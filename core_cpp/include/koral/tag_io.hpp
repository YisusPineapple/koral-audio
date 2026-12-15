#pragma once

#include "koral/track.hpp"
#include <string>

namespace koral {

class TagTools {
public:
  /* Formats a filename or folder path using template tokens:
     %artist%, %album_artist%, %album%, %title%, %track%, %disc%, %year%, %genre% */
  static std::string format_rename_template(const Track &track, const std::string &tmpl);

  /* Sanitizes illegal filesystem characters across Linux and Android FAT32/exFAT/ext4 */
  static std::string sanitize_filename(const std::string &name);

  /* Parses lightweight WAV RIFF PCM header offline without external libs */
  static bool inspect_wav_header(const std::string &file_path, Track &out_track);
};

} // namespace koral
