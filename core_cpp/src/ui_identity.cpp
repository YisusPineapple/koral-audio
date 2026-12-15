#include "koral/ui_identity.hpp"

#include <algorithm>
#include <sstream>

namespace koral {

namespace {

std::string density_to_str(DensityMode d) {
  switch (d) {
    case DensityMode::Compact: return "compact";
    case DensityMode::Comfortable: return "comfortable";
    case DensityMode::TouchLarge: return "touch";
  }
  return "comfortable";
}

DensityMode str_to_density(const std::string &s) {
  if (s == "compact") return DensityMode::Compact;
  if (s == "touch") return DensityMode::TouchLarge;
  return DensityMode::Comfortable;
}

std::string spec_to_str(SpectrumVisualMode m) {
  switch (m) {
    case SpectrumVisualMode::Off: return "off";
    case SpectrumVisualMode::AnalyzerBars: return "bars";
    case SpectrumVisualMode::WaveformRibbon: return "waveform";
    case SpectrumVisualMode::PrismOrbit: return "prism_orbit";
  }
  return "bars";
}

SpectrumVisualMode str_to_spec(const std::string &s) {
  if (s == "off") return SpectrumVisualMode::Off;
  if (s == "waveform") return SpectrumVisualMode::WaveformRibbon;
  if (s == "prism_orbit") return SpectrumVisualMode::PrismOrbit;
  return SpectrumVisualMode::AnalyzerBars;
}

} // namespace

std::vector<UiSkinConfig> UiIdentityManager::builtin_identities() {
  return {
      {
          "studio_dark",
          "Studio DAW Dark",
          "Universal",
          UiIdentityPreset::StudioDark,
          true,
          "#3b82f6",
          "#090d16",
          "#111827",
          "#f1f5f9",
          "#94a3b8",
          "hairline",
          "solid",
          0,
          1.0f,
          "sans",
          "top",
          "prism_frame",
          10,
          1.0f,
          DensityMode::Comfortable,
          SpectrumVisualMode::AnalyzerBars,
          true,
          true,
          "resonance_prism",
          {"topbar", "library_tree", "track_table", "eq_rack", "now_playing"},
      },
      {
          "minimal_nord",
          "Nordic Editorial",
          "Universal",
          UiIdentityPreset::MinimalistNord,
          true,
          "#38bdf8",
          "#1e2430",
          "#283040",
          "#eceff4",
          "#a5b4cf",
          "elevated",
          "solid",
          0,
          1.0f,
          "editorial",
          "rail",
          "full_bleed",
          12,
          1.05f,
          DensityMode::Comfortable,
          SpectrumVisualMode::WaveformRibbon,
          true,
          true,
          "spectrum_bars",
          {"topbar", "album_grid", "track_table", "lyrics_drawer"},
      },
      {
          "compact_classic",
          "Compact Classic (640x480 / 1280x1024)",
          "Universal",
          UiIdentityPreset::CompactClassic,
          false,
          "#2563eb",
          "#f1f5f9",
          "#ffffff",
          "#0f172a",
          "#475569",
          "hairline",
          "solid",
          0,
          1.0f,
          "mono",
          "top",
          "minimal_square",
          4,
          0.92f,
          DensityMode::Compact,
          SpectrumVisualMode::Off,
          true,
          true,
          "waveform_badge",
          {"menubar", "folder_tree", "dense_playlist", "mini_eq"},
      },
      {
          "material_touch",
          "Material Touch Unified",
          "Universal",
          UiIdentityPreset::MaterialTouch,
          true,
          "#60a5fa",
          "#0f172a",
          "#1e293b",
          "#f8fafc",
          "#94a3b8",
          "elevated",
          "solid",
          0,
          1.0f,
          "sans",
          "bottom",
          "prism_frame",
          16,
          1.08f,
          DensityMode::TouchLarge,
          SpectrumVisualMode::PrismOrbit,
          true,
          false,
          "resonance_prism",
          {"cover_hero", "swipe_queue", "bottom_transport", "quick_eq"},
      },
      {
          "oled_zero",
          "Pure OLED High-Contrast",
          "Universal",
          UiIdentityPreset::HighContrastOled,
          true,
          "#10b981",
          "#000000",
          "#0a0a0a",
          "#ffffff",
          "#a1a1aa",
          "minimal",
          "solid",
          0,
          1.0f,
          "sans",
          "bottom",
          "vinyl_spin",
          8,
          1.0f,
          DensityMode::TouchLarge,
          SpectrumVisualMode::AnalyzerBars,
          true,
          false,
          "vinyl_disc",
          {"cover_hero", "track_table", "bottom_transport"},
      },
      {
          "liquid_glass",
          "Liquid Glass Translucent",
          "Universal",
          UiIdentityPreset::MaterialTouch,
          true,
          "#38bdf8",
          "#071122",
          "#0f1e36",
          "#f8fafc",
          "#bae6fd",
          "elevated",
          "liquid_glass",
          18,
          0.72f,
          "sans",
          "top",
          "prism_frame",
          18,
          1.02f,
          DensityMode::Comfortable,
          SpectrumVisualMode::PrismOrbit,
          true,
          true,
          "resonance_prism",
          {"glass_header", "floating_deck", "lyrics_drawer", "eq_rack"},
      },
      {
          "neo_tactile",
          "Neo Tactile Soft",
          "Universal",
          UiIdentityPreset::MinimalistNord,
          true,
          "#f59e0b",
          "#161922",
          "#1d212c",
          "#f1f5f9",
          "#94a3b8",
          "elevated",
          "neo_tactile",
          0,
          1.0f,
          "editorial",
          "rail",
          "vinyl_spin",
          16,
          1.02f,
          DensityMode::Comfortable,
          SpectrumVisualMode::WaveformRibbon,
          true,
          true,
          "vinyl_disc",
          {"topbar", "neo_deck", "eq_rack", "now_playing"},
      },
  };
}

UiSkinConfig UiIdentityManager::preset_by_id(const std::string &id) {
  auto list = builtin_identities();
  for (const auto &s : list) {
    if (s.id == id) return s;
  }
  return list.front();
}

UiSkinConfig UiIdentityManager::combine_skins(const UiSkinConfig &layout_source,
                                              const UiSkinConfig &palette_source,
                                              const UiSkinConfig &typography_source,
                                              const std::string &custom_name,
                                              const std::string &emblem_override) {
  UiSkinConfig mixed = layout_source;
  mixed.id = "custom_mix";
  mixed.name = custom_name.empty() ? (layout_source.name + " x " + palette_source.name) : custom_name;
  mixed.dark_mode = palette_source.dark_mode;
  mixed.accent_hex = palette_source.accent_hex;
  mixed.surface_bg_hex = palette_source.surface_bg_hex;
  mixed.panel_bg_hex = palette_source.panel_bg_hex;
  mixed.text_hex = palette_source.text_hex;
  mixed.muted_text_hex = palette_source.muted_text_hex;
  mixed.font_family_style = typography_source.font_family_style;
  mixed.font_scale = typography_source.font_scale;
  mixed.density = typography_source.density;
  mixed.corner_radius_px = typography_source.corner_radius_px;
  if (!emblem_override.empty()) {
    mixed.vector_emblem = emblem_override;
  }
  return mixed;
}

std::vector<VectorPrimitive> UiIdentityManager::emblem_primitives(const std::string &emblem_id) {
  if (emblem_id == "none") return {};
  if (emblem_id == "resonance_prism") {
    /* Architectural asymmetric tuning prism + phase orbit core (unexpected Koral flagship emblem) */
    return {
        {VectorShapeKind::Polygon, {{50.0f, 6.0f}, {92.0f, 38.0f}, {74.0f, 92.0f}, {16.0f, 66.0f}}, "accent_dark", 0.0f},
        {VectorShapeKind::Polygon, {{50.0f, 14.0f}, {82.0f, 42.0f}, {46.0f, 84.0f}, {22.0f, 52.0f}}, "accent", 0.0f},
        {VectorShapeKind::Polygon, {{48.0f, 22.0f}, {66.0f, 46.0f}, {46.0f, 70.0f}}, "light", 0.0f},
        {VectorShapeKind::Circle, {{64.0f, 58.0f}, {11.0f, 11.0f}}, "ink", 0.0f},
        {VectorShapeKind::Circle, {{64.0f, 58.0f}, {5.0f, 5.0f}}, "gold", 0.0f},
    };
  }
  if (emblem_id == "vinyl_disc") {
    return {
        {VectorShapeKind::Circle, {{50.0f, 50.0f}, {42.0f, 42.0f}}, "ink", 0.0f},
        {VectorShapeKind::Circle, {{50.0f, 50.0f}, {28.0f, 28.0f}}, "accent_dark", 0.0f},
        {VectorShapeKind::Circle, {{50.0f, 50.0f}, {16.0f, 16.0f}}, "accent", 0.0f},
        {VectorShapeKind::Circle, {{50.0f, 50.0f}, {5.0f, 5.0f}}, "light", 0.0f},
    };
  }
  if (emblem_id == "spectrum_bars") {
    return {
        {VectorShapeKind::RoundedRect, {{10.0f, 12.0f}, {80.0f, 76.0f}}, "accent_dark", 14.0f},
        {VectorShapeKind::RoundedRect, {{20.0f, 52.0f}, {10.0f, 24.0f}}, "accent", 3.0f},
        {VectorShapeKind::RoundedRect, {{35.0f, 34.0f}, {10.0f, 42.0f}}, "light", 3.0f},
        {VectorShapeKind::RoundedRect, {{50.0f, 24.0f}, {10.0f, 52.0f}}, "accent", 3.0f},
        {VectorShapeKind::RoundedRect, {{65.0f, 42.0f}, {10.0f, 34.0f}}, "gold", 3.0f},
    };
  }
  /* "waveform_badge" — identical across Android Jetpack Canvas, Linux SDL3, and Web SVG */
  return {
      {VectorShapeKind::RoundedRect, {{10.0f, 10.0f}, {80.0f, 80.0f}}, "accent_dark", 18.0f},
      {VectorShapeKind::RoundedRect, {{22.0f, 42.0f}, {8.0f, 16.0f}}, "light", 4.0f},
      {VectorShapeKind::RoundedRect, {{34.0f, 28.0f}, {8.0f, 44.0f}}, "accent", 4.0f},
      {VectorShapeKind::RoundedRect, {{46.0f, 20.0f}, {8.0f, 60.0f}}, "light", 4.0f},
      {VectorShapeKind::RoundedRect, {{58.0f, 32.0f}, {8.0f, 36.0f}}, "accent", 4.0f},
      {VectorShapeKind::RoundedRect, {{70.0f, 40.0f}, {8.0f, 20.0f}}, "gold", 4.0f},
  };
}

std::string UiIdentityManager::serialize_kskin(const UiSkinConfig &skin) {
  std::ostringstream oss;
  oss << "id=" << skin.id << "\n"
      << "name=" << skin.name << "\n"
      << "platform=" << skin.target_platform << "\n"
      << "dark_mode=" << (skin.dark_mode ? "1" : "0") << "\n"
      << "accent=" << skin.accent_hex << "\n"
      << "surface_bg=" << skin.surface_bg_hex << "\n"
      << "panel_bg=" << skin.panel_bg_hex << "\n"
      << "text=" << skin.text_hex << "\n"
      << "muted_text=" << skin.muted_text_hex << "\n"
      << "border_style=" << skin.border_style << "\n"
      << "surface_material=" << skin.surface_material << "\n"
      << "glass_blur_px=" << static_cast<int>(skin.glass_blur_px) << "\n"
      << "surface_opacity=" << skin.surface_opacity << "\n"
      << "font_style=" << skin.font_family_style << "\n"
      << "nav_pos=" << skin.nav_position << "\n"
      << "cover_style=" << skin.cover_style << "\n"
      << "radius=" << static_cast<int>(skin.corner_radius_px) << "\n"
      << "font_scale=" << skin.font_scale << "\n"
      << "density=" << density_to_str(skin.density) << "\n"
      << "spectrum=" << spec_to_str(skin.spectrum_mode) << "\n"
      << "quality_badges=" << (skin.show_quality_badges ? "1" : "0") << "\n"
      << "sidebar_tree=" << (skin.show_sidebar_tree ? "1" : "0") << "\n"
      << "emblem=" << skin.vector_emblem << "\n"
      << "slots=";
  for (size_t i = 0; i < skin.module_slots.size(); ++i) {
    if (i > 0) oss << ",";
    oss << skin.module_slots[i];
  }
  oss << "\n";
  return oss.str();
}

UiSkinConfig UiIdentityManager::deserialize_kskin(const std::string &kskin_text) {
  UiSkinConfig skin = preset_by_id("studio_dark");
  std::istringstream iss(kskin_text);
  std::string line;
  while (std::getline(iss, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq);
    std::string v = line.substr(eq + 1);
    while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
    if (k == "id") skin.id = v;
    else if (k == "name") skin.name = v;
    else if (k == "platform") skin.target_platform = v;
    else if (k == "dark_mode") skin.dark_mode = (v == "1" || v == "true");
    else if (k == "accent") skin.accent_hex = v;
    else if (k == "surface_bg") skin.surface_bg_hex = v;
    else if (k == "panel_bg") skin.panel_bg_hex = v;
    else if (k == "text") skin.text_hex = v;
    else if (k == "muted_text") skin.muted_text_hex = v;
    else if (k == "border_style") skin.border_style = v;
    else if (k == "surface_material" && (v == "solid" || v == "liquid_glass" || v == "neo_tactile")) {
      skin.surface_material = v;
    } else if (k == "glass_blur_px") {
      try { skin.glass_blur_px = static_cast<uint8_t>(std::clamp(std::stoi(v), 0, 28)); } catch (...) {}
    } else if (k == "surface_opacity") {
      try { skin.surface_opacity = std::clamp(std::stof(v), 0.50f, 1.0f); } catch (...) {}
    } else if (k == "font_style") skin.font_family_style = v;
    else if (k == "nav_pos") skin.nav_position = v;
    else if (k == "cover_style") skin.cover_style = v;
    else if (k == "radius") {
      try { skin.corner_radius_px = static_cast<uint8_t>(std::clamp(std::stoi(v), 0, 28)); } catch (...) {}
    } else if (k == "font_scale") {
      try { skin.font_scale = std::clamp(std::stof(v), 0.75f, 1.50f); } catch (...) {}
    } else if (k == "density") skin.density = str_to_density(v);
    else if (k == "spectrum") skin.spectrum_mode = str_to_spec(v);
    else if (k == "quality_badges") skin.show_quality_badges = (v == "1" || v == "true");
    else if (k == "sidebar_tree") skin.show_sidebar_tree = (v == "1" || v == "true");
    else if (k == "emblem") skin.vector_emblem = v;
    else if (k == "slots") {
      skin.module_slots.clear();
      std::istringstream ss(v);
      std::string tok;
      while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) skin.module_slots.push_back(tok);
      }
    }
  }
  return skin;
}

} // namespace koral
