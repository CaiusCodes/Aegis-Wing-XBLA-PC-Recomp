#pragma once

#include <imgui.h>

// Keycaps for keyboard players. Without a connected controller the game's
// button icons (the menus' A / B / X / Y / Start / bumper / trigger prompts in
// Media\Wingmen.xzp, and the co-op prompt over the ships, Media\Textures\X.png)
// show the key bound to that button instead, and so do the port's own screens.
namespace aegis_wing {

enum class PadButton { kA, kB, kX, kY, kStart, kLeftShoulder, kRightShoulder, kLeftTrigger, kRightTrigger };

// Once, after the runtime is set up and before the game loads anything
// (OnPostSetup): finds the icons and installs the VFS read filter that swaps
// them. The game reads the menu archive (and the co-op icon) once, when it
// starts, and keeps the icons it decodes, so the choice of controller buttons
// or keycaps, and the keys shown, are those at start. (Rewriting the archive in
// memory later reached only icons no open menu had decoded yet: tried, removed.)
void InstallKeycapPrompts();

// For the port's own screens: draws the controller button (a circle of
// `circle_color`, radius 15 * scale, with `letter`) or, without a controller,
// the keycap of the key bound to `button`, its left edge where the circle's
// was. Returns how much wider than the circle it drew, in layout units (pixels
// / scale), so the caption after it can move right by that much.
float DrawButtonHint(ImDrawList* draw_list, ImFont* bold_font, ImVec2 center, float scale,
                     PadButton button, ImU32 circle_color, const char* letter);

// What DrawButtonHint will return, without drawing: for laying out a row.
float ButtonHintExtra(ImFont* bold_font, PadButton button);

}  // namespace aegis_wing
