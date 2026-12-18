#pragma once

// Include after the Home Assistant radar action adapter.
#include <algorithm>
#include <new>
#include <string_view>
#include <utility>

#include "flights_radar_data.h"
#include "page_entity_state_runtime.h"
#include "page_modal_admission.h"

namespace espcontrol::pages {
// Reserve source records before publishing a layout. Entity names are views
// into the matching PageStore, never copies of the (potentially large) options.
class PageFlightsRadarRuntime final : public PageRuntimeResources {
 public:
  PageFlightsRadarRuntime(PageArenaAllocator& allocator, PageEntityStateRuntime& graph)
      : allocator_(allocator), graph_(graph) {}
  ~PageFlightsRadarRuntime() override {
    discard_prepared();
    retire_active();
  }
  PageFlightsRadarRuntime(const PageFlightsRadarRuntime&) = delete;
  PageFlightsRadarRuntime& operator=(const PageFlightsRadarRuntime&) = delete;

  struct Memory { size_t active_bytes, staged_bytes, sources; };
  Memory memory() const { return {active_.bytes, staged_.bytes, active_.count}; }

  bool prepare(const PageStore& store) override {
    discard_prepared();
    size_t cards = 0;
    for_each_sensor(store, [&](CardId, std::string_view) { ++cards; });
    if (!cards) return true;
    const size_t bytes = cards * sizeof(Source);
    auto* sources = static_cast<Source*>(allocator_.allocate(bytes));
    if (!sources) return false;
    staged_ = {sources, bytes, 0};
    for_each_sensor(store, [&](CardId id, std::string_view entity) {
      for (size_t i = 0; i < staged_.count; ++i)
        if (sources[i].entity == entity) return;
      new (sources + staged_.count++) Source{entity, id, 0};
    });
    return true;
  }
  void discard_prepared() override { release(staged_); }
  void activate_prepared(const PageStore& store) override {
    retire_active();
    active_ = std::exchange(staged_, Slot{});
    generation_ = store.generation();
    reset_deadlines(esphome::millis());
  }
  void retire_active() override {
    requests_.cancel();
    release(active_);
  }

  void loop() {
    if (!active_.count) return;
    const uint32_t now = esphome::millis();
    if (connection_ != ha_read_coordinator().connection_generation()) {
      requests_.cancel();
      reset_deadlines(now);
    }
    if (!ha_api_state_connected()) return;
    if (requests_.pending()) {
      if (now - started_ < TIMEOUT_MS) return;
      requests_.cancel();
    }
    if (static_cast<int32_t>(now - scan_due_) < 0) return;
    scan_due_ = now + REFRESH_MS;
    for (size_t i = 0; i < active_.count; ++i) {
      const auto index = next_;
      next_ = (next_ + 1) % active_.count;
      auto& source = active_.sources[index];
      if (static_cast<int32_t>(now - source.due) >= 0) {
        source.due = now + REFRESH_MS;
        if (!has_template(source)) {
          pending_index_ = index;
          started_ = now;
          // Space requests apart on dashboards with multiple distinct sensors.
          if (active_.count > 1) scan_due_ = now + 1000;
          requests_.start(source.entity, this, receive);
          return;
        }
      }
      if (static_cast<int32_t>(source.due - scan_due_) < 0) scan_due_ = source.due;
    }
  }

 private:
  static constexpr uint32_t REFRESH_MS = 30000, TIMEOUT_MS = 10000;
  struct Source {
    std::string_view entity;
    CardId card;
    uint32_t due;
  };
  struct Slot {
    Source* sources{nullptr};
    size_t bytes{0}, count{0};
  };
  void release(Slot& slot) {
    if (slot.sources) allocator_.release(slot.sources, slot.bytes);
    slot = {};
  }
  template<typename Visit>
  static void for_each_sensor(const PageStore& store, Visit visit) {
    for (PageId page = 0; page < store.page_count(); ++page) {
      for (CardId id : store.page(page)->runtime_cards()) {
        const auto& card = *store.card(id);
        if (store.field(card, CardField::TYPE) != "flights" ||
            admission::encoded_option(store.field(card, CardField::OPTIONS), "area") != "radar_view") continue;
        const auto entity = store.field(card, CardField::ENTITY);
        // Only validated sensor IDs can enter the response template.
        if (entity.size() <= 7 || entity.size() > 128 || entity.substr(0, 7) != "sensor.") continue;
        if (std::all_of(entity.begin() + 7, entity.end(), [](char c) {
              return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            })) visit(id, entity);
      }
    }
  }
  void reset_deadlines(uint32_t now) {
    connection_ = ha_read_coordinator().connection_generation();
    scan_due_ = now;
    next_ = 0;
    for (size_t i = 0; i < active_.count; ++i) active_.sources[i].due = now;
  }
  static bool is_projection(std::string_view value) {
    return value == "FR1" || value.substr(0, 4) == "FR1;";
  }
  bool has_template(const Source& source) {
    const auto data = graph_.read_attribute({generation_, source.card}, source.entity, "radar");
    return data.status == PageEntityStatus::AVAILABLE && data.value != "None" &&
           data.value != "unknown" && data.value != "unavailable" && !is_projection(data.value);
  }
  static void receive(void* owner, std::string_view payload) {
    auto& self = *static_cast<PageFlightsRadarRuntime*>(owner);
    if (self.connection_ != ha_read_coordinator().connection_generation() ||
        self.pending_index_ >= self.active_.count || !is_projection(payload)) return;
    const auto& source = self.active_.sources[self.pending_index_];
    // A subscribed template may have arrived while the lookup was in flight.
    if (!self.has_template(source))
      self.graph_.publish_attribute({self.generation_, source.card}, source.entity, "radar",
                                    flights_radar::complete_rows(payload));
  }

  PageArenaAllocator& allocator_;
  PageEntityStateRuntime& graph_;
  PageFlightsRadarRequests requests_;
  Slot active_, staged_;
  size_t next_{0}, pending_index_{0};
  uint32_t generation_{0}, connection_{0}, started_{0}, scan_due_{0};
};
}  // namespace espcontrol::pages
