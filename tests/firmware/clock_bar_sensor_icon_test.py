#!/usr/bin/env python3
"""Exercise clock bar refresh and sensor icon sizing with production layout code."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
header = (root / 'components/espcontrol/editable_clock_bar.h').read_text()
helpers = header[header.index('inline int text_width('):header.index('inline bool apply(')]
program = r'''
#include <algorithm>
#include <cassert>
#include <string>
#include <cmath>
#include <cstdio>
#include "clock_bar_layout.h"
#include "weather_condition.h"
using namespace espcontrol;
using namespace espcontrol::clockbar;
struct lv_font_t { int width, height; };
struct lv_point_t { int x, y; };
struct lv_obj_t {
 const lv_font_t *font;
 int color = 0, width = 0, height = 0, align = 0, x = 0;
 std::string text{};
 bool hidden = false;
};
constexpr int LV_PART_MAIN = 0, LV_COORD_MAX = 32767, LV_TEXT_FLAG_NONE = 0;
constexpr int LV_ALIGN_LEFT_MID = 1;
const lv_font_t *lv_obj_get_style_text_font(lv_obj_t *o, int) { return o->font; }
int lv_obj_get_style_text_letter_space(lv_obj_t *, int) { return 0; }
int lv_obj_get_style_text_color(lv_obj_t *o, int) { return o->color; }
int lv_font_get_line_height(const lv_font_t *f) { return f->height; }
void lv_obj_set_style_text_font(lv_obj_t *o, const lv_font_t *f, int) { o->font = f; }
void lv_obj_set_style_text_color(lv_obj_t *o, int color, int) { o->color = color; }
void lv_text_get_size(lv_point_t *p, const char *, const lv_font_t *f, int, int, int, int) { p->x = f->width; p->y = f->height; }
void lv_obj_set_size(lv_obj_t *o, int width, int height) { o->width = width; o->height = height; }
void lv_obj_set_width(lv_obj_t *o, int width) { o->width = width; }
void lv_obj_align(lv_obj_t *o, int align, int x, int) { o->align = align; o->x = x; }
const char *lv_label_get_text(lv_obj_t *o) { return o->text.c_str(); }
constexpr int LV_ALIGN_TOP_LEFT = 2, LV_TEXT_ALIGN_CENTER = 1, LV_TEXT_ALIGN_LEFT = 0;
int writes = 0, previews = 0, screen_width = 480;
bool lv_color_eq(int a, int b) { return a == b; }
void lv_obj_set_height(lv_obj_t *o, int height) { o->height = height; }
void lv_obj_set_style_text_align(lv_obj_t *, int, int) {}
lv_obj_t *lv_obj_get_parent(lv_obj_t *o) { return o; }
void lv_label_set_display_text(lv_obj_t *o, const char *text) { o->text = text; ++writes; }
void clock_bar_set_widget_hidden(lv_obj_t *o, bool hidden) { if (o) o->hidden = hidden; }
bool clock_bar_editable_layout_active() { return true; }
int clock_bar_current_screen_width(int) { return screen_width; }
std::string title;
const auto &clock_bar_left_title() { return title; }
const char *battery_status_icon(float) { return "B"; }
const char *find_icon(const char *icon) { return icon; }
unsigned ha_subscription_generation() { return 0; }
void raise_settings() {}
void bind() { assert(false); }
struct PreviewReading { int width = 0; std::string text; };
struct Preview {
 void publish_preview(const std::string &, int, const std::vector<PreviewReading> &) { ++previews; }
};
Preview configuration() { return {}; }
'''
program += header[header.index('struct Widget {'):header.index('// One coordinator')]
program += r'''
'''
program += helpers + r'''
int main() {
 const lv_font_t text_font{65, 33}, icon_font{26, 36};
 lv_obj_t text{&text_font}, icon{&text_font}, prototype{&icon_font};
 text.color = 0x333333;
 Widget widget; widget.label = &text; widget.sensor_icon = &icon;
 assert(sensor_icon_prefix(widget, &prototype, 30) == 30);
 assert(icon.font == &icon_font && text.font == &text_font);
 assert(icon.color == text.color && icon.height == 30 && icon.width == 26);
 size_content(widget, 100, 0);
 assert(icon.x == 0 && icon.align == LV_ALIGN_LEFT_MID);
 assert(text.width == 70 && text.x == 30 && text.align == LV_ALIGN_LEFT_MID);
 assert(icon.x + icon.width < text.x && text.x + text.width == 100);
 size_content(widget, 100, 6);
 assert(icon.x == 6 && text.x == 36 && text.width == 58 && text.x + text.width == 94);
 size_content(widget, 20, 0); assert(text.width == 0);
 text.color = 0xffffff;
 assert(sensor_icon_prefix(widget, &prototype, 50) == 30);
 assert(icon.color == text.color && icon.height == 36);
 Widget plain; plain.label = &text;
 assert(sensor_icon_prefix(plain, &prototype, 30) == 0);
 size_content(plain, 100, 6);
 assert(text.width == 88 && text.x == 6 && text.align == LV_ALIGN_LEFT_MID);

 auto &s = runtime();
 lv_obj_t clock{&text_font}, heading{&text_font}, box{&text_font}, time_box{&text_font}, time{&text_font};
 clock.text = "10:00";
 s.clock = &clock; s.title = &heading; s.network = &prototype;
 widget.config.type = "temperature"; widget.config.source = "ha"; widget.config.group = "left";
 widget.value = 22; widget.box = &box;
 Widget middle; middle.config.type = "time"; middle.config.group = "middle";
 middle.box = &time_box; middle.label = &time;
 s.widgets = {widget, middle}; s.readings.resize(2);
 refresh(true);
 assert(previews == 1 && time.text == "10:00" && text.text == "22" && !box.hidden);
 const auto initial = writes;
 text.text = "...";  // DOT truncation must not trigger repeated writes.
 for (int i = 0; i < 1000; ++i) refresh(true);
 assert(writes == initial && previews == 1);
 clock.text = "10:01"; refresh(true);
 assert(time.text == clock.text && previews == 2 && text.text == "...");
 s.widgets[0].value = 23; refresh(true);
 assert(text.text == "23" && previews == 3);
 clock.color = 0x123456; refresh(true);
 assert(icon.color == clock.color && time.color == clock.color && heading.color == clock.color);
 prototype.font = &text_font; refresh(true);
 assert(icon.font == &text_font);
 title = "Room"; refresh(true);
 assert(!heading.hidden && heading.text == title && box.hidden);
 title.clear(); screen_width = 180; refresh(true);
 assert(heading.hidden && !box.hidden && time_box.hidden);
 screen_width = 480; refresh(true);
 assert(!time_box.hidden);
 refresh(false); assert(box.hidden && time_box.hidden);
 refresh(true); assert(!box.hidden && !time_box.hidden);
}
'''
with tempfile.TemporaryDirectory(prefix='clock-bar-icons-') as directory:
    source = Path(directory) / 'test.cpp'
    binary = Path(directory) / 'test'
    source.write_text(program)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', str(root / 'components/espcontrol'), str(source), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('Clock bar skips unchanged refreshes and follows live readings, theme, navigation and visibility.')
