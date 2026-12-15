#include "koral/library_store.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace fs = std::filesystem;

namespace koral {

static std::string norm_key(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

uint64_t LibraryStore::add_track(Track track) {
  if (track.id == 0) {
    track.id = next_track_id_++;
  } else if (track.id >= next_track_id_) {
    next_track_id_ = track.id + 1;
  }
  if (track.codec == AudioCodecFamily::Unknown && !track.extension.empty()) {
    track.codec = detect_codec_from_extension(track.extension);
  }
  tracks_.push_back(std::move(track));
  return tracks_.back().id;
}

Track *LibraryStore::find_track(uint64_t id) {
  for (auto &t : tracks_) {
    if (t.id == id) return &t;
  }
  return nullptr;
}

const Track *LibraryStore::find_track(uint64_t id) const {
  for (const auto &t : tracks_) {
    if (t.id == id) return &t;
  }
  return nullptr;
}

uint64_t LibraryStore::create_playlist(std::string name) {
  Playlist p;
  p.id = next_playlist_id_++;
  p.name = std::move(name);
  playlists_.push_back(std::move(p));
  return playlists_.back().id;
}

Playlist *LibraryStore::find_playlist(uint64_t id) {
  for (auto &p : playlists_) {
    if (p.id == id) return &p;
  }
  return nullptr;
}

bool LibraryStore::apply_silence_scan(uint64_t track_id,
                                      uint32_t leading_ms,
                                      uint32_t trailing_ms,
                                      uint32_t low_energy_tail_ms,
                                      bool abrupt_ending,
                                      bool progressive_intro,
                                      bool has_reverb_tail,
                                      float integrated_lufs) {
  Track *t = find_track(track_id);
  if (!t) return false;
  t->leading_silence_ms = leading_ms;
  t->trailing_silence_ms = trailing_ms;
  t->low_energy_tail_ms = low_energy_tail_ms;
  t->abrupt_ending = abrupt_ending;
  t->progressive_intro = progressive_intro;
  t->has_reverb_tail = has_reverb_tail;
  t->integrated_lufs = integrated_lufs;
  t->silence_scanned = true;
  return true;
}

bool LibraryStore::apply_replaygain(uint64_t track_id,
                                    float track_gain_db,
                                    float track_peak,
                                    float album_gain_db,
                                    float album_peak) {
  Track *t = find_track(track_id);
  if (!t) return false;
  auto sanitize_gain = [](float g) {
    return std::isfinite(g) ? std::clamp(g, -30.0f, 30.0f) : 0.0f;
  };
  auto sanitize_peak = [](float p) {
    return (std::isfinite(p) && p > 0.0f) ? std::clamp(p, 0.0001f, 8.0f) : 1.0f;
  };
  t->rg_track_gain = sanitize_gain(track_gain_db);
  t->rg_track_peak = sanitize_peak(track_peak);
  t->rg_album_gain = sanitize_gain(album_gain_db);
  t->rg_album_peak = sanitize_peak(album_peak);
  t->rg_analyzed = true;
  return true;
}

bool LibraryStore::set_track_lyric_offset(uint64_t track_id, int64_t offset_ms) {
  Track *t = find_track(track_id);
  if (!t) return false;
  t->lyric_offset_ms = std::clamp<int64_t>(offset_ms, -30000LL, 30000LL);
  return true;
}

std::vector<DuplicateGroup> LibraryStore::detect_duplicates() const {
  std::unordered_map<std::string, std::vector<uint64_t>> buckets;
  for (const auto &t : tracks_) {
    std::string key = !t.content_fingerprint.empty()
                          ? ("fp:" + t.content_fingerprint)
                          : (norm_key(t.artist) + "|" + norm_key(t.album) + "|" + norm_key(t.title) +
                             "|" + std::to_string(t.duration_ms / 1000));
    buckets[key].push_back(t.id);
  }
  std::vector<DuplicateGroup> groups;
  for (auto &kv : buckets) {
    if (kv.second.size() > 1) {
      groups.push_back({kv.first, std::move(kv.second)});
    }
  }
  return groups;
}

LibraryRepairReport LibraryStore::repair_and_relocate(
    const std::unordered_map<std::string, std::string> &available_files_by_name) {
  LibraryRepairReport report;
  std::unordered_set<uint64_t> valid_ids;
  for (auto &t : tracks_) {
    valid_ids.insert(t.id);
    if (t.missing) {
      auto it = available_files_by_name.find(t.filename);
      if (it != available_files_by_name.end()) {
        t.path = it->second;
        t.missing = false;
        report.relocated_missing_tracks++;
      } else {
        report.missing_tracks_marked++;
      }
    }
  }

  for (auto &pl : playlists_) {
    size_t before = pl.track_ids.size();
    pl.track_ids.erase(std::remove_if(pl.track_ids.begin(), pl.track_ids.end(),
                                      [&](uint64_t tid) { return !valid_ids.contains(tid); }),
                       pl.track_ids.end());
    report.dangling_playlist_refs_removed += (before - pl.track_ids.size());
  }
  return report;
}

static std::string escape_field(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  for (char c : in) {
    if (c == '\\') out += "\\\\";
    else if (c == '\t') out += "\\t";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else out.push_back(c);
  }
  return out;
}

static std::string unescape_field(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '\\' && i + 1 < in.size()) {
      char n = in[++i];
      if (n == 't') out.push_back('\t');
      else if (n == 'n') out.push_back('\n');
      else if (n == 'r') out.push_back('\r');
      else out.push_back(n);
    } else {
      out.push_back(in[i]);
    }
  }
  return out;
}

bool LibraryStore::save_atomic(const std::string &state_file_path) const {
  std::string tmp_path = state_file_path + ".tmp";
  std::string bak_path = state_file_path + ".bak";
  {
    std::ofstream ofs(tmp_path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;

    ofs << "KORAL_NATIVE_STATE\t1\t" << next_track_id_ << "\t" << next_playlist_id_ << "\n";
    for (const auto &t : tracks_) {
      ofs << "TRK\t" << t.id << "\t" << escape_field(t.path) << "\t" << escape_field(t.filename) << "\t"
          << escape_field(t.extension) << "\t" << escape_field(t.title) << "\t" << escape_field(t.artist) << "\t"
          << escape_field(t.album) << "\t" << escape_field(t.genre) << "\t" << escape_field(t.date) << "\t"
          << t.track_number << "\t" << t.duration_ms << "\t" << t.sample_rate << "\t" << t.bit_depth << "\t"
          << static_cast<int>(t.channels) << "\t" << t.play_count << "\t" << t.skip_count << "\t"
          << static_cast<int>(t.rating) << "\t" << (t.loved ? 1 : 0) << "\t" << (t.blocked ? 1 : 0) << "\t"
          << (t.missing ? 1 : 0) << "\t" << escape_field(t.content_fingerprint) << "\n";
      if (t.silence_scanned) {
        ofs << "SIL\t" << t.id << "\t" << t.leading_silence_ms << "\t" << t.trailing_silence_ms << "\t"
            << t.low_energy_tail_ms << "\t" << (t.abrupt_ending ? 1 : 0) << "\t"
            << (t.progressive_intro ? 1 : 0) << "\t" << (t.has_reverb_tail ? 1 : 0) << "\t"
            << t.integrated_lufs << "\n";
      }
      if (t.rg_analyzed) {
        ofs << "RG\t" << t.id << "\t" << t.rg_track_gain << "\t" << t.rg_track_peak << "\t"
            << t.rg_album_gain << "\t" << t.rg_album_peak << "\n";
      }
      if (t.lyric_offset_ms != 0) {
        ofs << "LYR\t" << t.id << "\t" << t.lyric_offset_ms << "\n";
      }
    }
    for (const auto &p : playlists_) {
      ofs << "PLS\t" << p.id << "\t" << escape_field(p.name) << "\t" << (p.is_smart ? 1 : 0) << "\t"
          << escape_field(p.smart_dsl);
      for (uint64_t tid : p.track_ids) {
        ofs << "\t" << tid;
      }
      ofs << "\n";
    }
    ofs.flush();
    if (!ofs.good()) return false;
  }

  std::error_code ec;
  if (fs::exists(state_file_path, ec)) {
    fs::copy_file(state_file_path, bak_path, fs::copy_options::overwrite_existing, ec);
  }
  fs::rename(tmp_path, state_file_path, ec);
  return !ec;
}

static std::vector<std::string> split_tabs(const std::string &line) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (true) {
    size_t pos = line.find('\t', start);
    if (pos == std::string::npos) {
      parts.push_back(line.substr(start));
      break;
    }
    parts.push_back(line.substr(start, pos - start));
    start = pos + 1;
  }
  return parts;
}

static uint64_t safe_u64(const std::string &s, uint64_t fallback = 0) {
  if (s.empty()) return fallback;
  try { return std::stoull(s); } catch (...) { return fallback; }
}

static uint32_t safe_u32(const std::string &s, uint32_t fallback = 0) {
  if (s.empty()) return fallback;
  try {
    unsigned long v = std::stoul(s);
    return static_cast<uint32_t>(std::min<unsigned long>(v, 0xFFFFFFFFUL));
  } catch (...) {
    return fallback;
  }
}

static int64_t safe_i64(const std::string &s, int64_t fallback = 0) {
  if (s.empty()) return fallback;
  try { return std::stoll(s); } catch (...) { return fallback; }
}

static float safe_f32(const std::string &s, float fallback = 0.0f) {
  if (s.empty()) return fallback;
  try {
    float v = std::stof(s);
    return std::isfinite(v) ? v : fallback;
  } catch (...) {
    return fallback;
  }
}

bool LibraryStore::load_atomic(const std::string &state_file_path) {
  std::ifstream ifs(state_file_path, std::ios::binary);
  if (!ifs.is_open()) return false;

  tracks_.clear();
  playlists_.clear();
  std::string line;
  constexpr size_t kMaxStateLines = 500000;
  constexpr size_t kMaxPlaylistRefs = 100000;
  size_t line_count = 0;

  while (line_count < kMaxStateLines && std::getline(ifs, line)) {
    ++line_count;
    if (line.size() > 65536) continue;
    auto cols = split_tabs(line);
    if (cols.empty()) continue;
    if (cols[0] == "KORAL_NATIVE_STATE" && cols.size() >= 4) {
      next_track_id_ = std::max<uint64_t>(1, safe_u64(cols[2], 1));
      next_playlist_id_ = std::max<uint64_t>(1, safe_u64(cols[3], 1));
    } else if (cols[0] == "TRK" && cols.size() >= 22) {
      Track t;
      t.id = safe_u64(cols[1], 0);
      if (t.id == 0) continue;
      t.path = unescape_field(cols[2]);
      t.filename = unescape_field(cols[3]);
      t.extension = unescape_field(cols[4]);
      t.codec = detect_codec_from_extension(t.extension);
      t.title = unescape_field(cols[5]);
      t.artist = unescape_field(cols[6]);
      t.album = unescape_field(cols[7]);
      t.genre = unescape_field(cols[8]);
      t.date = unescape_field(cols[9]);
      t.track_number = safe_u32(cols[10], 0);
      t.duration_ms = safe_u64(cols[11], 0);
      t.sample_rate = std::clamp<uint32_t>(safe_u32(cols[12], 44100), 8000, 384000);
      t.bit_depth = static_cast<uint16_t>(std::clamp<uint32_t>(safe_u32(cols[13], 16), 8, 64));
      t.channels = static_cast<uint8_t>(std::clamp<uint32_t>(safe_u32(cols[14], 2), 1, 16));
      t.play_count = safe_u32(cols[15], 0);
      t.skip_count = safe_u32(cols[16], 0);
      t.rating = static_cast<uint8_t>(std::min<uint32_t>(safe_u32(cols[17], 0), 10));
      t.loved = (cols[18] == "1");
      t.blocked = (cols[19] == "1");
      t.missing = (cols[20] == "1");
      t.content_fingerprint = unescape_field(cols[21]);
      if (t.id >= next_track_id_) next_track_id_ = t.id + 1;
      tracks_.push_back(std::move(t));
    } else if (cols[0] == "SIL" && cols.size() >= 9) {
      apply_silence_scan(
          safe_u64(cols[1], 0),
          safe_u32(cols[2], 0),
          safe_u32(cols[3], 0),
          safe_u32(cols[4], 0),
          cols[5] == "1",
          cols[6] == "1",
          cols[7] == "1",
          std::clamp(safe_f32(cols[8], -14.0f), -70.0f, 0.0f));
    } else if (cols[0] == "RG" && cols.size() >= 6) {
      apply_replaygain(
          safe_u64(cols[1], 0),
          safe_f32(cols[2], 0.0f),
          safe_f32(cols[3], 1.0f),
          safe_f32(cols[4], 0.0f),
          safe_f32(cols[5], 1.0f));
    } else if (cols[0] == "LYR" && cols.size() >= 3) {
      set_track_lyric_offset(safe_u64(cols[1], 0), safe_i64(cols[2], 0));
    } else if (cols[0] == "PLS" && cols.size() >= 5) {
      Playlist p;
      p.id = safe_u64(cols[1], 0);
      if (p.id == 0) continue;
      p.name = unescape_field(cols[2]);
      p.is_smart = (cols[3] == "1");
      p.smart_dsl = unescape_field(cols[4]);
      const size_t limit = std::min(cols.size(), 5 + kMaxPlaylistRefs);
      for (size_t i = 5; i < limit; ++i) {
        if (!cols[i].empty()) {
          uint64_t tid = safe_u64(cols[i], 0);
          if (tid > 0) p.track_ids.push_back(tid);
        }
      }
      if (p.id >= next_playlist_id_) next_playlist_id_ = p.id + 1;
      playlists_.push_back(std::move(p));
    }
  }
  return true;
}

} // namespace koral
