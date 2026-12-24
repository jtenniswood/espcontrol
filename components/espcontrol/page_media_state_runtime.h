#pragma once

#include <list>

#include "ha_state_limits.h"
#include "media_group_discovery.h"
#include "media_input_state.h"
#include "media_metadata_policy.h"
#include "media_playback_clock.h"
#include "page_entity_state_runtime.h"

namespace espcontrol::pages {
class PageMediaTransport {
 public:
  virtual ~PageMediaTransport() = default;
  virtual bool connected() const = 0;
  virtual uint32_t connection_generation() const = 0;
  virtual uint32_t now_ms() const = 0;
  virtual int64_t epoch_seconds() const = 0;
  virtual void reannounce() = 0;
};
struct PageMediaSeekProof {
  uint32_t connection{0}, revision{0};
};
struct PageMediaPlaybackSnapshot {
  float seconds{0}, duration{0};
  uint8_t percent{0};
  bool available{false}, playing{false}, has_duration{false}, has_position{false};
  uint32_t seek_revision{0};
};
struct PageMediaSourceSnapshot {
  bool state_known{false}, available{false}, usable{false}, has_content{false};
  bool has_artwork{false}, source_known{false}, external{false};
};
struct PageMediaRouteSnapshot {
  // Borrowed from the active media arena. Dispatch synchronously and validate
  // the originating binding; never retain these views across replacement.
  std::string_view primary, secondary, entity;
  PageMediaSourceSnapshot state;
  bool secondary_selected{false}, external_fallback{false};
  bool idle_placeholder{false}, clear_artwork{false}, suppress_artwork{false};
};
struct PageMediaMemory {
  size_t active_bytes{0}, staged_bytes{0}, peak_bytes{0}, sources{0}, reannouncements{0}, ignored{0};
  size_t peak_preparation_bytes{0};
};
// Configuration-owned metadata freshness, independent of visible widgets. Raw
// values remain in PageEntityStateRuntime rather than being copied here.
// Prepare this owner before the state graph so staged live deliveries are seen.
class PageMediaStateRuntime final : public PageRuntimeResources, public PageEntityObserver {
 public:
  PageMediaStateRuntime(PageArenaAllocator& allocator, PageMediaTransport& transport,
                        PageEntitySubscriptions* subscriptions = nullptr)
      : allocator_(allocator),
        transport_(transport),
        subscriptions_(subscriptions),
        connection_(transport.connection_generation()),
        tick_ms_(transport.now_ms()) {}
  ~PageMediaStateRuntime() override;
  PageMediaStateRuntime(const PageMediaStateRuntime&) = delete;
  PageMediaStateRuntime& operator=(const PageMediaStateRuntime&) = delete;
  bool prepare(const PageStore&) override;
  void discard_prepared() override;
  void activate_prepared(const PageStore&) override;
  void retire_active() override;
  void observed(uint32_t, std::string_view, std::string_view, std::string_view, bool) override;
  void observed_update(uint32_t, std::string_view, std::string_view, std::string_view, bool,
                       std::string_view) override;
  bool current(ConfigurationHandle, std::string_view entity, std::string_view attribute) const;
  bool playback(ConfigurationHandle, std::string_view entity, PageMediaPlaybackSnapshot&) const;
  bool external_input(ConfigurationHandle, std::string_view entity) const;
  bool source_snapshot(ConfigurationHandle, std::string_view entity, PageMediaSourceSnapshot&) const;
  bool cover_route(ConfigurationHandle, PageMediaRouteSnapshot&) const;
  // The caller supplies its decoded cache view. A synthesized or cleared input
  // overrides that view; raw cache bytes cannot resurrect a cleared TV source.
  std::string_view effective_source(ConfigurationHandle, std::string_view entity,
                                    std::string_view decoded_cache) const;
  uint32_t now_ms() const {
    return transport_.now_ms();
  }
  uint32_t connection_generation() const {
    return transport_.connection_generation();
  }
  // Counts live membership reports, including unchanged values. Copied cache
  // snapshots do not acknowledge a pending confirmation.
  uint32_t group_revision(ConfigurationHandle, std::string_view entity) const;
  uint32_t group_readings_revision() const { return group_readings_revision_; }
  bool group_member_reading(const std::string& entity, MediaGroupMemberReading& output) const;
  void loop(PageEntityStateRuntime* graph = nullptr);
  uint64_t revision() const {
    return revision_ + playback_ticks_;
  }
  // A clock tick changes progress, but leaves metadata and controls intact.
  uint64_t state_revision() const {
    return revision_;
  }
  PageMediaMemory memory() const;

 private:
  struct Source {
    std::string_view entity;
    uint16_t fresh{0}, present{0};
    uint8_t artwork_content{0};
    bool state_known{false}, resync{false}, role_refresh{false};
    uint8_t requirements{0};
    CardId group_card{NO_CARD};
    char state[HA_SHORT_STATE_MAX_LEN + 1]{};
    media::PlaybackClock clock;
    media::MediaInputState input;
    uint64_t content_fingerprint{0};
    uint32_t title_refresh_started_ms{0}, group_revision{0}, seek_revision{0};
    bool title_awaiting_refresh{false}, metadata_refresh{false};
  };
  static constexpr uint16_t NO_SOURCE = UINT16_MAX;
  struct CardSources {
    CardId card{NO_CARD};
    uint16_t primary{NO_SOURCE}, secondary{NO_SOURCE};
    bool cover{false};
  };
  struct Slot {
    void* arena{nullptr};
    Source* sources{nullptr};
    CardSources* cards{nullptr};
    size_t count{0}, links{0}, bytes{0};
    uint32_t generation{0};
    size_t card_count{0};
  };
  struct GroupMember {
    PageMediaStateRuntime* runtime;
    MediaGroupMemberReading reading;
    PageEntitySubscriptionBatch batch;
  };
  bool update_group_subscriptions(PageEntityStateRuntime&, const Slot&);
  static void deliver_group_reading(void*, uint32_t, uint32_t, std::string_view);
  void release_group_subscriptions();
  const CardSources* card_sources(ConfigurationHandle) const;
  const Source* source(ConfigurationHandle, std::string_view entity) const;
  static bool content_present(const Source&);
  static PageMediaSourceSnapshot snapshot(const Source&);
  static uint16_t attribute_bit(std::string_view);
  void advance_seek(Source&);
  void synchronize();
  void release(int);
  PageArenaAllocator& allocator_;
  PageMediaTransport& transport_;
  PageEntitySubscriptions* subscriptions_;
  std::list<GroupMember> group_readings_;
  uint32_t group_readings_revision_{0};
  bool groups_dirty_{false};
  Slot slots_[2];
  int active_{-1}, staged_{-1};
  uint32_t connection_, tick_ms_, next_seek_revision_{0};
  uint64_t revision_{0}, playback_ticks_{0};
  PageMediaMemory memory_;
};
}  // namespace espcontrol::pages
