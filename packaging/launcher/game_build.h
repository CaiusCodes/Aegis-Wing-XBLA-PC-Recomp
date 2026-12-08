// Aegis Wing XBLA PC Recomp - the game build both importers accept: the
// Windows launcher (core.cpp) and the Linux setup tool
// (packaging/linux/aegis_wing_setup.cpp). One copy, so they cannot drift.
#pragma once

#include <cstdint>

namespace aw {

// The port is a static recompilation of one specific build of the game
// program: its code is compiled into the game exe and the package supplies
// the data that build expects. Only a package carrying that exact build works.
constexpr uint32_t kTitleId = 0x5841083C;
constexpr uint32_t kContentType = 0x000D0000;  // Xbox LIVE Arcade title
constexpr const char* kXexSha256 = "C57F6A8136EC0C7D966ED83717D1F211CACF64F7D756182E7183C416A55F2873";
// SHA-256 of Media\Wingmen.xzp after this release's PC menu changes (menu_patch.cpp,
// tools\Patch-PcMenuText.ps1). A previous install's archive can be copied as it
// is only when it is exactly this; Make-Release.ps1 checks the constant against
// the development build's patched copy so it cannot drift.
constexpr const char* kPatchedMenuSha256 = "1AD18824A43374CBE623A526663920560BAE8163D643D261AE3E803976426BB7";
// The files a complete copy of the game data has, as the package names them
// (backslash separated).
const wchar_t* const kRequiredGameFiles[] = {L"default.xex", L"Media\\Wingmen.xzp", L"Media\\UI\\OptionSlots.xml",
                                             L"Media\\ERASMD.ttf", L"Media\\ERASBD.ttf"};
// assets/<marker> is written last by a good import.
constexpr const char* kMarkerName = ".aw-import-ok";

}  // namespace aw
