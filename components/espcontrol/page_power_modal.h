#pragma once

#include "page_modal_runtime.h"
#include "page_power_readings.h"
#include "page_lvgl_dispatch.h"

namespace espcontrol::pages {
struct PagePowerModalStyle {
  void *owner{nullptr};
  bool (*resolve)(void *, PageModalToken, const ParsedCfg &, PagePowerModalStyle &){nullptr};
  DisplayProfile display{};
  uint32_t flow_color{DEFAULT_ACCENT_COLOR};
  const lv_font_t *font{nullptr};
  int columns{1}, rows{1}, gap{0}, pad{0}, radius{0};
  bool continuous{false};
};

// The scene owns the subscriptions. Only the open view holds a copy of the
// meter IDs, so deferred retirement never borrows a recycled cell or page.
class PagePowerModalPort final : public PageModalPort {
 public:
  PagePowerModalPort(PageArenaAllocator &allocator, PageEntityStateRuntime &graph,
                     const PagePowerModalStyle &style, void *owner, bool (*valid)(void *, PageBindingToken))
      : allocator_(allocator), graph_(graph), style_(style), owner_(owner), valid_(valid) {}
  bool install(PageModalRuntime &) { return style_.resolve && !power_flow_ui().card; }
  bool valid_origin(PageBindingToken token) const override { return valid_ && valid_(owner_, token); }
  ControlModalKind kind(const PageStore &store, ConfigurationHandle handle) const override {
    const auto *card = store.card(handle);
    return card && store.field(*card, CardField::TYPE) == "power"
        ? ControlModalKind::POWER_FLOW : ControlModalKind::NONE;
  }
  bool ready() const override { return !page_lvgl_dispatching() && !ha_read_coordinator().dispatching(); }
  bool connected() const override { return true; }
  uint32_t connection_generation() const override { return 0; }
  void *create(const PageStore &store, ConfigurationHandle handle, PageModalToken token) override {
    if (kind(store, handle) != ControlModalKind::POWER_FLOW || !ha_internal_heap_available("power flow"))
      return nullptr;
    const auto *card = store.card(handle);
    ParsedCfg config;
    config.type = "power";
    config.entity = store.field(*card, CardField::ENTITY);
    config.options = store.field(*card, CardField::OPTIONS);
    auto env = style_;
    if (!env.resolve(env.owner, token, config, env) || !env.font || !display_icon_font(env.display))
      return nullptr;
    auto *memory = allocator_.allocate(sizeof(Record));
    if (!memory) return nullptr;
    auto *record = new (memory) Record{};
    record->handle = handle;
    record->config = power::decode_config_v1(config);
    auto &view = record->view;
    view.display = env.display;
    view.palette = record->config.palette;
    view.flow_color = env.flow_color;
    view.label_font = env.font;
    view.grid_cols = env.columns;
    view.grid_rows = env.rows;
    view.grid_gap = env.gap;
    view.card_pad = env.pad;
    view.radius = env.radius;
    view.continuous_corners = env.continuous;
    view.integrated = !record->config.energy_entity.empty();
    view.has_soc = (record->config.installed_components & power::component_bit(power::Node::BATTERY)) &&
                   !record->config.battery_soc_entity.empty();
    return record;
  }
  bool initialize(void *pointer, PageModalToken) override {
    auto &record = *static_cast<Record *>(pointer);
    if (control_modal_active().kind != ControlModalKind::NONE) return false;
    refresh(record);
    power_flow_open(&record.view);
    return visible(pointer);
  }
  bool visible(void *pointer) const override {
    return power_flow_ui().card == &static_cast<Record *>(pointer)->view && power_flow_ui().shell.overlay;
  }
  void update(void *pointer, PageModalToken) override {
    auto &record = *static_cast<Record *>(pointer);
    if (visible(pointer) && !power_flow_ui().tab) power_flow_animate(lv_tick_get());
    const auto revision = graph_.revision();
    if (record.seen == revision) return;
    if (!graph_.changed_since(record.handle, record.seen)) {
      record.seen = revision;
      return;
    }
    // Bound normal bursts without postponing a disconnect or adding a timer.
    if (record.connection == graph_.connection_generation() && lv_tick_get() - record.updated < 200) return;
    refresh(record);
    power_flow_update(&record.view);
  }
  ControlModalDismissPolicy dismiss_policy(void *) const override { return ControlModalDismissPolicy::DISMISS; }
  void retire(void *pointer, PageModalClose) override {
    if (visible(pointer) && !page_lvgl_dispatching()) power_flow_hide();
  }
  void destroy(void *pointer) override {
    if (visible(pointer)) power_flow_hide();
    static_cast<Record *>(pointer)->~Record();
    allocator_.release(pointer, sizeof(Record));
  }
 private:
  struct Record {
    PowerCardCtx view;
    power::ConfigV1 config;
    ConfigurationHandle handle;
    uint64_t seen{};
    uint32_t connection{}, updated{}, stamps[2]{};
  };
  void refresh(Record &record) {
    const auto &c = record.config;
    auto &view = record.view;
    const bool reset = !record.seen || record.connection != graph_.connection_generation();
    record.seen = graph_.revision();
    record.connection = graph_.connection_generation();
    record.updated = lv_tick_get();
    if (view.integrated) {
      const auto frame = [&](const char *name) { return energy_frame(graph_, record.handle, c.energy_entity, name); };
      view.calculation = power::decode_live(frame("energy_live"), view.battery_soc);
      view.has_soc = view.battery_soc.valid();
      // Live power can change every second. Leave the daily totals
      // untouched until a statistics channel or the connection changes.
      const char *keys[] = {"energy_today","energy_cost"};
      std::string_view frames[2];
      view.report_changed = reset;
      for (size_t i=0; i<2; ++i) {
        const auto field = graph_.read_attribute(record.handle, c.energy_entity, keys[i]);
        if (field.status == PageEntityStatus::AVAILABLE) frames[i] = field.value;
        view.report_changed |= field.revision != record.stamps[i];
        record.stamps[i] = field.revision;
      }
      if (view.report_changed) power::decode_report(view.report,frames[0],frames[1]);
      return;
    }
    view.calculation = read_power_flow(graph_, record.handle,
        {{c.solar_entity, c.home_entity, c.grid_entity, c.battery_entity},
         {c.invert_grid, c.invert_battery}, c.installed_components});
    if (view.has_soc)
      view.battery_soc = read_power_measurement(graph_, record.handle, c.battery_soc_entity, power::Node::BATTERY, true);
  }
  PageArenaAllocator &allocator_;
  PageEntityStateRuntime &graph_;
  PagePowerModalStyle style_;
  void *owner_;
  bool (*valid_)(void *, PageBindingToken);
};
}  // namespace espcontrol::pages
