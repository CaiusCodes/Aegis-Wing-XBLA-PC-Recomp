#pragma once

// The X button icon the game shows over the ships in co-op (the "link up"
// prompt; Media\Textures\X.png). Without a connected controller the game is
// given a keycap with the keyboard key bound to X instead.
namespace aegis_wing {

// Once, after the runtime is set up and before the game loads its textures
// (OnPostSetup): writes the keycap image, mounts it and redirects X.png.
void InstallKeycapPrompt();

}  // namespace aegis_wing
