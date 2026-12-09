// Aegis Wing XBLA PC Recomp - the launcher ("Aegis Wing.exe" in the release root).
//
// Release folder:
//   Aegis Wing.exe        this program: starts the game, or shows setup first
//   README.txt, licenses\
//   resources\
//     runtime\            the game (Aegis Wing.exe, DLLs, the port's pictures), logs\
//     assets\             imported once from the player's own Xbox 360 package
//     userdata\           saves, caches and aegis_wing.toml (settings)
//
// Everything is found relative to this exe, so the folder can be moved.
#pragma once

// The Linux setup tool (packaging/linux/aegis_wing_setup.cpp) reuses the
// package reader and the menu patcher, so this header also builds without
// Windows; everything else here is the Windows launcher's.
#ifdef _WIN32
#include <windows.h>
#endif

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "game_build.h"

namespace fs = std::filesystem;

namespace aw {

struct Paths {
  fs::path root;       // the folder holding this launcher
  fs::path launcher;   // root\Aegis Wing.exe
  fs::path resources;  // root\resources
  fs::path runtime;    // resources\runtime
  fs::path game_exe;   // runtime\Aegis Wing.exe
  fs::path assets;     // resources\assets
  fs::path userdata;   // resources\userdata, or the player's own save folder
  fs::path default_userdata;  // resources\userdata
  fs::path userdata_pointer;  // resources\userdata-location.txt: the player's own save folder, if any
  bool custom_userdata = false;
  fs::path config;     // userdata\aegis_wing.toml
  fs::path logs;       // runtime\logs (the game's own logs go there too)
  fs::path staging;    // resources\.import        (an import in progress)
  fs::path previous;   // resources\.assets-previous (the old copy during the swap)
};
Paths MakePaths();

extern const wchar_t* const kVersion;  // VERSION, set by the build
// kMarkerName (assets\<marker>, written last by a good import): game_build.h.

// ------------------------------------------------------------------ log --
void LogTo(const fs::path& logs_dir);
void Log(const std::wstring& line);

// --------------------------------------------------------------- state --
// Cheap checks only (no hashing): the runtime files and a finished import.
// *missing names the first missing file.
bool IsInstalled(const Paths& p, std::wstring* missing);
// The imported menu archive is the one this release makes (it hashes the
// archive, so not for every start). False after an update that changed the
// PC menus: the game data must then be imported again from the package.
bool MenusCurrent(const Paths& p);
// Puts back resources\assets from .assets-previous if an import was cut off
// in the middle of swapping the folders. Safe to call any time.
void RecoverInterruptedSwap(const Paths& p);
// True while the game from this folder is running (its exe cannot be opened
// for writing then).
bool GameRunning(const Paths& p);

// -------------------------------------------------------------- sources --
// GameFiles: the package's files already extracted (default.xex and Media\),
// as Velocity, Xenia and similar tools save them.
enum class SourceKind { Package, PreviousInstall, GameFiles };
struct Source {
  SourceKind kind = SourceKind::Package;
  fs::path path;        // the package file, or a previous install's Game folder
  uint64_t bytes = 0;   // package size, or the size of the previous install's assets
};
std::wstring Describe(const Source& s);  // one line for the window

// Header check of one file: an Xbox 360 package of the Aegis Wing XBLA game.
// *why gets a sentence for the player when it is not.
bool CheckPackageHeader(const fs::path& file, std::wstring* why, uint64_t* bytes);
// A previous release's Game folder (or a release folder holding one) with the
// game data in it.
bool CheckPreviousInstall(const fs::path& folder, fs::path* game_dir, uint64_t* bytes);
// Extracted game files in the folder or a folder up to two levels inside it
// (never an install's assets folder). *root is the folder with default.xex.
bool CheckGameFiles(const fs::path& folder, fs::path* root);

// What a file or folder the player chose (or dropped) contains. Folders are
// searched a few levels deep. Returns the usable sources; *why explains an
// empty result.
std::vector<Source> SourcesIn(const fs::path& chosen, std::wstring* why);
// Automatic detection beside the launcher: the root's files, "Game Package"
// and the other folders beside the launcher (a few levels deep), and previous
// releases' Game folders here or in sibling folders. Never wider than that.
std::vector<Source> DetectSources(const Paths& p);
// A previous release's Game folder found beside this one, for carrying saves over.
fs::path FindPreviousInstall(const Paths& p);

// --------------------------------------------------------------- import --
using Report = std::function<void(int percent, const std::wstring& phase, const std::wstring& detail)>;
struct ImportResult {
  bool ok = false;
  bool cancelled = false;
  bool bad_source = false;  // it failed because of the chosen file or folder, not this PC
  std::wstring message;    // why it failed
  std::wstring migrated;   // what was carried over from a previous install
};
// Validates the source against the build this port was compiled from, then
// imports the game data into resources\assets through a staging folder. The
// source is only ever read. saves_from: a previous Game folder whose saves and
// settings are copied into resources\userdata where none exist yet (may be empty).
ImportResult Import(const Paths& p, const Source& source, const fs::path& saves_from,
                    const std::atomic<bool>& cancel, const Report& report);

// ------------------------------------------------------------ menu text --
// The PC wording and layout changes in Media\Wingmen.xzp (the game's menu
// archive), ported from tools\Patch-PcMenuText.ps1. menu_patch.cpp.
enum class MenuPatch { Patched, AlreadyPatched, Unexpected };
// Patches the archive bytes in place (they may change size). *count is the
// number of entries changed; *why says what did not match.
MenuPatch PatchMenuArchive(std::vector<uint8_t>& archive, int* count, std::wstring* why);

// ------------------------------------------------------------- settings --
// aegis_wing.toml holds one "key = value" per line. Set replaces the key's
// line or appends one; every other line is left as it is.
bool ReadConfig(const Paths& p, const std::string& key, std::string* value);
bool WriteConfig(const Paths& p, const std::string& key, const std::string& value);
// Writes the default aegis_wing.toml when there is none, and picks a player name.
void EnsureSettings(const Paths& p);

// --------------------------------------------------------------- extras --
struct Extras {
  bool stage_select = false;  // the level selector Insane completion unlocks
  bool fullscreen = false;
  bool shortcut = false;
};
Extras CurrentExtras(const Paths& p, const fs::path& shortcut_folder);
// Applies only what differs from `was`. ask_replace is asked before an
// existing desktop shortcut that is not ours is replaced (nullptr: never).
// Returns a note for the player when something could not be done.
std::wstring ApplyExtras(const Paths& p, const Extras& want, const Extras& was,
                         const fs::path& shortcut_folder,
                         const std::function<bool(const fs::path&)>& ask_replace);
// Points our desktop shortcut at this folder again after the folder moved.
void RepairShortcut(const Paths& p, const fs::path& shortcut_folder);

// ---------------------------------------------------------- save folder --
// Saves, high scores, settings and caches live in resources\userdata unless
// the player chose another folder in setup; resources\userdata-location.txt
// then names it (the game reads the same file, aegis_wing_paths.h).
// The folder the saves would go in for a folder the player picked: the
// folder itself when it is empty or already holds Aegis Wing saves,
// otherwise an "Aegis Wing" folder inside it.
fs::path SaveFolderFor(const fs::path& picked);
// Moves the saves to `folder` (empty: back to resources\userdata). Copies
// what is there now when the new folder has no saves yet; the old copy is
// never deleted. When both folders hold saves, keep_existing is asked: true
// uses the ones already there, false copies the current saves over them
// (nullptr: keep them). Updates p. *note gets a sentence for the player;
// false (with *note saying why) when nothing was changed.
bool SetSaveFolder(Paths& p, const fs::path& folder, const std::function<bool(const fs::path&)>& keep_existing,
                   std::wstring* note);
// The player's save folder can be used (it exists or could be created).
bool SaveFolderReachable(const Paths& p);

// ----------------------------------------------------------------- game --
// Starts the game from resources\runtime. args are passed on unchanged.
bool LaunchGame(const Paths& p, const std::wstring& args, std::wstring* error);

// ------------------------------------------------------------------- UI --
struct SetupOptions {
  fs::path package;          // preselected (--package)
  fs::path shortcut_folder;  // where the desktop shortcut goes (--shortcut-folder, testing)
  std::wstring game_args;    // passed to the game on Play
  bool forced = false;       // --setup on a complete install
  std::wstring reason;       // why setup opened (a missing file), for the log
};
#ifdef _WIN32
int RunSetupWindow(HINSTANCE instance, const Paths& p, const SetupOptions& options);
#endif

// ---------------------------------------------------------------- utils --
std::wstring FormatMB(uint64_t bytes);
std::wstring Quote(const std::wstring& s);
std::wstring Widen(const std::string& s);   // UTF-8 -> UTF-16
std::string Narrow(const std::wstring& s);  // UTF-16 -> UTF-8
bool SameFile(const fs::path& a, const fs::path& b);
bool FileExists(const fs::path& path);
bool DirExists(const fs::path& path);
bool ReadAll(const fs::path& path, std::string* out);
// Written to a temporary file first, then moved over the target.
bool WriteAll(const fs::path& path, const std::string& data);

}  // namespace aw
