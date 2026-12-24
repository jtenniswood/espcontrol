#include <cassert>

#include "image_pipeline_policy.h"

using esphome::artwork_image::p4_pipeline_candidate_precedes;
using esphome::artwork_image::p4_pipeline_http_status_is_success;
using esphome::artwork_image::p4_pipeline_result_is_current;
using esphome::artwork_image::image_pipeline_completion_needs_recovery;
using esphome::artwork_image::image_pipeline_modal_can_open;
using esphome::artwork_image::image_pipeline_modal_cache_matches;
using esphome::artwork_image::image_pipeline_cached_target_changed;
using esphome::artwork_image::image_pipeline_memory_failure;
using esphome::artwork_image::image_pipeline_modal_max_target_side;
using esphome::artwork_image::image_resize_aspect_differs;
using esphome::artwork_image::image_pipeline_should_cancel_modal_cleanup;
using esphome::artwork_image::image_pipeline_should_preempt_stale_modal;
using esphome::artwork_image::image_pipeline_should_retain_modal_cache;
using esphome::artwork_image::ImagePipelineMemoryFailure;
using esphome::artwork_image::p4_pipeline_transfer_capacity;
using esphome::artwork_image::cover_alignment_edge_overscan;
using esphome::artwork_image::p4_cover_scale_plan;
using esphome::artwork_image::p4_jpeg_hardware_target_supported;
using esphome::artwork_image::BackgroundTransferTlsMode;
using esphome::artwork_image::background_transfer_result_can_publish;
using esphome::artwork_image::background_transfer_decode_is_incomplete;
using esphome::artwork_image::background_transfer_resolve_redirect_url;
using esphome::artwork_image::background_transfer_header_is_sensitive;
using esphome::artwork_image::background_transfer_psram_growth_preserves_reserve;
using esphome::artwork_image::background_transfer_psram_reserve_is_available;
using esphome::artwork_image::background_transfer_same_origin;
using esphome::artwork_image::background_transfer_should_follow_redirect;
using esphome::artwork_image::background_transfer_tls_mode;

int main() {
  using esphome::artwork_image::image_pipeline_modal_cache_remaining_ms;
  // One policy governs immediate reopen, delayed reopen, and timer rescheduling.
  assert(image_pipeline_modal_cache_remaining_ms(false, 0, 0, 15000) == 0);
  assert(image_pipeline_modal_cache_remaining_ms(true, 0, 0, 15000) == 15000);
  assert(image_pipeline_modal_cache_remaining_ms(true, 0, 14999, 15000) == 1);
  assert(image_pipeline_modal_cache_remaining_ms(true, 0, 15000, 15000) == 0);
  assert(image_pipeline_modal_cache_remaining_ms(true, 1000, 17000, 15000) == 0);
  assert(image_pipeline_modal_cache_remaining_ms(true, UINT32_MAX - 999, 0, 15000) == 14000);
  assert(image_pipeline_modal_cache_remaining_ms(true, UINT32_MAX - 999, 14000, 15000) == 0);

  constexpr size_t internal_free_min = 40 * 1024;
  constexpr size_t internal_largest_min = 24 * 1024;
  constexpr size_t image_bytes = 320 * 320 * 2;
  constexpr size_t pipeline_bytes = image_bytes * 2 + 128 * 1024;
  constexpr size_t psram_headroom = 96 * 1024;

  // Constrained displays use a smaller modal and release it after closing;
  // standard P4 displays keep their existing 800px cache.
  assert(image_pipeline_modal_max_target_side(true) == 480);
  assert(image_pipeline_modal_max_target_side(false) == 800);
  assert(!image_pipeline_should_retain_modal_cache(true));
  assert(image_pipeline_should_retain_modal_cache(false));
  assert(image_pipeline_should_retain_modal_cache(
      true, true, false, pipeline_bytes + psram_headroom, image_bytes,
      image_bytes, pipeline_bytes, psram_headroom));
  assert(!image_pipeline_should_retain_modal_cache(
      true, true, true, pipeline_bytes + psram_headroom, image_bytes,
      image_bytes, pipeline_bytes, psram_headroom));
  assert(!image_pipeline_should_retain_modal_cache(
      true, true, false, pipeline_bytes + psram_headroom - 1, image_bytes,
      image_bytes, pipeline_bytes, psram_headroom));
  assert(image_pipeline_should_retain_modal_cache(
      false, true, false, 1, 1, image_bytes, pipeline_bytes,
      psram_headroom));

  assert(background_transfer_psram_growth_preserves_reserve(
      512 * 1024, 64 * 1024, 128 * 1024, 320 * 1024));
  assert(!background_transfer_psram_growth_preserves_reserve(
      383 * 1024, 64 * 1024, 128 * 1024, 320 * 1024));
  assert(background_transfer_psram_growth_preserves_reserve(
      1, 128 * 1024, 128 * 1024, 320 * 1024));
  assert(background_transfer_psram_reserve_is_available(
      320 * 1024, image_bytes, 320 * 1024, image_bytes));
  assert(!background_transfer_psram_reserve_is_available(
      320 * 1024, image_bytes - 1, 320 * 1024, image_bytes));

  assert(image_pipeline_memory_failure(
             true, internal_free_min, internal_largest_min,
             pipeline_bytes + psram_headroom, image_bytes,
             image_bytes, pipeline_bytes, psram_headroom,
             internal_free_min, internal_largest_min) ==
         ImagePipelineMemoryFailure::NONE);
  assert(image_pipeline_memory_failure(
             true, internal_free_min - 1, internal_largest_min,
             pipeline_bytes + psram_headroom, image_bytes,
             image_bytes, pipeline_bytes, psram_headroom,
             internal_free_min, internal_largest_min) ==
         ImagePipelineMemoryFailure::INTERNAL_FREE);
  assert(image_pipeline_memory_failure(
             true, internal_free_min, internal_largest_min - 1,
             pipeline_bytes + psram_headroom, image_bytes,
             image_bytes, pipeline_bytes, psram_headroom,
             internal_free_min, internal_largest_min) ==
         ImagePipelineMemoryFailure::INTERNAL_LARGEST);
  assert(image_pipeline_memory_failure(
             true, internal_free_min, internal_largest_min,
             pipeline_bytes + psram_headroom - 1, image_bytes,
             image_bytes, pipeline_bytes, psram_headroom,
             internal_free_min, internal_largest_min) ==
         ImagePipelineMemoryFailure::PSRAM_FREE);
  assert(image_pipeline_memory_failure(
             true, internal_free_min, internal_largest_min,
             pipeline_bytes + psram_headroom, image_bytes - 1,
             image_bytes, pipeline_bytes, psram_headroom,
             internal_free_min, internal_largest_min) ==
         ImagePipelineMemoryFailure::PSRAM_LARGEST);
  // Standard displays still require PSRAM, but do not inherit the S3's tight
  // internal-memory floor.
  assert(image_pipeline_memory_failure(
             false, 1, 1, pipeline_bytes + psram_headroom, image_bytes,
             image_bytes, pipeline_bytes, psram_headroom,
             internal_free_min, internal_largest_min) ==
         ImagePipelineMemoryFailure::NONE);

  // Public HTTPS cannot inherit the explicitly permitted local insecure mode.
  assert(background_transfer_tls_mode(true, false, true) ==
         BackgroundTransferTlsMode::VERIFIED_HTTPS);
  assert(background_transfer_tls_mode(true, true, false) ==
         BackgroundTransferTlsMode::VERIFIED_HTTPS);
  assert(background_transfer_tls_mode(true, true, true) ==
         BackgroundTransferTlsMode::INSECURE_LOCAL_HTTPS);
  assert(background_transfer_tls_mode(false, true, true) ==
         BackgroundTransferTlsMode::PLAIN_HTTP);

  // Redirects are resolved before creating the next client, allowing its TLS
  // policy to be recalculated for the destination host.
  assert(background_transfer_resolve_redirect_url(
             "https://ha.local/api/image", "https://cdn.example/art.jpg") ==
         "https://cdn.example/art.jpg");
  assert(background_transfer_resolve_redirect_url(
             "https://ha.local/api/image", "//cdn.example/art.jpg") ==
         "https://cdn.example/art.jpg");
  assert(background_transfer_resolve_redirect_url(
             "https://ha.local/api/image", "/media/art.jpg?token=1") ==
         "https://ha.local/media/art.jpg?token=1");
  assert(background_transfer_resolve_redirect_url(
             "https://ha.local/api/images/current", "../art.jpg") ==
         "https://ha.local/api/art.jpg");
  assert(background_transfer_resolve_redirect_url(
             "https://ha.local/api/image?old=1", "?new=1") ==
         "https://ha.local/api/image?new=1");
  assert(background_transfer_resolve_redirect_url(
             "https://ha.local/api/image", "ftp://cdn.example/art.jpg").empty());
  assert(background_transfer_should_follow_redirect(true, true));
  assert(!background_transfer_should_follow_redirect(false, true));
  assert(!background_transfer_should_follow_redirect(true, false));
  assert(background_transfer_same_origin(
      "https://HA.local/api/image", "https://ha.local:443/media/art.jpg"));
  assert(!background_transfer_same_origin(
      "https://ha.local/api/image", "https://cdn.example/art.jpg"));
  assert(!background_transfer_same_origin(
      "https://ha.local/api/image", "http://ha.local/api/image"));
  assert(background_transfer_header_is_sensitive("Authorization"));
  assert(background_transfer_header_is_sensitive("Cookie"));
  assert(background_transfer_header_is_sensitive("X-Auth-Token"));
  assert(!background_transfer_header_is_sensitive("Accept"));

  // A synchronous decoder that cannot finish from the complete buffered body
  // is malformed/truncated and must release the serialized artwork request.
  assert(!background_transfer_decode_is_incomplete(true, false));
  assert(!background_transfer_decode_is_incomplete(false, true));
  assert(background_transfer_decode_is_incomplete(false, false));

  // Stale generations, cancellation, connection failure, allocation failure,
  // and oversized responses are never published to the image decoder.
  constexpr size_t transfer_limit = 2 * 1024 * 1024;
  assert(background_transfer_result_can_publish(
      7, 7, false, true, true, true, false, 4096, transfer_limit));
  assert(background_transfer_result_can_publish(
      7, 7, false, true, true, true, true, 0, transfer_limit));
  assert(!background_transfer_result_can_publish(
      7, 6, false, true, true, true, false, 4096, transfer_limit));
  assert(!background_transfer_result_can_publish(
      7, 7, true, true, true, true, false, 4096, transfer_limit));
  assert(!background_transfer_result_can_publish(
      7, 7, false, false, true, true, false, 4096, transfer_limit));
  assert(!background_transfer_result_can_publish(
      7, 7, false, true, false, true, false, 4096, transfer_limit));
  assert(!background_transfer_result_can_publish(
      7, 7, false, true, true, true, false, transfer_limit + 1,
      transfer_limit));

  // Modal work preempts queued tile work.
  assert(p4_pipeline_candidate_precedes(2, 20, 1, 10));
  assert(!p4_pipeline_candidate_precedes(1, 10, 2, 20));

  // Tiles at the same priority remain first-in, first-out.
  assert(p4_pipeline_candidate_precedes(1, 10, 1, 20));
  assert(!p4_pipeline_candidate_precedes(1, 20, 1, 10));

  // Cancelled and superseded downloads can never replace the visible image.
  assert(p4_pipeline_result_is_current(4, 4, false));
  assert(!p4_pipeline_result_is_current(4, 3, false));
  assert(!p4_pipeline_result_is_current(4, 4, true));

  // Only Home Assistant's media proxy may return valid bytes with status 0.
  assert(p4_pipeline_http_status_is_success(200, false));
  assert(p4_pipeline_http_status_is_success(304, false));
  assert(p4_pipeline_http_status_is_success(0, true));
  assert(!p4_pipeline_http_status_is_success(0, false));
  assert(!p4_pipeline_http_status_is_success(404, true));

  // Preemption must requeue both active tiles and the selected card when it was
  // waiting in the tile queue. Inactive, source-less, or idle work is discarded.

  // A completed startup image is recovered only while the card has not yet
  // applied it and the downloader still represents the card's current URL.
  assert(image_pipeline_completion_needs_recovery(false, true, true));
  assert(!image_pipeline_completion_needs_recovery(true, true, true));
  assert(!image_pipeline_completion_needs_recovery(false, false, true));
  assert(!image_pipeline_completion_needs_recovery(false, true, false));

  // A changed source URL invalidates an otherwise matching modal cache entry.
  assert(image_pipeline_modal_cache_matches(true, true, true, true, false, true));
  assert(image_pipeline_modal_cache_matches(true, true, true, true, true, false));
  assert(!image_pipeline_modal_cache_matches(true, true, true, true, true, true));
  assert(!image_pipeline_modal_cache_matches(true, true, true, false, false, false));
  assert(!image_pipeline_modal_cache_matches(false, true, true, true, false, false));

  // A card without a tile or a source cannot progress beyond modal loading.
  assert(image_pipeline_modal_can_open(true, false));
  assert(image_pipeline_modal_can_open(false, true));
  assert(!image_pipeline_modal_can_open(false, false));

  // A stale card cleanup must leave the shared modal request alone while a
  // newly opened card is using it. An otherwise idle separate buffer is safe
  // to cancel.
  assert(image_pipeline_should_cancel_modal_cleanup(true, false));
  assert(!image_pipeline_should_cancel_modal_cleanup(true, true));
  assert(!image_pipeline_should_cancel_modal_cleanup(false, false));

  // The 7-inch panel compensates media artwork to 98% width. LVGL rounds its
  // cover scale down (261/256 here), rendering 194 pixels into a 195-pixel
  // card. A one-pixel clipped overscan closes that visible right-hand seam.
  assert(cover_alignment_edge_overscan(191, 178, 195, 178, 256) == 1);
  assert(cover_alignment_edge_overscan(593, 535, 605, 535, 256) == 2);
  assert(cover_alignment_edge_overscan(195, 178, 195, 178, 256) == 0);
  assert(cover_alignment_edge_overscan(0, 178, 195, 178, 256) == 0);

  // Switching cards inside the delayed cleanup window should cancel the old
  // request only when both cards use the same modal-quality image buffer.
  assert(image_pipeline_should_preempt_stale_modal(true, true, true, true));
  assert(!image_pipeline_should_preempt_stale_modal(false, true, true, true));
  assert(!image_pipeline_should_preempt_stale_modal(true, false, true, true));
  assert(!image_pipeline_should_preempt_stale_modal(true, true, false, true));
  assert(!image_pipeline_should_preempt_stale_modal(true, true, true, false));

  // The P4 background worker can accept the next queued tile immediately.
  // Modal work remains deferred separately so the preview paints first.

  // Known-length responses reserve once instead of repeatedly copying through
  // 16, 32, 64, and larger KiB transfer buffers. Unknown or inaccurate lengths
  // retain bounded geometric growth.
  assert(p4_pipeline_transfer_capacity(0, 4096, 250000, 16384, 2 * 1024 * 1024) == 250000);
  assert(p4_pipeline_transfer_capacity(0, 4096, 0, 16384, 2 * 1024 * 1024) == 16384);
  assert(p4_pipeline_transfer_capacity(16384, 20000, 0, 16384, 2 * 1024 * 1024) == 32768);
  assert(p4_pipeline_transfer_capacity(0, 4096, 3 * 1024 * 1024, 16384,
                                       2 * 1024 * 1024) == 0);
  assert(p4_pipeline_transfer_capacity(1024 * 1024, 3 * 1024 * 1024, 0, 16384,
                                       2 * 1024 * 1024) == 0);

  // An animated radar GIF can exceed the still-image transfer budget. Only
  // P4 GIFs receive the larger bound; ordinary images and S3 keep 2 MiB.
  using esphome::artwork_image::image_pipeline_transfer_limit;
  using esphome::artwork_image::image_pipeline_gif_signature;
  assert(image_pipeline_transfer_limit(true, true) == 8 * 1024 * 1024);
  assert(image_pipeline_transfer_limit(true, false) == 2 * 1024 * 1024);
  assert(image_pipeline_transfer_limit(false, true) == 2 * 1024 * 1024);
  assert(image_pipeline_transfer_limit(false, false) == 2 * 1024 * 1024);
  assert(p4_pipeline_transfer_capacity(0, 4096, 3 * 1024 * 1024, 16384,
                                      image_pipeline_transfer_limit(true, true)) == 3 * 1024 * 1024);
  const uint8_t gif[] = {'G', 'I', 'F', '8', '9', 'a'};
  assert(image_pipeline_gif_signature(gif, sizeof(gif)));
  assert(!image_pipeline_gif_signature(gif, 5));
  assert(!image_pipeline_gif_signature(nullptr, 6));

  // Reusing a ready tile at a different card size keeps the preview but must
  // force a correctly sized refresh. Stable or not-yet-ready targets do not.
  assert(image_pipeline_cached_target_changed(true, 320, 240, 480, 320));
  assert(!image_pipeline_cached_target_changed(true, 320, 240, 320, 240));
  assert(!image_pipeline_cached_target_changed(false, 320, 240, 480, 320));

  // Square album artwork still needs cover scaling when its card is wide or
  // tall. Matching source/target ratios can safely skip that work.
  assert(image_resize_aspect_differs(600, 600, 480, 320));
  assert(image_resize_aspect_differs(600, 600, 320, 480));
  assert(!image_resize_aspect_differs(600, 600, 320, 320));
  assert(!image_resize_aspect_differs(1200, 800, 480, 320));
  assert(image_resize_aspect_differs(1200, 800, 320, 480));

  // PPA stores scale in sixteenth-step units. The old arbitrary ratio was
  // truncated (for example 0.672 to 0.625), leaving noisy right/bottom strips.
  // The adjusted centred crop must produce every target pixel exactly.
  const auto landscape_plan = p4_cover_scale_plan(1024, 768, 688, 504, 16, 4095);
  assert(landscape_plan.valid);
  assert(landscape_plan.crop_width * landscape_plan.scale_units / 16 == 688);
  assert(landscape_plan.crop_height * landscape_plan.scale_units / 16 == 504);
  assert(landscape_plan.crop_x == (1024 - landscape_plan.crop_width) / 2);
  assert(landscape_plan.crop_y == (768 - landscape_plan.crop_height) / 2);

  const auto portrait_plan = p4_cover_scale_plan(720, 1280, 688, 504, 16, 4095);
  assert(portrait_plan.valid);
  assert(portrait_plan.crop_width * portrait_plan.scale_units / 16 == 688);
  assert(portrait_plan.crop_height * portrait_plan.scale_units / 16 == 504);
  assert(!p4_cover_scale_plan(0, 768, 688, 504, 16, 4095).valid);

  // Local covers keep the largest possible centred crop. The scaler can
  // produce a slightly larger surface for the final RGB565 copy to trim.
  for (uint32_t side : {200u, 256u}) {
    for (uint32_t w = 40; w <= 1280; w += 7) {
      for (uint32_t h = 40; h <= 1280; h += 11) {
        const auto plan = p4_cover_scale_plan(side, side, w, h, 16, 4095, true);
        assert(plan.valid);
        assert(plan.scale_units == (std::max(w, h) * 16 + side - 1) / side);
        assert(plan.crop_width <= side && plan.crop_x == (side - plan.crop_width) / 2);
        assert(plan.crop_height <= side && plan.crop_y == (side - plan.crop_height) / 2);
        assert(plan.output_width == plan.crop_width * plan.scale_units / 16);
        assert(plan.output_height == plan.crop_height * plan.scale_units / 16);
        assert(plan.output_width >= w && (plan.output_width - w) * 16 < plan.scale_units);
        assert(plan.output_height >= h && (plan.output_height - h) * 16 < plan.scale_units);
      }
    }
  }
  assert(!p4_cover_scale_plan(200, 200, 800, 480, 16, 63, true).valid);

  // Packed RGB565 output is safe only for RGB565 image targets. Every other
  // configured type must fall back to the format-aware software decoder.
  assert(p4_jpeg_hardware_target_supported(true));
  assert(!p4_jpeg_hardware_target_supported(false));
}
