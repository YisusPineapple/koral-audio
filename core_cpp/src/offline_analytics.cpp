#include "koral/offline_analytics.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <unordered_set>

namespace koral {

namespace {

std::string norm_str(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  size_t b = 0;
  while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) b++;
  size_t e = s.size();
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
  return s.substr(b, e - b);
}

uint32_t calc_longest_streak(const std::set<uint64_t> &days) {
  if (days.empty()) return 0;
  uint32_t best = 1;
  uint32_t run = 1;
  uint64_t prev = *days.begin();
  auto it = days.begin();
  ++it;
  for (; it != days.end(); ++it) {
    if (*it == prev + 1) {
      run++;
      if (run > best) best = run;
    } else {
      run = 1;
    }
    prev = *it;
  }
  return best;
}

} // namespace

bool OfflineAnalyticsEngine::is_qualified_play(uint64_t track_duration_ms, uint64_t listened_ms) {
  if (track_duration_ms == 0) return listened_ms >= 30000ULL;
  if (track_duration_ms <= 60000ULL) {
    return listened_ms * 100ULL >= track_duration_ms * 70ULL;
  }
  return listened_ms >= 30000ULL && (listened_ms * 100ULL >= track_duration_ms * 25ULL);
}

TrackMetadataLayer OfflineAnalyticsEngine::normalize_track_metadata(const Track &track,
                                                                    const std::string &override_artist) {
  TrackMetadataLayer layer;
  layer.track_id = track.id;
  layer.raw_artist = track.artist;

  if (!override_artist.empty()) {
    layer.override_artist = override_artist;
    layer.normalized_artist = override_artist;
    layer.artist_provenance = MetadataProvenance::UserOverride;
  } else if (!track.artists.empty()) {
    layer.normalized_artist = track.artists.front();
    layer.normalized_artists = track.artists;
    layer.artist_provenance = MetadataProvenance::NormalizedClean;
  } else if (!track.artist.empty()) {
    layer.normalized_artists = split_multi_tag_values(track.artist, true);
    layer.normalized_artist = layer.normalized_artists.empty() ? track.artist : layer.normalized_artists.front();
    layer.artist_provenance = MetadataProvenance::NormalizedClean;
  } else {
    layer.normalized_artist = track.folder.empty() ? "Unknown Artist" : track.folder;
    layer.artist_provenance = MetadataProvenance::InferredLocal;
  }

  if (!track.genres.empty()) {
    layer.normalized_genres = track.genres;
  } else if (!track.genre.empty()) {
    layer.normalized_genres = split_multi_tag_values(track.genre, false);
  }
  return layer;
}

ListeningEvent OfflineAnalyticsEngine::record_playback_completion(uint64_t track_id,
                                                                  uint64_t session_id,
                                                                  uint64_t started_epoch_sec,
                                                                  uint64_t active_listened_ms,
                                                                  uint64_t track_duration_ms,
                                                                  bool explicit_skip,
                                                                  uint32_t seek_backward_count) {
  ListeningEvent ev;
  ev.event_id = next_event_id_++;
  ev.track_id = track_id;
  ev.session_id = session_id;
  ev.started_epoch_sec = started_epoch_sec;
  ev.day_bucket = started_epoch_sec / 86400ULL;
  ev.weekday = static_cast<uint8_t>((ev.day_bucket + 4ULL) % 7ULL); /* 1970-01-01 was Thursday (4) */
  ev.hour = static_cast<uint8_t>((started_epoch_sec % 86400ULL) / 3600ULL);
  ev.listened_ms = active_listened_ms;
  ev.track_duration_ms = track_duration_ms;
  ev.seek_backward_count = seek_backward_count;
  ev.qualified_play = is_qualified_play(track_duration_ms, active_listened_ms);
  ev.skipped = !privacy_.disable_skip_tracking && explicit_skip && !ev.qualified_play;

  if (!privacy_.pause_history) {
    events_.push_back(ev);
  }
  if (!privacy_.disable_analytics) {
    preserved_ms_by_track_[track_id] += active_listened_ms;
    if (ev.qualified_play) preserved_plays_by_track_[track_id] += 1;
  }
  return ev;
}

void OfflineAnalyticsEngine::clear_history_preserve_stats() {
  events_.clear();
}

void OfflineAnalyticsEngine::reset_all_stats_and_history() {
  events_.clear();
  preserved_ms_by_track_.clear();
  preserved_plays_by_track_.clear();
}

std::vector<HistorySummaryEntry> OfflineAnalyticsEngine::summarized_history() const {
  std::unordered_map<uint64_t, HistorySummaryEntry> map;
  for (const auto &ev : events_) {
    auto &row = map[ev.track_id];
    row.track_id = ev.track_id;
    if (ev.qualified_play) row.plays += 1;
    row.total_listened_ms += ev.listened_ms;
    if (ev.started_epoch_sec > row.last_played_epoch_sec) {
      row.last_played_epoch_sec = ev.started_epoch_sec;
    }
  }
  std::vector<HistorySummaryEntry> out;
  out.reserve(map.size());
  for (const auto &kv : map) out.push_back(kv.second);
  std::sort(out.begin(), out.end(), [](const HistorySummaryEntry &a, const HistorySummaryEntry &b) {
    return a.last_played_epoch_sec > b.last_played_epoch_sec;
  });
  return out;
}

ListeningStatsSummary OfflineAnalyticsEngine::compute_stats(const std::vector<Track> &library,
                                                            uint64_t since_epoch_sec,
                                                            uint64_t until_epoch_sec) const {
  ListeningStatsSummary summary;
  if (privacy_.disable_analytics) return summary;

  std::unordered_map<uint64_t, const Track *> track_by_id;
  for (const auto &t : library) track_by_id[t.id] = &t;

  std::set<uint64_t> active_day_set;
  uint32_t weekday_counts[7]{};
  uint32_t hour_counts[24]{};
  std::unordered_map<uint64_t, RankedCountItem> track_acc;
  std::unordered_map<std::string, RankedCountItem> artist_acc;
  std::unordered_map<std::string, RankedCountItem> genre_acc;

  uint32_t total_events_in_window = 0;
  for (const auto &ev : events_) {
    if (ev.started_epoch_sec < since_epoch_sec || ev.started_epoch_sec > until_epoch_sec) continue;
    total_events_in_window++;
    summary.total_listened_ms += ev.listened_ms;
    if (ev.qualified_play) summary.qualified_plays++;
    if (ev.skipped) summary.skipped_plays++;
    active_day_set.insert(ev.day_bucket);
    weekday_counts[ev.weekday % 7]++;
    hour_counts[ev.hour % 24]++;

    auto tr_it = track_by_id.find(ev.track_id);
    std::string t_title = (tr_it != track_by_id.end()) ? tr_it->second->title : ("Track #" + std::to_string(ev.track_id));
    auto &tr_row = track_acc[ev.track_id];
    tr_row.id = ev.track_id;
    tr_row.label = t_title;
    tr_row.listened_ms += ev.listened_ms;
    if (ev.qualified_play) tr_row.qualified_plays++;

    if (tr_it != track_by_id.end()) {
      const Track &tr = *tr_it->second;
      auto layer = normalize_track_metadata(tr);
      for (const auto &art : layer.normalized_artists) {
        auto &ar = artist_acc[norm_str(art)];
        ar.label = art;
        ar.listened_ms += ev.listened_ms;
        if (ev.qualified_play) ar.qualified_plays++;
      }
      for (const auto &g : layer.normalized_genres) {
        auto &gr = genre_acc[norm_str(g)];
        gr.label = g;
        gr.listened_ms += ev.listened_ms;
        if (ev.qualified_play) gr.qualified_plays++;
      }
    }
  }

  /* If detailed history was cleared while aggregate stats remain, fall back cleanly */
  if (total_events_in_window == 0 && !preserved_ms_by_track_.empty()) {
    for (const auto &kv : preserved_ms_by_track_) {
      summary.total_listened_ms += kv.second;
      uint32_t qp = preserved_plays_by_track_.count(kv.first) ? preserved_plays_by_track_.at(kv.first) : 0U;
      summary.qualified_plays += qp;
      auto tr_it = track_by_id.find(kv.first);
      std::string title = (tr_it != track_by_id.end()) ? tr_it->second->title : ("Track #" + std::to_string(kv.first));
      track_acc[kv.first] = {title, kv.first, qp, kv.second};
    }
  }

  summary.active_days = static_cast<uint32_t>(active_day_set.size());
  summary.longest_streak_days = calc_longest_streak(active_day_set);

  for (uint8_t d = 0; d < 7; ++d) {
    if (weekday_counts[d] > weekday_counts[summary.favorite_weekday]) summary.favorite_weekday = d;
  }
  for (uint8_t h = 0; h < 24; ++h) {
    if (hour_counts[h] > hour_counts[summary.favorite_hour]) summary.favorite_hour = h;
  }
  if (!track_acc.empty() && summary.qualified_plays > 0) {
    summary.repeat_rate = static_cast<double>(summary.qualified_plays) / static_cast<double>(track_acc.size());
  }

  auto sort_top = [](std::unordered_map<uint64_t, RankedCountItem> &m) {
    std::vector<RankedCountItem> v;
    for (const auto &kv : m) v.push_back(kv.second);
    std::sort(v.begin(), v.end(), [](const RankedCountItem &a, const RankedCountItem &b) {
      if (a.qualified_plays != b.qualified_plays) return a.qualified_plays > b.qualified_plays;
      return a.listened_ms > b.listened_ms;
    });
    return v;
  };
  auto sort_top_str = [](std::unordered_map<std::string, RankedCountItem> &m) {
    std::vector<RankedCountItem> v;
    for (const auto &kv : m) v.push_back(kv.second);
    std::sort(v.begin(), v.end(), [](const RankedCountItem &a, const RankedCountItem &b) {
      if (a.qualified_plays != b.qualified_plays) return a.qualified_plays > b.qualified_plays;
      return a.listened_ms > b.listened_ms;
    });
    return v;
  };

  summary.top_tracks = sort_top(track_acc);
  summary.top_artists = sort_top_str(artist_acc);
  summary.top_genres = sort_top_str(genre_acc);
  return summary;
}

std::vector<RecommendationCandidate> OfflineAnalyticsEngine::recommend_offline(const std::vector<Track> &library,
                                                                               AutoplayMode mode,
                                                                               size_t limit,
                                                                               size_t max_per_artist) const {
  if (library.empty() || limit == 0) return {};

  std::unordered_map<uint64_t, uint32_t> plays_by_track;
  std::unordered_map<uint64_t, uint32_t> skips_by_track;
  std::unordered_map<std::string, uint32_t> plays_by_artist;
  std::unordered_map<std::string, uint32_t> plays_by_genre;

  for (const auto &ev : events_) {
    if (ev.qualified_play) plays_by_track[ev.track_id]++;
    if (ev.skipped) skips_by_track[ev.track_id]++;
  }

  for (const auto &t : library) {
    uint32_t p = std::max(t.play_count, plays_by_track[t.id]);
    auto layer = normalize_track_metadata(t);
    for (const auto &a : layer.normalized_artists) plays_by_artist[norm_str(a)] += p;
    for (const auto &g : layer.normalized_genres) plays_by_genre[norm_str(g)] += p;
  }

  std::vector<RecommendationCandidate> scored;
  for (const auto &t : library) {
    if (t.missing || t.blocked) continue;
    auto layer = normalize_track_metadata(t);
    uint32_t p = std::max(t.play_count, plays_by_track[t.id]);
    uint32_t s = std::max(t.skip_count, skips_by_track[t.id]);

    double rel_sim = 0.0;
    for (const auto &a : layer.normalized_artists) {
      rel_sim += std::min(1.0, static_cast<double>(plays_by_artist[norm_str(a)]) / 10.0);
    }
    for (const auto &g : layer.normalized_genres) {
      rel_sim += 0.6 * std::min(1.0, static_cast<double>(plays_by_genre[norm_str(g)]) / 10.0);
    }
    double freq_norm = std::min(1.0, static_cast<double>(p) / 8.0);
    double novelty = (p == 0) ? 1.0 : 1.0 / (1.0 + static_cast<double>(p));
    double affinity = (t.loved ? 1.0 : 0.0) + (static_cast<double>(t.rating) / 10.0);
    double fatigue = std::min(1.0, static_cast<double>(s) * 0.35);

    double score = 0.0;
    std::string reason;
    if (privacy_.disable_personalization) {
      /* Cold-start / Privacy-strict metadata ranking without behavioral history */
      score = 0.6 * affinity + 0.4 * (t.is_lossless() ? 1.0 : 0.4);
      reason = "Cold-start metadata & explicit rating match";
    } else if (mode == AutoplayMode::Familiar) {
      score = 0.40 * freq_norm + 0.35 * affinity + 0.25 * rel_sim - 0.30 * fatigue;
      reason = p > 0 ? "High affinity & familiar rotation" : "Explicit favorite";
    } else if (mode == AutoplayMode::Discovery) {
      score = 0.45 * novelty + 0.30 * rel_sim + 0.20 * affinity - 0.25 * fatigue;
      reason = p == 0 ? "Unheard track matching local genre/artist taste" : "Low-play discovery";
    } else {
      score = 0.30 * rel_sim + 0.22 * freq_norm + 0.23 * affinity + 0.25 * novelty - 0.25 * fatigue;
      reason = "Balanced offline taste & freshness mix";
    }

    scored.push_back({t.id, score, reason});
  }

  std::sort(scored.begin(), scored.end(), [](const RecommendationCandidate &a, const RecommendationCandidate &b) {
    return a.score > b.score;
  });

  std::unordered_map<uint64_t, const Track *> by_id;
  for (const auto &t : library) by_id[t.id] = &t;

  std::vector<RecommendationCandidate> diversified;
  std::unordered_map<std::string, size_t> artist_counts;
  for (const auto &cand : scored) {
    const Track *tr = by_id[cand.track_id];
    std::string primary_art = tr ? norm_str(tr->artist) : "";
    if (!primary_art.empty() && max_per_artist > 0 && artist_counts[primary_art] >= max_per_artist) {
      continue;
    }
    if (!primary_art.empty()) artist_counts[primary_art]++;
    diversified.push_back(cand);
    if (diversified.size() >= limit) break;
  }
  return diversified;
}

OfflineRecapReport OfflineAnalyticsEngine::build_recap(const std::vector<Track> &library,
                                                       const std::string &period_label,
                                                       uint64_t since_epoch_sec,
                                                       uint64_t until_epoch_sec) const {
  auto st = compute_stats(library, since_epoch_sec, until_epoch_sec);
  OfflineRecapReport rep;
  rep.period_label = period_label;
  rep.total_listened_ms = st.total_listened_ms;
  rep.qualified_plays = st.qualified_plays;
  rep.unique_tracks = static_cast<uint32_t>(st.top_tracks.size());
  rep.unique_artists = static_cast<uint32_t>(st.top_artists.size());
  rep.longest_streak_days = st.longest_streak_days;
  rep.top_tracks = st.top_tracks;
  rep.top_artists = st.top_artists;
  rep.top_genres = st.top_genres;
  rep.has_minimum_data = (st.qualified_plays >= 1 || st.total_listened_ms >= 30000ULL);
  static const char *kDays[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  rep.peak_habit_note = std::string(kDays[st.favorite_weekday % 7]) + " around " +
                        std::to_string(st.favorite_hour) + ":00 local time";
  return rep;
}

} // namespace koral
