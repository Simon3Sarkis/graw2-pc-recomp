// Ghost Recon Advanced Warfighter 2's pause menu style: teal rows that fade out to the right behind
// a white bar, the focus the same in orange and moved right, a teal title band with a thin double
// line. Copy it into the game's src and give MakePauseMenuStyle's result to
// rex::ui::PauseMenuConfig.
#pragma once

#include <rex/ui/overlay/pause_menu_style.h>

namespace pause_styles::graw2 {

inline rex::ui::PauseMenuStyle MakePauseMenuStyle() {
  using namespace rex::ui::pause_menu;
  constexpr Color kLight = 0x96F4EAFF, kWhite = 0xFFFFFFFF;
  PauseMenuStyle s;

  auto& l = s.layout;
  l.row_height = 52;
  l.row_gap = 12;
  l.row_padding = 26;
  l.focused_shift = 26;
  l.title_top = 92;
  l.title_height = 68;
  l.title_x = 26;
  l.rows_top = 208;
  l.panel_top = 208;
  l.panel_gap = 84;
  l.footer_height = 56;
  l.footer_bottom = 42;

  s.title = {36, kWhite, 0x00202080, 1, 2};
  s.row = {21, 0xEAFBF9FF, 0x002A28A0, 1, 1};
  s.row_focused = {22, kWhite, 0x5A1A00B0, 1, 1};
  s.row_open = {21, kWhite, 0x5A1A00B0, 1, 1};
  s.panel_title = {25, kWhite, 0x00202080, 1, 1};
  s.help = {19, 0xE2F6F4FF, 0x00202080, 1, 1};
  s.tab = {16, 0xB8E4DFFF};
  s.tab_open = {16, kWhite, 0x5A1A0080, 1, 1};
  s.setting = {18, 0xE2F6F4FF, 0x00202080, 1, 1};
  s.setting_focused = {18, kWhite, 0x5A1A00B0, 1, 1};
  s.value = {17, kWhite, 0x00202080, 1, 1};
  s.value_focused = {17, kWhite, 0x5A1A00B0, 1, 1};
  s.restart = {12, 0xFFB890FF};
  s.restart_focused = {12, 0xFFF0E0FF, 0x5A1A00B0, 1, 1};
  s.box_title = {26, kWhite, 0x00202080, 1, 1};
  s.box_text = {19, 0xE2F6F4FF, 0x00202080, 1, 1};
  s.button = {19, 0xEAFBF9FF, 0x002A2880, 1, 1};
  s.button_focused = {19, kWhite, 0x5A1A00B0, 1, 1};
  s.footer = {17, 0xE2F6F4FF, 0x002020A0, 1, 1};

  s.scrim = {
      Fill({}, Flat(0x04101078)),
      Fill({WindowNear(), WindowNear(), {0.6f, 0, true}, WindowFar()},
           Across(0x041414B0, 0x04141400)),
  };
  s.title_part = {
      Fill({WindowNear(), Near(0), WindowFar(), Far(0)}, Across(0x437F7BF4, 0x437F7B30)),
      Fill({WindowNear(), Near(0), WindowFar(), At(0.5f)}, Across(0xFFFFFF28, 0xFFFFFF04)),
      Fill({WindowNear(), Far(4), WindowFar(), Far(6)}, Across(kLight, 0x96F4EA20)),
      Fill({WindowNear(), Far(10), WindowFar(), Far(11)}, Across(0x96F4EAA0, 0x96F4EA10)),
  };

  const auto bar = [=](Color color, Color fade, Color glow) {
    return Shapes{
        Fill({}, Across(color, fade)),
        Fill({Near(0), Near(0), Far(0), At(0.5f)}, Across(glow, 0xFFFFFF00)),
        Fill({Near(0), Near(0), Near(7), Far(0)}, Flat(kWhite)),
    };
  };
  s.row_part = bar(0x2E8A86F0, 0x2E8A8618, 0xFFFFFF1C);
  s.row_part.push_back(Fill({Near(7), Far(-1), Far(0), Far(0)}, Across(0x96F4EA90, 0x96F4EA00)));
  s.row_focused_part = bar(0xF0703CFF, 0xEC623860, 0xFFFFFF2C);
  s.row_focused_part.insert(s.row_focused_part.begin(),
                            Glow(Inset(0), Across(0xFF7A4070, 0xFF7A4010), 16));
  s.row_open_part = bar(0xB04E2CF0, 0xB04E2C30, 0xFFFFFF20);

  const Shapes panel = {
      Fill({}, Down(0x0E3A39E8, 0x072221E8)),
      Fill({Near(0), Near(0), Far(0), Near(4)}, Across(kLight, 0x437F7BFF)),
      Fill({Near(0), Near(8), Far(0), Near(9)}, Across(0x96F4EA80, 0x96F4EA20)),
      Outline({}, Flat(0x437F7BC0), 1),
  };
  s.help_panel = panel;
  s.settings_panel = panel;
  s.box = panel;
  s.box.insert(s.box.begin(), Fill({}, Flat(0x0A2A29FF)));  // nothing shines through a question
  s.box_scrim = {Fill({}, Flat(0x020C0CB0))};

  s.tabs_part = {Fill({Near(0), Far(-2), Far(0), Far(0)}, Flat(0x437F7BFF))};
  s.tab_part = {Fill({}, Down(0x2E8A8650, 0x2E8A8620))};
  s.tab_open_part = {
      Fill({}, Down(0xF47A48FF, 0xDC5226FF)),
      Fill({Near(0), Near(0), Far(0), Near(3)}, Flat(kWhite)),
  };
  s.setting_part = {
      Fill({}, Across(0x2E8A8670, 0x2E8A8618)),
      Fill({Near(0), Near(0), Near(3), Far(0)}, Flat(0x96F4EAB0)),
  };
  s.setting_focused_part = bar(0xF0703CFF, 0xEC6238A0, 0xFFFFFF30);
  s.settings_help = {Fill({}, Flat(0x00000058)),
                     Fill({Near(0), Near(0), Near(3), Far(0)}, Flat(kLight))};
  s.button_part = {Fill({}, Down(0x2E8A86F0, 0x1F6461F0)), Outline({}, Flat(0x96F4EA70), 1)};
  s.button_focused_part = {
      Glow(Inset(0), Flat(0xFF7A4070), 16),
      Fill({}, Down(0xF47A48FF, 0xDC5226FF)),
      Fill({Near(0), Near(0), Near(6), Far(0)}, Flat(kWhite)),
  };

  s.footer_part = {
      Fill({WindowNear(), Near(0), WindowFar(), Far(0)}, Across(0x1B4E4CE8, 0x1B4E4C40)),
      Fill({WindowNear(), Near(0), WindowFar(), Near(1)}, Across(kLight, 0x96F4EA20)),
  };

  s.arrow = 0x96F4EAC0;
  s.arrow_focused = kWhite;
  s.track = 0x96F4EA38;
  s.track_focused = 0x5A1A0060;
  s.mark = 0x96F4EAD0;
  s.mark_focused = kWhite;
  s.scroll_track = 0x96F4EA28;
  s.scroll_thumb = kLight;
  s.key_fill = 0xEAF6F5FF;
  s.key_edge = 0x2E8A86FF;
  s.key_text = 0x0C2B2AFF;
  s.pad_fill = 0x0B2625FF;
  s.pad_edge = 0x96F4EA90;
  return s;
}

}  // namespace pause_styles::graw2
