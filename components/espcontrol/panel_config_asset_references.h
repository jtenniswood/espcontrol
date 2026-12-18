#pragma once

#include "configuration_buffer.h"
#include "legacy_card_config.h"
#include "panel_config_document.h"
#include "panel_config_document_v2.h"
#include "panel_config_representation.h"

#include <map>

namespace espcontrol {

namespace card_asset_detail {
using namespace configuration;
using Kind = PanelConfigV2Kind;
constexpr auto OPTIONS = static_cast<size_t>(PanelConfigV2Field::OPTIONS);

inline bool version_two(const uint8_t *document, size_t size) {
  return document && size >= PANEL_CONFIG_HEADER_SIZE &&
      panel_config_v2_detail::u16(document + 4) == PANEL_CONFIG_DOCUMENT_VERSION_2;
}

inline bool read_graph(PanelConfigV2Reader &reader, ConfigurationBuffer &scratch) {
  size_t bytes = 0;
  if (reader.workspace_bytes(&bytes) != PanelConfigStatus::OK ||
      !bytes || bytes > PANEL_CONFIG_CONVERSION_MAX_WORKSPACE) return false;
  auto *index = scratch.allocate(bytes);
  return index && reader.validate(index, bytes) == PanelConfigStatus::OK;
}

inline bool clear_graph(uint8_t *document, size_t &size, size_t capacity, const std::string &id,
                        ConfigurationBuffer::Allocate allocate, ConfigurationBuffer::Release release) {
  ConfigurationBuffer scratch(allocate, release);
  PanelConfigV2Reader reader(document, size);
  if (!read_graph(reader, scratch)) return false;
  bool changed = false;
  uint16_t max_string = 0;
  for (size_t i = 0; i < reader.record_count(); ++i) {
    PanelConfigV2Record row;
    if (!reader.record(i, &row)) return false;
    if (row.kind == Kind::STRING) max_string = std::max(max_string, row.id);
    if (row.kind == Kind::CARD && !changed) {
      std::string options(reader.string(row.fields[OPTIONS]));
      if (clear_card_background_option(options, id)) changed = true;
    }
  }
  if (!changed) return true;

  ConfigurationBuffer references(allocate, release);
  const size_t bitmap_bytes = size_t(max_string) / 8 + 1;
  auto *used = references.allocate(bitmap_bytes);
  if (!used) return false;
  std::memset(used, 0, bitmap_bytes);
  auto keep = [&](uint16_t key) {
    if (key <= max_string) used[key / 8] |= 1u << (key % 8);
  };

  ConfigurationBuffer rewritten(allocate, release);
  auto *output = rewritten.allocate(capacity);
  if (!output) return false;
  PanelConfigV2Writer writer(output, capacity);
  if (writer.begin() != PanelConfigStatus::OK) return false;
  // An option can share its string with a label or another field. Give the
  // changed value its own identity and keep all unrelated records intact.
  std::map<std::string, uint16_t> additions;
  uint16_t next_id = 1;
  auto add_string = [&](const std::string &text, uint16_t &identity) {
    if (text.empty()) { identity = 0; return true; }
    const auto existing = additions.find(text);
    if (existing != additions.end()) { identity = existing->second; return true; }
    PanelConfigV2Record row;
    for (size_t i = 0; i < reader.record_count(); ++i) {
      if (!reader.record(i, &row)) return false;
      if (row.kind == Kind::STRING && row.text == text) {
        identity = row.id;
        additions.emplace(text, identity);
        return true;
      }
    }
    while (next_id != PANEL_CONFIG_V2_NO_ID && reader.record(Kind::STRING, next_id, &row))
      ++next_id;
    if (next_id == PANEL_CONFIG_V2_NO_ID) return false;
    identity = next_id++;
    row = {};
    row.kind = Kind::STRING;
    row.id = identity;
    row.text = text;
    if (writer.append(row) != PanelConfigStatus::OK) return false;
    additions.emplace(text, identity);
    return true;
  };
  for (size_t i = 0; i < reader.record_count(); ++i) {
    PanelConfigV2Record row;
    if (!reader.record(i, &row)) return false;
    if (row.kind == Kind::CARD) {
      std::string options(reader.string(row.fields[OPTIONS]));
      if (clear_card_background_option(options, id)) {
        if (!add_string(options, row.fields[OPTIONS])) return false;
        if (!row.fields[OPTIONS]) row.field_mask &= ~(uint16_t{1} << OPTIONS);
        if (row.flags & PANEL_CONFIG_V2_RAW_SOURCE) {
          PanelConfigV2Record page;
          if (!reader.record(Kind::PAGE, row.first, &page)) return false;
          std::string raw(reader.string(row.raw_source));
          if (row.first != 0) {
            const std::string prefix = (page.flags & PANEL_CONFIG_V2_COMPACT_IMPORT) ? "~B|" : "B|";
            raw.insert(0, prefix);
            if (!clear_subpage_background_references(raw, id)) return false;
            raw.erase(0, prefix.size());
          } else if (!clear_card_background_reference(raw, id)) {
            return false;
          }
          if (!add_string(raw, row.raw_source)) return false;
        }
      }
    }
    if (row.kind == Kind::STRING) continue;
    if (row.kind == Kind::ENTITY) keep(row.first);
    if (row.kind == Kind::PAGE) keep(row.third);
    if (row.kind == Kind::SETTING) { keep(row.id); keep(row.first); }
    if (row.kind == Kind::CARD) {
      keep(row.raw_source);
      for (size_t field = 0; field < row.fields.size(); ++field)
        if (field != size_t(PanelConfigV2Field::ENTITY) && field != size_t(PanelConfigV2Field::SENSOR))
          keep(row.fields[field]);
    }
    if (writer.append(row) != PanelConfigStatus::OK) return false;
  }
  for (size_t i = 0; i < reader.record_count(); ++i) {
    PanelConfigV2Record row;
    if (!reader.record(i, &row)) return false;
    if (row.kind == Kind::STRING && (used[row.id / 8] & (1u << (row.id % 8))) &&
        writer.append(row) != PanelConfigStatus::OK) return false;
  }
  const size_t work_bytes = writer.workspace_bytes();
  if (work_bytes > PANEL_CONFIG_CONVERSION_MAX_WORKSPACE) return false;
  auto *index = scratch.allocate(work_bytes);
  size_t updated_size = 0;
  if (!index || writer.finish(index, work_bytes, &updated_size) != PanelConfigStatus::OK) return false;
  std::memcpy(document, output, updated_size);
  size = updated_size;
  return true;
}
}  // namespace card_asset_detail

// A malformed/unreadable document must never authorize image deletion.
inline bool panel_config_references_asset(const uint8_t *document, size_t size,
                                         const std::string &id, bool &referenced,
                                         configuration::ConfigurationBuffer::Allocate allocate =
                                             configuration::ConfigurationBuffer::allocate_host,
                                         configuration::ConfigurationBuffer::Release release =
                                             configuration::ConfigurationBuffer::release_host) {
  using namespace configuration;
  if (card_asset_detail::version_two(document, size)) {
    ConfigurationBuffer scratch(allocate, release);
    PanelConfigV2Reader reader(document, size);
    if (!card_asset_detail::read_graph(reader, scratch)) return false;
    referenced = false;
    for (size_t i = 0; i < reader.record_count(); ++i) {
      PanelConfigV2Record row;
      if (!reader.record(i, &row)) return false;
      if (row.kind != PanelConfigV2Kind::CARD) continue;
      std::string options(reader.string(row.fields[card_asset_detail::OPTIONS]));
      if (clear_card_background_option(options, id)) {
        referenced = true;
        break;
      }
    }
    return true;
  }
  PanelConfigReader reader(document, size);
  if (reader.begin() != PanelConfigStatus::OK) return false;
  referenced = false;
  PanelConfigRecord record;
  PanelConfigStatus status;
  while ((status = reader.next(&record)) == PanelConfigStatus::OK) {
    if (record.type != PanelConfigRecordType::BUTTON &&
        record.type != PanelConfigRecordType::SUBPAGE) continue;
    const std::string value(reinterpret_cast<const char *>(record.value), record.value_size);
    referenced |= record.type == PanelConfigRecordType::BUTTON
        ? card_config_references_asset(value, id)
        : subpage_config_references_asset(value, id);
  }
  return status == PanelConfigStatus::END;
}

// Removing an option only shrinks records. Copy each record before writing it
// so the reader can safely advance through the original document in place.
inline bool clear_panel_config_asset_references(uint8_t *document, size_t &size,
                                               const std::string &id) {
  using namespace configuration;
  PanelConfigReader reader(document, size);
  if (reader.begin() != PanelConfigStatus::OK) return false;
  PanelConfigWriter writer(document, size);
  if (writer.begin() != PanelConfigStatus::OK) return false;
  PanelConfigRecord record;
  PanelConfigStatus status;
  while ((status = reader.next(&record)) == PanelConfigStatus::OK) {
    std::string value(reinterpret_cast<const char *>(record.value), record.value_size);
    const auto *bytes = reinterpret_cast<const uint8_t *>(value.data());
    switch (record.type) {
      case PanelConfigRecordType::DEVICE_PROFILE:
        status = writer.append_device_profile(bytes, value.size());
        break;
      case PanelConfigRecordType::BUTTON:
        clear_card_background_reference(value, id);
        status = writer.append_button(record.slot, reinterpret_cast<const uint8_t *>(value.data()), value.size());
        break;
      case PanelConfigRecordType::SUBPAGE:
        clear_subpage_background_references(value, id);
        status = writer.append_subpage(record.slot, reinterpret_cast<const uint8_t *>(value.data()), value.size());
        break;
      case PanelConfigRecordType::SETTING: {
        const std::string key(reinterpret_cast<const char *>(record.key), record.key_size);
        status = writer.append_setting(reinterpret_cast<const uint8_t *>(key.data()), key.size(), bytes, value.size());
        break;
      }
    }
    if (status != PanelConfigStatus::OK) return false;
  }
  return status == PanelConfigStatus::END && writer.finish(&size) == PanelConfigStatus::OK;
}

inline bool clear_panel_config_asset_references(
    uint8_t *document, size_t &size, size_t capacity, const std::string &id,
    configuration::ConfigurationBuffer::Allocate allocate =
        configuration::ConfigurationBuffer::allocate_host,
    configuration::ConfigurationBuffer::Release release =
        configuration::ConfigurationBuffer::release_host) {
  if (size > capacity) return false;
  if (card_asset_detail::version_two(document, size))
    return card_asset_detail::clear_graph(document, size, capacity, id, allocate, release);
  return clear_panel_config_asset_references(document, size, id);
}

}  // namespace espcontrol
