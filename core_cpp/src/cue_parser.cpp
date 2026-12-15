#include "koral/cue_parser.hpp"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace koral {

static std::string trim_ws(std::string s) {
  auto not_space = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
  s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
  return s;
}

static std::string unquote(std::string s) {
  s = trim_ws(std::move(s));
  if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
    return s.substr(1, s.size() - 2);
  }
  return s;
}

static bool starts_with_ci(const std::string &line, const std::string &prefix) {
  if (line.size() < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::toupper(static_cast<unsigned char>(line[i])) !=
        std::toupper(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

uint64_t CueParser::parse_cue_timestamp_ms(const std::string &mm_ss_ff) {
  std::string s = trim_ws(mm_ss_ff);
  size_t c1 = s.find(':');
  size_t c2 = (c1 == std::string::npos) ? std::string::npos : s.find(':', c1 + 1);
  if (c1 == std::string::npos || c2 == std::string::npos) return 0;

  try {
    uint64_t mins = std::stoull(s.substr(0, c1));
    uint64_t secs = std::stoull(s.substr(c1 + 1, c2 - c1 - 1));
    uint64_t frames = std::stoull(s.substr(c2 + 1)); /* 75 frames per second in Red Book CD */
    return mins * 60000ULL + secs * 1000ULL + (frames * 1000ULL) / 75ULL;
  } catch (...) {
    return 0;
  }
}

std::string CueParser::format_cue_timestamp_ms(uint64_t ms) {
  uint64_t total_frames = (ms * 75ULL + 500ULL) / 1000ULL;
  uint64_t frames = total_frames % 75ULL;
  uint64_t total_secs = total_frames / 75ULL;
  uint64_t secs = total_secs % 60ULL;
  uint64_t mins = total_secs / 60ULL;
  std::ostringstream oss;
  oss << std::setw(2) << std::setfill('0') << mins << ":"
      << std::setw(2) << std::setfill('0') << secs << ":"
      << std::setw(2) << std::setfill('0') << frames;
  return oss.str();
}

CueSheet CueParser::parse(const std::string &cue_text, uint64_t container_duration_ms) {
  CueSheet sheet;
  std::istringstream iss(cue_text);
  std::string raw_line;

  std::string current_file;
  std::string current_file_type;
  CueTrackEntry *active_track = nullptr;

  while (std::getline(iss, raw_line)) {
    std::string line = trim_ws(raw_line);
    if (line.empty()) continue;

    if (starts_with_ci(line, "REM GENRE ")) {
      sheet.genre = unquote(line.substr(10));
    } else if (starts_with_ci(line, "REM DATE ")) {
      sheet.date = unquote(line.substr(9));
    } else if (starts_with_ci(line, "REM COMMENT ")) {
      sheet.comment = unquote(line.substr(12));
    } else if (starts_with_ci(line, "CATALOG ")) {
      sheet.catalog = unquote(line.substr(8));
    } else if (starts_with_ci(line, "FILE ")) {
      std::string rest = trim_ws(line.substr(5));
      if (!rest.empty() && rest.front() == '"') {
        size_t close_q = rest.find('"', 1);
        if (close_q != std::string::npos) {
          current_file = rest.substr(1, close_q - 1);
          current_file_type = trim_ws(rest.substr(close_q + 1));
        }
      } else {
        size_t sp = rest.rfind(' ');
        if (sp != std::string::npos) {
          current_file = rest.substr(0, sp);
          current_file_type = trim_ws(rest.substr(sp + 1));
        } else {
          current_file = rest;
        }
      }
    } else if (starts_with_ci(line, "TRACK ")) {
      std::istringstream ts(line.substr(6));
      uint32_t num = 0;
      ts >> num;
      CueTrackEntry entry;
      entry.track_number = num;
      entry.file_ref = current_file;
      entry.file_type = current_file_type;
      sheet.tracks.push_back(std::move(entry));
      active_track = &sheet.tracks.back();
    } else if (starts_with_ci(line, "TITLE ")) {
      std::string val = unquote(line.substr(6));
      if (active_track) {
        active_track->title = std::move(val);
      } else {
        sheet.album_title = std::move(val);
      }
    } else if (starts_with_ci(line, "PERFORMER ")) {
      std::string val = unquote(line.substr(10));
      if (active_track) {
        active_track->performer = std::move(val);
      } else {
        sheet.album_performer = std::move(val);
      }
    } else if (starts_with_ci(line, "ISRC ")) {
      if (active_track) {
        active_track->isrc = unquote(line.substr(5));
      }
    } else if (starts_with_ci(line, "INDEX 00 ")) {
      if (active_track) {
        active_track->index00_ms = parse_cue_timestamp_ms(line.substr(9));
        active_track->has_index00 = true;
      }
    } else if (starts_with_ci(line, "INDEX 01 ")) {
      if (active_track) {
        active_track->index01_ms = parse_cue_timestamp_ms(line.substr(9));
      }
    }
  }

  for (size_t i = 0; i < sheet.tracks.size(); ++i) {
    if (sheet.tracks[i].performer.empty()) {
      sheet.tracks[i].performer = sheet.album_performer;
    }
    if (i + 1 < sheet.tracks.size() && sheet.tracks[i].file_ref == sheet.tracks[i + 1].file_ref) {
      uint64_t next_start = sheet.tracks[i + 1].has_index00 ? sheet.tracks[i + 1].index00_ms
                                                            : sheet.tracks[i + 1].index01_ms;
      sheet.tracks[i].end_ms = next_start;
    } else if (container_duration_ms > 0 && sheet.tracks[i].index01_ms < container_duration_ms) {
      sheet.tracks[i].end_ms = container_duration_ms;
    }
  }

  return sheet;
}

std::string CueParser::serialize(const CueSheet &sheet) {
  std::ostringstream oss;
  if (!sheet.genre.empty()) oss << "REM GENRE \"" << sheet.genre << "\"\n";
  if (!sheet.date.empty()) oss << "REM DATE " << sheet.date << "\n";
  if (!sheet.comment.empty()) oss << "REM COMMENT \"" << sheet.comment << "\"\n";
  if (!sheet.catalog.empty()) oss << "CATALOG " << sheet.catalog << "\n";
  if (!sheet.album_performer.empty()) oss << "PERFORMER \"" << sheet.album_performer << "\"\n";
  if (!sheet.album_title.empty()) oss << "TITLE \"" << sheet.album_title << "\"\n";

  std::string last_file;
  for (const auto &tr : sheet.tracks) {
    if (tr.file_ref != last_file && !tr.file_ref.empty()) {
      std::string ftype = tr.file_type.empty() ? "WAVE" : tr.file_type;
      oss << "FILE \"" << tr.file_ref << "\" " << ftype << "\n";
      last_file = tr.file_ref;
    }
    oss << "  TRACK " << std::setw(2) << std::setfill('0') << tr.track_number << " AUDIO\n";
    if (!tr.title.empty()) oss << "    TITLE \"" << tr.title << "\"\n";
    if (!tr.performer.empty() && tr.performer != sheet.album_performer) {
      oss << "    PERFORMER \"" << tr.performer << "\"\n";
    }
    if (!tr.isrc.empty()) oss << "    ISRC " << tr.isrc << "\n";
    if (tr.has_index00) {
      oss << "    INDEX 00 " << format_cue_timestamp_ms(tr.index00_ms) << "\n";
    }
    oss << "    INDEX 01 " << format_cue_timestamp_ms(tr.index01_ms) << "\n";
  }
  return oss.str();
}

} // namespace koral
