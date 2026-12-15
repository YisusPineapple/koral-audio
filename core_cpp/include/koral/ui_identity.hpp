#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace koral {

enum class UiIdentityPreset {
  StudioDark,
  MinimalistNord,
  CompactClassic,
  MaterialTouch,
  HighContrastOled
};

enum class DensityMode {
  Compact,
  Comfortable,
  TouchLarge
};

enum class SpectrumVisualMode {
  Off,
  AnalyzerBars,
  WaveformRibbon,
  PrismOrbit
};

enum class VectorShapeKind {
  Circle,
  Polygon,
  RoundedRect
};

/* Cross-platform normalized 0..100 vector primitive so Linux (SDL3/CPU) and Android (Compose Canvas)
   render identical geometric artwork (resonance_prism, waveform_badge, vinyl_disc, spectrum_bars). */
struct VectorPrimitive {
  VectorShapeKind kind = VectorShapeKind::Polygon;
  std::vector<std::pair<float, float>> points; /* Polygon vertices OR [0]=center, [1]={rx,ry} */
  std::string color_role; /* "accent", "accent_dark", "light", "ink", "gold" */
  float corner_radius = 0.0f;
};

struct UiSkinConfig {
  std::string id;
  std::string name;
  std::string target_platform; /* "Linux Desktop", "Android", "Universal" */
  UiIdentityPreset base_preset = UiIdentityPreset::StudioDark;
  bool dark_mode = true;
  std::string accent_hex = "#3b82f6";
  std::string surface_bg_hex = "#0b1120";
  std::string panel_bg_hex = "#111827";
  std::string text_hex = "#f8fafc";
  std::string muted_text_hex = "#94a3b8";
  std::string border_style = "hairline";    /* "hairline" | "elevated" | "minimal" */
  std::string surface_material = "solid";   /* "solid" | "liquid_glass" | "neo_tactile" */
  uint8_t glass_blur_px = 0;                /* 0..28 backdrop blur for liquid_glass */
  float surface_opacity = 1.0f;             /* 0.50..1.00 panel surface alpha */
  std::string font_family_style = "sans";   /* "sans" | "editorial" | "mono" */
  std::string nav_position = "top";         /* "top" | "rail" | "bottom" */
  std::string cover_style = "prism_frame";  /* "prism_frame" | "vinyl_spin" | "full_bleed" | "minimal_square" */
  uint8_t corner_radius_px = 10;
  float font_scale = 1.0f;
  DensityMode density = DensityMode::Comfortable;
  SpectrumVisualMode spectrum_mode = SpectrumVisualMode::AnalyzerBars;
  bool show_quality_badges = true;
  bool show_sidebar_tree = true;
  std::string vector_emblem = "resonance_prism"; /* Identical geometric emblem on Linux & Android */
  std::vector<std::string> module_slots; /* Extensible user-ordered layout slots */
};

class UiIdentityManager {
public:
  static std::vector<UiSkinConfig> builtin_identities();
  static UiSkinConfig preset_by_id(const std::string &id);

  /* Mix-and-match combiner: blend layout structure, palette, typography, and emblem from different skins */
  static UiSkinConfig combine_skins(const UiSkinConfig &layout_source,
                                    const UiSkinConfig &palette_source,
                                    const UiSkinConfig &typography_source,
                                    const std::string &custom_name,
                                    const std::string &emblem_override = "");

  /* Shared normalized (0..100) geometric vector shapes for Linux + Android parity */
  static std::vector<VectorPrimitive> emblem_primitives(const std::string &emblem_id);

  /* Serializes/deserializes portable .kskin definitions so users can create & share interfaces */
  static std::string serialize_kskin(const UiSkinConfig &skin);
  static UiSkinConfig deserialize_kskin(const std::string &kskin_text);
};

} // namespace koral
