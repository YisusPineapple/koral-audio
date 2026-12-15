#pragma once

#include "koral/track.hpp"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace koral {

enum class MetadataProvenance {
  OriginalTag,
  NormalizedClean,
  UserOverride,
  InferredLocal
};

struct TrackMetadataLayer {
  uint64_t track_id = 0;
  std::string raw_artist;
  std::string normalized_artist;
  std::string override_artist;
  std::vector<std::string> normalized_artists;
  std::vector<std::string> normalized_genres;
  MetadataProvenance artist_provenance = MetadataProvenance::OriginalTag;
};

struct ListeningEvent {
  uint64_t event_id = 0;
  uint64_t track_id = 0;
  uint64_t session_id = 0;
  uint64_t started_epoch_sec = 0;
  uint64_t day_bucket = 0; /* floor(epoch / 86400) */
  uint8_t weekday = 0;     /* 0 = Sun .. 6 = Sat */
  uint8_t hour = 0;        /* 0 .. 23 */
  uint64_t listened_ms = 0;
  uint64_t track_duration_ms = 0;
  uint32_t seek_backward_count = 0;
  bool qualified_play = false;
  bool skipped = false;
  bool archived_track = false;
};

struct PrivacyControls {
  bool pause_history = false;
  bool disable_analytics = false;
  bool disable_personalization = false;
  bool disable_skip_tracking = false;
};

struct HistorySummaryEntry {
  uint64_t track_id = 0;
  uint32_t plays = 0;
  uint64_t total_listened_ms = 0;
  uint64_t last_played_epoch_sec = 0;
};

struct RankedCountItem {
  std::string label;
  uint64_t id = 0;
  uint32_t qualified_plays = 0;
  uint64_t listened_ms = 0;
};

struct ListeningStatsSummary {
  uint64_t total_listened_ms = 0;
  uint32_t qualified_plays = 0;
  uint32_t skipped_plays = 0;
  uint32_t active_days = 0;
  uint32_t longest_streak_days = 0;
  uint8_t favorite_weekday = 0;
  uint8_t favorite_hour = 0;
  double repeat_rate = 0.0;
  std::vector<RankedCountItem> top_tracks;
  std::vector<RankedCountItem> top_artists;
  std::vector<RankedCountItem> top_genres;
};

enum class AutoplayMode {
  Familiar,
  Balanced,
  Discovery
};

struct RecommendationCandidate {
  uint64_t track_id = 0;
  double score = 0.0;
  std::string reason;
};

struct OfflineRecapReport {
  std::string period_label;
  uint64_t total_listened_ms = 0;
  uint32_t qualified_plays = 0;
  uint32_t unique_tracks = 0;
  uint32_t unique_artists = 0;
  uint32_t longest_streak_days = 0;
  std::vector<RankedCountItem> top_tracks;
  std::vector<RankedCountItem> top_artists;
  std::vector<RankedCountItem> top_genres;
  std::string peak_habit_note;
  bool has_minimum_data = false;
};

class OfflineAnalyticsEngine {
public:
  static bool is_qualified_play(uint64_t track_duration_ms, uint64_t listened_ms);

  static TrackMetadataLayer normalize_track_metadata(const Track &track,
                                                     const std::string &override_artist = "");

  ListeningEvent record_playback_completion(uint64_t track_id,
                                            uint64_t session_id,
                                            uint64_t started_epoch_sec,
                                            uint64_t active_listened_ms,
                                            uint64_t track_duration_ms,
                                            bool explicit_skip,
                                            uint32_t seek_backward_count = 0);

  void set_privacy(const PrivacyControls &p) { privacy_ = p; }
  const PrivacyControls &privacy() const { return privacy_; }

  /* Independent clear operations requested by architecture spec */
  void clear_history_preserve_stats();
  void reset_all_stats_and_history();

  const std::vector<ListeningEvent> &complete_history() const { return events_; }
  std::vector<HistorySummaryEntry> summarized_history() const;

  ListeningStatsSummary compute_stats(const std::vector<Track> &library,
                                      uint64_t since_epoch_sec = 0,
                                      uint64_t until_epoch_sec = UINT64_MAX) const;

  std::vector<RecommendationCandidate> recommend_offline(const std::vector<Track> &library,
                                                         AutoplayMode mode,
                                                         size_t limit,
                                                         size_t max_per_artist = 2) const;

  OfflineRecapReport build_recap(const std::vector<Track> &library,
                                 const std::string &period_label,
                                 uint64_t since_epoch_sec = 0,
                                 uint64_t until_epoch_sec = UINT64_MAX) const;

private:
  PrivacyControls privacy_;
  uint64_t next_event_id_ = 1;
  std::vector<ListeningEvent> events_;
  std::unordered_map<uint64_t, uint64_t> preserved_ms_by_track_;
  std::unordered_map<uint64_t, uint32_t> preserved_plays_by_track_;
};

} // namespace koral
