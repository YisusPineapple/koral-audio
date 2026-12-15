#include "koral/art_theme.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace koral {

static double linearize(uint8_t channel) {
  double s = static_cast<double>(channel) / 255.0;
  return (s <= 0.03928) ? (s / 12.92) : std::pow((s + 0.055) / 1.055, 2.4);
}

double ArtThemeEngine::relative_luminance(Rgb c) {
  return 0.2126 * linearize(c.r) + 0.7152 * linearize(c.g) + 0.0722 * linearize(c.b);
}

double ArtThemeEngine::contrast_ratio(Rgb a, Rgb b) {
  double la = relative_luminance(a);
  double lb = relative_luminance(b);
  if (la < lb) std::swap(la, lb);
  return (la + 0.05) / (lb + 0.05);
}

static Rgb scale_rgb(Rgb c, double factor) {
  auto clamp_u8 = [](double v) -> uint8_t {
    if (v < 0.0) return 0;
    if (v > 255.0) return 255;
    return static_cast<uint8_t>(std::lround(v));
  };
  return {clamp_u8(c.r * factor), clamp_u8(c.g * factor), clamp_u8(c.b * factor)};
}

static Rgb mix_rgb(Rgb a, Rgb b, double t) {
  auto lerp = [t](uint8_t x, uint8_t y) -> uint8_t {
    return static_cast<uint8_t>(std::lround(x + (y - x) * t));
  };
  return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b)};
}

DynamicPalette ArtThemeEngine::extract_from_rgb(const std::vector<Rgb> &pixels, bool prefer_dark) {
  if (pixels.empty()) {
    Rgb bg = prefer_dark ? Rgb{18, 20, 24} : Rgb{245, 246, 248};
    Rgb fg = prefer_dark ? Rgb{238, 240, 244} : Rgb{20, 22, 26};
    return {bg, prefer_dark ? Rgb{28, 31, 38} : Rgb{232, 234, 238}, {79, 134, 247},
            fg, prefer_dark ? Rgb{160, 166, 178} : Rgb{92, 98, 110}, contrast_ratio(bg, fg)};
  }

  /* 4x4x4 quantized color histogram */
  struct Bucket { uint64_t r = 0, g = 0, b = 0, count = 0; };
  std::array<Bucket, 64> hist{};
  for (const auto &p : pixels) {
    size_t idx = ((p.r >> 6) << 4) | ((p.g >> 6) << 2) | (p.b >> 6);
    hist[idx].r += p.r;
    hist[idx].g += p.g;
    hist[idx].b += p.b;
    hist[idx].count++;
  }

  Rgb dominant{32, 36, 44};
  uint64_t max_count = 0;
  Rgb vivid{96, 148, 230};
  double best_chroma = -1.0;

  for (const auto &b : hist) {
    if (b.count == 0) continue;
    Rgb avg{static_cast<uint8_t>(b.r / b.count),
            static_cast<uint8_t>(b.g / b.count),
            static_cast<uint8_t>(b.b / b.count)};
    if (b.count > max_count) {
      max_count = b.count;
      dominant = avg;
    }
    int mx = std::max({avg.r, avg.g, avg.b});
    int mn = std::min({avg.r, avg.g, avg.b});
    double chroma = static_cast<double>(mx - mn) * std::log1p(static_cast<double>(b.count));
    if (chroma > best_chroma) {
      best_chroma = chroma;
      vivid = avg;
    }
  }

  DynamicPalette pal{};
  if (prefer_dark) {
    pal.bg_primary = mix_rgb(Rgb{16, 18, 22}, dominant, 0.22);
    pal.bg_surface = mix_rgb(pal.bg_primary, Rgb{255, 255, 255}, 0.06);
    pal.text_primary = Rgb{238, 240, 245};
    pal.text_muted = Rgb{164, 170, 182};
  } else {
    pal.bg_primary = mix_rgb(Rgb{246, 247, 249}, dominant, 0.12);
    pal.bg_surface = mix_rgb(pal.bg_primary, Rgb{0, 0, 0}, 0.05);
    pal.text_primary = Rgb{20, 22, 27};
    pal.text_muted = Rgb{86, 92, 104};
  }

  pal.accent = vivid;
  /* Ensure primary text satisfies >= 4.5:1 WCAG AA contrast against primary background */
  int guard = 0;
  while (contrast_ratio(pal.bg_primary, pal.text_primary) < 4.5 && guard++ < 16) {
    pal.bg_primary = prefer_dark ? scale_rgb(pal.bg_primary, 0.85)
                                 : mix_rgb(pal.bg_primary, Rgb{255, 255, 255}, 0.25);
  }
  pal.contrast_ratio = contrast_ratio(pal.bg_primary, pal.text_primary);
  return pal;
}

} // namespace koral
