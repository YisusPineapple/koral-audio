#pragma once

#include <string>
#include <vector>

namespace koral {

enum class LayoutNodeKind {
  Row,
  Column,
  Tabs,
  Widget
};

struct LayoutRect {
  float x = 0.0f;
  float y = 0.0f;
  float w = 0.0f;
  float h = 0.0f;
};

struct LayoutNode {
  std::string id;
  LayoutNodeKind kind = LayoutNodeKind::Widget;
  std::string widget_type; /* e.g. "tracklist", "gallery", "lyrics", "side_art", "queue", "waveform" */
  float weight = 1.0f;
  float min_size_px = 80.0f;
  size_t active_tab = 0;
  std::vector<LayoutNode> children;
  LayoutRect computed_rect;
};

enum class ViewportTier {
  ExtremeCompact, /* <= 680x520 (e.g. 640x480 VGA or small portrait phones) */
  CompactDesktop, /* 800x600 .. 1280x1024 */
  WideDesktop,    /* >= 1440x900 */
  MobileTouch     /* Narrow vertical phone <= 540px wide */
};

class LayoutEngine {
public:
  static ViewportTier classify_viewport(float width, float height);
  static LayoutNode create_adaptive_layout(float width, float height);
  static LayoutNode create_default_desktop_layout();
  static LayoutNode create_default_mobile_layout();

  static void solve_bounds(LayoutNode &root, float width, float height, float gap_px = 4.0f);
  static bool resize_split(LayoutNode &parent, size_t first_child_idx, float delta_ratio);
  static bool reparent_widget(LayoutNode &root, const std::string &node_id, const std::string &target_container_id);

  static std::string serialize_tlayout(const LayoutNode &root);
  static LayoutNode deserialize_tlayout(const std::string &text);
};

} // namespace koral
