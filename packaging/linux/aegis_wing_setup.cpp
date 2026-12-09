// SPDX-License-Identifier: GPL-3.0-only
//
// Aegis Wing XBLA PC Recomp - the Linux release's setup tool
// (resources/runtime/aegis_wing_setup, run by "Aegis Wing.sh").
//
// Imports the game data from the player's own Xbox 360 package into
// resources/assets, as the Windows launcher does (packaging/launcher/core.cpp,
// Import): the same checks, the same package reader (stfs.cpp) and PC menu
// changes (menu_patch.cpp), a staging folder, a marker written last and a
// folder swap. The package is only ever read. It also builds on Windows, for
// testing the import on a development PC; Windows players use the launcher.
//
// Because it is compiled with stfs.cpp (GPL-3.0-only, see that file), this
// program as a whole is distributed under the GPL-3.0, as the Windows
// launcher is. The game itself (resources/runtime/Aegis Wing) is a separate
// program and is not.
//
//   aegis_wing_setup [options] [PACKAGE | FOLDER]
//
// With no PACKAGE or FOLDER it looks beside the release, as the Windows
// launcher does: the release folder's files, then the folders in it ("Game
// Package" first) a few levels deep. A FOLDER may hold the package, the
// extracted game files (default.xex and Media/), or another copy of this
// release whose game data is current.
//
//   --check     exit 0 if the game data is imported, 3 if not (changes nothing
//               except finishing an interrupted folder swap)
//   --find      print what would be imported, one per line (changes nothing)
//   --progress  progress for "zenity --progress" on stdout; messages on stderr
//   --prepare   RecompLauncher's setup step (recomplauncher.json "prepare", run
//               by "Aegis Wing.sh --prepare"): imports from PACKAGE or FOLDER
//               only, printing "progress <0..1> <text>" lines on stdout. Already
//               imported by this release: "progress 1 Already built", no PACKAGE
//               needed. A wrong package: "wrong-input game <reason>".
//   --root DIR  the release folder (default: two folders above this program)
//   --version, --help
//
// Exit codes: 0 done, 1 the import failed (nothing was changed), 2 bad usage
// or not in a release, 3 not imported (--check; --prepare: no PACKAGE given),
// 4 no package found.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "aegis_wing_default_config.h"  // kAegisWingDefaultConfig: packaging/aegis_wing.toml
#include "aegis_wing_player_names.h"    // kAegisWingPlayerNames: packaging/player_names.txt
#include "game_build.h"
#include "launcher.h"  // aw::PatchMenuArchive (menu_patch.cpp)
#include "stfs.h"

#ifndef AEGISWING_VERSION
#define AEGISWING_VERSION "dev"
#endif

namespace {

// ------------------------------------------------------------- constants --
// The files a release's resources/runtime must hold (checked before importing).
#ifdef _WIN32
const char* const kRuntimeFiles[] = {"Aegis Wing.exe", "rexruntime.dll", "rexgpu-xenos.dll"};
#else
const char* const kRuntimeFiles[] = {"Aegis Wing", "librexruntime.so", "librexgpu-xenos.so"};
#endif

// Folder searches stay small, as in the launcher: a few levels below the
// starting folder and a bounded number of entries.
constexpr int kSearchDepth = 6;
constexpr int kSearchEntryLimit = 20000;
constexpr int kHeaderCheckLimit = 400;

// --------------------------------------------------------------- SHA-256 --
class Sha256 {
 public:
  void Add(const uint8_t* data, size_t size) {
    bytes_ += size;
    while (size > 0) {
      const size_t take = std::min(size, sizeof(buffer_) - used_);
      std::memcpy(buffer_ + used_, data, take);
      used_ += take;
      data += take;
      size -= take;
      if (used_ == sizeof(buffer_)) {
        Block(buffer_);
        used_ = 0;
      }
    }
  }

  // Upper-case hex, as kXexSha256 is written.
  std::string Hex() {
    const uint64_t bits = bytes_ * 8;
    const uint8_t one = 0x80, zero = 0;
    Add(&one, 1);
    while (used_ != 56) Add(&zero, 1);
    uint8_t length[8];
    for (int i = 0; i < 8; ++i) length[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
    Add(length, 8);
    std::string hex;
    char digits[9];
    for (uint32_t word : h_) {
      std::snprintf(digits, sizeof(digits), "%08X", word);
      hex += digits;
    }
    return hex;
  }

 private:
  static uint32_t Rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

  void Block(const uint8_t* p) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) | (uint32_t(p[i * 4 + 2]) << 8) |
             p[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t t1 = h + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      const uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      h = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h_[0] += a;
    h_[1] += b;
    h_[2] += c;
    h_[3] += d;
    h_[4] += e;
    h_[5] += f;
    h_[6] += g;
    h_[7] += h;
  }

  uint32_t h_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t buffer_[64] = {};
  size_t used_ = 0;
  uint64_t bytes_ = 0;
};

// ------------------------------------------------------- output and log --
bool g_progress = false;  // --progress: zenity's format on stdout
bool g_prepare = false;   // --prepare: RecompLauncher's "progress" lines on stdout
std::ofstream g_log;
std::string g_home;  // shown as "~" in messages and the log

// A path for the player and the log, without the home folder (and with it
// the user name) in it.
std::string Show(const fs::path& path) {
  std::string text = path.string();
  if (!g_home.empty() && text.compare(0, g_home.size(), g_home) == 0 &&
      (text.size() == g_home.size() || text[g_home.size()] == '/' || text[g_home.size()] == '\\')) {
    text = "~" + text.substr(g_home.size());
  }
  return text;
}

// The package reader's and menu patcher's messages are plain ASCII.
std::string Ascii(const std::wstring& text) {
  std::string out;
  for (wchar_t c : text) out.push_back(c > 0 && c < 0x80 ? static_cast<char>(c) : '?');
  return out;
}

void Log(const std::string& line) {
  if (!g_log.is_open()) return;
  const std::time_t now = std::time(nullptr);
  std::tm local = {};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char stamp[32];
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
  g_log << stamp << "  " << line << '\n';
  g_log.flush();
}

// A line for the player: the terminal (stderr while a progress window reads
// stdout) and the log.
void Say(const std::string& line) {
  (g_progress ? std::cerr : std::cout) << line << std::endl;
  Log(line);
}

// "PREPARING THE PC MENUS" -> "Preparing the PC menus": the first letter, "PC",
// "Aegis" and "Wing" keep their capitals.
std::string Sentence(const std::string& caps) {
  std::string s;
  size_t start = 0;
  while (start <= caps.size()) {
    size_t end = caps.find(' ', start);
    if (end == std::string::npos) end = caps.size();
    std::string word = caps.substr(start, end - start);
    if (word != "PC") {
      for (size_t i = (s.empty() || word == "AEGIS" || word == "WING") ? 1 : 0; i < word.size(); ++i)
        word[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(word[i])));
    }
    s += (s.empty() ? "" : " ") + word;
    start = end + 1;
  }
  return s;
}

// 42 -> "0.42", 100 -> "1" (no locale involved).
std::string Fraction(int percent) {
  percent = std::clamp(percent, 0, 100);
  if (percent == 100) return "1";
  return std::string(percent < 10 ? "0.0" : "0.") + std::to_string(percent);
}

void Progress(int percent, const std::string& phase, const std::string& detail) {
  static std::string last_phase;
  static int last_tenth = -1;
  static int last_percent = -1;
  if (g_prepare) {
    // The step's own last line says it is done; one line per percent.
    if (percent >= 100 || percent == last_percent) return;
    last_percent = percent;
    const std::string text = Sentence(phase);
    std::cout << "progress " << Fraction(percent) << " " << text << (detail.empty() ? "" : ": " + detail) << std::endl;
    Log("prepare: progress " + Fraction(percent) + " " + text);
    return;
  }
  if (g_progress) {
    std::cout << percent << "\n# " << phase << (detail.empty() ? "" : "  -  " + detail) << std::endl;
    return;
  }
  if (phase != last_phase) {
    last_phase = phase;
    last_tenth = -1;
    std::cout << phase << std::endl;
  }
  if (percent / 10 != last_tenth && percent < 100) {
    last_tenth = percent / 10;
    if (!detail.empty()) std::cout << "  " << percent << "%  " << detail << std::endl;
  }
}

std::string FormatMB(uint64_t bytes) {
  std::string digits = std::to_string((bytes + (1u << 19)) >> 20);
  for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<size_t>(i), ",");
  return digits + " MB";
}

// ----------------------------------------------------------------- files --
bool IsFile(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(path, ec);
}

bool IsDir(const fs::path& path) {
  std::error_code ec;
  return fs::is_directory(path, ec);
}

bool SameFile(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  return fs::equivalent(a, b, ec);
}

bool EqualNoCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  }
  return true;
}

// A path inside the package ("Media\UI\OptionSlots.xml") as a path on disk.
// The package reader only accepts printable ASCII names without separators.
fs::path DiskPath(const std::wstring& package_path) {
  fs::path out;
  std::string part;
  for (wchar_t c : package_path) {
    if (c == L'\\') {
      if (!part.empty()) out /= part;
      part.clear();
    } else {
      part.push_back(static_cast<char>(c));
    }
  }
  if (!part.empty()) out /= part;
  return out;
}

bool ReadAll(const fs::path& path, std::string* out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::error_code ec;
  const uint64_t size = fs::file_size(path, ec);
  if (ec) return false;
  out->resize(static_cast<size_t>(size));
  in.read(out->data(), static_cast<std::streamsize>(size));
  return static_cast<uint64_t>(in.gcount()) == size;
}

// Written to a temporary file first, then moved over the target.
bool WriteAll(const fs::path& path, const std::string& data) {
  fs::path temp = path;
  temp += ".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    if (out.fail()) {
      std::error_code ignored;
      fs::remove(temp, ignored);
      return false;
    }
  }
  std::error_code ec;
  fs::rename(temp, path, ec);
  if (ec) {
    std::error_code ignored;
    fs::remove(temp, ignored);
    return false;
  }
  return true;
}

std::string HashFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  Sha256 sha;
  std::vector<char> buffer(1 << 20);
  while (in) {
    in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const std::streamsize got = in.gcount();
    if (got > 0) sha.Add(reinterpret_cast<const uint8_t*>(buffer.data()), static_cast<size_t>(got));
  }
  return in.bad() ? std::string() : sha.Hex();
}

uint64_t FolderBytes(const fs::path& folder) {
  uint64_t total = 0;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    std::error_code type_ec;
    if (it->is_regular_file(type_ec)) total += it->file_size(type_ec);
  }
  return total;
}

uint32_t BE32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// ----------------------------------------------------------------- paths --
struct Paths {
  fs::path root;       // the release folder ("Aegis Wing.sh", README.txt, resources/)
  fs::path resources;  // root/resources
  fs::path runtime;    // resources/runtime: the game and this tool
  fs::path assets;     // resources/assets: the imported game data
  fs::path userdata;   // resources/userdata, or the save folder resources/userdata-location.txt names
  fs::path config;     // userdata/aegis_wing.toml
  fs::path logs;       // runtime/logs
  fs::path staging;    // resources/.import         (an import in progress)
  fs::path previous;   // resources/.assets-previous (the old copy during the swap)
};

Paths MakePaths(const fs::path& root) {
  Paths p;
  p.root = root;
  p.resources = root / "resources";
  p.runtime = p.resources / "runtime";
  p.assets = p.resources / "assets";
  p.userdata = p.resources / "userdata";
  // The save folder a player may have chosen; the game reads the same file
  // (src/aegis_wing_paths.h). One UTF-8 line, an absolute path.
  std::ifstream pointer(p.resources / "userdata-location.txt", std::ios::binary);
  std::string line;
  if (pointer && std::getline(pointer, line)) {
    if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    const fs::path chosen(line);  // Linux paths are bytes, UTF-8 by convention
    if (!line.empty() && chosen.is_absolute()) p.userdata = chosen;
  }
  p.config = p.userdata / "aegis_wing.toml";
  p.logs = p.runtime / "logs";
  p.staging = p.resources / ".import";
  p.previous = p.resources / ".assets-previous";
  return p;
}

// The folder holding this program.
fs::path ProgramFolder(const char* argv0) {
  std::error_code ec;
#ifdef _WIN32
  std::wstring buffer(32768, L'\0');
  const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
  if (length > 0 && length < buffer.size()) return fs::path(buffer.substr(0, length)).parent_path();
#else
  const fs::path self = fs::read_symlink("/proc/self/exe", ec);
  if (!ec) return self.parent_path();
#endif
  return fs::absolute(argv0, ec).parent_path();
}

bool Imported(const Paths& p) {
  return IsFile(p.assets / aw::kMarkerName) && IsFile(p.assets / "default.xex");
}

// Puts back resources/assets from .assets-previous if an import was cut off in
// the middle of swapping the folders (as the launcher's RecoverInterruptedSwap).
void RecoverInterruptedSwap(const Paths& p) {
  if (!IsDir(p.previous)) return;
  std::error_code ec;
  if (!IsFile(p.assets / aw::kMarkerName) && IsFile(p.previous / aw::kMarkerName)) {
    if (IsDir(p.assets)) fs::remove_all(p.assets, ec);
    fs::rename(p.previous, p.assets, ec);
    if (!ec) Log("Restored resources/assets from an interrupted import.");
    return;
  }
  if (IsFile(p.assets / aw::kMarkerName)) fs::remove_all(p.previous, ec);
}

// True while the game from this release is running.
bool GameRunning(const Paths& p) {
#ifdef _WIN32
  (void)p;
  return false;  // the Windows test build: not checked
#else
  std::error_code ec;
  const fs::path game = fs::weakly_canonical(p.runtime / kRuntimeFiles[0], ec);
  if (ec) return false;
  for (fs::directory_iterator it("/proc", ec), end; !ec && it != end; it.increment(ec)) {
    const std::string pid = it->path().filename().string();
    if (pid.empty() || pid.find_first_not_of("0123456789") != std::string::npos) continue;
    std::error_code link_ec;
    const fs::path exe = fs::read_symlink(it->path() / "exe", link_ec);
    if (!link_ec && exe == game) return true;
  }
  return false;
#endif
}

// -------------------------------------------------------------- settings --
std::vector<std::string> SplitLines(const std::string& text) {
  std::vector<std::string> lines;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(line);
    start = end + 1;
  }
  return lines;
}

// aegis_wing.toml holds one "key = value" per line (as the launcher's ReadConfig).
bool ReadConfig(const Paths& p, const std::string& key, std::string* value) {
  std::string text;
  if (!ReadAll(p.config, &text)) return false;
  for (const std::string& line : SplitLines(text)) {
    const size_t i = line.find_first_not_of(" \t");
    if (i == std::string::npos || line.compare(i, key.size(), key) != 0) continue;
    const size_t j = line.find_first_not_of(" \t", i + key.size());
    if (j == std::string::npos || line[j] != '=') continue;
    std::string v = line.substr(j + 1);
    v.erase(0, v.find_first_not_of(" \t"));
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
    *value = v;
    return true;
  }
  return false;
}

// Replaces the key's line or appends one; every other line stays as it is.
bool WriteConfig(const Paths& p, const std::string& key, const std::string& value) {
  std::string text;
  ReadAll(p.config, &text);
  std::vector<std::string> lines = SplitLines(text);
  bool found = false;
  for (std::string& line : lines) {
    const size_t i = line.find_first_not_of(" \t");
    if (i == std::string::npos || line.compare(i, key.size(), key) != 0) continue;
    const size_t j = line.find_first_not_of(" \t", i + key.size());
    if (j == std::string::npos || line[j] != '=') continue;
    line = key + " = " + value;
    found = true;
  }
  if (!found) lines.push_back(key + " = " + value);
  const char* eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
  std::string out;
  for (const std::string& line : lines) out += line + eol;
  if (!text.empty() && out == text) return true;
  std::error_code ec;
  fs::create_directories(p.config.parent_path(), ec);
  return WriteAll(p.config, out);
}

// The default aegis_wing.toml when there is none, and a player name for LAN
// play picked at random unless there is one (Help & Options, Settings
// changes it).
void EnsureSettings(const Paths& p) {
  std::error_code ec;
  fs::create_directories(p.userdata, ec);
  if (!IsFile(p.config) && WriteAll(p.config, kAegisWingDefaultConfig)) Log("Wrote the default aegis_wing.toml.");
  std::string name;
  if (!ReadConfig(p, "net_player_name", &name) || name.empty()) {
    std::vector<std::string_view> names;
    for (std::string_view candidate : kAegisWingPlayerNames) {
      if (candidate.size() <= 15) names.push_back(candidate);
    }
    if (!names.empty()) {
      std::random_device seed;
      const std::string picked(names[std::uniform_int_distribution<size_t>(0, names.size() - 1)(seed)]);
      if (WriteConfig(p, "net_player_name", "\"" + picked + "\"")) Log("Player name: " + picked);
    }
  }
}

// --------------------------------------------------------------- sources --
// GameFiles: the package's files already extracted (default.xex and Media/).
// PreviousInstall: another copy of this release (or its resources folder)
// whose game data is current.
enum class Kind { Package, PreviousInstall, GameFiles };
struct Source {
  Kind kind = Kind::Package;
  fs::path path;  // the package, the install's folder holding assets/, or the extracted files
  uint64_t bytes = 0;
};

std::string Describe(const Source& s) {
  if (s.kind == Kind::PreviousInstall) return "Previous install: " + Show(s.path);
  if (s.kind == Kind::GameFiles) return "Game files: " + Show(s.path);
  return Show(s.path);
}

// Header check of one file: an Xbox 360 package of the Aegis Wing XBLA game.
bool CheckPackageHeader(const fs::path& file, std::string* why, uint64_t* bytes) {
  std::error_code ec;
  *bytes = fs::file_size(file, ec);
  std::ifstream in(file, std::ios::binary);
  if (ec || !in) {
    *why = "The selected file could not be opened.";
    return false;
  }
  uint8_t header[0x1000] = {};
  in.read(reinterpret_cast<char*>(header), sizeof(header));
  if (in.gcount() < static_cast<std::streamsize>(sizeof(header)) || *bytes < 0xC000) {
    *why = "This file is too small to be an Xbox 360 package.";
    return false;
  }
  if (std::memcmp(header, "LIVE", 4) != 0 && std::memcmp(header, "PIRS", 4) != 0 &&
      std::memcmp(header, "CON ", 4) != 0) {
    *why = "This is not an Xbox 360 package. Choose the Aegis Wing package file itself.";
    return false;
  }
  const uint32_t title = BE32(header + 0x360);
  if (title != aw::kTitleId) {
    char text[160];
    std::snprintf(text, sizeof(text), "This package is for a different game (title ID %08X). Aegis Wing is 5841083C.",
                  title);
    *why = text;
    return false;
  }
  if (BE32(header + 0x344) != aw::kContentType) {
    *why = "This Aegis Wing package is not the game itself (it may be a title update or a save). Choose the Xbox "
           "LIVE Arcade game package.";
    return false;
  }
  return true;
}

bool HasGameFiles(const fs::path& dir) {
  for (const wchar_t* name : aw::kRequiredGameFiles) {
    if (!IsFile(dir / DiskPath(name))) return false;
  }
  return true;
}

// Another copy of this release, its resources folder, or an old release's
// Game folder, with the game data in assets/.
bool CheckPreviousInstall(const fs::path& folder, fs::path* game_dir) {
  for (const fs::path& dir : {folder, folder / "resources", folder / "Game"}) {
    if (HasGameFiles(dir / "assets")) {
      *game_dir = dir;
      return true;
    }
  }
  return false;
}

// Its menu archive is exactly this release's (only then is it copied as it is).
bool MenusCurrent(const fs::path& game_dir) {
  return HashFile(game_dir / "assets" / "Media" / "Wingmen.xzp") == aw::kPatchedMenuSha256;
}

// Extracted game files in the folder or a folder up to two levels inside it
// (never an install's assets folder).
bool CheckGameFiles(const fs::path& folder, fs::path* root) {
  if (HasGameFiles(folder)) {
    *root = folder;
    return true;
  }
  std::error_code ec;
  for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    std::error_code type_ec;
    if (!it->is_directory(type_ec) || it->is_symlink(type_ec)) continue;
    const bool assets = EqualNoCase(it->path().filename().string(), "assets");
    if (assets || it.depth() >= 1) it.disable_recursion_pending();
    if (assets) continue;
    if (HasGameFiles(it->path())) {
      *root = it->path();
      return true;
    }
  }
  return false;
}

struct Search {
  int entries = 0;
  int headers = 0;
};

void FindPackages(const fs::path& folder, int depth, Search& search, std::vector<Source>& out) {
  if (depth > kSearchDepth) return;
  std::error_code ec;
  fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
  std::vector<fs::path> subfolders;
  for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
    if (++search.entries > kSearchEntryLimit) return;
    const fs::directory_entry& entry = *it;
    std::error_code type_ec;
    // A link to a file (a package linked in rather than copied) is followed; a
    // link to a folder never is (it could lead out of the folder, or loop).
    if (entry.is_symlink(type_ec) && !entry.is_regular_file(type_ec)) continue;
    if (entry.is_directory(type_ec)) {
      subfolders.push_back(entry.path());
    } else if (entry.is_regular_file(type_ec) && search.headers < kHeaderCheckLimit) {
      if (entry.file_size(type_ec) < 0xC000) continue;
      ++search.headers;
      std::string why;
      uint64_t bytes = 0;
      if (CheckPackageHeader(entry.path(), &why, &bytes)) out.push_back({Kind::Package, entry.path(), bytes});
    }
  }
  std::sort(subfolders.begin(), subfolders.end());
  for (const fs::path& sub : subfolders) FindPackages(sub, depth + 1, search, out);
}

void AddUnique(std::vector<Source>& list, const Source& source) {
  for (const Source& s : list) {
    if (s.kind == source.kind && SameFile(s.path, source.path)) return;
  }
  list.push_back(source);
}

// What a file or folder the player named holds (as the launcher's SourcesIn).
std::vector<Source> SourcesIn(const Paths& p, const fs::path& chosen, std::string* why) {
  std::vector<Source> found;
  std::error_code ec;
  const fs::path path = fs::absolute(chosen, ec);
  if (IsFile(path)) {
    // default.xex picked from a folder of extracted game files: that folder.
    fs::path files_root;
    if (EqualNoCase(path.filename().string(), "default.xex") && CheckGameFiles(path.parent_path(), &files_root)) {
      found.push_back({Kind::GameFiles, files_root, FolderBytes(files_root)});
      return found;
    }
    uint64_t bytes = 0;
    if (CheckPackageHeader(path, why, &bytes)) found.push_back({Kind::Package, path, bytes});
    return found;
  }
  if (!IsDir(path)) {
    *why = "The file or folder " + Show(path) + " could not be found.";
    return found;
  }
  fs::path game_dir;
  if (CheckPreviousInstall(path, &game_dir)) {
    if (SameFile(game_dir, p.resources)) {
      *why = "That is this copy's own game data. Choose your Xbox 360 package instead.";
      return found;
    }
    if (!MenusCurrent(game_dir)) {
      *why = "That install is from an older release, so its menu files are out of date. Choose your Xbox 360 "
             "package instead.";
      return found;
    }
    found.push_back({Kind::PreviousInstall, game_dir, FolderBytes(game_dir / "assets")});
    return found;
  }
  fs::path files_root;
  if (CheckGameFiles(path, &files_root)) {
    if (SameFile(files_root, p.assets)) {
      *why = "That is this copy's own game data. Choose your Xbox 360 package instead.";
      return found;
    }
    found.push_back({Kind::GameFiles, files_root, FolderBytes(files_root)});
    return found;
  }
  Search search;
  std::vector<Source> packages;
  FindPackages(path, 0, search, packages);
  for (const Source& s : packages) AddUnique(found, s);
  if (found.empty()) *why = "No Aegis Wing package was found in " + Show(path) + ".";
  return found;
}

// Beside the release, as the launcher's DetectSources: the release folder's
// files, then its other folders ("Game Package" first) a few levels deep.
std::vector<Source> DetectSources(const Paths& p) {
  std::vector<Source> found;
  Search search;
  std::error_code ec;
  std::vector<fs::path> folders, game_package;
  for (fs::directory_iterator it(p.root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
       it.increment(ec)) {
    std::error_code type_ec;
    // Links to files are followed (a linked package), links to folders are not.
    if (it->is_symlink(type_ec) && !it->is_regular_file(type_ec)) continue;
    const std::string name = it->path().filename().string();
    if (it->is_directory(type_ec)) {
      if (EqualNoCase(name, "resources") || EqualNoCase(name, "licenses")) continue;
      (EqualNoCase(name, "Game Package") ? game_package : folders).push_back(it->path());
    } else if (it->is_regular_file(type_ec) && it->file_size(type_ec) >= 0xC000) {
      std::string why;
      uint64_t bytes = 0;
      if (CheckPackageHeader(it->path(), &why, &bytes)) AddUnique(found, {Kind::Package, it->path(), bytes});
    }
  }
  // Linux lists folders in no particular order: sorted, "Game Package" first.
  std::sort(folders.begin(), folders.end());
  folders.insert(folders.begin(), game_package.begin(), game_package.end());
  for (const fs::path& folder : folders) {
    fs::path game_dir;
    if (CheckPreviousInstall(folder, &game_dir)) {
      if (MenusCurrent(game_dir)) AddUnique(found, {Kind::PreviousInstall, game_dir, FolderBytes(game_dir / "assets")});
      continue;  // an install's own files are not searched for packages
    }
    fs::path files_root;
    if (CheckGameFiles(folder, &files_root)) {
      AddUnique(found, {Kind::GameFiles, files_root, FolderBytes(files_root)});
      continue;
    }
    std::vector<Source> packages;
    FindPackages(folder, 1, search, packages);
    for (const Source& s : packages) AddUnique(found, s);
  }
  return found;
}

// ---------------------------------------------------------------- import --
struct Result {
  bool ok = false;
  bool bad_source = false;  // it failed because of the chosen file or folder, not this PC
  std::string message;      // why it failed
};

std::string Stats(int files, int total_files, uint64_t done, uint64_t total) {
  return std::to_string(files) + " of " + std::to_string(total_files) + " files, " + FormatMB(done) + " of " +
         FormatMB(total);
}

bool CopyOne(const fs::path& from, const fs::path& to) {
  std::error_code ec;
  fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
  return !ec;
}

// Validates the source against the build this port was compiled from, then
// imports the game data into resources/assets through a staging folder.
Result Import(const Paths& p, const Source& source) {
  Result result;
  auto fail = [&](const std::string& message) {
    result.message = message;
    Log("FAILED: " + message);
    return result;
  };
  // A failure caused by the chosen file or folder (not by this PC): --prepare
  // reports it as RecompLauncher's wrong-input, so the player can pick another.
  auto bad = [&](const std::string& message) {
    result.bad_source = true;
    return fail(message);
  };
  Log(std::string("Import ") + AEGISWING_VERSION + " from " + Describe(source));

  for (const char* name : kRuntimeFiles) {
    if (!IsFile(p.runtime / name))
      return fail(std::string("This download is incomplete (resources/runtime/") + name +
                  " is missing). Extract the whole download again.");
  }
  if (GameRunning(p)) return fail("Aegis Wing is running from this folder. Close the game, then try again.");
  RecoverInterruptedSwap(p);

  std::error_code ec;
  fs::remove_all(p.staging, ec);
  fs::create_directories(p.staging, ec);
  if (ec) return fail("Could not create resources/.import. Make sure the Aegis Wing folder is writable.");

  // Anything that stops before the swap leaves only the staging folder, removed here.
  struct Cleanup {
    const fs::path& staging;
    bool keep = false;
    ~Cleanup() {
      if (!keep) {
        std::error_code ignored;
        fs::remove_all(staging, ignored);
      }
    }
  } cleanup{p.staging};

  // 1. Is this the build the port was compiled from? Checked before anything is unpacked.
  Progress(1, "CHECKING YOUR PACKAGE", "Checking the game build");
  std::unique_ptr<stfs::Package> package;
  uint64_t total = 0;
  int total_files = 0;
  std::vector<fs::path> copy_files;
  // Where the files are copied from: a previous install's assets, or the
  // extracted game files themselves.
  const fs::path copy_root = source.kind == Kind::GameFiles ? source.path : source.path / "assets";
  if (source.kind == Kind::Package) {
    std::string why;
    uint64_t bytes = 0;
    if (!CheckPackageHeader(source.path, &why, &bytes)) return bad(why);
    package = std::make_unique<stfs::Package>();
    std::wstring package_why;
    if (!package->Open(source.path, &package_why)) return bad(Ascii(package_why));
    for (const wchar_t* name : aw::kRequiredGameFiles) {
      if (!package->Find(name))
        return bad("This package does not contain " + Ascii(name) + ". It may be damaged or incomplete.");
    }
    Sha256 sha;
    if (!package->Read(
            *package->Find(L"default.xex"),
            [&](const uint8_t* d, size_t n) {
              sha.Add(d, n);
              return true;
            },
            &package_why))
      return bad(Ascii(package_why));
    const std::string hash = sha.Hex();
    Log("default.xex SHA-256 " + hash);
    if (hash != aw::kXexSha256)
      return bad("This Aegis Wing package carries a different build of the game program than the one this port "
                 "was made from, so it cannot be used. Nothing was changed. If you have a different version of "
                 "the game, please report it with resources/runtime/logs/setup.log.");
    total = package->total_file_bytes();
    for (const stfs::Entry& e : package->entries()) total_files += e.directory ? 0 : 1;
  } else {
    const bool loose = source.kind == Kind::GameFiles;
    for (const wchar_t* name : aw::kRequiredGameFiles) {
      if (!IsFile(copy_root / DiskPath(name)))
        return bad((loose ? "These game files are missing " : "The previous install is missing ") + Ascii(name) +
                   ". Choose your Xbox 360 package instead.");
    }
    const std::string hash = HashFile(copy_root / "default.xex");
    Log((loose ? "game files default.xex SHA-256 " : "previous default.xex SHA-256 ") + hash);
    if (hash != aw::kXexSha256)
      return bad(loose ? "These game files are a different build of the game program than the one this port was "
                         "made from, so they cannot be used. Nothing was changed. If you have a different version "
                         "of the game, please report it with resources/runtime/logs/setup.log."
                       : "The previous install holds a different build of the game program. Choose your Xbox 360 "
                         "package instead.");
    if (!loose && !MenusCurrent(source.path))
      return bad("The previous install is from an older release, so its menu files are out of date. Choose your "
                 "Xbox 360 package instead.");
    for (fs::recursive_directory_iterator it(copy_root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
      std::error_code type_ec;
      if (it->is_regular_file(type_ec) && it->path().filename() != aw::kMarkerName) {
        copy_files.push_back(it->path());
        total += it->file_size(type_ec);
      }
    }
    total_files = static_cast<int>(copy_files.size());
  }

  const fs::space_info space = fs::space(p.resources, ec);
  if (!ec && space.available < total + (64ull << 20))
    return fail("There is not enough free disk space here. The game data needs about " + FormatMB(total) + "; " +
                FormatMB(space.available) + " is free.");

  // 2. Unpack (or copy) into the staging folder.
  uint64_t done = 0;
  int files = 0;
  uint64_t last_report = 0;
  auto progress = [&](uint64_t add) {
    done += add;
    if (done - last_report >= (4u << 20) || done == total) {
      last_report = done;
      const int percent = 5 + static_cast<int>(80.0 * (total ? double(done) / double(total) : 1.0));
      Progress(percent, "IMPORTING YOUR GAME DATA", Stats(files, total_files, done, total));
    }
  };
  Progress(5, "IMPORTING YOUR GAME DATA", Stats(0, total_files, 0, total));
  if (package) {
    std::vector<char> buffer;
    buffer.reserve(1 << 20);
    for (const stfs::Entry& entry : package->entries()) {
      const fs::path target = p.staging / DiskPath(entry.path);
      if (entry.directory) {
        fs::create_directories(target, ec);
        continue;
      }
      fs::create_directories(target.parent_path(), ec);
      std::ofstream out(target, std::ios::binary | std::ios::trunc);
      if (!out) return fail("Could not write " + Show(target) + ".");
      bool write_ok = true;
      auto flush = [&]() {
        if (buffer.empty()) return;
        out.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        write_ok = write_ok && static_cast<bool>(out);
        buffer.clear();
      };
      std::wstring package_why;
      const bool read_ok = package->Read(
          entry,
          [&](const uint8_t* data, size_t size) {
            const char* bytes = reinterpret_cast<const char*>(data);
            buffer.insert(buffer.end(), bytes, bytes + size);
            if (buffer.size() >= (1u << 20)) flush();
            progress(size);
            return write_ok;
          },
          &package_why);
      flush();
      out.close();
      write_ok = write_ok && !out.fail();
      if (!write_ok) return fail("Could not write " + Show(target) + ". Is the disk full?");
      if (!read_ok)
        return bad(package_why.empty() ? "Could not unpack " + Ascii(entry.path) + "." : Ascii(package_why));
      ++files;
    }
    package.reset();  // the package is closed before anything else happens
  } else {
    for (const fs::path& file : copy_files) {
      const fs::path target = p.staging / file.lexically_relative(copy_root);
      fs::create_directories(target.parent_path(), ec);
      if (!CopyOne(file, target)) return fail("Could not copy " + Show(file) + ".");
      std::error_code size_ec;
      progress(fs::file_size(file, size_ec));
      ++files;
    }
  }

  // 3. The unpacked copy must still be the right build.
  Progress(88, "CHECKING THE GAME DATA", "Verifying the imported files");
  for (const wchar_t* name : aw::kRequiredGameFiles) {
    if (!IsFile(p.staging / DiskPath(name))) return fail("After importing, " + Ascii(name) + " is missing.");
  }
  if (HashFile(p.staging / "default.xex") != aw::kXexSha256)
    return fail("The imported default.xex does not match the package. The disk may be failing; try again.");

  // 4. The PC menu changes in Media/Wingmen.xzp. A package or loose files must
  // be the original archive; a previous install already carries the changes.
  Progress(92, "PREPARING THE PC MENUS", "Updating the menus for PC");
  {
    const fs::path archive_path = p.staging / "Media" / "Wingmen.xzp";
    if (source.kind == Kind::PreviousInstall) {
      Log("Menu text: the previous install already carries the PC menus");
    } else {
      std::string text;
      if (!ReadAll(archive_path, &text)) return fail("Could not read Media/Wingmen.xzp to update the menus.");
      std::vector<uint8_t> archive(text.begin(), text.end());
      text.clear();
      text.shrink_to_fit();
      int count = 0;
      std::wstring why;
      if (aw::PatchMenuArchive(archive, &count, &why) != aw::MenuPatch::Patched)
        return fail("The PC menu update could not be applied (" + Ascii(why) + "). Nothing was changed.");
      if (!WriteAll(archive_path, std::string(archive.begin(), archive.end())))
        return fail("The PC menu update could not be written. Nothing was changed.");
      Sha256 sha;
      sha.Add(archive.data(), archive.size());
      const std::string hash = sha.Hex();
      Log("Menu text: patched " + std::to_string(count) + " entries" +
          (hash == aw::kPatchedMenuSha256 ? " (this release's menus)" : " (note: archive SHA-256 " + hash + ")"));
    }
  }

  // 5. The marker goes in last, so only a complete copy is ever "imported".
  const std::string marker = std::string("version = ") + AEGISWING_VERSION + "\nsource = " + Describe(source) +
                             "\ndefault_xex_sha256 = " + aw::kXexSha256 + "\n";
  if (!WriteAll(p.staging / aw::kMarkerName, marker)) return fail("Could not write to resources/.import.");

  // 6. Swap the folders.
  Progress(96, "MOVING THE GAME DATA INTO PLACE", "");
  fs::remove_all(p.previous, ec);
  if (IsDir(p.assets)) {
    fs::rename(p.assets, p.previous, ec);
    if (ec)
      return fail("The old game data in resources/assets could not be replaced. Close anything using it and try "
                  "again.");
  }
  fs::rename(p.staging, p.assets, ec);
  if (ec) {
    std::error_code ignored;
    if (IsDir(p.previous)) fs::rename(p.previous, p.assets, ignored);
    return fail("The imported game data could not be moved into resources/assets.");
  }
  cleanup.keep = true;
  fs::remove_all(p.previous, ec);

  // 7. Settings. Keyboard controls are always on (as the launcher sets them).
  EnsureSettings(p);
  WriteConfig(p, "mnk_mode", "true");

  Progress(100, "AEGIS WING IS READY", "");
  Log("Import finished.");
  result.ok = true;
  return result;
}

void Usage() {
  std::cout << "Aegis Wing " AEGISWING_VERSION " setup: imports the game data from your own Xbox 360 package.\n\n"
               "  aegis_wing_setup [--check | --find | --prepare] [--progress] [--root DIR] [PACKAGE | FOLDER]\n\n"
               "With no PACKAGE or FOLDER it looks in the Aegis Wing folder and the folders in it.\n"
               "A FOLDER may hold the package, the extracted game files, or another copy of this\n"
               "release. The package is only read, never changed.\n\n"
               "  --check     exit 0 if the game data is imported, 3 if not\n"
               "  --find      list what would be imported, change nothing\n"
               "  --progress  progress for zenity --progress on stdout, messages on stderr\n"
               "  --prepare   RecompLauncher's setup step: import only, \"progress\" lines on stdout\n"
               "  --root DIR  the Aegis Wing folder (default: two folders above this program)\n";
}

}  // namespace

int main(int argc, char** argv) {
  bool check = false, find = false;
  fs::path root, chosen;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--check") {
      check = true;
    } else if (arg == "--find") {
      find = true;
    } else if (arg == "--progress") {
      g_progress = true;
    } else if (arg == "--prepare") {
      g_prepare = true;
    } else if (arg == "--root" && i + 1 < argc) {
      root = argv[++i];
    } else if (arg == "--version") {
      std::cout << AEGISWING_VERSION << std::endl;
      return 0;
    } else if (arg == "--help" || arg == "-h") {
      Usage();
      return 0;
    } else if (arg.rfind("--", 0) == 0 || !chosen.empty()) {
      std::cerr << "aegis_wing_setup: unexpected argument " << arg << " (--help lists the options)" << std::endl;
      return 2;
    } else {
      chosen = arg;
    }
  }

#ifdef _WIN32
  if (const char* profile = std::getenv("USERPROFILE")) g_home = profile;
#else
  if (const char* home = std::getenv("HOME")) g_home = home;
#endif
  while (g_home.size() > 1 && (g_home.back() == '/' || g_home.back() == '\\')) g_home.pop_back();

  std::error_code ec;
  if (root.empty()) {
    // resources/runtime/aegis_wing_setup -> the release folder.
    const fs::path runtime = ProgramFolder(argv[0]);
    if (!EqualNoCase(runtime.filename().string(), "runtime") ||
        !EqualNoCase(runtime.parent_path().filename().string(), "resources")) {
      std::cerr << "aegis_wing_setup: run this from the Aegis Wing folder's resources/runtime, or pass --root "
                   "<Aegis Wing folder>."
                << std::endl;
      return 2;
    }
    root = runtime.parent_path().parent_path();
  }
  root = fs::absolute(root, ec);
  const Paths p = MakePaths(root);
  if (!IsDir(p.resources)) {
    std::cerr << "aegis_wing_setup: " << Show(root) << " is not an Aegis Wing folder (no resources folder)."
              << std::endl;
    return 2;
  }

  if (check) {
    RecoverInterruptedSwap(p);
    return Imported(p) ? 0 : 3;
  }

  // RecompLauncher's setup step: import once, never start the game. Everything
  // goes to stdout (the launcher shows the last lines when the step fails, so
  // the reason is printed last).
  if (g_prepare) {
    g_progress = false;
    fs::create_directories(p.logs, ec);
    g_log.open(p.logs / "setup.log", std::ios::app);
    Log("RecompLauncher setup step");
    RecoverInterruptedSwap(p);
    const bool imported = Imported(p);
    if (imported && MenusCurrent(p.resources)) {
      // Imported by this release (the game data stays through updates): nothing to do.
      EnsureSettings(p);
      Say("progress 1 Already built");
      return 0;
    }
    if (chosen.empty()) {
      // RecompLauncher asks for the copy when this fails.
      Say(imported ? "This release changes the game's PC menus, so it needs your Aegis Wing package once more. "
                     "Choose it and set up again."
                   : "Choose your Aegis Wing Xbox Live Arcade package (the file named "
                     "22A577908CBB1AA2BC3B0D138F5D636EC6563CA158) and set up again.");
      return 3;
    }
    std::string why;
    const std::vector<Source> found = SourcesIn(p, chosen, &why);
    if (found.size() != 1) {
      Say("wrong-input game " +
          (found.empty() ? why : "That folder holds more than one Aegis Wing package. Choose the package file itself."));
      return 1;
    }
    Say("progress 0 Checking your package");
    const Result result = Import(p, found[0]);
    if (!result.ok) {
      Say((result.bad_source ? "wrong-input game " : "") + result.message);
      return 1;
    }
    Say("progress 1 Game data imported");
    return 0;
  }

  std::vector<Source> sources;
  std::string why;
  if (!chosen.empty()) {
    sources = SourcesIn(p, chosen, &why);
  } else {
    sources = DetectSources(p);
    if (sources.empty()) why = "No Aegis Wing package was found in the Aegis Wing folder.";
  }
  if (find) {
    for (const Source& s : sources) std::cout << Describe(s) << std::endl;
    if (sources.empty()) std::cerr << why << std::endl;
    return sources.empty() ? 4 : 0;
  }

  fs::create_directories(p.logs, ec);
  g_log.open(p.logs / "setup.log", std::ios::app);
  if (sources.empty()) {
    Say(why);
    return 4;
  }
  std::string failures;
  for (const Source& source : sources) {
    Say("Importing the game data from " + Describe(source));
    const Result result = Import(p, source);
    if (result.ok) {
      Say("Aegis Wing is ready.");
      return 0;
    }
    failures += (failures.empty() ? "" : "\n") + result.message;
  }
  Say(failures);
  return 1;
}
