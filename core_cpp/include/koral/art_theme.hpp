#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace koral {

struct Rgb {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
};

struct DynamicPalette {
  Rgb bg_primary;
  Rgb bg_surface;
  Rgb accent;
  Rgb text_primary;
  Rgb text_muted;
  double contrast_ratio = 0.0;
};

class ArtThemeEngine {
public:
  static double relative_luminance(Rgb c);
  static double contrast_ratio(Rgb a, Rgb b);
  static DynamicPalette extract_from_rgb(const std::vector<Rgb> &pixels, bool prefer_dark = true);
};

} // namespace koral
