#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace koral {

enum class LyricFormat {
  Plain,
  Lrc,
  EnhancedLrc,
  Srlc
};

struct LyricWord {
  uint64_t start_ms = 0;
  uint64_t duration_ms = 0; /* >0 in SRLC syllable-timed spans */
  std::string text;
};

struct LyricLine {
  uint64_t start_ms = 0;
  std::string plain_text;
  std::vector<LyricWord> words; /* non-empty for Enhanced LRC / SRLC word/syllable sync */
};

struct ActiveLyricCursor {
  int line_index = -1;
  int word_index = -1;
};

class LrcDocument {
public:
  std::string title;
  std::string artist;
  std::string album;
  int64_t offset_ms = 0;
  bool is_word_synced = false;
  LyricFormat format = LyricFormat::Plain;
  std::vector<LyricLine> lines;

  static LrcDocument parse(const std::string &lrc_text);
  ActiveLyricCursor active_at(uint64_t position_ms) const;
  void shift_all(int64_t delta_ms);
  std::string serialize() const;

  static std::string kana_to_romaji(const std::string &utf8_japanese);
};

} // namespace koral
