#pragma once

#include <filesystem>

namespace rex::ui {
class Presenter;
}

namespace aegis_wing {

// Saves the game's current picture (the guest output, without the port's
// ImGui screens) as a PNG. Test runs only.
bool SaveGuestScreenshot(rex::ui::Presenter* presenter, const std::filesystem::path& path);

}  // namespace aegis_wing
