#include "koral/track.hpp"
#include "koral/codec_registry.hpp"
#include <algorithm>
#include <cctype>

namespace koral {

AudioCodecFamily detect_codec_from_extension(const std::string &ext_in) {
  std::string ext = ext_in;
  if (!ext.empty() && ext.front() == '.') {
    ext.erase(ext.begin());
  }
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

  if (ext == "mp1" || ext == "mp2" || ext == "mp3" || ext == "mpga") return AudioCodecFamily::Mp3;
  if (ext == "flac" || ext == "fla") return AudioCodecFamily::Flac;
  if (ext == "alac") return AudioCodecFamily::Alac;
  if (ext == "ogg" || ext == "oga" || ext == "ogx") return AudioCodecFamily::Vorbis;
  if (ext == "opus") return AudioCodecFamily::Opus;
  if (ext == "spx") return AudioCodecFamily::Speex;
  if (ext == "aac" || ext == "adts" || ext == "m4a" || ext == "m4b" ||
      ext == "m4p" || ext == "m4r" || ext == "f4a" || ext == "3gp" || ext == "3g2") {
    return AudioCodecFamily::Aac;
  }
  if (ext == "ac3" || ext == "a52") return AudioCodecFamily::Ac3;
  if (ext == "eac3" || ext == "ec3" || ext == "ddp") return AudioCodecFamily::Eac3;
  if (ext == "ac4") return AudioCodecFamily::Ac4;
  if (ext == "dts" || ext == "dtshd" || ext == "cpt") return AudioCodecFamily::Dts;
  if (ext == "thd" || ext == "mlp" || ext == "truehd") return AudioCodecFamily::TrueHd;
  if (ext == "wav" || ext == "wave" || ext == "bwf" || ext == "rf64" ||
      ext == "au" || ext == "snd" || ext == "shn") {
    return AudioCodecFamily::Wav;
  }
  if (ext == "aiff" || ext == "aif" || ext == "aifc") return AudioCodecFamily::Aiff;
  if (ext == "caf") return AudioCodecFamily::Caf;
  if (ext == "wma" || ext == "asf") return AudioCodecFamily::Wma;
  if (ext == "ape") return AudioCodecFamily::Ape;
  if (ext == "wv" || ext == "wvc") return AudioCodecFamily::WavPack;
  if (ext == "tta") return AudioCodecFamily::Tta;
  if (ext == "tak" || ext == "ofr" || ext == "ofs") return AudioCodecFamily::Tak;
  if (ext == "mpc" || ext == "mp+" || ext == "mpp") return AudioCodecFamily::Musepack;
  if (ext == "oma" || ext == "aa3" || ext == "at3" || ext == "at9") return AudioCodecFamily::Atrac;
  if (ext == "dsf" || ext == "dff" || ext == "dsdiff" || ext == "wsd" || ext == "dst") {
    return AudioCodecFamily::Dsd;
  }

  if (ext == "mod" || ext == "xm" || ext == "s3m" || ext == "it" ||
      ext == "mptm" || ext == "umx" || ext == "okt" || ext == "mtm" ||
      ext == "669" || ext == "far" || ext == "wow" || ext == "dmf" ||
      ext == "med" || ext == "mt2" || ext == "ult" || ext == "stm" ||
      ext == "ptm" || ext == "amf" || ext == "psm" || ext == "j2b" ||
      ext == "mo3" || ext == "gdm" || ext == "imf" || ext == "dbm" ||
      ext == "digi") {
    return AudioCodecFamily::TrackerModule;
  }

  if (ext == "ay" || ext == "gbs" || ext == "gym" || ext == "hes" ||
      ext == "kss" || ext == "nsf" || ext == "nsfe" || ext == "sap" ||
      ext == "spc" || ext == "vgm" || ext == "vgz" || ext == "sid" ||
      ext == "psf" || ext == "psf2" || ext == "usf" || ext == "gsf" ||
      ext == "2sf" || ext == "ssf" || ext == "adx" || ext == "hca" ||
      ext == "brstm" || ext == "bcstm" || ext == "bfstm") {
    return AudioCodecFamily::GameMusicEmu;
  }

  if (ext == "mkv" || ext == "mka" || ext == "webm") {
    return AudioCodecFamily::MatroskaContainer;
  }
  if (ext == "ts" || ext == "m2ts" || ext == "mts" || ext == "vob" ||
      ext == "mpg" || ext == "mpeg") {
    return AudioCodecFamily::MpegTsContainer;
  }
  if (ext == "mp4" || ext == "m4v" || ext == "avi" || ext == "mov" ||
      ext == "flv" || ext == "f4v" || ext == "ra" || ext == "rm" ||
      ext == "ram" || ext == "ogv") {
    return AudioCodecFamily::VideoContainer;
  }

  return AudioCodecFamily::Unknown;
}

AudioQualityBadge classify_track_quality(const Track &t) {
  std::string sr_khz = std::to_string(t.sample_rate / 1000) +
                       ((t.sample_rate % 1000) ? "." + std::to_string((t.sample_rate % 1000) / 100) : "") +
                       " kHz";

  if (t.codec == AudioCodecFamily::Ac4 ||
      (t.codec == AudioCodecFamily::Eac3 && t.channels >= 6 && t.comment.find("Atmos") != std::string::npos) ||
      (t.codec == AudioCodecFamily::TrueHd && t.channels >= 8)) {
    return {AudioQualityTier::DolbyAtmos, "DOLBY ATMOS",
            std::to_string(t.channels) + "ch Spatial · " + sr_khz};
  }
  if (t.codec == AudioCodecFamily::Dsd) {
    return {AudioQualityTier::DsdMaster, "DSD MASTER", "1-bit Direct Stream"};
  }
  if (t.channels > 2 &&
      (t.codec == AudioCodecFamily::Eac3 || t.codec == AudioCodecFamily::Ac3 ||
       t.codec == AudioCodecFamily::Dts || t.codec == AudioCodecFamily::Opus ||
       t.codec == AudioCodecFamily::MatroskaContainer)) {
    return {AudioQualityTier::Surround, "SURROUND " + std::to_string(t.channels) + ".0",
            sr_khz + " · ITU-R Downmix Ready"};
  }
  if (t.codec == AudioCodecFamily::TrackerModule || t.codec == AudioCodecFamily::GameMusicEmu) {
    return {AudioQualityTier::TrackerChiptune, "TRACKER / CHIP", "Synthetic Native Render"};
  }
  if (t.is_lossless()) {
    if (t.bit_depth >= 24 || t.sample_rate >= 88200) {
      return {AudioQualityTier::HiRes, "HI-RES",
              std::to_string(t.bit_depth) + "-bit / " + sr_khz};
    }
    return {AudioQualityTier::CdQuality, "CD QUALITY",
            std::to_string(t.bit_depth) + "-bit / " + sr_khz};
  }
  if (t.codec != AudioCodecFamily::Unknown) {
    std::string br = t.bitrate_kbps > 0 ? (std::to_string(t.bitrate_kbps) + " kbps · ") : "";
    return {AudioQualityTier::Lossy, "LOSSY", br + sr_khz};
  }
  return {AudioQualityTier::Unknown, "AUDIO", sr_khz};
}

namespace {

std::string trim_copy(const std::string &s) {
  size_t b = 0;
  while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) b++;
  size_t e = s.size();
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
  return s.substr(b, e - b);
}

std::string lower_copy(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

} // namespace

std::vector<std::string> split_multi_tag_values(const std::string &raw, bool split_featuring) {
  std::vector<std::string> out;
  if (raw.empty()) return out;

  std::string working = raw;
  if (split_featuring) {
    const char *markers[] = {" feat. ", " ft. ", " featuring ", " FEAT. ", " FT. ", " x ", " & "};
    for (const char *m : markers) {
      std::string marker(m);
      size_t pos = 0;
      while ((pos = working.find(marker, pos)) != std::string::npos) {
        working.replace(pos, marker.size(), ";");
        pos += 1;
      }
    }
  }

  auto push_unique = [&](const std::string &token) {
    std::string clean = trim_copy(token);
    if (clean.empty()) return;
    std::string low = lower_copy(clean);
    for (const auto &existing : out) {
      if (lower_copy(existing) == low) return;
    }
    out.push_back(std::move(clean));
  };

  std::string current;
  for (size_t i = 0; i < working.size(); ++i) {
    char c = working[i];
    if (c == ';' || c == '|' || c == '\0' || c == '/') {
      push_unique(current);
      current.clear();
    } else {
      current.push_back(c);
    }
  }
  push_unique(current);
  return out;
}

ReleaseType parse_release_type(const std::string &raw) {
  std::string l = lower_copy(trim_copy(raw));
  if (l == "album" || l == "lp") return ReleaseType::Album;
  if (l == "ep") return ReleaseType::Ep;
  if (l == "single") return ReleaseType::Single;
  if (l == "compilation" || l == "comp") return ReleaseType::Compilation;
  if (l == "live") return ReleaseType::Live;
  if (l == "soundtrack" || l == "ost") return ReleaseType::Soundtrack;
  if (l == "remix") return ReleaseType::Remix;
  if (l == "audiobook" || l == "podcast") return ReleaseType::Audiobook;
  return ReleaseType::Unknown;
}

std::string release_type_to_string(ReleaseType rt) {
  switch (rt) {
    case ReleaseType::Album: return "Album";
    case ReleaseType::Ep: return "EP";
    case ReleaseType::Single: return "Single";
    case ReleaseType::Compilation: return "Compilation";
    case ReleaseType::Live: return "Live";
    case ReleaseType::Soundtrack: return "Soundtrack";
    case ReleaseType::Remix: return "Remix";
    case ReleaseType::Audiobook: return "Audiobook";
    case ReleaseType::Unknown: return "Unspecified";
  }
  return "Unspecified";
}

ExplicitStatus parse_explicit_status(const std::string &raw) {
  std::string l = lower_copy(trim_copy(raw));
  if (l == "1" || l == "true" || l == "yes" || l == "explicit" || l == "4") {
    return ExplicitStatus::Explicit;
  }
  if (l == "0" || l == "false" || l == "no" || l == "clean" || l == "2") {
    return ExplicitStatus::Clean;
  }
  return ExplicitStatus::Unspecified;
}

std::string explicit_status_to_string(ExplicitStatus ex) {
  switch (ex) {
    case ExplicitStatus::Explicit: return "Explicit";
    case ExplicitStatus::Clean: return "Clean";
    case ExplicitStatus::Unspecified: return "Unspecified";
  }
  return "Unspecified";
}

} // namespace koral
