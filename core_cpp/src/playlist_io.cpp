#include "koral/playlist_io.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_map>

namespace koral {

static std::string trim_str(std::string s) {
  auto ns = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), ns));
  s.erase(std::find_if(s.rbegin(), s.rend(), ns).base(), s.end());
  return s;
}

static std::string sanitize_single_line(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) {
    if (c == '\r' || c == '\n' || c == '\0' || (c < 0x20 && c != '\t')) {
      out.push_back(' ');
    } else {
      out.push_back(static_cast<char>(c));
    }
  }
  return out;
}

static std::string xml_escape(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char uc : s) {
    if (uc == '\0' || (uc < 0x20 && uc != '\t' && uc != '\n' && uc != '\r')) continue;
    char c = static_cast<char>(uc);
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&apos;"; break;
      default: out.push_back(c); break;
    }
  }
  return out;
}

std::vector<ImportedPlaylistItem> PlaylistIO::parse_m3u(const std::string &content) {
  std::vector<ImportedPlaylistItem> items;
  std::istringstream iss(content);
  std::string line;
  std::string pending_title;
  int64_t pending_dur = -1;

  while (std::getline(iss, line)) {
    line = trim_str(line);
    if (line.empty()) continue;
    if (line.rfind("#EXTINF:", 0) == 0) {
      std::string rest = line.substr(8);
      size_t comma = rest.find(',');
      if (comma != std::string::npos) {
        try { pending_dur = std::stoll(rest.substr(0, comma)); } catch (...) { pending_dur = -1; }
        pending_title = trim_str(rest.substr(comma + 1));
      }
      continue;
    }
    if (line.front() == '#') continue;
    items.push_back({line, pending_title, pending_dur});
    pending_title.clear();
    pending_dur = -1;
  }
  return items;
}

std::vector<ImportedPlaylistItem> PlaylistIO::parse_pls(const std::string &content) {
  std::unordered_map<int, ImportedPlaylistItem> map;
  std::istringstream iss(content);
  std::string line;
  while (std::getline(iss, line)) {
    line = trim_str(line);
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq);
    std::string v = trim_str(line.substr(eq + 1));
    if (k.rfind("File", 0) == 0) {
      try { map[std::stoi(k.substr(4))].path = v; } catch (...) {}
    } else if (k.rfind("Title", 0) == 0) {
      try { map[std::stoi(k.substr(5))].title = v; } catch (...) {}
    } else if (k.rfind("Length", 0) == 0) {
      try { map[std::stoi(k.substr(6))].duration_sec = std::stoll(v); } catch (...) {}
    }
  }
  std::vector<int> keys;
  for (const auto &kv : map) keys.push_back(kv.first);
  std::sort(keys.begin(), keys.end());
  std::vector<ImportedPlaylistItem> out;
  for (int id : keys) {
    if (!map[id].path.empty()) out.push_back(std::move(map[id]));
  }
  return out;
}

static std::string extract_xml_tag(const std::string &src, const std::string &tag, size_t start, size_t end) {
  std::string open = "<" + tag + ">";
  std::string close = "</" + tag + ">";
  size_t a = src.find(open, start);
  if (a == std::string::npos || a >= end) return "";
  a += open.size();
  size_t b = src.find(close, a);
  if (b == std::string::npos || b > end) return "";
  return trim_str(src.substr(a, b - a));
}

std::vector<ImportedPlaylistItem> PlaylistIO::parse_xspf(const std::string &content) {
  std::vector<ImportedPlaylistItem> out;
  size_t pos = 0;
  while (true) {
    size_t tr_open = content.find("<track>", pos);
    if (tr_open == std::string::npos) break;
    size_t tr_close = content.find("</track>", tr_open);
    if (tr_close == std::string::npos) break;
    std::string loc = extract_xml_tag(content, "location", tr_open, tr_close);
    std::string title = extract_xml_tag(content, "title", tr_open, tr_close);
    std::string dur = extract_xml_tag(content, "duration", tr_open, tr_close);
    int64_t sec = -1;
    if (!dur.empty()) {
      try { sec = std::stoll(dur) / 1000LL; } catch (...) {}
    }
    if (!loc.empty()) out.push_back({loc, title, sec});
    pos = tr_close + 8;
  }
  return out;
}

std::string PlaylistIO::export_m3u8(const std::vector<ImportedPlaylistItem> &items) {
  std::ostringstream oss;
  oss << "#EXTM3U\n";
  for (const auto &it : items) {
    if (!it.title.empty() || it.duration_sec >= 0) {
      oss << "#EXTINF:" << it.duration_sec << "," << sanitize_single_line(it.title) << "\n";
    }
    oss << sanitize_single_line(it.path) << "\n";
  }
  return oss.str();
}

std::string PlaylistIO::export_pls(const std::vector<ImportedPlaylistItem> &items) {
  std::ostringstream oss;
  oss << "[playlist]\n";
  for (size_t i = 0; i < items.size(); ++i) {
    size_t idx = i + 1;
    oss << "File" << idx << "=" << sanitize_single_line(items[i].path) << "\n";
    if (!items[i].title.empty()) {
      oss << "Title" << idx << "=" << sanitize_single_line(items[i].title) << "\n";
    }
    if (items[i].duration_sec >= 0) {
      oss << "Length" << idx << "=" << items[i].duration_sec << "\n";
    }
  }
  oss << "NumberOfEntries=" << items.size() << "\nVersion=2\n";
  return oss.str();
}

std::string PlaylistIO::export_xspf(const std::vector<ImportedPlaylistItem> &items,
                                    const std::string &playlist_title) {
  std::ostringstream oss;
  oss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<playlist version=\"1\" xmlns=\"http://xspf.org/ns/0/\">\n"
      << "  <title>" << xml_escape(playlist_title) << "</title>\n"
      << "  <trackList>\n";
  for (const auto &it : items) {
    oss << "    <track>\n"
        << "      <location>" << xml_escape(it.path) << "</location>\n";
    if (!it.title.empty()) {
      oss << "      <title>" << xml_escape(it.title) << "</title>\n";
    }
    if (it.duration_sec >= 0) {
      oss << "      <duration>" << (it.duration_sec * 1000LL) << "</duration>\n";
    }
    oss << "    </track>\n";
  }
  oss << "  </trackList>\n</playlist>\n";
  return oss.str();
}

} // namespace koral
