#include "koral/layout_engine.hpp"
#include <algorithm>
#include <sstream>

namespace koral {

ViewportTier LayoutEngine::classify_viewport(float width, float height) {
  if (width <= 540.0f && height > width) {
    return ViewportTier::MobileTouch;
  }
  if (width <= 680.0f || height <= 520.0f) {
    return ViewportTier::ExtremeCompact;
  }
  if (width >= 1400.0f && height >= 820.0f) {
    return ViewportTier::WideDesktop;
  }
  return ViewportTier::CompactDesktop;
}

LayoutNode LayoutEngine::create_adaptive_layout(float width, float height) {
  auto tier = classify_viewport(width, height);
  if (tier == ViewportTier::MobileTouch || tier == ViewportTier::ExtremeCompact) {
    LayoutNode root = create_default_mobile_layout();
    solve_bounds(root, width, height, 2.0f);
    return root;
  }
  LayoutNode root = create_default_desktop_layout();
  solve_bounds(root, width, height, 4.0f);
  return root;
}

LayoutNode LayoutEngine::create_default_desktop_layout() {
  LayoutNode root;
  root.id = "root";
  root.kind = LayoutNodeKind::Row;

  LayoutNode sidebar;
  sidebar.id = "left_side";
  sidebar.kind = LayoutNodeKind::Column;
  sidebar.weight = 0.28f;
  sidebar.min_size_px = 240.0f;
  sidebar.children.push_back({"art_panel", LayoutNodeKind::Widget, "side_art", 0.55f, 140.0f, 0, {}, {}});
  sidebar.children.push_back({"lyrics_panel", LayoutNodeKind::Widget, "lyrics", 0.45f, 120.0f, 0, {}, {}});

  LayoutNode main_col;
  main_col.id = "main_col";
  main_col.kind = LayoutNodeKind::Column;
  main_col.weight = 0.72f;
  main_col.min_size_px = 420.0f;

  LayoutNode tabs;
  tabs.id = "main_tabs";
  tabs.kind = LayoutNodeKind::Tabs;
  tabs.weight = 0.85f;
  tabs.children.push_back({"tab_tracks", LayoutNodeKind::Widget, "tracklist", 1.0f, 200.0f, 0, {}, {}});
  tabs.children.push_back({"tab_gallery", LayoutNodeKind::Widget, "gallery", 1.0f, 200.0f, 0, {}, {}});
  tabs.children.push_back({"tab_queue", LayoutNodeKind::Widget, "queue", 1.0f, 200.0f, 0, {}, {}});

  main_col.children.push_back(std::move(tabs));
  main_col.children.push_back({"waveform_bar", LayoutNodeKind::Widget, "waveform", 0.15f, 48.0f, 0, {}, {}});

  root.children.push_back(std::move(sidebar));
  root.children.push_back(std::move(main_col));
  return root;
}

LayoutNode LayoutEngine::create_default_mobile_layout() {
  LayoutNode root;
  root.id = "mobile_root";
  root.kind = LayoutNodeKind::Column;

  LayoutNode tabs;
  tabs.id = "compact_tabs";
  tabs.kind = LayoutNodeKind::Tabs;
  tabs.weight = 0.84f;
  tabs.children.push_back({"m_tracks", LayoutNodeKind::Widget, "tracklist", 1.0f, 120.0f, 0, {}, {}});
  tabs.children.push_back({"m_now", LayoutNodeKind::Widget, "side_art", 1.0f, 120.0f, 0, {}, {}});
  tabs.children.push_back({"m_lyrics", LayoutNodeKind::Widget, "lyrics", 1.0f, 120.0f, 0, {}, {}});
  tabs.children.push_back({"m_queue", LayoutNodeKind::Widget, "queue", 1.0f, 120.0f, 0, {}, {}});

  root.children.push_back(std::move(tabs));
  root.children.push_back({"m_transport", LayoutNodeKind::Widget, "mini_transport", 0.16f, 52.0f, 0, {}, {}});
  return root;
}

static void solve_recursive(LayoutNode &node, LayoutRect rect, float gap) {
  node.computed_rect = rect;
  if (node.children.empty() || node.kind == LayoutNodeKind::Widget) return;

  if (node.kind == LayoutNodeKind::Tabs) {
    for (size_t i = 0; i < node.children.size(); ++i) {
      if (i == node.active_tab) {
        solve_recursive(node.children[i], rect, gap);
      } else {
        node.children[i].computed_rect = {0, 0, 0, 0};
      }
    }
    return;
  }

  float total_weight = 0.0f;
  float min_sum = 0.0f;
  for (const auto &c : node.children) {
    total_weight += std::max(0.05f, c.weight);
    min_sum += c.min_size_px;
  }
  float total_gap = gap * static_cast<float>(node.children.size() > 1 ? node.children.size() - 1 : 0);

  if (node.kind == LayoutNodeKind::Row) {
    /* On extreme small screens (e.g. 640x480), give primary panel full width if children cannot fit */
    if (rect.w + total_gap < min_sum && node.children.size() > 1) {
      node.children[0].computed_rect = {0, 0, 0, 0};
      solve_recursive(node.children[1], rect, gap);
      for (size_t i = 2; i < node.children.size(); ++i) {
        node.children[i].computed_rect = {0, 0, 0, 0};
      }
      return;
    }
    float avail_w = std::max(0.0f, rect.w - total_gap);
    float cursor_x = rect.x;
    for (size_t i = 0; i < node.children.size(); ++i) {
      float cw = avail_w * (std::max(0.05f, node.children[i].weight) / total_weight);
      solve_recursive(node.children[i], {cursor_x, rect.y, cw, rect.h}, gap);
      cursor_x += cw + gap;
    }
  } else if (node.kind == LayoutNodeKind::Column) {
    float avail_h = std::max(0.0f, rect.h - total_gap);
    float cursor_y = rect.y;
    for (size_t i = 0; i < node.children.size(); ++i) {
      float ch = avail_h * (std::max(0.05f, node.children[i].weight) / total_weight);
      solve_recursive(node.children[i], {rect.x, cursor_y, rect.w, ch}, gap);
      cursor_y += ch + gap;
    }
  }
}

void LayoutEngine::solve_bounds(LayoutNode &root, float width, float height, float gap_px) {
  solve_recursive(root, {0.0f, 0.0f, width, height}, gap_px);
}

bool LayoutEngine::resize_split(LayoutNode &parent, size_t first_child_idx, float delta_ratio) {
  if (first_child_idx + 1 >= parent.children.size()) return false;
  float &w1 = parent.children[first_child_idx].weight;
  float &w2 = parent.children[first_child_idx + 1].weight;
  float sum = w1 + w2;
  float next_w1 = std::clamp(w1 + delta_ratio, 0.1f, sum - 0.1f);
  w1 = next_w1;
  w2 = sum - next_w1;
  return true;
}

static bool extract_node(LayoutNode &cur, const std::string &id, LayoutNode &out) {
  for (auto it = cur.children.begin(); it != cur.children.end(); ++it) {
    if (it->id == id) {
      out = std::move(*it);
      cur.children.erase(it);
      return true;
    }
    if (extract_node(*it, id, out)) return true;
  }
  return false;
}

static LayoutNode *find_node(LayoutNode &cur, const std::string &id) {
  if (cur.id == id) return &cur;
  for (auto &c : cur.children) {
    if (auto *found = find_node(c, id)) return found;
  }
  return nullptr;
}

bool LayoutEngine::reparent_widget(LayoutNode &root, const std::string &node_id, const std::string &target_container_id) {
  if (node_id == root.id || node_id == target_container_id) return false;
  LayoutNode extracted;
  if (!extract_node(root, node_id, extracted)) return false;
  LayoutNode *target = find_node(root, target_container_id);
  if (!target || target->kind == LayoutNodeKind::Widget) {
    root.children.push_back(std::move(extracted));
    return false;
  }
  target->children.push_back(std::move(extracted));
  return true;
}

static const char *kind_name(LayoutNodeKind k) {
  switch (k) {
    case LayoutNodeKind::Row: return "ROW";
    case LayoutNodeKind::Column: return "COL";
    case LayoutNodeKind::Tabs: return "TABS";
    case LayoutNodeKind::Widget: return "WIDGET";
  }
  return "WIDGET";
}

static void serialize_node(const LayoutNode &n, int depth, std::ostringstream &oss) {
  for (int i = 0; i < depth; ++i) oss << "  ";
  oss << kind_name(n.kind) << " " << n.id << " "
      << (n.widget_type.empty() ? "-" : n.widget_type) << " "
      << n.weight << " " << n.min_size_px << " " << n.active_tab << "\n";
  for (const auto &c : n.children) {
    serialize_node(c, depth + 1, oss);
  }
}

std::string LayoutEngine::serialize_tlayout(const LayoutNode &root) {
  std::ostringstream oss;
  serialize_node(root, 0, oss);
  return oss.str();
}

LayoutNode LayoutEngine::deserialize_tlayout(const std::string &text) {
  std::istringstream iss(text);
  std::string line;
  struct Entry { int depth; LayoutNode node; };
  std::vector<Entry> stack;
  LayoutNode root;
  bool has_root = false;

  while (std::getline(iss, line)) {
    if (line.empty()) continue;
    int spaces = 0;
    while (spaces < static_cast<int>(line.size()) && line[static_cast<size_t>(spaces)] == ' ') {
      spaces++;
    }
    int depth = spaces / 2;
    std::istringstream ls(line.substr(static_cast<size_t>(spaces)));
    std::string kstr, id, wtype;
    float weight = 1.0f, min_px = 80.0f;
    size_t act_tab = 0;
    ls >> kstr >> id >> wtype >> weight >> min_px >> act_tab;

    LayoutNode n;
    n.id = id;
    n.widget_type = (wtype == "-") ? "" : wtype;
    n.weight = weight;
    n.min_size_px = min_px;
    n.active_tab = act_tab;
    if (kstr == "ROW") n.kind = LayoutNodeKind::Row;
    else if (kstr == "COL") n.kind = LayoutNodeKind::Column;
    else if (kstr == "TABS") n.kind = LayoutNodeKind::Tabs;
    else n.kind = LayoutNodeKind::Widget;

    while (!stack.empty() && stack.back().depth >= depth) {
      Entry finished = std::move(stack.back());
      stack.pop_back();
      if (stack.empty()) {
        root = std::move(finished.node);
        has_root = true;
      } else {
        stack.back().node.children.push_back(std::move(finished.node));
      }
    }
    stack.push_back({depth, std::move(n)});
  }

  while (!stack.empty()) {
    Entry finished = std::move(stack.back());
    stack.pop_back();
    if (stack.empty()) {
      root = std::move(finished.node);
      has_root = true;
    } else {
      stack.back().node.children.push_back(std::move(finished.node));
    }
  }
  return has_root ? root : create_default_desktop_layout();
}

} // namespace koral
