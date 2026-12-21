// Ghost Recon Advanced Warfighter 2's menu cursor: its rows' solid teal with the white bar at the left, the
// focused row's orange when pressed. Drawn from code, no game art.
#pragma once
#include <rex/ui/menu_cursor.h>

namespace graw2 {

inline rex::ui::MenuCursorStyle MakeMenuCursor() {
  using Layer = rex::ui::MenuCursorLayer;
  const std::vector<std::array<float, 2>> arrow = {{0.0f, 0.0f}, {0.0f, 0.94f}, {0.24f, 0.715f}, {0.44f, 0.715f}, {0.66f, 0.63f}};
  const std::vector<std::array<float, 2>> bar = {{0.0f, 0.0f}, {0.0f, 0.94f}, {0.10f, 0.846f}, {0.10f, 0.096f}};
  rex::ui::MenuCursorStyle style;
  style.normal = {
      Layer{arrow, 0.02f, 0.11f, 0, 0, {0, 24, 26, 190}, {0, 24, 26, 190}},
      Layer{arrow, 0.032f, 0, 0, 0, {150, 244, 234, 255}, {84, 186, 178, 255}},
      Layer{arrow, 0, 0, 0, 0, {46, 138, 134, 255}, {14, 66, 68, 255}},
      Layer{bar, 0, 0, 0, 0, {255, 255, 255, 255}, {214, 246, 242, 255}},
  };
  style.pressed = {
      Layer{arrow, 0.02f, 0.15f, 0, 0, {240, 90, 40, 190}, {240, 90, 40, 190}},
      Layer{arrow, 0.032f, 0, 0, 0, {255, 206, 180, 255}, {240, 130, 90, 255}},
      Layer{arrow, 0, 0, 0, 0, {236, 98, 56, 255}, {150, 44, 20, 255}},
      Layer{bar, 0, 0, 0, 0, {255, 255, 255, 255}, {255, 236, 226, 255}},
  };
  return style;
}

}  // namespace graw2
