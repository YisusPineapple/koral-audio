#include "koral/library_store.hpp"
#include "koral/codec_registry.hpp"
#include "koral/playlist_cue_manager.hpp"
#include "koral/tag_io.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

#if !defined(_WIN32)
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace koral {

static std::string norm_key(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

void LibraryStore::rebuild_indexes() {
  id_to_index_.clear();
  id_to_index_.reserve(tracks_.size());
  identity_to_id_.clear();
  identity_to_id_.reserve(tracks_.size());
  for (size_t i = 0; i < tracks_.size(); ++i) {
    id_to_index_[tracks_[i].id] = i;
    std::string key = track_identity_key(tracks_[i]);
    if (!key.empty()) {
      identity_to_id_.emplace(std::move(key), tracks_[i].id);
    }
  }
}

uint64_t LibraryStore::allocate_track_id() {
  while (id_to_index_.find(next_track_id_) != id_to_index_.end()) {
    ++next_track_id_;
  }
  return next_track_id_++;
}

std::string LibraryStore::normalize_track_path(const std::string &path) {
  if (path.empty()) return "";
  std::string clean = path;
  std::replace(clean.begin(), clean.end(), '\\', '/');
  return fs::path(clean).lexically_normal().generic_string();
}

std::string LibraryStore::track_identity_key(const Track &track) {
  std::string norm_path = normalize_track_path(track.path);
  if (norm_path.empty()) return "";
  if (track.source == SourceType::CueSubtrack) {
    return "cue|" + norm_path + "|" + std::to_string(track.start_ms) + "|" +
           std::to_string(track.end_ms);
  }
  return "file|" + norm_path;
}

bool LibraryStore::contains_track_identity(const Track &track) const {
  std::string key = track_identity_key(track);
  return !key.empty() && identity_to_id_.find(key) != identity_to_id_.end();
}

uint64_t LibraryStore::add_track(Track track) {
  std::string key = track_identity_key(track);
  if (!key.empty()) {
    auto existing = identity_to_id_.find(key);
    if (existing != identity_to_id_.end()) {
      return existing->second;
    }
  }
  if (track.id == 0 || find_track(track.id) != nullptr) {
    track.id = allocate_track_id();
  } else if (track.id >= next_track_id_) {
    next_track_id_ = track.id + 1;
  }
  if (track.codec == AudioCodecFamily::Unknown && !track.extension.empty()) {
    track.codec = detect_codec_from_extension(track.extension);
  }
  const size_t new_index = tracks_.size();
  tracks_.push_back(std::move(track));
  const uint64_t assigned_id = tracks_.back().id;
  id_to_index_[assigned_id] = new_index;
  if (!key.empty()) {
    identity_to_id_.emplace(std::move(key), assigned_id);
  }
  return assigned_id;
}

bool LibraryStore::remove_track(uint64_t id) {
  auto it = id_to_index_.find(id);
  if (it == id_to_index_.end() || it->second >= tracks_.size()) return false;
  const size_t idx = it->second;
  const std::string key = track_identity_key(tracks_[idx]);
  if (!key.empty()) {
    identity_to_id_.erase(key);
  }
  id_to_index_.erase(it);
  tracks_.erase(tracks_.begin() + static_cast<std::ptrdiff_t>(idx));
  for (size_t i = idx; i < tracks_.size(); ++i) {
    id_to_index_[tracks_[i].id] = i;
  }
  return true;
}

size_t LibraryStore::scan_directory(const std::string &dir_path, PlaylistCueManager *pl_mgr) {
  fs::path dir(dir_path);
  std::error_code ec;
  if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return 0;

  PlaylistCueManager fallback_mgr(this);
  PlaylistCueManager *active_mgr = pl_mgr ? pl_mgr : &fallback_mgr;
  active_mgr->bind_library_store(this);

  std::vector<fs::path> entries;
  for (auto it = fs::recursive_directory_iterator(dir, ec);
       it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec || !it->is_regular_file(ec)) continue;
    entries.push_back(it->path());
  }
  std::sort(entries.begin(), entries.end(), [](const fs::path &a, const fs::path &b) {
    return normalize_track_path(a.string()) < normalize_track_path(b.string());
  });

  size_t imported = 0;
  std::unordered_set<std::string> cue_referenced_paths;

  /* Pass 1: expand .cue sheets in deterministic order and collect referenced media files */
  for (const auto &p : entries) {
    if (norm_key(p.extension().string()) != ".cue") continue;
    std::string norm_cue = normalize_track_path(p.string());
    const OfflinePlaylist *existing_pl = active_mgr->find_playlist_by_source(norm_cue);
    if (!existing_pl) {
      std::ifstream ifs(p, std::ios::binary);
      if (!ifs) continue;
      std::string cue_text((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
      if (cue_text.empty()) continue;
      uint64_t pid = active_mgr->import_from_text(
          p.stem().string(), norm_cue, cue_text, normalize_track_path(p.parent_path().string()));
      existing_pl = active_mgr->find_playlist(pid);
    }
    if (existing_pl) {
      for (const auto &subtrack : existing_pl->tracks) {
        std::string norm_ref = normalize_track_path(subtrack.path);
        if (!norm_ref.empty()) {
          cue_referenced_paths.insert(std::move(norm_ref));
        }
        if (!contains_track_identity(subtrack)) {
          add_track(subtrack);
          ++imported;
        }
      }
    }
  }

  /* Pass 2: index standalone audio files not referenced by any .cue sheet */
  for (const auto &p : entries) {
    std::string ext = p.extension().string();
    if (norm_key(ext) == ".cue") continue;
    auto codec = detect_codec_from_extension(ext);
    if (codec == AudioCodecFamily::Unknown) continue;

    std::string norm_path = normalize_track_path(p.string());
    if (cue_referenced_paths.find(norm_path) != cue_referenced_paths.end()) {
      continue;
    }

    Track t;
    t.source = SourceType::LocalFile;
    t.path = norm_path;
    t.filename = p.filename().string();
    t.extension = ext;
    t.folder = p.parent_path().filename().string();
    t.title = p.stem().string();
    t.album = t.folder;
    t.codec = codec;
    t.file_size_bytes = fs::file_size(p, ec);

    if (contains_track_identity(t)) {
      continue;
    }

    std::ifstream hdr_file(p, std::ios::binary);
    if (hdr_file) {
      uint8_t buf[512]{};
      hdr_file.read(reinterpret_cast<char *>(buf), sizeof(buf));
      auto n = static_cast<size_t>(hdr_file.gcount());
      if (n > 0) {
        auto probe = CodecRegistry::probe_magic_header({buf, n}, ext);
        if (probe.codec != AudioCodecFamily::Unknown) {
          t.codec = probe.codec;
        }
      }
    }
    if (t.codec == AudioCodecFamily::Wav) {
      TagTools::inspect_wav_header(t.path, t);
    }
    add_track(std::move(t));
    ++imported;
  }

  return imported;
}

Track *LibraryStore::find_track(uint64_t id) {
  auto it = id_to_index_.find(id);
  if (it == id_to_index_.end() || it->second >= tracks_.size()) return nullptr;
  return &tracks_[it->second];
}

const Track *LibraryStore::find_track(uint64_t id) const {
  auto it = id_to_index_.find(id);
  if (it == id_to_index_.end() || it->second >= tracks_.size()) return nullptr;
  return &tracks_[it->second];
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

#if !defined(_WIN32)
static bool write_and_fsync_file(const std::string &path, const std::string &data) {
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) return false;

  size_t offset = 0;
  while (offset < data.size()) {
    ssize_t written = ::write(fd, data.data() + offset, data.size() - offset);
    if (written < 0) {
      if (errno == EINTR) continue;
      ::close(fd);
      return false;
    }
    offset += static_cast<size_t>(written);
  }

  while (::fsync(fd) != 0) {
    if (errno == EINTR) continue;
    ::close(fd);
    return false;
  }
  return ::close(fd) == 0;
}

static bool fsync_parent_directory(const std::string &file_path) {
  fs::path parent = fs::path(file_path).parent_path();
  if (parent.empty()) parent = ".";
  int dir_fd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
  if (dir_fd < 0) return false;

  int rc = 0;
  int saved_errno = 0;
  do {
    rc = ::fsync(dir_fd);
    saved_errno = errno;
  } while (rc != 0 && saved_errno == EINTR);
  ::close(dir_fd);

  if (rc != 0 && saved_errno != EINVAL && saved_errno != EROFS && saved_errno != EBADF) {
    return false;
  }
  return true;
}
#endif

bool LibraryStore::save_atomic(const std::string &state_file_path, const PlaylistCueManager *pl_mgr) const {
  std::string tmp_path = state_file_path + ".tmp";
  std::string bak_path = state_file_path + ".bak";

  std::ostringstream ofs;
  ofs << "KORAL_NATIVE_STATE\t1\t" << next_track_id_ << "\t" << next_playlist_id_ << "\n";
  for (const auto &t : tracks_) {
    ofs << "TRK\t" << t.id << "\t" << escape_field(t.path) << "\t" << escape_field(t.filename) << "\t"
        << escape_field(t.extension) << "\t" << escape_field(t.title) << "\t" << escape_field(t.artist) << "\t"
        << escape_field(t.album) << "\t" << escape_field(t.genre) << "\t" << escape_field(t.date) << "\t"
        << t.track_number << "\t" << t.duration_ms << "\t" << t.sample_rate << "\t" << t.bit_depth << "\t"
        << static_cast<int>(t.channels) << "\t" << t.play_count << "\t" << t.skip_count << "\t"
        << static_cast<int>(t.rating) << "\t" << (t.loved ? 1 : 0) << "\t" << (t.blocked ? 1 : 0) << "\t"
        << (t.missing ? 1 : 0) << "\t" << escape_field(t.content_fingerprint) << "\t"
        << static_cast<int>(t.source) << "\t" << t.start_ms << "\t" << t.end_ms << "\t"
        << escape_field(t.cue_sheet_path) << "\n";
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
  if (pl_mgr) {
    for (const auto &pl : pl_mgr->playlists()) {
      ofs << "OPL\t" << pl.id << "\t" << escape_field(pl.name) << "\t"
          << escape_field(pl.source_file) << "\t" << (pl.dirty ? 1 : 0) << "\n";
      for (const auto &t : pl.tracks) {
        ofs << "OTRK\t" << pl.id << "\t" << t.id << "\t" << escape_field(t.path) << "\t"
            << escape_field(t.filename) << "\t" << escape_field(t.extension) << "\t"
            << escape_field(t.title) << "\t" << escape_field(t.artist) << "\t"
            << escape_field(t.album) << "\t" << escape_field(t.genre) << "\t"
            << escape_field(t.date) << "\t" << t.track_number << "\t" << t.duration_ms << "\t"
            << t.sample_rate << "\t" << t.bit_depth << "\t" << static_cast<int>(t.channels) << "\t"
            << static_cast<int>(t.source) << "\t" << t.start_ms << "\t" << t.end_ms << "\t"
            << escape_field(t.cue_sheet_path) << "\n";
      }
    }
  }

  const std::string payload = ofs.str();
  std::error_code ec;
#if !defined(_WIN32)
  if (!write_and_fsync_file(tmp_path, payload)) {
    fs::remove(tmp_path, ec);
    return false;
  }
#else
  {
    std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    out.flush();
    if (!out.good()) {
      out.close();
      fs::remove(tmp_path, ec);
      return false;
    }
  }
#endif

  if (fs::exists(state_file_path, ec)) {
    fs::copy_file(state_file_path, bak_path, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      fs::remove(tmp_path, ec);
      return false;
    }
  }
  fs::rename(tmp_path, state_file_path, ec);
  if (ec) {
    fs::remove(tmp_path, ec);
    return false;
  }
#if !defined(_WIN32)
  if (!fsync_parent_directory(state_file_path)) {
    return false;
  }
#endif
  return true;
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

bool LibraryStore::load_atomic(const std::string &state_file_path, PlaylistCueManager *pl_mgr) {
  std::ifstream ifs(state_file_path, std::ios::binary);
  if (!ifs.is_open()) return false;

  LibraryStore staging;
  std::vector<OfflinePlaylist> staged_opl;
  std::unordered_map<uint64_t, size_t> opl_id_to_index;
  std::string line;
  constexpr size_t kMaxStateLines = 500000;
  constexpr size_t kMaxPlaylistRefs = 100000;
  size_t line_count = 0;

  while (std::getline(ifs, line)) {
    ++line_count;
    if (line_count >= kMaxStateLines) {
      std::fprintf(stderr,
                   "LibraryStore::load_atomic error: '%s' reached kMaxStateLines (%zu); preserving existing state.\n",
                   state_file_path.c_str(),
                   kMaxStateLines);
      return false;
    }
    if (line.size() > 65536) continue;
    auto cols = split_tabs(line);
    if (cols.empty()) continue;
    if (cols[0] == "KORAL_NATIVE_STATE" && cols.size() >= 4) {
      staging.next_track_id_ = std::max<uint64_t>(1, safe_u64(cols[2], 1));
      staging.next_playlist_id_ = std::max<uint64_t>(1, safe_u64(cols[3], 1));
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
      if (cols.size() >= 26) {
        const uint32_t src_val = safe_u32(cols[22], 0);
        if (src_val <= static_cast<uint32_t>(SourceType::Subsonic)) {
          t.source = static_cast<SourceType>(src_val);
        }
        t.start_ms = safe_u64(cols[23], 0);
        t.end_ms = safe_u64(cols[24], 0);
        t.cue_sheet_path = unescape_field(cols[25]);
      }
      if (t.id >= staging.next_track_id_) staging.next_track_id_ = t.id + 1;
      const size_t new_index = staging.tracks_.size();
      const uint64_t tid = t.id;
      std::string key = track_identity_key(t);
      staging.tracks_.push_back(std::move(t));
      staging.id_to_index_[tid] = new_index;
      if (!key.empty()) staging.identity_to_id_.emplace(std::move(key), tid);
    } else if (cols[0] == "SIL" && cols.size() >= 9) {
      staging.apply_silence_scan(
          safe_u64(cols[1], 0), safe_u32(cols[2], 0), safe_u32(cols[3], 0),
          safe_u32(cols[4], 0), cols[5] == "1", cols[6] == "1", cols[7] == "1",
          std::clamp(safe_f32(cols[8], -14.0f), -70.0f, 0.0f));
    } else if (cols[0] == "RG" && cols.size() >= 6) {
      staging.apply_replaygain(
          safe_u64(cols[1], 0), safe_f32(cols[2], 0.0f), safe_f32(cols[3], 1.0f),
          safe_f32(cols[4], 0.0f), safe_f32(cols[5], 1.0f));
    } else if (cols[0] == "LYR" && cols.size() >= 3) {
      staging.set_track_lyric_offset(safe_u64(cols[1], 0), safe_i64(cols[2], 0));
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
      if (p.id >= staging.next_playlist_id_) staging.next_playlist_id_ = p.id + 1;
      staging.playlists_.push_back(std::move(p));
    } else if (pl_mgr && cols[0] == "OPL" && cols.size() >= 5) {
      OfflinePlaylist pl;
      pl.id = safe_u64(cols[1], 0);
      if (pl.id == 0) continue;
      pl.name = unescape_field(cols[2]);
      pl.source_file = unescape_field(cols[3]);
      pl.dirty = (cols[4] == "1");
      opl_id_to_index[pl.id] = staged_opl.size();
      staged_opl.push_back(std::move(pl));
    } else if (pl_mgr && cols[0] == "OTRK" && cols.size() >= 20) {
      const uint64_t pl_id = safe_u64(cols[1], 0);
      auto it = opl_id_to_index.find(pl_id);
      if (it == opl_id_to_index.end()) continue;
      Track t;
      t.id = safe_u64(cols[2], 0);
      t.path = unescape_field(cols[3]);
      t.filename = unescape_field(cols[4]);
      t.extension = unescape_field(cols[5]);
      t.codec = detect_codec_from_extension(t.extension);
      t.title = unescape_field(cols[6]);
      t.artist = unescape_field(cols[7]);
      t.album = unescape_field(cols[8]);
      t.genre = unescape_field(cols[9]);
      t.date = unescape_field(cols[10]);
      t.track_number = safe_u32(cols[11], 0);
      t.duration_ms = safe_u64(cols[12], 0);
      t.sample_rate = std::clamp<uint32_t>(safe_u32(cols[13], 44100), 8000, 384000);
      t.bit_depth = static_cast<uint16_t>(std::clamp<uint32_t>(safe_u32(cols[14], 16), 8, 64));
      t.channels = static_cast<uint8_t>(std::clamp<uint32_t>(safe_u32(cols[15], 2), 1, 16));
      const uint32_t src_val = safe_u32(cols[16], 0);
      if (src_val <= static_cast<uint32_t>(SourceType::Subsonic)) {
        t.source = static_cast<SourceType>(src_val);
      }
      t.start_ms = safe_u64(cols[17], 0);
      t.end_ms = safe_u64(cols[18], 0);
      t.cue_sheet_path = unescape_field(cols[19]);
      if (t.id >= staging.next_track_id_) staging.next_track_id_ = t.id + 1;
      staged_opl[it->second].tracks.push_back(std::move(t));
    }
  }
  staging.rebuild_indexes();
  *this = std::move(staging);
  if (pl_mgr) {
    pl_mgr->clear();
    for (auto &pl : staged_opl) {
      pl_mgr->restore_playlist(std::move(pl));
    }
  }
  return true;
}

} // namespace koral
