#include "card_background_rendering.cpp"

using namespace espcontrol::card_background;
using espcontrol::assets;

uint32_t drain_background_queue() {
  auto &runtime = card_background_runtime();
  uint32_t delay = 0;
  for (int n = 0; runtime.next_download_timer; ++n) {
    assert(n < MAX_GRID_SLOTS);
    auto *timer = runtime.next_download_timer;
    const int before = reads;
    delay += timer->period;
    timer->tick(timer);
    assert(reads - before <= static_cast<int>(CARD_BACKGROUND_BATCH_FRAMES));
  }
  assert(runtime.controller.next_queued() == CardBackgroundController::NO_RESOURCE);
  return delay;
}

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
  assert(reads == 4 && bytes_read == 4 * 160 * 160 * 2);
  assert(!widgets[0]->hidden && widgets[4]->hidden);
  const auto delay = drain_background_queue();
  assert(delay == 20 && reads == MAX_GRID_SLOTS && timers == 0);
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
  assets.read_ms = CARD_BACKGROUND_BATCH_MS;
  activate_page(grid, visible = &second);
  assert(reads == 3);  // Slow flash read consumes the entire first batch.
  assets.read_ms = 0;
  drain_background_queue();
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

void rotate_grid(const GridConfig &grid) {
  lv_obj_t page, button{&page};
  BtnSlot slot{&button};
  visible = &page;
  reset_image_pool(grid);
  reads = releases = 0;
  for (int columns : {2, 3, 2}) {
    const int previous_reads = reads;
    prepare_native_page();
    clear_image(slot);
    apply_image(slot, {"cover"});
    // Native refresh binds shells before it swaps the LVGL grid tracks.
    // No image should start loading against the previous orientation.
    assert(!widgets.front()->source && reads == previous_reads);
    button.width = (columns == 2 ? 480 : 800) / columns;
    button.height = (columns == 2 ? 800 : 480) / (6 / columns);
    activate_page(grid, &page);
    const auto *image = static_cast<const Image *>(widgets.front()->source);
    assert(image && image->width == button.width && image->height == button.height);
    assert(image->frame.size() == static_cast<size_t>(button.width * button.height * 2));
  }
  assert(reads == 3 && releases == 2);
  clear_image(slot);
  reset_image_pool(grid);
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

void mixed_loads_and_navigation(const GridConfig &grid) {
  lv_obj_t page, empty, buttons[MAX_GRID_SLOTS];
  reset_image_pool(grid);
  reads = loads = writes = 0;
  for (int i = 0; i < MAX_GRID_SLOTS; ++i) {
    buttons[i].parent = &page;
    BtnSlot slot{&buttons[i]};
    apply_image(slot, {std::to_string(i)});
  }
  assets.cached = false;
  activate_page(grid, visible = &page);
  assert(loads == 1 && reads == 0);
  assets.cached = true;
  grid.card_background_images[0]->complete();
  auto &runtime = card_background_runtime();
  assert(!runtime.cache_write_timer);
  const auto delay = drain_background_queue();
  std::printf("1 JPEG followed by 19 cached frames: %u ms scheduled delay\n", delay);
  assert(delay == 60 && loads == 1 && reads == 19);
  for (auto *widget : widgets) assert(widget->source && !widget->hidden);

  // Carry the fresh JPEG into a new grid. Its delayed cache write must
  // yield to active decoding, even if a timer from the old page was due.
  prepare_native_page();
  buttons[1].width = 320;
  assets.cached = false;
  activate_page(grid, &page);
  assert(loads == 2 && runtime.cache_write_timer);
  runtime.cache_write_timer->tick(runtime.cache_write_timer);
  assert(writes == 0);
  grid.card_background_images[1]->complete();
  runtime.cache_write_timer->tick(runtime.cache_write_timer);
  assert(writes == 1);

  // Navigating during a burst cancels the remaining reads and any writes.
  assets.cached = true;
  ++assets.crc;
  prepare_native_page();
  activate_page(grid, &page);
  assert(runtime.next_download_timer);
  const int partial = reads;
  activate_page(grid, visible = &empty);
  assert(!runtime.next_download_timer && !runtime.cache_write_timer && timers == 0);
  assert(drain_background_queue() == 0 && reads == partial);
  for (auto *widget : widgets) assert(!widget->source && widget->hidden);
  reset_image_pool(grid);
  while (!widgets.empty()) lv_obj_del(widgets.back());
  assets.cached = false;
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
  rotate_grid(grid);
  deferred_loads(grid);
  mixed_loads_and_navigation(grid);
  retry_and_shutdown(grid);
}
