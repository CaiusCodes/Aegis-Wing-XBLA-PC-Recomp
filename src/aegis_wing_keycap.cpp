#include "aegis_wing_keycap.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "generated/default/aegis_wing_init.h"
#include "aegis_wing_app.h"
#include "aegis_wing_paths.h"
#include "aegis_wing_title_prompt.h"

// A private copy of stb_truetype (ImGui's), for drawing the key's label.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace aegis_wing {
namespace {

// The retail icon is 32x32; the keycap is drawn at 64x64 so it stays sharp at
// the higher render scales (the game draws it at a fixed size on screen).
constexpr int kSize = 64;
// Every keycap file has this size, so the mounted folder's file entry (whose
// size is read once, when it is mounted) stays right when the key changes.
constexpr size_t kFileSize = 20480;
constexpr std::string_view kMount = "\\Device\\AegisWingKeycap";

std::mutex keycap_mutex;
std::filesystem::path keycap_file;
std::vector<unsigned char> font_data;
std::string written_label;  // the label in keycap_file now
int last_logged = -1;       // 0 controller icon, 1 keycap: logged once per change

// --- PNG writer (8-bit RGBA, stored deflate blocks) --------------------------

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc = 0) {
  static const auto table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t n = 0; n < 256; ++n) {
      uint32_t c = n;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[n] = c;
    }
    return t;
  }();
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void PutU32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v >> 24));
  out.push_back(uint8_t(v >> 16));
  out.push_back(uint8_t(v >> 8));
  out.push_back(uint8_t(v));
}

void PutChunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  PutU32(out, uint32_t(data.size()));
  const size_t type_at = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data.begin(), data.end());
  PutU32(out, Crc32(out.data() + type_at, data.size() + 4));
}

// A PNG of exactly `file_size` bytes (a tEXt chunk pads it; decoders skip it).
std::vector<uint8_t> EncodePng(const std::vector<uint8_t>& rgba, int width, int height,
                               size_t file_size) {
  std::vector<uint8_t> raw;
  raw.reserve(size_t(height) * (size_t(width) * 4 + 1));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);  // filter: none
    raw.insert(raw.end(), rgba.begin() + size_t(y) * width * 4,
               rgba.begin() + size_t(y + 1) * width * 4);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  for (size_t at = 0; at < raw.size() || at == 0;) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    const bool last = at + n >= raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(uint8_t(n));
    z.push_back(uint8_t(n >> 8));
    z.push_back(uint8_t(~n));
    z.push_back(uint8_t(~n >> 8));
    z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
    at += n;
    if (last) break;
  }
  PutU32(z, (b << 16) | a);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> ihdr;
  PutU32(ihdr, uint32_t(width));
  PutU32(ihdr, uint32_t(height));
  ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});  // 8-bit RGBA, not interlaced
  PutChunk(png, "IHDR", ihdr);
  PutChunk(png, "IDAT", z);
  constexpr size_t kChunkOverhead = 12;
  const std::string_view keyword("Comment\0", 8);
  if (png.size() + 2 * kChunkOverhead + keyword.size() <= file_size) {
    std::vector<uint8_t> text(keyword.begin(), keyword.end());
    text.resize(file_size - png.size() - 2 * kChunkOverhead, ' ');
    PutChunk(png, "tEXt", text);
  }
  PutChunk(png, "IEND", {});
  return png;
}

// --- Drawing -------------------------------------------------------------------

struct Rgba {
  float r, g, b, a;
};

// Signed distance from (x, y) to a rounded rectangle (negative inside).
float RoundedRectDistance(float x, float y, float x0, float y0, float x1, float y1, float radius) {
  const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
  const float hx = (x1 - x0) * 0.5f - radius, hy = (y1 - y0) * 0.5f - radius;
  const float dx = std::max(std::abs(x - cx) - hx, 0.0f);
  const float dy = std::max(std::abs(y - cy) - hy, 0.0f);
  const float inside = std::min(std::max(std::abs(x - cx) - hx, std::abs(y - cy) - hy), 0.0f);
  return std::sqrt(dx * dx + dy * dy) + inside - radius;
}

void Blend(std::vector<float>& px, int x, int y, Rgba c, float coverage) {
  const float a = c.a * std::clamp(coverage, 0.0f, 1.0f);
  if (a <= 0.0f) return;
  float* p = &px[(size_t(y) * kSize + x) * 4];
  // Premultiplied "over".
  p[0] = c.r * a + p[0] * (1.0f - a);
  p[1] = c.g * a + p[1] * (1.0f - a);
  p[2] = c.b * a + p[2] * (1.0f - a);
  p[3] = a + p[3] * (1.0f - a);
}

void FillRoundedRect(std::vector<float>& px, float x0, float y0, float x1, float y1, float radius,
                     Rgba top, Rgba bottom) {
  for (int y = 0; y < kSize; ++y) {
    const float t = std::clamp((y + 0.5f - y0) / std::max(1.0f, y1 - y0), 0.0f, 1.0f);
    const Rgba c = {top.r + (bottom.r - top.r) * t, top.g + (bottom.g - top.g) * t,
                    top.b + (bottom.b - top.b) * t, top.a + (bottom.a - top.a) * t};
    for (int x = 0; x < kSize; ++x) {
      const float d = RoundedRectDistance(x + 0.5f, y + 0.5f, x0, y0, x1, y1, radius);
      Blend(px, x, y, c, 0.5f - d);
    }
  }
}

// The key's label as the keyboard shows it: "R", "SPACE", "LMB".
std::string LabelForBind(const std::string& bind) {
  std::string first = bind.substr(0, bind.find(','));
  first.erase(0, first.find_first_not_of(' '));
  if (const size_t end = first.find_last_not_of(' '); end != std::string::npos) {
    first.erase(end + 1);
  }
  if (first.empty()) return "X";
  std::string upper;
  for (char ch : first) upper += char(std::toupper(static_cast<unsigned char>(ch)));
  static const std::pair<std::string_view, std::string_view> kShort[] = {
      {"LSHIFT", "SHIFT"}, {"RSHIFT", "SHIFT"},  {"LCTRL", "CTRL"},     {"RCTRL", "CTRL"},
      {"CONTROL", "CTRL"}, {"LCONTROL", "CTRL"}, {"RCONTROL", "CTRL"},  {"LALT", "ALT"},
      {"RALT", "ALT"},     {"MENU", "ALT"},      {"RETURN", "ENTER"},   {"ESCAPE", "ESC"},
      {"BACKSPACE", "BKSP"}, {"BACK", "BKSP"},   {"DELETE", "DEL"},     {"INSERT", "INS"},
      {"PAGEUP", "PGUP"},  {"PAGEDOWN", "PGDN"}, {"CAPSLOCK", "CAPS"},  {"WHEELUP", "WHL"},
      {"WHEELDOWN", "WHL"}};
  for (const auto& [name, label] : kShort) {
    if (upper == name) return std::string(label);
  }
  if (upper.size() > 5) upper.resize(5);
  return upper;
}

// Draws `label` centred in the box, as large as fits (at most `max_px` tall).
void DrawLabel(std::vector<float>& px, const std::string& label, float box_x0, float box_y0,
               float box_x1, float box_y1, float max_px, Rgba color) {
  stbtt_fontinfo font;
  if (font_data.empty() || !stbtt_InitFont(&font, font_data.data(), 0)) return;
  float pixel_height = label.size() == 1 ? max_px : max_px * 0.62f;
  // Shrink until it fits the box's width.
  for (int attempt = 0; attempt < 20; ++attempt) {
    const float scale = stbtt_ScaleForPixelHeight(&font, pixel_height);
    int width = 0;
    for (size_t i = 0; i < label.size(); ++i) {
      int advance = 0, lsb = 0;
      stbtt_GetCodepointHMetrics(&font, label[i], &advance, &lsb);
      width += advance;
      if (i + 1 < label.size()) width += stbtt_GetCodepointKernAdvance(&font, label[i], label[i + 1]);
    }
    if (width * scale <= (box_x1 - box_x0) || pixel_height < 10.0f) break;
    pixel_height *= 0.9f;
  }
  const float scale = stbtt_ScaleForPixelHeight(&font, pixel_height);
  // Measure the drawn glyphs (not the font's line height) to centre them.
  float pen = 0.0f;
  int min_y = 1 << 20, max_y = -(1 << 20);
  float max_x = 0.0f, min_x = 1e9f;
  struct Glyph {
    int x0, y0, x1, y1;
    float x;
    int codepoint;
  };
  std::vector<Glyph> glyphs;
  for (size_t i = 0; i < label.size(); ++i) {
    int advance = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&font, label[i], &advance, &lsb);
    Glyph g{};
    g.codepoint = label[i];
    g.x = pen;
    stbtt_GetCodepointBitmapBoxSubpixel(&font, label[i], scale, scale, pen - std::floor(pen), 0.0f,
                                        &g.x0, &g.y0, &g.x1, &g.y1);
    min_y = std::min(min_y, g.y0);
    max_y = std::max(max_y, g.y1);
    min_x = std::min(min_x, std::floor(pen) + g.x0);
    max_x = std::max(max_x, std::floor(pen) + g.x1);
    glyphs.push_back(g);
    pen += advance * scale;
    if (i + 1 < label.size()) pen += stbtt_GetCodepointKernAdvance(&font, label[i], label[i + 1]) * scale;
  }
  if (glyphs.empty() || max_y <= min_y) return;
  const float origin_x = (box_x0 + box_x1) * 0.5f - (min_x + max_x) * 0.5f;
  const float origin_y = (box_y0 + box_y1) * 0.5f - (min_y + max_y) * 0.5f;
  for (const Glyph& g : glyphs) {
    const int w = g.x1 - g.x0, h = g.y1 - g.y0;
    if (w <= 0 || h <= 0) continue;
    std::vector<unsigned char> bitmap(size_t(w) * h);
    const float base_x = origin_x + std::floor(g.x);
    const float frac = (origin_x + g.x) - std::floor(origin_x + g.x);
    stbtt_MakeCodepointBitmapSubpixel(&font, bitmap.data(), w, h, w, scale, scale, frac, 0.0f,
                                      g.codepoint);
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const int tx = int(std::floor(base_x)) + g.x0 + x;
        const int ty = int(std::lround(origin_y)) + g.y0 + y;
        if (tx < 0 || ty < 0 || tx >= kSize || ty >= kSize) continue;
        Blend(px, tx, ty, color, bitmap[size_t(y) * w + x] / 255.0f);
      }
    }
  }
}

// A light keycap with a darker base, the label in dark grey.
std::vector<uint8_t> DrawKeycap(const std::string& label) {
  std::vector<float> px(size_t(kSize) * kSize * 4, 0.0f);
  // Soft shadow and a dark rim, so it reads on bright backgrounds too.
  FillRoundedRect(px, 2.0f, 4.0f, 62.0f, 63.0f, 12.0f, {0, 0, 0, 0.35f}, {0, 0, 0, 0.45f});
  FillRoundedRect(px, 3.0f, 3.0f, 61.0f, 61.0f, 11.0f, {0.10f, 0.11f, 0.13f, 1.0f},
                  {0.10f, 0.11f, 0.13f, 1.0f});
  // The key's sides.
  FillRoundedRect(px, 4.5f, 4.5f, 59.5f, 59.5f, 9.5f, {0.62f, 0.66f, 0.71f, 1.0f},
                  {0.36f, 0.39f, 0.43f, 1.0f});
  // Its top, raised towards the upper edge.
  FillRoundedRect(px, 8.0f, 6.5f, 56.0f, 51.0f, 7.5f, {0.98f, 0.99f, 1.0f, 1.0f},
                  {0.80f, 0.83f, 0.87f, 1.0f});
  DrawLabel(px, label, 11.0f, 9.0f, 53.0f, 48.5f, 34.0f, {0.10f, 0.12f, 0.15f, 1.0f});
  std::vector<uint8_t> rgba(px.size());
  for (size_t i = 0; i < px.size(); i += 4) {
    const float a = px[i + 3];
    for (int c = 0; c < 3; ++c) {
      // Un-premultiply.
      const float v = a > 0.0f ? px[i + c] / a : 0.0f;
      rgba[i + c] = uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    }
    rgba[i + 3] = uint8_t(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
  }
  return rgba;
}

// Writes the keycap for the current X key if it is not the one on disk.
// Holds keycap_mutex.
bool WriteKeycapLocked() {
  const std::string label = LabelForBind(rex::cvar::GetFlagByName("keybind_x"));
  if (label == written_label && std::filesystem::exists(keycap_file)) return true;
  const std::vector<uint8_t> png = EncodePng(DrawKeycap(label), kSize, kSize, kFileSize);
  if (png.size() != kFileSize) {
    REXLOG_WARN("[keycap] image is {} bytes, expected {}", png.size(), kFileSize);
    return false;
  }
  std::ofstream out(keycap_file, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
  if (!out) {
    REXLOG_WARN("[keycap] could not write {}", keycap_file.string());
    return false;
  }
  written_label = label;
  return true;
}

bool EndsWithNoCase(std::string_view text, std::string_view suffix) {
  if (text.size() < suffix.size()) return false;
  return std::equal(suffix.begin(), suffix.end(), text.end() - suffix.size(),
                    [](char a, char b) {
                      return std::tolower(static_cast<unsigned char>(a)) ==
                             std::tolower(static_cast<unsigned char>(b));
                    });
}

}  // namespace

void InstallKeycapPrompt() {
  auto* runtime = AegisWingApp::GetRuntime();
  auto* vfs = runtime ? runtime->file_system() : nullptr;
  if (!vfs) return;
  {
    std::ifstream font(AssetsPath() / "Media" / "ERASBD.ttf", std::ios::binary);
    font_data.assign(std::istreambuf_iterator<char>(font), std::istreambuf_iterator<char>());
  }
  const std::filesystem::path folder = UserDataPath() / "cache" / "keycap";
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  keycap_file = folder / "X.png";
  {
    std::lock_guard lock(keycap_mutex);
    if (!WriteKeycapLocked()) return;
  }
  auto device = std::make_unique<rex::filesystem::HostPathDevice>(std::string(kMount), folder, true);
  if (!device->Initialize() || !vfs->RegisterDevice(std::move(device))) {
    REXLOG_WARN("[keycap] could not mount {}", folder.string());
    return;
  }
  vfs->SetPathRedirect([](std::string_view path) -> std::string {
    if (!EndsWithNoCase(path, "\\Media\\Textures\\X.png")) return {};
    std::lock_guard lock(keycap_mutex);
    const bool keycap = !GamepadConnected();
    if (keycap && !WriteKeycapLocked()) return {};
    if (last_logged != int(keycap)) {
      last_logged = int(keycap);
      if (keycap) {
        REXLOG_INFO("[keycap] X prompt: keycap \"{}\" (no controller connected)", written_label);
      } else {
        REXLOG_INFO("[keycap] X prompt: controller button");
      }
    }
    return keycap ? std::string(kMount) + "\\X.png" : std::string();
  });
  REXLOG_INFO("[keycap] ready: {}", keycap_file.string());
}

}  // namespace aegis_wing
