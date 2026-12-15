#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace koral {

struct CueTrackEntry {
  uint32_t track_number = 0;
  std::string title;
  std::string performer;
  std::string isrc;
  std::string file_ref;
  std::string file_type;
  uint64_t index00_ms = 0; /* Optional pregap start */
  bool has_index00 = false;
  uint64_t index01_ms = 0; /* Track audio start */
  uint64_t end_ms = 0;     /* 0 means until audio file EOF */
};

struct CueSheet {
  std::string album_title;
  std::string album_performer;
  std::string catalog;
  std::string genre;
  std::string date;
  std::string comment;
  std::vector<CueTrackEntry> tracks;
};

class CueParser {
public:
  static CueSheet parse(const std::string &cue_text, uint64_t container_duration_ms = 0);
  static std::string serialize(const CueSheet &sheet);
  static uint64_t parse_cue_timestamp_ms(const std::string &mm_ss_ff);
  static std::string format_cue_timestamp_ms(uint64_t ms);
};

} // namespace koral
