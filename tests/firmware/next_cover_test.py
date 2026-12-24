"""Exercise production prediction, scheduling and handoff with a fake clock and worker."""
from pathlib import Path
import subprocess
import sys
import tempfile

component = Path(__file__).resolve().parents[2] / "components/artwork_image"
cpp = (component / "artwork_image.cpp").read_text()
methods = cpp[cpp.index("std::string ArtworkImage::request_update_url("):cpp.index("void ArtworkImage::start_update_()")]
methods += cpp[cpp.index("void ArtworkImage::complete_service_request_()"):cpp.index("void ArtworkImage::queue_pending_update_(")]
service = (component / "image_service.cpp").read_text().replace('#include "artwork_image.h"', '')
source = r'''
#include <cassert>
#include <ctime>
#include <functional>
#include <string_view>
#include <utility>
#include "artwork_url.h"
#include "image_pipeline_policy.h"
#include "image_service.h"
#define USE_ESPCONTROL_NEXT_COVER
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
namespace esphome::artwork_image {
enum class ImageResizeMode { COVER, FIT };
constexpr int MALLOC_CAP_SPIRAM=1, MALLOC_CAP_8BIT=2, HTTP_CODE_OK=200;
uint32_t now=0;
uint32_t millis() { return now; }
struct multi_heap_info_t { size_t total_free_bytes, largest_free_block; };
multi_heap_info_t available{16<<20,16<<20};
void heap_caps_get_info(multi_heap_info_t *info,int) { *info=available; }
static ArtworkImage *prefetch_worker_owner;
class ArtworkImage { public:
 uint32_t cover_ticket_=0, cover_request_generation_=0, service_generation_=0;
 uint64_t applied_cover_track_=0;
 uint32_t applied_cover_at_=0, request_started_ms_=0;
 std::function<void()> deferred;
 void defer(const char *, std::function<void()> task) { deferred=std::move(task); }
 void run_deferred() { assert(deferred); std::exchange(deferred,{})(); }
 bool has_image() const {return published!=nullptr;}
 int fixed_width_=0, fixed_height_=0, type_=0, transparency_=0;
 int decode_offset_x_=0, decode_offset_y_=0;
 int decode_buffer_width_=0, decode_buffer_height_=0, decode_content_width_=0, decode_content_height_=0;
 int last_http_status_=0,requests=0,publications=0,fills=0;
 time_t start_time_=0;
 bool service_pending_=false,service_active_=false,is_big_endian_=false;
 bool p4_pipeline_pending_=false,update_pending_=false;
 char *decode_buffer_=nullptr,*worker_result=nullptr,*published=nullptr;
 void *downloader_=nullptr,*decoder_=nullptr;
 ImageResizeMode resize_mode_=ImageResizeMode::FIT;
 ImageRequestPriority request_priority_=ImageRequestPriority::COVER_ART;
 std::string url_,pending_url_;
 struct { void clear() {} } result_channel_;
 void enable_loop() {}
 bool can_use_p4_pipeline(const std::string &u) { return u.rfind("http://local/",0)==0; }
 bool validate_url_(const std::string &u) {return !u.empty();}
 bool is_busy_() { return service_pending_ || service_active_; }
 void end_connection_() { p4_pipeline_pending_=false;decode_buffer_=worker_result=nullptr; }
 void release() { end_connection_();cancel_service_request_(); }
 const std::string &get_url() {return url_;}
 void set_target_size(int w,int h) {fixed_width_=w;fixed_height_=h;}
 void set_resize_mode(ImageResizeMode m) {resize_mode_=m;}
 void discard_decode_buffer_() {decode_buffer_=nullptr;}
 void fill_fit_background_() {++fills;}
 void finish_download_() {
   ++publications;
   published=std::exchange(decode_buffer_,nullptr);
   complete_service_request_();
 }
 void start_update_() {
   request_started_ms_=now;
   applied_cover_track_=0;
   if (take_prefetched_cover_()) return;
   ++requests;
   p4_pipeline_pending_=true;
 }
 bool consume_p4_pipeline_result_() {
   assert(p4_pipeline_pending_);
   if (!worker_result) return false;
   decode_buffer_width_=decode_content_width_=fixed_width_;
   decode_buffer_height_=decode_content_height_=fixed_height_;
   decode_buffer_=std::exchange(worker_result,nullptr);
   p4_pipeline_pending_=false;
   complete_service_request_();
   return true;
 }
 void queue_pending_update_(const std::string&) {assert(false);}
 std::string request_update_url(const std::string&,int=0);
 void update();
 bool start_service_update_(uint32_t);
 void cancel_update();
 void cancel_service_request_();
 void complete_service_request_();
 void service_cover_hint();
 void yield_cover_prefetch_();
 void prefetch_cover(const std::string &,uint64_t,uint64_t,const std::string &);
 static void observe_cover_track(std::string_view,uint64_t);
 static uint64_t prepared_cover_track(std::string_view,int,int,bool);
 bool prepared_cover_matches(std::string_view,uint64_t) const;
 bool just_applied_cover(uint64_t) const;
 static uint32_t cover_ticket(std::string_view,uint64_t,int,int,bool);
 void arm_cover_ticket(uint32_t);
 bool take_prefetched_cover_();
};
''' + methods + r'''
}
''' + service + r'''
using namespace esphome::artwork_image;
int main() {
 ArtworkImage donor,display,other;
 donor.request_priority_=ImageRequestPriority::BACKGROUND;
 display.set_target_size(320,320);
 const std::string player="media_player.test",url="http://local/track2.jpg";
 char pixels=1,replacement=2;
 auto ticket=[&](int track){return display.cover_ticket(player,track,320,320,false);};
 auto dispatch=[](){ImageService::instance().process_pending();};
 auto tick=[&](){donor.service_cover_hint();dispatch();};
 auto ready=[&](char *data){
   donor.worker_result=data;
   assert(donor.consume_p4_pipeline_result_());
 };
 auto request=[&](uint32_t token){
   display.request_update_url("http://local/proxy");
   display.arm_cover_ticket(token);
 };

 // A hint can precede its first view. Foreground work wins the queue,
 // but must not discard a background job that has not started yet.
 donor.prefetch_cover(player,1,2,url);donor.run_deferred();dispatch();assert(!donor.requests);
 assert(!ticket(1));donor.service_cover_hint();
 other.update();dispatch();
 assert(other.requests==1 && donor.service_pending_ && !donor.requests);
 other.cancel_update();dispatch();assert(donor.requests==1);
 // Interrupt active speculation once, then retry behind the foreground.
 other.update();dispatch();assert(!donor.is_busy_());
 tick();assert(donor.service_pending_ && donor.requests==1);
 other.cancel_update();dispatch();assert(donor.requests==2);
 ready(&pixels);
 donor.prefetch_cover(player,1,2,url);tick();
 assert(donor.requests==2 && donor.decode_buffer_==&pixels);
 assert(!display.prepared_cover_matches(player,0));
 assert(display.prepared_cover_matches(player,2) && !display.just_applied_cover(2));
 assert(!display.prepared_cover_matches(player,1) && !display.prepared_cover_matches("media_player.other",2));
 assert(!display.prepared_cover_track(player,321,320,false));
 assert(!display.prepared_cover_track(player,320,320,true));
 assert(next_cover.visible_track==1 && next_cover.visible_player==player);
 assert(!display.cover_ticket("media_player.other",2,320,320,false));
 assert(!display.cover_ticket(player,2,800,800,false));
 assert(!display.cover_ticket(player,2,320,320,true));
 const auto token=ticket(2);assert(token);
 donor.prefetch_cover(player,2,3,"http://local/track3.jpg");donor.run_deferred();dispatch();
 now+=200;
 donor.prefetch_cover(player,2,3,"http://local/track3.jpg");
 donor.prefetch_cover(player,1,2,url);
 assert(next_cover.pending.track==3 && next_cover.pending.received_at==0 && !donor.deferred);
 assert(ticket(2)==token && donor.requests==2);
 request(token);display.update();dispatch(); // Superseded request generation.
 assert(!display.publications && display.requests==1);display.cancel_update();
 request(token);dispatch();
 assert(!donor.decode_buffer_ && display.published==&pixels);
 assert(display.publications==1 && display.fills==1 && !donor.fills && !ticket(2));
 assert(display.just_applied_cover(2) && !display.just_applied_cover(3));
 assert(!display.prepared_cover_matches(player,2));
 donor.prefetch_cover(player,1,2,url);
 assert(next_cover.pending.track==3);
 donor.run_deferred();dispatch();assert(donor.requests==3);ready(&pixels);
 donor.prefetch_cover(player,1,2,url);
 assert(next_cover.staged.track==3 && donor.decode_buffer_==&pixels);
 now+=2000;assert(!display.just_applied_cover(2));

 // Same ID with a new URL immediately revokes the old pixels, even if a
 // request still holds the first ticket. Do not apply the 4 s grace here.
 donor.prefetch_cover(player,2,3,"https://cdn.example/corrected.jpg");
 assert(!donor.decode_buffer_);
 donor.run_deferred();dispatch();assert(donor.requests==4);ready(&replacement);
 request(ticket(3));dispatch();assert(display.published==&replacement && display.publications==2);

 // A newer metadata event can arrive while the same proxy URL is queued.
 donor.prefetch_cover(player,3,4,url);tick();ready(&pixels);
 request(ticket(4));
 display.observe_cover_track(player,5);
 dispatch();assert(display.publications==2 && display.requests==2 && !ticket(4));
 assert(!display.just_applied_cover(3));
 display.cancel_update();tick();assert(!donor.decode_buffer_);

 // A change of view while the old item still plays should resize from
 // the original URL. No second hint is needed.
 assert(!ticket(5));
 donor.prefetch_cover(player,5,6,"http://local/rest/getCoverArt?id=six&size=96");tick();ready(&pixels);
 donor.prefetch_cover(player,5,6,"http://local/rest/getCoverArt?id=six&size=160");
 assert(donor.decode_buffer_==&pixels);  // Both thumbnail hints resolve to the same view.
 assert(donor.get_url()=="http://local/rest/getCoverArt?id=six&size=320");
 assert(!display.cover_ticket(player,5,800,800,true));tick();
 assert(donor.get_url()=="http://local/rest/getCoverArt?id=six&size=800");
 assert(donor.resize_mode_==ImageResizeMode::COVER && donor.fixed_width_==800);
 // The worker already finished but the donor loop has not run yet.
 donor.worker_result=&replacement;
 donor.prefetch_cover(player,6,7,url);
 display.observe_cover_track(player,6);
 tick();assert(donor.worker_result==&replacement && donor.p4_pipeline_pending_);
 display.set_target_size(800,800);display.set_resize_mode(ImageResizeMode::COVER);
 display.request_update_url("http://local/proxy");
 display.arm_cover_ticket(display.cover_ticket(player,6,800,800,true));dispatch();
 assert(display.published==&replacement && display.publications==3 && display.requests==2);
 display.set_target_size(320,320);display.set_resize_mode(ImageResizeMode::FIT);
 ticket(6);

 // Foreground churn must not spin or restart a preempted job indefinitely.
 const int before=donor.requests;
 donor.prefetch_cover(player,6,7,url);
 for(int i=0;i<2;++i) {tick();other.update();dispatch();other.cancel_update();}
 tick();tick();assert(donor.requests==before+2 && !donor.is_busy_());
 // Repeating the hint should not defeat the interruption limit.
 donor.prefetch_cover(player,6,7,url);tick();assert(donor.requests==before+2);
 // Skip before dispatch. A stale job must never touch the network.
 now+=30000;
 donor.prefetch_cover(player,6,7,url);donor.service_cover_hint();
 assert(donor.service_pending_);
 display.observe_cover_track(player,8);dispatch();
 assert(!donor.is_busy_() && donor.requests==before+2);

 // Low or fragmented PSRAM, invalid URLs and a cleared queue fall back.
 donor.prefetch_cover(player,8,9,url);donor.run_deferred();
 assert(donor.service_pending_);
 available={1024,1024};dispatch();assert(!donor.is_busy_() && donor.requests==before+2);
 available={16<<20,1024};donor.prefetch_cover(player,8,9,url);tick();
 available={16<<20,16<<20};donor.prefetch_cover(player,8,9,"http://remote/image");tick();
 assert(donor.requests==before+2);
 available={1024,1024};donor.prefetch_cover(player,8,9,url);donor.run_deferred();
 available={16<<20,16<<20};dispatch();ready(&pixels);
 donor.prefetch_cover(player,8,0,"");assert(!donor.decode_buffer_ && !ticket(9));

 // A failed JPEG is rate limited across clock wrap. A corrected URL
 // remains eligible immediately, and low-memory rejections above do not count.
 now=UINT32_MAX-100;
 donor.prefetch_cover(player,9,10,url);tick();
 donor.end_connection_();donor.complete_service_request_();
 const int failed=donor.requests;
 now+=29999;donor.prefetch_cover(player,9,10,url);tick();
 assert(donor.requests==failed);
 now++;donor.prefetch_cover(player,9,10,url);tick();
 assert(donor.requests==failed+1);
 donor.end_connection_();donor.complete_service_request_();
 donor.prefetch_cover(player,9,10,"http://local/new.jpg");tick();
 assert(donor.requests==failed+2);
 donor.prefetch_cover(player,9,0,"");

 // Check expiry both at dispatch and during periodic cleanup, across wrap.
 now=UINT32_MAX-100;
 donor.prefetch_cover(player,9,10,url);tick();ready(&pixels);
 now+=200;const auto last=ticket(10);assert(last);
 request(last);now+=15*60*1000;dispatch();
 assert(display.publications==3 && display.requests==3 && !ticket(10));
 assert(!display.just_applied_cover(3));
 display.cancel_update();tick();assert(!donor.decode_buffer_);
}
'''
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "test.cpp"
    path.write_text(source)
    binary = path.with_suffix("")
    subprocess.run([sys.argv[1], "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I",
                    str(component), str(path), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
