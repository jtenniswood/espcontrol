"""Exercise production prediction admission, handoff and cancellation with a fake clock."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
component = root / "components/artwork_image"
cpp = (component / "artwork_image.cpp").read_text()
methods = cpp[cpp.index("struct CoverPrediction {"):cpp.index("\n#endif\n\nvoid ArtworkImage::update()")]
source = r'''
#include <cassert>
#include <cstdint>
#include <ctime>
#include <string>
#include <string_view>
#include <utility>
#include "artwork_url.h"
using namespace esphome::artwork_image;
enum class ImageResizeMode { COVER, FIT };
constexpr int MALLOC_CAP_SPIRAM=1, MALLOC_CAP_8BIT=2, HTTP_CODE_OK=200;
unsigned now=0;
size_t available=16<<20;
unsigned millis() { return now; }
size_t heap_caps_get_free_size(int) { return available; }
size_t heap_caps_get_largest_free_block(int) { return available; }
#define ESP_LOGI(...) ((void)0)
struct ArtworkImage {
 unsigned cover_ticket_=0, cover_request_generation_=0, service_generation_=1;
 int fixed_width_=0, fixed_height_=0, type_=0, transparency_=0;
 int buffer_width_=0, buffer_height_=0, buffer_content_width_=0, buffer_content_height_=0;
 int buffer_offset_x_=0, buffer_offset_y_=0, decode_offset_x_=0, decode_offset_y_=0;
 int decode_buffer_width_=0, decode_buffer_height_=0, decode_content_width_=0, decode_content_height_=0;
 int width_=0,height_=0,last_http_status_=0,requests=0,publications=0;
 time_t start_time_=0;
 bool service_pending_=false,is_big_endian_=false;
 char *buffer_=nullptr,*decode_buffer_=nullptr,*data_start_=nullptr;
 ImageResizeMode resize_mode_=ImageResizeMode::FIT;
 std::string url;
 bool can_use_p4_pipeline(const std::string &u) { return u.rfind("http://local/",0)==0; }
 bool is_busy_() { return service_pending_; }
 void release() { buffer_=nullptr;service_pending_=false; }
 void request_update_url(std::string u) {url=u;service_pending_=true;++requests;}
 const std::string &get_url() {return url;}
 void set_target_size(int w,int h) {fixed_width_=w;fixed_height_=h;}
 void set_resize_mode(ImageResizeMode m) {resize_mode_=m;}
 void discard_decode_buffer_() {}
 void invalidate_lvgl_cache_() {}
 void fill_fit_background_() {}
 void finish_download_() {++publications;}
 void complete(char *pixels) {
   buffer_width_=buffer_content_width_=fixed_width_;buffer_height_=buffer_content_height_=fixed_height_;
   buffer_=pixels;service_pending_=false;
 }
 void service_cover_hint();
 void prefetch_cover(const std::string &,uint64_t,uint64_t,const std::string &);
 static uint32_t cover_ticket(std::string_view,uint64_t,int,int,bool);
 void arm_cover_ticket(uint32_t);
 bool take_prefetched_cover_();
};
static ArtworkImage *prefetch_worker_owner;
''' + methods + r'''
int main() {
 ArtworkImage donor,display;
 const std::string player="media_player.test",url="http://local/track2.jpg";
 auto ticket=[&](int track){return display.cover_ticket(player,track,320,320,false);};
 donor.prefetch_cover(player,1,2,url);donor.service_cover_hint();assert(!donor.requests);
 assert(!ticket(1)); donor.service_cover_hint();assert(donor.requests==1);
 char pixels=0;donor.complete(&pixels);
 assert(!display.cover_ticket("media_player.other",2,320,320,false));
 assert(!display.cover_ticket(player,2,800,800,false));
 assert(!ticket(3));
 const auto ready=ticket(2);assert(ready);
 donor.prefetch_cover(player,2,3,"http://local/track3.jpg");donor.service_cover_hint();
 assert(ticket(2)==ready && donor.requests==1);
 display.set_target_size(320,320);display.service_pending_=true;
 display.arm_cover_ticket(ready);++display.service_generation_;assert(!display.take_prefetched_cover_());
 display.arm_cover_ticket(ready);assert(display.take_prefetched_cover_());
 assert(!donor.buffer_ && display.decode_buffer_==&pixels && display.publications==1);
 assert(!display.take_prefetched_cover_());
 donor.service_cover_hint();assert(donor.requests==2);
 donor.complete(&pixels);assert(ticket(3));
 donor.prefetch_cover(player,0,0,"");assert(!ticket(3) && !donor.buffer_);
 available=1024;donor.prefetch_cover(player,3,4,url);donor.service_cover_hint();assert(donor.requests==2);
 available=16<<20;donor.prefetch_cover(player,3,4,url);donor.service_cover_hint();donor.complete(&pixels);
 now+=15*60*1000;donor.service_cover_hint();assert(!ticket(4) && !donor.buffer_);
}
'''
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "test.cpp"
    path.write_text(source)
    binary = path.with_suffix("")
    subprocess.run([sys.argv[1], "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I",
                    str(component), str(path), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
