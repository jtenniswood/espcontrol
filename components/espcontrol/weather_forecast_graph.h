#pragma once

#include "weather_daily_forecast.h"
#include <cstdint>
#include <new>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
#ifdef LVGL_VERSION_MAJOR
#include "src/misc/cache/instance/lv_image_cache.h"
#include "lvgl_object_flags.h"
#endif

namespace espcontrol::weather {

// Coordinates are relative to the graph. Keep a flat shoulder at each day
// so even a steep change cannot cross the adjacent temperature labels.
struct ForecastGraph {
  static constexpr int margin = 7;
  static constexpr int missing = -1;
  std::array<int, MAX_DAYS> high{}, low{};
  int count = 0, pitch = 0, span = 0;

  ForecastGraph() = default;
  ForecastGraph(const Forecast &forecast, int step, int height)
      : count(static_cast<int>(std::min(forecast.count, MAX_DAYS))), pitch(step), span(height) {
    float bottom = INFINITY, top = -INFINITY;
    for (int i = 0; i < count; ++i) {
      for (float value : {forecast.days[i].high, forecast.days[i].low}) {
        if (!std::isfinite(value)) continue;
        bottom = std::min(bottom, value);
        top = std::max(top, value);
      }
    }
    auto ordinate = [&](float value) {
      if (!std::isfinite(value)) return missing;
      if (top == bottom) return span / 2;
      return static_cast<int>(std::round((top - value) * span / (top - bottom)));
    };
    for (int i = 0; i < count; ++i) {
      high[i] = ordinate(forecast.days[i].high);
      low[i] = ordinate(forecast.days[i].low);
      if (high[i] != missing && low[i] != missing && high[i] > low[i])
        std::swap(high[i], low[i]);
    }
  }

  int width() const { return count ? (count - 1) * pitch + 2 * margin + 1 : 0; }
  int height() const { return span + 2 * margin + 1; }

  // A single alpha channel holds both traces, their markers and the shaded
  // range. LVGL applies the active theme colour and clips it while scrolling.
  void render(uint8_t *pixels, int stride) const {
    std::memset(pixels, 0, static_cast<size_t>(stride) * height());
    const int shoulder = std::min(pitch / 4, 32);
    for (int i = 1; i < count; ++i) {
      for (int dx = 0; dx <= pitch; ++dx) {
        const float t = std::clamp(float(dx - shoulder) / (pitch - 2 * shoulder), 0.0f, 1.0f);
        const float blend = t * t * (3 - 2 * t);
        auto interpolate = [&](const auto &points) {
          const int a = points[i - 1], b = points[i];
          return a == missing || b == missing ? -1.0f : margin + a + (b - a) * blend;
        };
        const float upper = interpolate(high), lower = interpolate(low);
        auto *column = pixels + margin + (i - 1) * pitch + dx;
        if (upper >= 0 && lower > upper) {
          const float gradient = 34 / (lower - upper);
          // Ordered dithering softens the visible bands on RGB565 displays.
          static constexpr int8_t dither[4][4] = {
              {-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};
          for (int y = static_cast<int>(upper) + 1; y < lower; ++y)
            column[y * stride] = static_cast<uint8_t>(48 - (y - upper) * gradient + dither[y % 4][dx % 4]);
        }
        auto stroke = [&](float center, float radius, int opacity) {
          if (center < 0) return;
          const int row = static_cast<int>(center);
          for (int y = row - 2; y <= row + 2; ++y) {
            float coverage = std::clamp(radius + 0.5f - std::abs(y - center), 0.0f, 1.0f);
            auto &pixel = column[y * stride];
            pixel = std::max(pixel, static_cast<uint8_t>(coverage * opacity));
          }
        };
        stroke(lower, 1, 145);
        stroke(upper, 1.5f, 255);
      }
    }
    for (int i = 0; i < count; ++i) {
      auto marker = [&](int row, bool filled) {
        if (row == missing) return;
        for (int y = -5; y <= 5; ++y) {
          for (int x = -5; x <= 5; ++x) {
            const float radius = std::sqrt(float(x*x + y*y));
            if (radius >= 5.5f) continue;
            const float edge = filled ? 5.5f - radius : 1.5f - std::abs(radius - 4);
            auto &pixel = pixels[(margin + row + y) * stride + margin + i * pitch + x];
            const auto alpha = static_cast<uint8_t>(std::clamp(edge, 0.0f, 1.0f) * (filled ? 255 : 145));
            pixel = radius > 4 ? std::max(pixel, alpha) : alpha;
          }
        }
      };
      marker(low[i], false);
      marker(high[i], true);
    }
  }
};

#ifdef LVGL_VERSION_MAJOR
// The widget owns the descriptor until LVGL deletes the scroll strip.
struct ForecastGraphImage {
  lv_obj_t *widget = nullptr;
  lv_obj_t *highlight_widget = nullptr;
  lv_image_dsc_t image{};
  uint8_t *pixels = nullptr;
  ForecastGraph previous;

  static ForecastGraphImage *create(lv_obj_t *parent) {
    auto *graph = new (std::nothrow) ForecastGraphImage;
    if (!graph) return nullptr;
    graph->widget = lv_image_create(parent);
    if (!graph->widget || !lv_obj_add_event_cb(graph->widget, [](lv_event_t *event) {
          delete static_cast<ForecastGraphImage *>(lv_event_get_user_data(event));
        }, LV_EVENT_DELETE, graph)) {
      if (graph->widget) lv_obj_delete(graph->widget);
      delete graph;
      return nullptr;
    }
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(graph->widget, false);
    lv_obj_set_style_image_recolor_opa(graph->widget, LV_OPA_COVER, LV_PART_MAIN);
    return graph;
  }

  // Reuse the same mask, clipped by Today's opaque panel, for contrasting lines.
  void hide_highlight() {
    if (highlight_widget) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(highlight_widget, true);
  }
  void highlight(lv_obj_t *panel, int x, int y, lv_color_t color) {
    if (!highlight_widget) {
      highlight_widget = lv_image_create(panel);
      if (!highlight_widget) return;
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(highlight_widget, false);
      lv_obj_set_style_image_recolor_opa(highlight_widget, LV_OPA_COVER, LV_PART_MAIN);
    } else if (lv_obj_get_parent(highlight_widget) != panel) {
      lv_obj_set_parent(highlight_widget, panel);
    }
    lv_image_set_src(highlight_widget, &image);
    lv_obj_set_pos(highlight_widget, x - ForecastGraph::margin, y - ForecastGraph::margin);
    lv_obj_set_style_image_recolor(highlight_widget, color, LV_PART_MAIN);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(highlight_widget, false);
  }

  void release() {
    if (!pixels) return;
    lv_image_cache_drop(&image);
    std::free(pixels);
    pixels = nullptr;
    image = {};
  }
  ~ForecastGraphImage() { release(); }

  bool update(const ForecastGraph &graph, int x, int y, lv_color_t color) {
    const int w = graph.width(), h = graph.height();
    if (w <= 0 || w > 4096 || h <= 0 || h > 512) return false;
    if (image.header.w != w || image.header.h != h) {
      if (highlight_widget) lv_image_set_src(highlight_widget, nullptr);
      lv_image_set_src(widget, nullptr);
      release();
      const int stride = lv_draw_buf_width_to_stride(w, LV_COLOR_FORMAT_A8);
      const size_t bytes = static_cast<size_t>(stride) * h;
#ifdef ESP_PLATFORM
      pixels = static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
#else
      pixels = static_cast<uint8_t *>(std::malloc(bytes));
#endif
      if (!pixels) return false;
      image.header.magic = LV_IMAGE_HEADER_MAGIC;
      image.header.cf = LV_COLOR_FORMAT_A8;
      image.header.w = w;
      image.header.h = h;
      image.header.stride = stride;
      image.data_size = bytes;
      image.data = pixels;
      previous.count = 0;
    }
    if (previous.count != graph.count || previous.high != graph.high || previous.low != graph.low) {
      graph.render(pixels, image.header.stride);
      if (!previous.count) lv_image_set_src(widget, &image);
      previous = graph;
      lv_obj_invalidate(widget);
    }
    lv_obj_set_pos(widget, x - ForecastGraph::margin, y - ForecastGraph::margin);
    lv_obj_set_style_image_recolor(widget, color, LV_PART_MAIN);
    return true;
  }
};
#endif
}  // namespace espcontrol::weather
