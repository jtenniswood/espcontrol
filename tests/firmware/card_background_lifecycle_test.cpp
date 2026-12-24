#include "card_background_rendering.cpp"

using namespace espcontrol::card_background;
using espcontrol::assets;

void switch_pages(const GridConfig &grid) {
  lv_obj_t first, second, buttons[2][MAX_GRID_SLOTS];
  reset_image_pool(grid);
  for (int page = 0; page < 2; ++page) {
    for (int i = 0; i < MAX_GRID_SLOTS; ++i) {
      auto &button = buttons[page][i];
      button.parent = page ? &second : &first;
      BtnSlot slot{&button};
      // Reverse order so a retained frame can't be selected by position.
      apply_image(slot, {std::to_string(page ? MAX_GRID_SLOTS - i - 1 : i)});
    }
  }
  activate_page(grid, visible = &first);
  assert(reads == MAX_GRID_SLOTS);
  bytes_read = reads = layouts = releases = clears = 0;
  activate_page(grid, visible = &second);
  for (int i = 0; i < MAX_GRID_SLOTS; ++i) {
    assert(!widgets[i]->source && widgets[i]->hidden);
    auto *widget = widgets[MAX_GRID_SLOTS + i];
    assert(!widget->hidden && widget->source);
    const auto *image = static_cast<const Image *>(widget->source);
    assert(image->key == "card-image:" + std::to_string(MAX_GRID_SLOTS - i - 1));
  }
  std::printf("20-card switch: %d cache reads, %zu copied bytes, %d releases, %d clears, %d layouts\n",
              reads, bytes_read, releases, clears, layouts);
  assert(reads == 0 && bytes_read == 0 && releases == 0);
  assert(clears == MAX_GRID_SLOTS && layouts == 1);

  // With all decoders busy a single card can still trade its old crop for a new one.
  auto &wide = buttons[1][0];
  wide.width = 320;
  BtnSlot slot{&wide};
  sync_image(slot, {std::to_string(MAX_GRID_SLOTS - 1)});
  assert(static_cast<const Image *>(widgets[MAX_GRID_SLOTS]->source)->width == 320);
  assert(reads == 1 && releases == 1);
  activate_page(grid, &second);
  assert(reads == 1 && releases == 1);
  activate_page(grid, visible = &first);
  assert(reads == 2 && releases == 2);
  // Identical IDs and geometry never justify using replaced or deleted data.
  ++assets.crc;
  activate_page(grid, visible = &second);
  assert(reads == 2 + MAX_GRID_SLOTS);
  assets.present = false;
  activate_page(grid, visible = &first);
  for (auto *widget : widgets) assert(widget->hidden && !widget->source);
  assets.present = true;
  reset_image_pool(grid);
  while (!widgets.empty()) lv_obj_del(widgets.back());
  assert(timers == 0);
}

void native_rebind(const GridConfig &grid) {
  lv_obj_t page, first{&page}, second{&page};
  BtnSlot a{&first}, b{&second};
  visible = &page;
  reset_image_pool(grid);
  reads = releases = layouts = 0;
  for (int i = 0; i < 50; ++i) {
    prepare_native_page();
    clear_image(a);
    clear_image(b);
    apply_image(a, {"cover"});
    apply_image(b, {"cover"});
    activate_page(grid, &page);
    assert(widgets.size() == 2 && widgets[0]->source == widgets[1]->source);
    assert(!widgets[0]->hidden && !widgets[1]->hidden);
    assert(card_background_controller().resource(0).binding_count == 2);
  }
  assert(reads == 1 && releases == 0 && layouts == 50);
  // If one shared card changes size it must leave its neighbour untouched.
  const void *original = widgets[0]->source;
  second.height = 320;
  sync_image(b, {"cover"});
  assert(widgets[0]->source == original && widgets[1]->source != original);
  assert(reads == 2 && releases == 0);
  second.height = 160;
  sync_image(b, {"cover"});
  assert(widgets[1]->source == original && releases == 1 && reads == 2);
  grid.card_background_images[0]->set_target_size(40, 40);
  sync_image(a, {"cover"});
  assert(reads == 3 && releases == 2);
  assert(widgets[0]->source == widgets[1]->source && !widgets[1]->hidden);
  clear_image(a);
  assert(widgets.front()->source == original && releases == 2);
  prepare_native_page();
  clear_image(b);
  activate_page(grid, &page);  // Empty page reclaims all retired frames.
  assert(releases == 3 && widgets.empty() && timers == 0);
}

void deferred_loads(const GridConfig &grid) {
  lv_obj_t page, other, first{&page}, second{&page}, third{&page}, next{&other};
  BtnSlot a{&first}, b{&second}, c{&third}, d{&next};
  reset_image_pool(grid);
  assets.cached = false;
  visible = &other;
  apply_image(a, {"cover"});
  apply_image(b, {"cover"});
  apply_image(c, {"portrait"});
  apply_image(d, {"cover"});
  activate_page(grid, &page);
  assert(loads == 1);
  auto &runtime = card_background_runtime();
  auto *cover = grid.card_background_images[0];
  auto *portrait = grid.card_background_images[1];
  cover->complete();
  assert(runtime.final_refresh_timer && runtime.next_download_timer);
  runtime.final_refresh_timer->tick(runtime.final_refresh_timer);
  assert(widgets[0]->hidden && widgets[1]->hidden && widgets[2]->hidden);
  runtime.next_download_timer->tick(runtime.next_download_timer);
  assert(loads == 2);
  visible = &page;
  portrait->complete();
  assert(!runtime.final_refresh_timer && !widgets[0]->hidden && !widgets[1]->hidden);
  assert(!widgets[2]->hidden && widgets[3]->hidden);

  // Reuse even before deferred persistence, and still write the frame once.
  activate_page(grid, visible = &other);
  assert(loads == 2 && widgets[3]->source == cover && !widgets[3]->hidden);
  assert(runtime.cache_write_timer);
  runtime.cache_write_timer->tick(runtime.cache_write_timer);
  runtime.cache_write_timer->tick(runtime.cache_write_timer);
  assert(writes == 1 && !runtime.cache_write_timer);
  unregister_page(&page);
  assert(widgets[3]->source == cover);
  unregister_page(&other);
  assert(!widgets[3]->source && timers == 0);
  while (!widgets.empty()) lv_obj_del(widgets.back());
}

void retry_and_shutdown(const GridConfig &grid) {
  lv_obj_t page, first{&page}, second{&page};
  BtnSlot a{&first}, b{&second};
  reset_image_pool(grid);
  visible = &page;
  apply_image(a, {"one"});
  activate_page(grid, &page);
  auto *image = grid.card_background_images[0];
  assert(image->errors.size() == 1 && image->finished.size() == 1);
  image->errors.front()();
  const int failed_loads = loads;
  apply_image(b, {"one"});
  assert(loads == failed_loads);  // A shared card cannot bypass retry backoff.
  esphome::now += CARD_BACKGROUND_IMAGE_RETRY_DELAY_MS;
  refresh_due();
  assert(loads == failed_loads + 1);
  image->complete();
  auto &runtime = card_background_runtime();
  assert(!widgets[0]->hidden && !widgets[1]->hidden);
  card_background_runtime_shutdown(runtime);
  assert(timers == 0 && !widgets[0]->source && !widgets[1]->source);
  while (!widgets.empty()) lv_obj_del(widgets.back());

  runtime = CardBackgroundRuntimeState{};
  activate_page(grid, &page);
  apply_image(a, {"two"});
  assert(image->errors.size() == 2 && image->finished.size() == 2);
  image->finished.front()(false);
  image->errors.front()();
  assert(widgets[0]->hidden && runtime.controller.resource(0).retry_count == 0);
  image->complete();
  assert(!widgets[0]->hidden);
  card_background_runtime_shutdown(runtime);
  lv_obj_del(widgets.front());
  assert(timers == 0);
}

int main() {
  Image images[MAX_GRID_SLOTS];
  Image *pool[MAX_GRID_SLOTS];
  for (int i = 0; i < MAX_GRID_SLOTS; ++i) pool[i] = &images[i];
  const GridConfig grid{pool, MAX_GRID_SLOTS};
  switch_pages(grid);
  native_rebind(grid);
  deferred_loads(grid);
  retry_and_shutdown(grid);
}
