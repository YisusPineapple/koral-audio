#include "koral/lrc_parser.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <unordered_map>

namespace koral {

static bool parse_tag_time(const std::string &ts, uint64_t &out_ms) {
  size_t colon = ts.find(':');
  if (colon == std::string::npos) return false;
  try {
    uint64_t mins = std::stoull(ts.substr(0, colon));
    std::string sec_part = ts.substr(colon + 1);
    size_t dot = sec_part.find('.');
    if (dot == std::string::npos) dot = sec_part.find(':');
    uint64_t secs = 0;
    uint64_t frac_ms = 0;
    if (dot == std::string::npos) {
      secs = std::stoull(sec_part);
    } else {
      secs = std::stoull(sec_part.substr(0, dot));
      std::string frac = sec_part.substr(dot + 1);
      if (frac.size() == 1) frac_ms = std::stoull(frac) * 100ULL;
      else if (frac.size() == 2) frac_ms = std::stoull(frac) * 10ULL;
      else frac_ms = std::stoull(frac.substr(0, 3));
    }
    out_ms = mins * 60000ULL + secs * 1000ULL + frac_ms;
    return true;
  } catch (...) {
    return false;
  }
}

static bool parse_srlc_span(const std::string &spec, uint64_t &out_start, uint64_t &out_dur) {
  size_t comma = spec.find(',');
  if (comma == std::string::npos) return false;
  try {
    out_start = std::stoull(spec.substr(0, comma));
    out_dur = std::stoull(spec.substr(comma + 1));
    return true;
  } catch (...) {
    return false;
  }
}

static bool parse_range_tag(const std::string &spec, uint64_t &out_start, uint64_t &out_dur) {
  size_t dash = spec.find('-');
  if (dash == std::string::npos) return false;
  uint64_t s_ms = 0, e_ms = 0;
  if (!parse_tag_time(spec.substr(0, dash), s_ms)) return false;
  if (!parse_tag_time(spec.substr(dash + 1), e_ms)) return false;
  out_start = s_ms;
  out_dur = (e_ms >= s_ms) ? (e_ms - s_ms) : 0;
  return true;
}

static std::vector<LyricWord> parse_enhanced_words(const std::string &body,
                                                   uint64_t default_start,
                                                   bool &out_has_syllable_durations) {
  std::vector<LyricWord> words;
  size_t pos = 0;
  while (pos < body.size()) {
    size_t open_ang = body.find('<', pos);
    size_t open_brace = body.find('{', pos);
    size_t open = std::min(open_ang, open_brace);
    if (open == std::string::npos) {
      std::string rem = body.substr(pos);
      if (!rem.empty() && !words.empty()) {
        words.back().text += rem;
      }
      break;
    }
    if (open > pos && words.empty()) {
      words.push_back({default_start, 0, body.substr(pos, open - pos)});
    } else if (open > pos && !words.empty()) {
      words.back().text += body.substr(pos, open - pos);
    }

    bool is_brace = (open == open_brace);
    size_t close = body.find(is_brace ? '}' : '>', open + 1);
    if (close == std::string::npos) break;

    std::string inner = body.substr(open + 1, close - open - 1);
    uint64_t w_ms = 0;
    uint64_t w_dur = 0;
    bool valid = false;
    if (is_brace) {
      valid = parse_srlc_span(inner, w_ms, w_dur);
      if (valid) out_has_syllable_durations = true;
    } else {
      if (parse_range_tag(inner, w_ms, w_dur)) {
        valid = true;
        out_has_syllable_durations = true;
      } else {
        valid = parse_tag_time(inner, w_ms);
      }
    }

    if (valid) {
      size_t next_ang = body.find('<', close + 1);
      size_t next_brace = body.find('{', close + 1);
      size_t next_open = std::min(next_ang, next_brace);
      std::string word_txt = (next_open == std::string::npos)
                                 ? body.substr(close + 1)
                                 : body.substr(close + 1, next_open - close - 1);
      words.push_back({w_ms, w_dur, word_txt});
      pos = (next_open == std::string::npos) ? body.size() : next_open;
    } else {
      pos = close + 1;
    }
  }
  return words;
}

static std::string strip_word_tags(const std::string &body) {
  std::string out;
  out.reserve(body.size());
  size_t i = 0;
  while (i < body.size()) {
    if (body[i] == '<') {
      size_t close = body.find('>', i + 1);
      if (close != std::string::npos) {
        std::string inner = body.substr(i + 1, close - i - 1);
        uint64_t dummy = 0, dummy_dur = 0;
        if (parse_tag_time(inner, dummy) || parse_range_tag(inner, dummy, dummy_dur)) {
          i = close + 1;
          continue;
        }
      }
    } else if (body[i] == '{') {
      size_t close = body.find('}', i + 1);
      if (close != std::string::npos) {
        std::string inner = body.substr(i + 1, close - i - 1);
        uint64_t ds = 0, dd = 0;
        if (parse_srlc_span(inner, ds, dd)) {
          i = close + 1;
          continue;
        }
      }
    }
    out.push_back(body[i++]);
  }
  return out;
}

LrcDocument LrcDocument::parse(const std::string &lrc_text) {
  LrcDocument doc;
  std::istringstream iss(lrc_text);
  std::string line;
  bool any_timed_line = false;
  bool any_syllable_dur = false;

  while (std::getline(iss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;

    std::vector<uint64_t> line_times;
    size_t pos = 0;
    bool meta_only = false;

    while (pos < line.size() && line[pos] == '[') {
      size_t close = line.find(']', pos + 1);
      if (close == std::string::npos) break;
      std::string tag = line.substr(pos + 1, close - pos - 1);
      uint64_t ms = 0;
      if (parse_tag_time(tag, ms)) {
        line_times.push_back(ms);
        pos = close + 1;
      } else {
        size_t colon = tag.find(':');
        if (colon != std::string::npos) {
          std::string key = tag.substr(0, colon);
          std::string val = tag.substr(colon + 1);
          if (key == "ti") doc.title = val;
          else if (key == "ar") doc.artist = val;
          else if (key == "al") doc.album = val;
          else if (key == "offset") {
            try { doc.offset_ms = std::stoll(val); } catch (...) {}
          }
          meta_only = true;
          pos = close + 1;
        } else {
          break;
        }
      }
    }

    if (line_times.empty()) {
      if (!meta_only && !line.empty()) {
        doc.lines.push_back({0, line, {}});
      }
      continue;
    }

    any_timed_line = true;
    std::string body = line.substr(pos);
    for (uint64_t t : line_times) {
      LyricLine entry;
      entry.start_ms = t;
      entry.plain_text = strip_word_tags(body);
      if (body.find('<') != std::string::npos || body.find('{') != std::string::npos) {
        entry.words = parse_enhanced_words(body, t, any_syllable_dur);
        if (!entry.words.empty()) doc.is_word_synced = true;
      }
      doc.lines.push_back(std::move(entry));
    }
  }

  std::sort(doc.lines.begin(), doc.lines.end(),
            [](const LyricLine &a, const LyricLine &b) { return a.start_ms < b.start_ms; });

  if (any_syllable_dur) {
    doc.format = LyricFormat::Srlc;
  } else if (doc.is_word_synced) {
    doc.format = LyricFormat::EnhancedLrc;
  } else if (any_timed_line) {
    doc.format = LyricFormat::Lrc;
  } else {
    doc.format = LyricFormat::Plain;
  }
  return doc;
}

ActiveLyricCursor LrcDocument::active_at(uint64_t position_ms) const {
  ActiveLyricCursor cur;
  if (lines.empty()) return cur;

  int64_t effective = static_cast<int64_t>(position_ms) - offset_ms;
  if (effective < 0) effective = 0;
  uint64_t t = static_cast<uint64_t>(effective);

  for (size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].start_ms <= t) {
      cur.line_index = static_cast<int>(i);
    } else {
      break;
    }
  }
  if (cur.line_index >= 0) {
    const auto &words = lines[static_cast<size_t>(cur.line_index)].words;
    for (size_t w = 0; w < words.size(); ++w) {
      if (words[w].start_ms <= t) {
        cur.word_index = static_cast<int>(w);
      } else {
        break;
      }
    }
  }
  return cur;
}

void LrcDocument::shift_all(int64_t delta_ms) {
  for (auto &line : lines) {
    int64_t s = static_cast<int64_t>(line.start_ms) + delta_ms;
    line.start_ms = static_cast<uint64_t>(s < 0 ? 0 : s);
    for (auto &w : line.words) {
      int64_t ws = static_cast<int64_t>(w.start_ms) + delta_ms;
      w.start_ms = static_cast<uint64_t>(ws < 0 ? 0 : ws);
    }
  }
}

static std::string fmt_ms(uint64_t ms) {
  uint64_t mins = ms / 60000ULL;
  uint64_t secs = (ms % 60000ULL) / 1000ULL;
  uint64_t cs = (ms % 1000ULL) / 10ULL;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02llu:%02llu.%02llu",
                static_cast<unsigned long long>(mins),
                static_cast<unsigned long long>(secs),
                static_cast<unsigned long long>(cs));
  return std::string(buf);
}

std::string LrcDocument::serialize() const {
  std::ostringstream oss;
  if (!title.empty()) oss << "[ti:" << title << "]\n";
  if (!artist.empty()) oss << "[ar:" << artist << "]\n";
  if (!album.empty()) oss << "[al:" << album << "]\n";
  if (offset_ms != 0) oss << "[offset:" << offset_ms << "]\n";
  for (const auto &line : lines) {
    oss << "[" << fmt_ms(line.start_ms) << "]";
    if (!line.words.empty()) {
      for (const auto &w : line.words) {
        if (w.duration_ms > 0) {
          oss << "{" << w.start_ms << "," << w.duration_ms << "}" << w.text;
        } else {
          oss << "<" << fmt_ms(w.start_ms) << ">" << w.text;
        }
      }
    } else {
      oss << line.plain_text;
    }
    oss << "\n";
  }
  return oss.str();
}

std::string LrcDocument::kana_to_romaji(const std::string &utf8_japanese) {
  static const std::unordered_map<std::string, std::string> kana_map = {
      {"あ", "a"}, {"い", "i"}, {"う", "u"}, {"え", "e"}, {"お", "o"},
      {"か", "ka"}, {"き", "ki"}, {"く", "ku"}, {"け", "ke"}, {"こ", "ko"},
      {"さ", "sa"}, {"し", "shi"}, {"す", "su"}, {"せ", "se"}, {"そ", "so"},
      {"た", "ta"}, {"ち", "chi"}, {"つ", "tsu"}, {"て", "te"}, {"と", "to"},
      {"な", "na"}, {"に", "ni"}, {"ぬ", "nu"}, {"ね", "ne"}, {"の", "no"},
      {"は", "ha"}, {"ひ", "hi"}, {"ふ", "fu"}, {"へ", "he"}, {"ほ", "ho"},
      {"ま", "ma"}, {"み", "mi"}, {"む", "mu"}, {"め", "me"}, {"も", "mo"},
      {"や", "ya"}, {"ゆ", "yu"}, {"よ", "yo"},
      {"ら", "ra"}, {"り", "ri"}, {"る", "ru"}, {"れ", "re"}, {"ろ", "ro"},
      {"わ", "wa"}, {"を", "wo"}, {"ん", "n"},
      {"が", "ga"}, {"ぎ", "gi"}, {"ぐ", "gu"}, {"げ", "ge"}, {"ご", "go"},
      {"ざ", "za"}, {"じ", "ji"}, {"ず", "zu"}, {"ぜ", "ze"}, {"ぞ", "zo"},
      {"だ", "da"}, {"ぢ", "ji"}, {"づ", "zu"}, {"で", "de"}, {"ど", "do"},
      {"ば", "ba"}, {"び", "bi"}, {"ぶ", "bu"}, {"べ", "be"}, {"ぼ", "bo"},
      {"ぱ", "pa"}, {"ぴ", "pi"}, {"ぷ", "pu"}, {"ぺ", "pe"}, {"ぽ", "po"},
      {"ア", "a"}, {"イ", "i"}, {"ウ", "u"}, {"エ", "e"}, {"オ", "o"},
      {"カ", "ka"}, {"キ", "ki"}, {"ク", "ku"}, {"ケ", "ke"}, {"コ", "ko"},
      {"サ", "sa"}, {"シ", "shi"}, {"ス", "su"}, {"セ", "se"}, {"ソ", "so"},
      {"タ", "ta"}, {"チ", "chi"}, {"ツ", "tsu"}, {"テ", "te"}, {"ト", "to"},
      {"ナ", "na"}, {"ニ", "ni"}, {"ヌ", "nu"}, {"ネ", "ne"}, {"ノ", "no"},
      {"ハ", "ha"}, {"ヒ", "hi"}, {"フ", "fu"}, {"ヘ", "he"}, {"ホ", "ho"},
      {"マ", "ma"}, {"ミ", "mi"}, {"ム", "mu"}, {"メ", "me"}, {"モ", "mo"},
      {"ヤ", "ya"}, {"ユ", "yu"}, {"ヨ", "yo"},
      {"ラ", "ra"}, {"リ", "ri"}, {"ル", "ru"}, {"レ", "re"}, {"ロ", "ro"},
      {"ワ", "wa"}, {"ヲ", "wo"}, {"ン", "n"},
      {"ー", "-"}
  };

  std::string out;
  size_t i = 0;
  while (i < utf8_japanese.size()) {
    unsigned char b = static_cast<unsigned char>(utf8_japanese[i]);
    size_t len = 1;
    if ((b & 0xE0) == 0xC0) len = 2;
    else if ((b & 0xF0) == 0xE0) len = 3;
    else if ((b & 0xF8) == 0xF0) len = 4;

    if (i + len > utf8_japanese.size()) len = 1;
    std::string ch = utf8_japanese.substr(i, len);
    auto it = kana_map.find(ch);
    if (it != kana_map.end()) {
      out += it->second;
    } else {
      out += ch;
    }
    i += len;
  }
  return out;
}

} // namespace koral
