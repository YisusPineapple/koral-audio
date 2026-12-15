#include "koral/tag_io.hpp"
#include <cstdio>
#include <fstream>

namespace koral {

std::string TagTools::sanitize_filename(const std::string &name) {
  std::string out;
  out.reserve(name.size());
  for (char c : name) {
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|') {
      out.push_back('_');
    } else {
      out.push_back(c);
    }
  }
  return out;
}

static void replace_all(std::string &s, const std::string &from, const std::string &to) {
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
}

std::string TagTools::format_rename_template(const Track &track, const std::string &tmpl) {
  std::string out = tmpl;
  char track_buf[16];
  std::snprintf(track_buf, sizeof(track_buf), "%02u", track.track_number);
  char disc_buf[16];
  std::snprintf(disc_buf, sizeof(disc_buf), "%u", track.disc_number);

  replace_all(out, "%artist%", sanitize_filename(track.artist.empty() ? "Unknown Artist" : track.artist));
  replace_all(out, "%album_artist%", sanitize_filename(track.album_artist.empty() ? track.artist : track.album_artist));
  replace_all(out, "%album%", sanitize_filename(track.album.empty() ? "Unknown Album" : track.album));
  replace_all(out, "%title%", sanitize_filename(track.title.empty() ? track.filename : track.title));
  replace_all(out, "%track%", track_buf);
  replace_all(out, "%disc%", disc_buf);
  replace_all(out, "%year%", sanitize_filename(track.date));
  replace_all(out, "%genre%", sanitize_filename(track.genre));
  return out;
}

bool TagTools::inspect_wav_header(const std::string &file_path, Track &out_track) {
  std::ifstream ifs(file_path, std::ios::binary);
  if (!ifs.is_open()) return false;
  unsigned char hdr[44]{};
  ifs.read(reinterpret_cast<char *>(hdr), 44);
  if (ifs.gcount() < 44) return false;
  if (hdr[0] != 'R' || hdr[1] != 'I' || hdr[2] != 'F' || hdr[3] != 'F') return false;
  if (hdr[8] != 'W' || hdr[9] != 'A' || hdr[10] != 'V' || hdr[11] != 'E') return false;

  uint16_t channels = static_cast<uint16_t>(hdr[22] | (hdr[23] << 8));
  uint32_t sample_rate = static_cast<uint32_t>(hdr[24] | (hdr[25] << 8) | (hdr[26] << 16) | (hdr[27] << 24));
  uint32_t byte_rate = static_cast<uint32_t>(hdr[28] | (hdr[29] << 8) | (hdr[30] << 16) | (hdr[31] << 24));
  uint16_t bits_per_sample = static_cast<uint16_t>(hdr[34] | (hdr[35] << 8));
  uint32_t data_bytes = static_cast<uint32_t>(hdr[40] | (hdr[41] << 8) | (hdr[42] << 16) | (hdr[43] << 24));

  out_track.channels = static_cast<uint8_t>(channels);
  out_track.sample_rate = sample_rate;
  out_track.bit_depth = bits_per_sample;
  out_track.codec = AudioCodecFamily::Wav;
  if (byte_rate > 0) {
    out_track.duration_ms = (static_cast<uint64_t>(data_bytes) * 1000ULL) / byte_rate;
    out_track.bitrate_kbps = (byte_rate * 8U) / 1000U;
  }
  return true;
}

} // namespace koral
