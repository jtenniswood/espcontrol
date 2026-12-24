#include "page_store.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <tuple>

#include "button_grid_subpage_parser.h"
#include "panel_config_document.h"
#include "panel_config_projection.h"

namespace espcontrol::pages {
namespace {

using namespace espcontrol::configuration;

struct SourceValue {
  const uint8_t *data{nullptr};
  size_t size{0};
  std::string text() const {
    return data == nullptr ? std::string{} :
      std::string(reinterpret_cast<const char *>(data), size);
  }
};

bool overlaps(const void *a, size_t a_size, const void *b, size_t b_size) {
  if (a_size == 0 || b_size == 0) return false;
  const uintptr_t left = reinterpret_cast<uintptr_t>(a);
  const uintptr_t right = reinterpret_cast<uintptr_t>(b);
  return left <= right ? right - left < a_size : left - right < b_size;
}

std::string subpage_order(const std::string &value) {
  const size_t start = !value.empty() && value.front() == '~' ? 1 : 0;
  return value.substr(start, value.find('|', start) - start);
}

// Temporary graph lookup/grouping lives in caller-owned scratch, never in the
// retained store or a table sized for the entire uint16 identity namespace.
struct V2StageState {
  std::array<uint16_t, PANEL_CONFIG_MAX_SLOT_COUNT> roots{};
  std::array<PageId, PANEL_CONFIG_MAX_SLOT_COUNT> first_level_pages{};
  char *decoded{nullptr};
};
constexpr size_t V2_STAGE_FIXED = (sizeof(V2StageState) + 7) & ~size_t(7);
struct V2Position {
  uint16_t page, slot, card;
};

// Runtime order is Home, then first-level pages by slot, then nested pages
// by their parent's Home slot and their own slot. Home has both slots zero.
struct V2PagePosition {
  uint16_t page, parent_slot, owner_slot;
};
static_assert(alignof(V2PagePosition) == alignof(V2Position));

size_t staging_bytes(const PanelConfigV2Reader::Layout &layout) {
  return V2_STAGE_FIXED + layout.index_bytes + layout.child_cards * sizeof(V2Position) +
      layout.pages * sizeof(V2PagePosition) +
      (layout.has_raw_cards ? PANEL_CONFIG_V2_MAX_STRING_BYTES : 0);
}

}  // namespace

class PageStoreBuilder {
 public:
  PageStoreBuilder(uint8_t *arena, size_t capacity, uint32_t generation)
      : arena_(arena), capacity_(capacity) {
    store_.arena_ = arena;
    store_.arena_capacity_ = capacity;
    store_.generation_ = generation;
  }

  PageStoreStatus build(const uint8_t *document, size_t size,
                       const DeviceUiLimits &limits, PageStore *output) {
    PanelConfigReader reader(document, size);
    if (reader.validate() != PanelConfigStatus::OK)
      return PageStoreStatus::INVALID_DOCUMENT;

    std::array<SourceValue, PANEL_CONFIG_MAX_SLOT_COUNT> buttons{};
    std::array<SourceValue, PANEL_CONFIG_MAX_SLOT_COUNT> subpages{};
    SourceValue order;
    reader.begin();
    PanelConfigRecord record;
    while (reader.next(&record) == PanelConfigStatus::OK) {
      if (record.type == PanelConfigRecordType::DEVICE_PROFILE) {
        if (std::string_view(reinterpret_cast<const char *>(record.value),
                             record.value_size) != limits.device_profile)
          return PageStoreStatus::PROFILE_MISMATCH;
      } else if (record.type == PanelConfigRecordType::BUTTON) {
        buttons[record.slot - 1] = {record.value, record.value_size};
      } else if (record.type == PanelConfigRecordType::SUBPAGE) {
        subpages[record.slot - 1] = {record.value, record.value_size};
      } else if (record.type == PanelConfigRecordType::SETTING &&
                 std::string_view(reinterpret_cast<const char *>(record.key),
                                  record.key_size) == "button_order") {
        order = {record.value, record.value_size};
      }
    }

    // Count stored definitions, including source slots hidden by the profile
    // or orientation. Never size the runtime for a larger device by default.
    size_t root_count = limits.slot_count;
    for (size_t i = root_count; i < buttons.size(); ++i) {
      if (buttons[i].data != nullptr || subpages[i].data != nullptr)
        root_count = i + 1;
    }
    size_t page_count = 1;
    size_t card_count = root_count;
    for (size_t i = 0; i < root_count; ++i) {
      const bool folder = parse_cfg(buttons[i].text()).type == "subpage";
      if (!folder && subpages[i].data == nullptr) continue;
      ++page_count;
      card_count += parse_subpage_config(subpages[i].text()).size();
    }
    if (card_count >= NO_CARD) return PageStoreStatus::INVALID_DOCUMENT;

    auto *pages = take<PageDefinition>(page_count);
    auto *cards = take<CardDefinition>(card_count);
    auto *source = take<uint8_t>(size);
    if (pages == nullptr || cards == nullptr || source == nullptr)
      return PageStoreStatus::BUFFER_TOO_SMALL;
    std::memcpy(source, document, size);
    store_.pages_ = pages;
    store_.cards_ = cards;
    store_.source_ = source;
    store_.page_count_ = page_count;
    store_.card_count_ = card_count;
    store_.strings_begin_ = offset_;
    store_.memory_.record_bytes = page_count * sizeof(PageDefinition) +
                                  card_count * sizeof(CardDefinition);
    store_.memory_.source_bytes = size;
    pages[0].card_count = root_count;
    pages[0].navigable = true;
    pages[0].order = intern(order.text());
    set_runtime_cards(pages[0], limits, true);

    PageId next_page = 1;
    CardId next_card = root_count;
    for (size_t i = 0; i < root_count; ++i) {
      const ParsedCfg parsed = parse_cfg(buttons[i].text());
      set_card(cards[i], parsed, i + 1);
      if (parsed.type != "subpage" && subpages[i].data == nullptr) continue;
      auto &page = pages[next_page];
      page.parent = 0;
      page.owner = i;
      page.first_card = next_card;
      page.navigable = parsed.type == "subpage" && i < limits.slot_count;
      if (page.navigable) cards[i].target = next_page;
      const std::string raw = subpages[i].text();
      page.order = intern(subpage_order(raw));
      const auto children = parse_subpage_config(raw);
      page.card_count = children.size();
      set_runtime_cards(page, limits);
      for (size_t child = 0; child < children.size(); ++child) {
        // This is precisely the existing subpage-to-grid interpretation,
        // including generated card normalization and compact field decoding.
        set_card(cards[next_card++], parsed_cfg_from_subpage_btn(children[child]), child + 1);
      }
      ++next_page;
    }
    if (failed_) return PageStoreStatus::BUFFER_TOO_SMALL;
    store_.memory_.arena_bytes = offset_;
    store_.memory_.string_bytes = offset_ - store_.strings_begin_;
    *output = store_;
    return PageStoreStatus::OK;
  }

  PageStoreStatus build_v2(const uint8_t *document, size_t size,
      const DeviceUiLimits &limits, void *workspace, const PanelConfigV2Reader::Layout &layout,
      PageStore *output) {
    auto *state = new (workspace) V2StageState{};
    auto *index = static_cast<uint8_t *>(workspace) + V2_STAGE_FIXED;
    PanelConfigV2Reader reader(document, size);
    if (reader.validate(index, layout.index_bytes) != PanelConfigStatus::OK)
      return PageStoreStatus::INVALID_DOCUMENT;

    auto *positions = reinterpret_cast<V2Position *>(index + layout.index_bytes);
    auto *pages = reinterpret_cast<V2PagePosition *>(positions + layout.child_cards);
    if (layout.has_raw_cards) state->decoded = reinterpret_cast<char *>(pages + layout.pages);
    return build_v2_pages(reader, document, size, limits, *state, positions, pages, output);
  }

 private:
  void set_runtime_cards(PageDefinition &page, const DeviceUiLimits &limits, bool root = false) {
    static_assert(MAX_GRID_SLOTS <= 32, "Page membership must cover the renderer's card IDs");
    // Trailing empty folders have no cards to look up. Keep them navigable
    // while bounding searches to the pages that can own a card.
    if (page.card_count) store_.last_card_page_ = static_cast<PageId>(&page - store_.pages_);
    page.runtime_card_mask = 0;
    if (page.navigable) {
      const size_t capacity = root ? limits.slot_count : limits.cards_per_subpage;
      if (root || page.card_count <= capacity) {
        // Keep the established state ownership for ordinary saved pages.
        const size_t count = std::min<size_t>(page.card_count, capacity);
        page.runtime_card_mask = count == 32 ? UINT32_MAX : (uint32_t{1} << count) - 1;
      } else {
        // With retained extra rows, Back does not imply that the final row is
        // hidden: the actual order may place that row in any visible cell.
        store_.memory_.arena_bytes = offset_;
        SubpageOrder order;
        parse_subpage_order(std::string(store_.string(page.order)), limits.slot_count, page.card_count, order);
        for (size_t position = 0; position < limits.slot_count; ++position) {
          const int slot = order.positions[position];
          const size_t cell = order.has_back_token ? position : position + 1;
          if (cell < limits.slot_count && slot > 0 && slot <= 32)
            page.runtime_card_mask |= uint32_t{1} << (slot - 1);
        }
      }
    }
    page.runtime_card_count = __builtin_popcount(page.runtime_card_mask);
  }
  static bool normalize_v2(PanelConfigV2Reader &reader,const PanelConfigV2Record &card,
                          bool child,bool compact,V2StageState &state,ParsedCfg *parsed) {
    using namespace panel_config_projection_detail;
    const auto fields=saved_fields(reader,card,child);
    if(card.flags==PANEL_CONFIG_V2_RAW_SOURCE) {
      Fields raw;
      if(!raw_fields(reader.string(card.raw_source),child,compact,state.decoded,
                     PANEL_CONFIG_V2_MAX_STRING_BYTES,&raw) || raw!=fields)return false;
    }
    ParsedCfg saved{std::string(fields[0]),std::string(fields[1]),std::string(fields[2]),
      std::string(fields[3]),std::string(fields[4]),std::string(fields[5]),
      std::string(fields[6]),std::string(fields[7]),std::string(fields[8])};
    if(child) {
      SubpageBtn button{std::move(saved.entity), std::move(saved.label), std::move(saved.icon),
        std::move(saved.icon_on), std::move(saved.sensor), std::move(saved.unit),
        std::move(saved.type), std::move(saved.precision), std::move(saved.options)};
      *parsed=parsed_cfg_from_subpage_btn(normalize_subpage_btn(std::move(button)));
    } else *parsed=normalize_parsed_cfg(std::move(saved));
    return true;
  }

  PageStoreStatus build_v2_pages(PanelConfigV2Reader &reader, const uint8_t *document, size_t size,
      const DeviceUiLimits &limits, V2StageState &state, V2Position *positions,
      V2PagePosition *page_positions, PageStore *output) {
    using Kind = PanelConfigV2Kind;
    using Row = PanelConfigV2Record;
    size_t position_count = 0, page_count = 0, root_count = limits.slot_count;
    Row row, root;
    reader.record(Kind::PAGE, 0, &root);
    for (size_t i = 0; i < reader.record_count(); ++i) {
      reader.record(i, &row);
      if (row.kind == Kind::DEVICE_PROFILE && row.text != limits.device_profile)
        return PageStoreStatus::PROFILE_MISMATCH;
      if (row.kind == Kind::SETTING && reader.string(row.id) == "button_order" &&
          reader.string(row.first) != reader.string(root.third))
        return PageStoreStatus::INVALID_DOCUMENT;
      if (row.kind == Kind::CARD) {
        // The reader checks navigation targets. Every folder also needs a link.
        if (reader.string(row.fields[size_t(PanelConfigV2Field::TYPE)]) == "subpage") {
          Row navigation;
          if (!reader.record(Kind::NAVIGATION, row.id, &navigation))
            return PageStoreStatus::INVALID_DOCUMENT;
        }
        if (row.first) {
          new (positions + position_count++) V2Position{row.first, row.second, row.id};
        } else {
          if (row.second > state.roots.size()) return PageStoreStatus::INVALID_DOCUMENT;
          state.roots[row.second - 1] = row.id;
          root_count = std::max(root_count, size_t(row.second));
        }
      }
      if (row.kind != Kind::PAGE) continue;
      uint16_t parent_slot = 0, owner_slot = 0;
      if (row.id) {
        if (limits.max_navigation_depth < (row.first ? 2 : 1))
          return PageStoreStatus::INVALID_DOCUMENT;
        Row owner;
        reader.record(Kind::CARD, row.second, &owner);
        owner_slot = owner.second;
        if (row.first) {
          Row parent, root_owner;
          reader.record(Kind::PAGE, row.first, &parent);
          reader.record(Kind::CARD, parent.second, &root_owner);
          parent_slot = root_owner.second;
        }
      }
      new (page_positions + page_count++) V2PagePosition{row.id, parent_slot, owner_slot};
    }
    if (page_count >= NO_PAGE) return PageStoreStatus::INVALID_DOCUMENT;
    std::sort(page_positions, page_positions + page_count, [](const auto &a, const auto &b) {
      return std::tie(a.parent_slot, a.owner_slot) < std::tie(b.parent_slot, b.owner_slot);
    });
    // Graph validation guarantees one page per owner and one card per slot.
    // Root card slots were checked above before indexing this lookup.
    for (size_t i = 1; i < page_count && !page_positions[i].parent_slot; ++i)
      state.first_level_pages[page_positions[i].owner_slot - 1] = static_cast<PageId>(i);
    const size_t card_count = root_count + position_count;
    if (card_count >= NO_CARD) return PageStoreStatus::INVALID_DOCUMENT;
    std::sort(positions, positions + position_count, [](const auto &a, const auto &b) {
      return std::tie(a.page, a.slot) < std::tie(b.page, b.slot);
    });
    // All child references have validated parents. Check the sorted runs once,
    // including stored children outside the visible grid, before using slot offsets.
    for (size_t i = 0; i < position_count; ++i) {
      const auto &child = positions[i];
      const auto expected = i && positions[i - 1].page == child.page ? positions[i - 1].slot + 1 : 1;
      if (child.slot != expected) return PageStoreStatus::INVALID_DOCUMENT;
    }
    auto range = [&](uint16_t page) {
      auto *begin = std::lower_bound(positions, positions + position_count, page,
          [](const V2Position &position, uint16_t id) { return position.page < id; });
      auto *end = begin;
      while (end != positions + position_count && end->page == page) ++end;
      return std::make_pair(begin, end);
    };
    auto *pages=take<PageDefinition>(page_count);auto *cards=take<CardDefinition>(card_count);
    auto *source=take<uint8_t>(size);
    if(!pages || !cards || !source)return PageStoreStatus::BUFFER_TOO_SMALL;
    std::memcpy(source,document,size);
    store_.pages_=pages;store_.cards_=cards;store_.source_=source;
    store_.page_count_=page_count;store_.card_count_=card_count;
    store_.source_version_=PANEL_CONFIG_DOCUMENT_VERSION_2;store_.strings_begin_=offset_;
    store_.memory_.record_bytes=page_count*sizeof(PageDefinition)+card_count*sizeof(CardDefinition);
    store_.memory_.source_bytes=size;
    pages[0].card_count=root_count;
    pages[0].navigable=true;pages[0].order=intern(reader.string(root.third));
    set_runtime_cards(pages[0],limits,true);
    for(size_t slot=0;slot<root_count;++slot) {
      ParsedCfg parsed;
      if(state.roots[slot]) {
        reader.record(Kind::CARD,state.roots[slot],&row);
        if(!normalize_v2(reader,row,false,false,state,&parsed) ||
           (row.flags==PANEL_CONFIG_V2_ABSENT_IMPORT && !state.first_level_pages[slot]))return PageStoreStatus::INVALID_DOCUMENT;
      } else parsed = parse_cfg("");
      set_card(cards[slot],parsed,slot+1);
    }
    CardId next_card=root_count;
    for(size_t index=1;index<page_count;++index) {
      const auto &position=page_positions[index];Row page;
      reader.record(Kind::PAGE,position.page,&page);
      auto &target=pages[index];
      target.first_card=next_card;target.order=intern(reader.string(page.third));
      const auto children=range(position.page);target.card_count=children.second-children.first;
      for(auto *child=children.first;child!=children.second;++child) {
        ParsedCfg parsed;reader.record(Kind::CARD,child->card,&row);
        if(row.flags==PANEL_CONFIG_V2_ABSENT_IMPORT ||
           !normalize_v2(reader,row,true,page.flags==PANEL_CONFIG_V2_COMPACT_IMPORT,state,&parsed))
          return PageStoreStatus::INVALID_DOCUMENT;
        set_card(cards[next_card++],parsed,child->slot);
      }
      // Parents precede children. Home includes empty slots, and saved child
      // slots were checked for contiguity before the arena was allocated.
      target.parent = position.parent_slot ? state.first_level_pages[position.parent_slot - 1] : 0;
      const auto &parent_page = pages[target.parent];
      target.owner = parent_page.first_card + position.owner_slot - 1;
      Row navigation;
      const bool navigable = reader.record(Kind::NAVIGATION, page.second, &navigation);
      if (page.flags == PANEL_CONFIG_V2_ABSENT_IMPORT &&
          (page.third || target.card_count || !navigable))
        return PageStoreStatus::INVALID_DOCUMENT;
      target.navigable=navigable && parent_page.includes_runtime_card(target.owner);
      set_runtime_cards(target,limits);
      if(target.navigable)cards[target.owner].target=index;
    }
    if(failed_)return PageStoreStatus::BUFFER_TOO_SMALL;
    store_.memory_.arena_bytes=offset_;store_.memory_.string_bytes=offset_-store_.strings_begin_;
    *output=store_;return PageStoreStatus::OK;
  }

  template<typename T> T *take(size_t count) {
    const size_t padding = (alignof(T) - offset_ % alignof(T)) % alignof(T);
    if (padding > capacity_ - offset_) return nullptr;
    offset_ += padding;
    if (count > (capacity_ - offset_) / sizeof(T)) return nullptr;
    T *result = reinterpret_cast<T *>(arena_ + offset_);
    for (size_t i = 0; i < count; ++i) new (result + i) T{};
    offset_ += sizeof(T) * count;
    return result;
  }

  StringId intern(std::string_view value) {
    if (value.empty() || failed_) return EMPTY_STRING;
    for (size_t cursor = store_.strings_begin_; cursor < offset_;) {
      uint32_t length;
      std::memcpy(&length, arena_ + cursor, sizeof(length));
      cursor += sizeof(length);
      if (length == value.size() &&
          std::memcmp(arena_ + cursor, value.data(), length) == 0)
        return cursor;
      cursor += length;
    }
    if (capacity_ - offset_ < sizeof(uint32_t) ||
        value.size() > capacity_ - offset_ - sizeof(uint32_t)) {
      failed_ = true;
      return EMPTY_STRING;
    }
    const auto length = static_cast<uint32_t>(value.size());
    std::memcpy(arena_ + offset_, &length, sizeof(length));
    offset_ += sizeof(length);
    const StringId id = offset_;
    std::memcpy(arena_ + offset_, value.data(), value.size());
    offset_ += value.size();
    ++store_.memory_.string_count;
    return id;
  }

  void set_card(CardDefinition &card, const ParsedCfg &parsed, uint16_t slot) {
    card.slot = slot;
    card.fields = {intern(parsed.entity), intern(parsed.label), intern(parsed.icon),
      intern(parsed.icon_on), intern(parsed.sensor), intern(parsed.unit),
      intern(parsed.type), intern(parsed.precision), intern(parsed.options)};
  }

  uint8_t *arena_;
  size_t capacity_;
  size_t offset_{0};
  bool failed_{false};
  PageStore store_;
};

PageStoreStatus PageStore::stage_v1(const uint8_t *document, size_t size,
    const DeviceUiLimits &limits, uint32_t generation, void *arena,
    size_t capacity, PageStore *output) {
  if (document == nullptr || arena == nullptr || output == nullptr ||
      limits.device_profile == nullptr || limits.slot_count == 0 ||
      limits.slot_count > PANEL_CONFIG_MAX_SLOT_COUNT ||
      capacity > UINT32_MAX ||
      reinterpret_cast<uintptr_t>(arena) % alignof(PageDefinition) != 0 ||
      reinterpret_cast<uintptr_t>(arena) % alignof(CardDefinition) != 0 ||
      overlaps(document, size, arena, capacity) ||
      overlaps(output, sizeof(*output), arena, capacity) ||
      overlaps(output->arena_, output->arena_capacity_, arena, capacity))
    return PageStoreStatus::INVALID_ARGUMENT;
  return PageStoreBuilder(static_cast<uint8_t *>(arena), capacity, generation)
      .build(document, size, limits, output);
}

PageStoreStatus PageStore::v2_workspace_bytes(const uint8_t *document,
    size_t size, size_t *bytes) {
  if (!bytes || overlaps(document, size, bytes, sizeof(*bytes)))
    return PageStoreStatus::INVALID_ARGUMENT;
  const auto layout = PanelConfigV2Reader(document, size).measure();
  *bytes = layout.index_bytes ? staging_bytes(layout) : 0;
  if (!layout.index_bytes) return PageStoreStatus::INVALID_DOCUMENT;
  return PageStoreStatus::OK;
}

PageStoreStatus PageStore::stage_v2(const uint8_t *document, size_t size,
    const DeviceUiLimits &limits, uint32_t generation, void *arena, size_t capacity,
    void *workspace, size_t workspace_capacity, PageStore *output) {
  if (!document || !arena || !output || !workspace || !limits.device_profile ||
      !limits.slot_count || limits.slot_count > PANEL_CONFIG_MAX_SLOT_COUNT || capacity > UINT32_MAX ||
      reinterpret_cast<uintptr_t>(arena) % alignof(PageDefinition) ||
      reinterpret_cast<uintptr_t>(arena) % alignof(CardDefinition) ||
      reinterpret_cast<uintptr_t>(workspace) % 8 ||
      overlaps(document, size, arena, capacity) || overlaps(document, size, workspace, workspace_capacity) ||
      overlaps(output, sizeof(*output), document, size) ||
      overlaps(output, sizeof(*output), arena, capacity) ||
      overlaps(output, sizeof(*output), workspace, workspace_capacity) ||
      overlaps(arena, capacity, workspace, workspace_capacity) ||
      overlaps(output->arena_, output->arena_capacity_, arena, capacity) ||
      overlaps(output->arena_, output->arena_capacity_, workspace, workspace_capacity))
    return PageStoreStatus::INVALID_ARGUMENT;
  const auto layout = PanelConfigV2Reader(document, size).measure();
  if (!layout.index_bytes) return PageStoreStatus::INVALID_DOCUMENT;
  if (workspace_capacity < staging_bytes(layout)) return PageStoreStatus::BUFFER_TOO_SMALL;
  return PageStoreBuilder(static_cast<uint8_t *>(arena), capacity, generation)
      .build_v2(document, size, limits, workspace, layout, output);
}

PageStoreStatus PageStore::relocate(void *destination) {
  if (!destination || reinterpret_cast<uintptr_t>(destination) % alignof(PageDefinition) ||
      reinterpret_cast<uintptr_t>(destination) % alignof(CardDefinition) ||
      overlaps(destination, memory_.arena_bytes, arena_, arena_capacity_))
    return PageStoreStatus::INVALID_ARGUMENT;

  // Both formats store pages, cards, then the source document and strings.
  // All links and string IDs are relative, so only the view pointers move.
  auto *bytes = static_cast<uint8_t *>(destination);
  auto *pages = reinterpret_cast<PageDefinition *>(bytes);
  auto *cards = reinterpret_cast<CardDefinition *>(bytes +
      (reinterpret_cast<const uint8_t *>(cards_) - arena_));
  const size_t source_offset = source_ - arena_;
  std::uninitialized_copy_n(pages_, page_count_, pages);
  std::uninitialized_copy_n(cards_, card_count_, cards);
  std::memcpy(bytes + source_offset, source_, memory_.arena_bytes - source_offset);
  arena_ = bytes;
  arena_capacity_ = memory_.arena_bytes;
  pages_ = pages;
  cards_ = cards;
  source_ = bytes + source_offset;
  return PageStoreStatus::OK;
}

std::string_view PageStore::string(StringId id) const {
  if (id == EMPTY_STRING || id < strings_begin_ + sizeof(uint32_t) ||
      id > memory_.arena_bytes) return {};
  uint32_t length;
  std::memcpy(&length, arena_ + id - sizeof(length), sizeof(length));
  if (length > memory_.arena_bytes - id) return {};
  return {reinterpret_cast<const char *>(arena_ + id), length};
}

}  // namespace espcontrol::pages
