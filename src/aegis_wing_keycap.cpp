#include "aegis_wing_keycap.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "generated/default/aegis_wing_init.h"
#include "aegis_wing_app.h"
#include "aegis_wing_paths.h"
#include "aegis_wing_title_prompt.h"

// A private copy of stb_truetype (ImGui's), for drawing the keys' labels.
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

// Testing only: writes each keycap image the game is given to
// userdata\cache\keycap, to check them outside the game.
REXCVAR_DEFINE_BOOL(aw_keycap_dump, false, "AegisWing",
                    "Testing: save the keycap images given to the game in userdata/cache/keycap");

namespace aegis_wing {
namespace {

// --- Which key a button is on -------------------------------------------------

enum class Symbol {
  kNone,
  kSpace,
  kShift,
  kEnter,
  kUp,
  kDown,
  kLeft,
  kRight,
  kMouseLeft,
  kMouseRight,
  kMouseMiddle,
};

struct KeyLabel {
  std::string image_text;  // drawn on an image keycap when there is no symbol: "Q", "ESC"
  std::string hint_text;   // the port's own screens: "Space", "Esc", "Q"
  Symbol symbol = Symbol::kNone;
  bool empty() const { return image_text.empty() && symbol == Symbol::kNone; }
  bool operator==(const KeyLabel& o) const {
    return image_text == o.image_text && symbol == o.symbol;
  }
};

const char* BindCvar(PadButton button) {
  switch (button) {
    case PadButton::kA: return "keybind_a";
    case PadButton::kB: return "keybind_b";
    case PadButton::kX: return "keybind_x";
    case PadButton::kY: return "keybind_y";
    case PadButton::kStart: return "keybind_start";
    case PadButton::kLeftShoulder: return "keybind_left_shoulder";
    case PadButton::kRightShoulder: return "keybind_right_shoulder";
    case PadButton::kLeftTrigger: return "keybind_left_trigger";
    case PadButton::kRightTrigger: return "keybind_right_trigger";
  }
  return "";
}

bool EqualsNoCase(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) ==
                  std::tolower(static_cast<unsigned char>(y));
         });
}

bool EndsWithNoCase(std::string_view text, std::string_view suffix) {
  return text.size() >= suffix.size() && EqualsNoCase(text.substr(text.size() - suffix.size()), suffix);
}

KeyLabel LabelForKeyName(std::string_view name) {
  struct Named {
    std::string_view name, image, hint;
    Symbol symbol;
  };
  static constexpr Named kNamed[] = {
      {"Space", "", "Space", Symbol::kSpace},
      {"Shift", "", "Shift", Symbol::kShift},
      {"Return", "", "Enter", Symbol::kEnter},
      {"NumpadEnter", "", "Enter", Symbol::kEnter},
      {"Up", "", "Up", Symbol::kUp},
      {"Down", "", "Down", Symbol::kDown},
      {"Left", "", "Left", Symbol::kLeft},
      {"Right", "", "Right", Symbol::kRight},
      {"LMB", "", "LMB", Symbol::kMouseLeft},
      {"RMB", "", "RMB", Symbol::kMouseRight},
      {"MMB", "", "MMB", Symbol::kMouseMiddle},
      {"Escape", "ESC", "Esc", Symbol::kNone},
      {"Tab", "TAB", "Tab", Symbol::kNone},
      {"Backspace", "BKSP", "Backspace", Symbol::kNone},
      {"Control", "CTRL", "Ctrl", Symbol::kNone},
      {"Alt", "ALT", "Alt", Symbol::kNone},
      {"CapsLock", "CAPS", "Caps Lock", Symbol::kNone},
      {"Delete", "DEL", "Delete", Symbol::kNone},
      {"Insert", "INS", "Insert", Symbol::kNone},
      {"Home", "HOME", "Home", Symbol::kNone},
      {"End", "END", "End", Symbol::kNone},
      {"PageUp", "PGUP", "Page Up", Symbol::kNone},
      {"PageDown", "PGDN", "Page Down", Symbol::kNone},
      {"PrintScreen", "PRTSC", "Print Screen", Symbol::kNone},
      {"Pause", "PAUSE", "Pause", Symbol::kNone},
      {"NumLock", "NUM", "Num Lock", Symbol::kNone},
      {"ScrollLock", "SCRL", "Scroll Lock", Symbol::kNone},
      {"Mouse4", "M4", "Mouse 4", Symbol::kNone},
      {"Mouse5", "M5", "Mouse 5", Symbol::kNone},
      {"Backtick", "`", "`", Symbol::kNone},
      {"Minus", "-", "-", Symbol::kNone},
      {"Plus", "=", "=", Symbol::kNone},
      {"Comma", ",", ",", Symbol::kNone},
      {"Period", ".", ".", Symbol::kNone},
      {"Semicolon", ";", ";", Symbol::kNone},
      {"Slash", "/", "/", Symbol::kNone},
      {"Backslash", "\\", "\\", Symbol::kNone},
      {"LBracket", "[", "[", Symbol::kNone},
      {"RBracket", "]", "]", Symbol::kNone},
      {"Quote", "'", "'", Symbol::kNone},
      {"NumpadPlus", "+", "Num +", Symbol::kNone},
      {"NumpadMinus", "-", "Num -", Symbol::kNone},
      {"NumpadStar", "*", "Num *", Symbol::kNone},
      {"NumpadSlash", "/", "Num /", Symbol::kNone},
  };
  for (const Named& named : kNamed) {
    if (EqualsNoCase(name, named.name)) {
      return {std::string(named.image), std::string(named.hint), named.symbol};
    }
  }
  if (name.size() == 7 && EqualsNoCase(name.substr(0, 6), "Numpad")) {
    return {"NUM" + std::string(1, name[6]), "Num " + std::string(1, name[6]), Symbol::kNone};
  }
  std::string upper;
  for (char ch : name) upper += char(std::toupper(static_cast<unsigned char>(ch)));
  std::string hint(name);
  if (hint.size() == 1) hint = upper;
  if (upper.size() > 5) upper.resize(5);
  return {upper, hint, Symbol::kNone};
}

// The key shown for a button: the first one bound to it (Start prefers Enter,
// which is how the menus are started; Esc pauses).
KeyLabel LabelFor(PadButton button) {
  const std::string binds = rex::cvar::GetFlagByName(BindCvar(button));
  std::vector<std::string_view> keys;
  size_t start = 0;
  while (start <= binds.size()) {
    size_t end = binds.find(',', start);
    if (end == std::string::npos) end = binds.size();
    std::string_view key(binds.data() + start, end - start);
    while (!key.empty() && key.front() == ' ') key.remove_prefix(1);
    while (!key.empty() && key.back() == ' ') key.remove_suffix(1);
    if (!key.empty()) keys.push_back(key);
    start = end + 1;
  }
  if (keys.empty()) return {};
  if (button == PadButton::kStart) {
    for (std::string_view key : keys) {
      if (EqualsNoCase(key, "Return") || EqualsNoCase(key, "NumpadEnter")) {
        return LabelForKeyName(key);
      }
    }
  }
  return LabelForKeyName(keys.front());
}

// --- Drawing ---------------------------------------------------------------------

struct Rgba {
  float r, g, b, a;
};

Rgba Lerp(Rgba a, Rgba b, float t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
          a.a + (b.a - a.a) * t};
}

constexpr Rgba kShadowTop{0, 0, 0, 0.35f}, kShadowBottom{0, 0, 0, 0.45f};
constexpr Rgba kRim{0.10f, 0.11f, 0.13f, 1.0f};
constexpr Rgba kSideTop{0.62f, 0.66f, 0.71f, 1.0f}, kSideBottom{0.36f, 0.39f, 0.43f, 1.0f};
constexpr Rgba kFaceTop{0.98f, 0.99f, 1.0f, 1.0f}, kFaceBottom{0.80f, 0.83f, 0.87f, 1.0f};
constexpr Rgba kInk{0.10f, 0.12f, 0.15f, 1.0f};

struct Box {
  float x0, y0, x1, y1;
  float w() const { return x1 - x0; }
  float h() const { return y1 - y0; }
  float cx() const { return (x0 + x1) * 0.5f; }
  float cy() const { return (y0 + y1) * 0.5f; }
};

struct Point {
  float x, y;
};

// Premultiplied RGBA floats; shapes are sampled 4x4 per pixel.
struct Canvas {
  int w, h;
  bool flat = false;  // one colour per part instead of gradients (packs smaller)
  std::vector<float> px;
  Canvas(int width, int height) : w(width), h(height), px(size_t(width) * height * 4, 0.0f) {}

  void Blend(int x, int y, Rgba c, float coverage) {
    const float a = c.a * std::clamp(coverage, 0.0f, 1.0f);
    if (a <= 0.0f) return;
    float* p = &px[(size_t(y) * w + x) * 4];
    p[0] = c.r * a + p[0] * (1.0f - a);
    p[1] = c.g * a + p[1] * (1.0f - a);
    p[2] = c.b * a + p[2] * (1.0f - a);
    p[3] = a + p[3] * (1.0f - a);
  }

  template <typename Inside>
  void Fill(Box bounds, Inside inside, Rgba top, Rgba bottom) {
    if (flat) top = bottom = Lerp(top, bottom, 0.5f);
    const int x0 = std::max(0, int(std::floor(bounds.x0))), x1 = std::min(w, int(std::ceil(bounds.x1)));
    const int y0 = std::max(0, int(std::floor(bounds.y0))), y1 = std::min(h, int(std::ceil(bounds.y1)));
    for (int y = y0; y < y1; ++y) {
      const float t = std::clamp((y + 0.5f - bounds.y0) / std::max(1.0f, bounds.h()), 0.0f, 1.0f);
      const Rgba c = Lerp(top, bottom, t);
      for (int x = x0; x < x1; ++x) {
        int count = 0;
        for (int sy = 0; sy < 4; ++sy) {
          for (int sx = 0; sx < 4; ++sx) {
            if (inside(x + (sx + 0.5f) * 0.25f, y + (sy + 0.5f) * 0.25f)) ++count;
          }
        }
        if (count) Blend(x, y, c, count / 16.0f);
      }
    }
  }
};

float RoundedRectDistance(float x, float y, Box b, float radius) {
  radius = std::min(radius, std::min(b.w(), b.h()) * 0.5f);
  const float hx = b.w() * 0.5f - radius, hy = b.h() * 0.5f - radius;
  const float qx = std::abs(x - b.cx()) - hx, qy = std::abs(y - b.cy()) - hy;
  const float outside = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f));
  return outside + std::min(std::max(qx, qy), 0.0f) - radius;
}

void FillRoundedRect(Canvas& c, Box b, float radius, Rgba top, Rgba bottom) {
  c.Fill(b, [&](float x, float y) { return RoundedRectDistance(x, y, b, radius) <= 0.0f; }, top,
         bottom);
}

float SegmentDistance(Point p, Point a, Point b) {
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float len2 = dx * dx + dy * dy;
  const float t = len2 > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0f, 1.0f) : 0.0f;
  return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

Box Bounds(const std::vector<Point>& points, float pad) {
  Box b{1e9f, 1e9f, -1e9f, -1e9f};
  for (Point p : points) {
    b.x0 = std::min(b.x0, p.x - pad);
    b.y0 = std::min(b.y0, p.y - pad);
    b.x1 = std::max(b.x1, p.x + pad);
    b.y1 = std::max(b.y1, p.y + pad);
  }
  return b;
}

// A line through `points` (closed: back to the first), `width` thick.
void Stroke(Canvas& c, const std::vector<Point>& points, float width, bool closed, Rgba color) {
  const float half = width * 0.5f;
  c.Fill(Bounds(points, half + 1.0f),
         [&](float x, float y) {
           const size_t n = points.size();
           for (size_t i = 0; i + 1 < n + (closed ? 1 : 0); ++i) {
             if (SegmentDistance({x, y}, points[i], points[(i + 1) % n]) <= half) return true;
           }
           return false;
         },
         color, color);
}

void FillPolygon(Canvas& c, const std::vector<Point>& points, Rgba color) {
  c.Fill(Bounds(points, 1.0f),
         [&](float x, float y) {
           bool in = false;
           for (size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
             const Point a = points[i], b = points[j];
             if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
           }
           return in;
         },
         color, color);
}

// A light keycap with a darker base, filling `b`; returns its top face.
Box DrawKeycap(Canvas& c, Box b) {
  const float s = std::min(b.w(), b.h());
  FillRoundedRect(c, {b.x0 + 0.03f * s, b.y0 + 0.06f * s, b.x1 - 0.03f * s, b.y1 - 0.01f * s},
                  0.19f * s, kShadowTop, kShadowBottom);
  FillRoundedRect(c, {b.x0 + 0.045f * s, b.y0 + 0.045f * s, b.x1 - 0.045f * s, b.y1 - 0.045f * s},
                  0.17f * s, kRim, kRim);
  FillRoundedRect(c, {b.x0 + 0.07f * s, b.y0 + 0.07f * s, b.x1 - 0.07f * s, b.y1 - 0.07f * s},
                  0.15f * s, kSideTop, kSideBottom);
  const Box face{b.x0 + 0.125f * s, b.y0 + 0.10f * s, b.x1 - 0.125f * s, b.y1 - 0.205f * s};
  FillRoundedRect(c, face, 0.12f * s, kFaceTop, kFaceBottom);
  return face;
}

std::vector<unsigned char> font_data;

// `text` centred in `box`, as large as fits (at most `max_px` tall).
void DrawText(Canvas& c, const std::string& text, Box box, float max_px, Rgba color) {
  stbtt_fontinfo font;
  if (font_data.empty() || !stbtt_InitFont(&font, font_data.data(), 0)) return;
  auto measure = [&](float scale, int& min_x, int& max_x, int& min_y, int& max_y) {
    float pen = 0.0f;
    min_x = min_y = 1 << 20;
    max_x = max_y = -(1 << 20);
    for (size_t i = 0; i < text.size(); ++i) {
      int x0, y0, x1, y1, advance, lsb;
      stbtt_GetCodepointBitmapBox(&font, text[i], scale, scale, &x0, &y0, &x1, &y1);
      stbtt_GetCodepointHMetrics(&font, text[i], &advance, &lsb);
      if (x1 > x0) {
        min_x = std::min(min_x, int(pen) + x0);
        max_x = std::max(max_x, int(pen) + x1);
        min_y = std::min(min_y, y0);
        max_y = std::max(max_y, y1);
      }
      pen += advance * scale;
      if (i + 1 < text.size()) pen += stbtt_GetCodepointKernAdvance(&font, text[i], text[i + 1]) * scale;
    }
  };
  // Pixel height = cap height here: scale so the glyphs' ink fits.
  float px_height = max_px;
  int min_x, max_x, min_y, max_y;
  float scale = 0.0f;
  for (int attempt = 0; attempt < 30; ++attempt) {
    scale = stbtt_ScaleForPixelHeight(&font, px_height * 1.35f);
    measure(scale, min_x, max_x, min_y, max_y);
    if (max_x < min_x) return;
    if ((max_x - min_x) <= box.w() && (max_y - min_y) <= std::min(box.h(), max_px)) break;
    px_height *= 0.92f;
  }
  const float origin_x = std::round(box.cx() - (min_x + max_x) * 0.5f);
  const float origin_y = std::round(box.cy() - (min_y + max_y) * 0.5f);
  float pen = 0.0f;
  for (size_t i = 0; i < text.size(); ++i) {
    int x0, y0, x1, y1, advance, lsb;
    stbtt_GetCodepointBitmapBox(&font, text[i], scale, scale, &x0, &y0, &x1, &y1);
    stbtt_GetCodepointHMetrics(&font, text[i], &advance, &lsb);
    const int gw = x1 - x0, gh = y1 - y0;
    if (gw > 0 && gh > 0) {
      std::vector<unsigned char> bitmap(size_t(gw) * gh);
      stbtt_MakeCodepointBitmap(&font, bitmap.data(), gw, gh, gw, scale, scale, text[i]);
      for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
          const int tx = int(origin_x) + int(pen) + x0 + x, ty = int(origin_y) + y0 + y;
          if (tx < 0 || ty < 0 || tx >= c.w || ty >= c.h) continue;
          c.Blend(tx, ty, color, bitmap[size_t(y) * gw + x] / 255.0f);
        }
      }
    }
    pen += advance * scale;
    if (i + 1 < text.size()) pen += stbtt_GetCodepointKernAdvance(&font, text[i], text[i + 1]) * scale;
  }
}

void DrawSymbol(Canvas& c, Symbol symbol, Box f) {
  const float t = std::max(1.2f, 0.11f * std::min(f.w(), f.h()));  // line width
  auto at = [&](float u, float v) { return Point{f.x0 + u * f.w(), f.y0 + v * f.h()}; };
  switch (symbol) {
    case Symbol::kSpace:  // an open bracket lying down
      Stroke(c, {at(0.18f, 0.38f), at(0.18f, 0.68f), at(0.82f, 0.68f), at(0.82f, 0.38f)}, t, false,
             kInk);
      break;
    case Symbol::kShift:  // an outlined arrow, up
      Stroke(c,
             {at(0.50f, 0.14f), at(0.86f, 0.52f), at(0.67f, 0.52f), at(0.67f, 0.86f),
              at(0.33f, 0.86f), at(0.33f, 0.52f), at(0.14f, 0.52f)},
             t, true, kInk);
      break;
    case Symbol::kEnter:  // down from the top right, then left to an arrowhead
      Stroke(c, {at(0.80f, 0.18f), at(0.80f, 0.62f), at(0.40f, 0.62f)}, t, false, kInk);
      FillPolygon(c, {at(0.16f, 0.62f), at(0.42f, 0.38f), at(0.42f, 0.86f)}, kInk);
      break;
    case Symbol::kUp:
      FillPolygon(c, {at(0.50f, 0.20f), at(0.82f, 0.76f), at(0.18f, 0.76f)}, kInk);
      break;
    case Symbol::kDown:
      FillPolygon(c, {at(0.18f, 0.24f), at(0.82f, 0.24f), at(0.50f, 0.80f)}, kInk);
      break;
    case Symbol::kLeft:
      FillPolygon(c, {at(0.20f, 0.50f), at(0.76f, 0.18f), at(0.76f, 0.82f)}, kInk);
      break;
    case Symbol::kRight:
      FillPolygon(c, {at(0.24f, 0.18f), at(0.80f, 0.50f), at(0.24f, 0.82f)}, kInk);
      break;
    default:
      break;
  }
}

// A mouse seen from above, the bound button dark.
void DrawMouse(Canvas& c, Box b, Symbol symbol) {
  const float bh = b.h() * 0.94f;
  const float bw = std::min(b.w() * 0.92f, bh * 0.66f);
  const Box body{b.cx() - bw * 0.5f, b.cy() - bh * 0.5f, b.cx() + bw * 0.5f, b.cy() + bh * 0.5f};
  const float r = bw * 0.46f;
  const float s = bw;
  FillRoundedRect(c, {body.x0 + 0.02f * s, body.y0 + 0.05f * s, body.x1 + 0.02f * s, body.y1 + 0.03f * s}, r,
                  kShadowTop, kShadowBottom);
  FillRoundedRect(c, body, r, kRim, kRim);
  const float rim = std::max(1.0f, 0.07f * s);
  const Box inner{body.x0 + rim, body.y0 + rim, body.x1 - rim, body.y1 - rim};
  FillRoundedRect(c, inner, r - rim, kFaceTop, kFaceBottom);
  const float split_y = body.y0 + bh * 0.44f;
  const float line = std::max(1.0f, 0.06f * s);
  if (symbol == Symbol::kMouseLeft || symbol == Symbol::kMouseRight) {
    const bool left = symbol == Symbol::kMouseLeft;
    const Box half{left ? inner.x0 : body.cx(), inner.y0, left ? body.cx() : inner.x1, split_y};
    c.Fill(half,
           [&](float x, float y) {
             return y <= split_y && (left ? x <= body.cx() : x >= body.cx()) &&
                    RoundedRectDistance(x, y, inner, r - rim) <= 0.0f;
           },
           kInk, kInk);
  }
  // The seam between the buttons and across under them.
  Stroke(c, {{body.cx(), inner.y0}, {body.cx(), split_y}}, line, false, kRim);
  Stroke(c, {{inner.x0, split_y}, {inner.x1, split_y}}, line, false, kRim);
  // The wheel.
  const Box wheel{body.cx() - bw * 0.09f, body.y0 + bh * 0.12f, body.cx() + bw * 0.09f, body.y0 + bh * 0.31f};
  FillRoundedRect(c, wheel, bw * 0.09f, symbol == Symbol::kMouseMiddle ? kInk : kSideBottom,
                  symbol == Symbol::kMouseMiddle ? kInk : kSideBottom);
}

bool IsMouse(Symbol s) {
  return s == Symbol::kMouseLeft || s == Symbol::kMouseRight || s == Symbol::kMouseMiddle;
}

// The image for a key, `width` x `height` like the controller icon it replaces.
std::vector<uint8_t> DrawKeyImage(const KeyLabel& label, int width, int height, bool flat) {
  Canvas c(width, height);
  c.flat = flat;
  const Box all{0.0f, 0.0f, float(width), float(height)};
  if (IsMouse(label.symbol)) {
    DrawMouse(c, all, label.symbol);
  } else {
    Box key = all;
    const bool short_label = label.symbol != Symbol::kNone || label.image_text.size() <= 2;
    if (width > height && short_label) {
      key = {all.cx() - height * 0.5f, 0.0f, all.cx() + height * 0.5f, float(height)};
    } else if (height > width) {
      key = {0.0f, all.cy() - width * 0.5f, float(width), all.cy() + width * 0.5f};
    }
    const Box face = DrawKeycap(c, key);
    if (label.symbol != Symbol::kNone) {
      DrawSymbol(c, label.symbol, face);
    } else {
      const float s = std::min(key.w(), key.h());
      const Box text_box{face.x0 + 0.04f * s, face.y0 + 0.05f * s, face.x1 - 0.04f * s, face.y1 - 0.03f * s};
      DrawText(c, label.image_text, text_box, (label.image_text.size() == 1 ? 0.50f : 0.30f) * s, kInk);
    }
  }
  std::vector<uint8_t> rgba(c.px.size());
  for (size_t i = 0; i < c.px.size(); i += 4) {
    const float a = c.px[i + 3];
    for (int k = 0; k < 3; ++k) {
      const float v = a > 0.0f ? c.px[i + k] / a : 0.0f;  // un-premultiply
      rgba[i + k] = uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    }
    rgba[i + 3] = uint8_t(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
  }
  return rgba;
}

// --- PNG of an exact size (deflate with fixed Huffman codes) --------------------

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc = 0) {
  static const auto table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t n = 0; n < 256; ++n) {
      uint32_t v = n;
      for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
      t[n] = v;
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

class BitWriter {
 public:
  explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
  void Bits(uint32_t value, int count) {  // least significant bit first
    acc_ |= value << used_;
    used_ += count;
    while (used_ >= 8) {
      out_.push_back(uint8_t(acc_));
      acc_ >>= 8;
      used_ -= 8;
    }
  }
  void Code(uint32_t code, int length) {  // Huffman codes go most significant bit first
    uint32_t reversed = 0;
    for (int i = 0; i < length; ++i) reversed |= ((code >> i) & 1u) << (length - 1 - i);
    Bits(reversed, length);
  }
  void Flush() {
    if (used_ > 0) out_.push_back(uint8_t(acc_));
    acc_ = 0;
    used_ = 0;
  }

 private:
  std::vector<uint8_t>& out_;
  uint32_t acc_ = 0;
  int used_ = 0;
};

void PutLiteralOrLength(BitWriter& bw, int symbol) {
  if (symbol < 144) bw.Code(0x30 + symbol, 8);
  else if (symbol < 256) bw.Code(0x190 + (symbol - 144), 9);
  else if (symbol < 280) bw.Code(symbol - 256, 7);
  else bw.Code(0xC0 + (symbol - 280), 8);
}

// A zlib stream: `empty_stored_blocks` empty stored blocks (5 bytes each, to
// tune the size), then one block of LZ77 with the fixed Huffman codes.
std::vector<uint8_t> ZlibCompress(const std::vector<uint8_t>& data, int empty_stored_blocks) {
  static constexpr int kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                          31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static constexpr int kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static constexpr int kDistBase[30] = {1,    2,    3,    4,    5,    7,     9,     13,    17,  25,
                                        33,   49,   65,   97,   129,  193,   257,   385,   513, 769,
                                        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static constexpr int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                         6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  std::vector<uint8_t> out = {0x78, 0x01};
  BitWriter bw(out);
  for (int i = 0; i < empty_stored_blocks; ++i) {
    bw.Bits(0, 1);
    bw.Bits(0, 2);
    bw.Flush();
    out.insert(out.end(), {0x00, 0x00, 0xFF, 0xFF});
  }
  bw.Bits(1, 1);  // final block
  bw.Bits(1, 2);  // fixed Huffman codes
  const int n = int(data.size());
  constexpr int kHashSize = 1 << 13;
  std::vector<int> head(kHashSize, -1), prev(data.size(), -1);
  auto hash = [&](int i) {
    return ((data[i] << 10) ^ (data[i + 1] << 5) ^ data[i + 2]) & (kHashSize - 1);
  };
  auto insert = [&](int i) {
    if (i + 3 > n) return;
    const int h = hash(i);
    prev[i] = head[h];
    head[h] = i;
  };
  int i = 0;
  while (i < n) {
    int best_len = 0, best_dist = 0;
    if (i + 3 <= n) {
      int chain = 0;
      for (int j = head[hash(i)]; j >= 0 && i - j <= 32768 && chain < 256; j = prev[j], ++chain) {
        int len = 0;
        const int max_len = std::min(258, n - i);
        while (len < max_len && data[j + len] == data[i + len]) ++len;
        if (len > best_len) {
          best_len = len;
          best_dist = i - j;
          if (len == max_len) break;
        }
      }
    }
    if (best_len >= 3) {
      int k = 28;
      while (kLengthBase[k] > best_len) --k;
      PutLiteralOrLength(bw, 257 + k);
      bw.Bits(best_len - kLengthBase[k], kLengthExtra[k]);
      int d = 29;
      while (kDistBase[d] > best_dist) --d;
      bw.Code(d, 5);
      bw.Bits(best_dist - kDistBase[d], kDistExtra[d]);
      for (int m = 0; m < best_len; ++m) insert(i + m);
      i += best_len;
    } else {
      PutLiteralOrLength(bw, data[i]);
      insert(i);
      ++i;
    }
  }
  PutLiteralOrLength(bw, 256);
  bw.Flush();
  uint32_t a = 1, b = 0;
  for (uint8_t v : data) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  PutU32(out, (b << 16) | a);
  return out;
}

int Paeth(int a, int b, int c) {
  const int p = a + b - c;
  const int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
  return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

// Rows with PNG filters: `filter` 0-4 for every row, or -1 to pick per row.
std::vector<uint8_t> FilterRows(const std::vector<uint8_t>& rgba, int width, int height, int filter) {
  const size_t stride = size_t(width) * 4;
  std::vector<uint8_t> out;
  out.reserve((stride + 1) * height);
  std::vector<uint8_t> row(stride), best(stride);
  for (int y = 0; y < height; ++y) {
    const uint8_t* cur = &rgba[y * stride];
    const uint8_t* up = y ? &rgba[(y - 1) * stride] : nullptr;
    long best_cost = -1;
    int best_type = 0;
    for (int type = 0; type < 5; ++type) {
      if (filter >= 0 && type != filter) continue;
      long cost = 0;
      for (size_t x = 0; x < stride; ++x) {
        const int a = x >= 4 ? cur[x - 4] : 0, b = up ? up[x] : 0, c = (x >= 4 && up) ? up[x - 4] : 0;
        int pred = 0;
        if (type == 1) pred = a;
        if (type == 2) pred = b;
        if (type == 3) pred = (a + b) / 2;
        if (type == 4) pred = Paeth(a, b, c);
        row[x] = uint8_t(cur[x] - pred);
        cost += std::abs(int(int8_t(row[x])));
      }
      if (best_cost < 0 || cost < best_cost) {
        best_cost = cost;
        best_type = type;
        best = row;
      }
    }
    out.push_back(uint8_t(best_type));
    out.insert(out.end(), best.begin(), best.end());
  }
  return out;
}

// A PNG of exactly `file_size` bytes (a tEXt chunk takes up the rest; decoders
// skip it), or nothing if it cannot be made that small.
std::vector<uint8_t> EncodePngOfSize(const std::vector<uint8_t>& rgba, int width, int height,
                                     size_t file_size) {
  constexpr size_t kPadMinimum = 12 + 8;  // chunk overhead + "Comment\0"
  for (int stored = 0; stored <= 2; ++stored) {
    for (int filter : {-1, 2, 1, 4, 0, 3}) {
      std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
      std::vector<uint8_t> ihdr;
      PutU32(ihdr, uint32_t(width));
      PutU32(ihdr, uint32_t(height));
      ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});  // 8-bit RGBA, not interlaced
      PutChunk(png, "IHDR", ihdr);
      PutChunk(png, "IDAT", ZlibCompress(FilterRows(rgba, width, height, filter), stored));
      const size_t with_end = png.size() + 12;
      if (with_end > file_size) continue;
      const size_t gap = file_size - with_end;
      if (gap != 0 && gap < kPadMinimum) continue;
      if (gap) {
        std::vector<uint8_t> text = {'C', 'o', 'm', 'm', 'e', 'n', 't', 0};
        text.resize(gap - 12, ' ');
        PutChunk(png, "tEXt", text);
      }
      PutChunk(png, "IEND", {});
      return png;
    }
  }
  return {};
}

// --- The icons and the read filter ---------------------------------------------

struct Icon {
  PadButton button;
  std::string name;   // the archive entry, or "co-op" for Media\Textures\X.png
  uint64_t offset;    // in the file the game reads
  uint32_t size;      // bytes the replacement must fill exactly
  int width, height;  // of the retail image (co-op: 0, picked from kCoopSizes)
  KeyLabel label;     // what `png` shows
  std::vector<uint8_t> png;
};

constexpr int kCoopSizes[] = {64, 48, 32};

std::mutex icons_mutex;
std::vector<Icon> menu_icons;  // in Media\Wingmen.xzp
Icon coop_icon{PadButton::kX, "co-op", 0, 0, 0, 0, {}, {}};
bool coop_known = false;
std::atomic<int> logged_menu{-1}, logged_coop{-1};

uint32_t ReadU32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// Makes `icon.png` show `label`. Holds icons_mutex.
void RenderIconLocked(Icon& icon, const KeyLabel& label) {
  icon.label = label;
  icon.png.clear();
  if (label.empty()) return;
  for (bool flat : {false, true}) {
    if (icon.name == "co-op") {
      for (int size : kCoopSizes) {
        icon.png = EncodePngOfSize(DrawKeyImage(label, size, size, flat), size, size, icon.size);
        if (!icon.png.empty()) break;
      }
    } else {
      icon.png = EncodePngOfSize(DrawKeyImage(label, icon.width, icon.height, flat), icon.width,
                                 icon.height, icon.size);
    }
    if (!icon.png.empty()) break;
  }
  if (icon.png.empty()) {
    REXLOG_WARN("[keycap] {}: no keycap fits in {} bytes; the controller icon stays", icon.name, icon.size);
    return;
  }
  if (REXCVAR_GET(aw_keycap_dump)) {
    std::error_code error;
    const auto folder = UserDataPath() / "cache" / "keycap";
    std::filesystem::create_directories(folder, error);
    std::ofstream out(folder / (icon.name == "co-op" ? std::string("coop-X.png") : icon.name),
                      std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(icon.png.data()), std::streamsize(icon.png.size()));
  }
}

// Copies the part of `icon` that [offset, offset + data.size()) covers.
void Overlay(Icon& icon, uint64_t offset, std::span<uint8_t> data) {
  const KeyLabel label = LabelFor(icon.button);
  if (!(label == icon.label)) RenderIconLocked(icon, label);
  if (icon.png.size() != icon.size) return;
  const uint64_t begin = std::max<uint64_t>(offset, icon.offset);
  const uint64_t end = std::min<uint64_t>(offset + data.size(), icon.offset + icon.size);
  if (begin >= end) return;
  std::memcpy(data.data() + (begin - offset), icon.png.data() + (begin - icon.offset), size_t(end - begin));
}

bool ControllerConnectedNow() {
  UpdateTitlePrompt();  // asks the input system; cheap
  return GamepadConnected();
}

void LogChoice(std::atomic<int>& logged, bool keycaps, const char* what) {
  if (logged.exchange(int(keycaps)) == int(keycaps)) return;
  if (keycaps) {
    REXLOG_INFO("[keycap] {}: keycaps (no controller connected)", what);
  } else {
    REXLOG_INFO("[keycap] {}: controller buttons", what);
  }
}

void ReadFilter(const rex::filesystem::Entry& entry, uint64_t offset, std::span<uint8_t> data) {
  const std::string& name = entry.name();
  if (EqualsNoCase(name, "Wingmen.xzp")) {
    const uint64_t end = offset + data.size();
    bool overlaps = false;
    for (const Icon& icon : menu_icons) {
      if (offset < icon.offset + icon.size && icon.offset < end) overlaps = true;
    }
    if (!overlaps) return;
    const bool keycaps = !ControllerConnectedNow();
    LogChoice(logged_menu, keycaps, "menu icons");
    if (!keycaps) return;
    std::lock_guard lock(icons_mutex);
    for (Icon& icon : menu_icons) Overlay(icon, offset, data);
  } else if (coop_known && EqualsNoCase(name, "X.png") && EndsWithNoCase(entry.path(), "Textures\\X.png")) {
    const bool keycaps = !ControllerConnectedNow();
    LogChoice(logged_coop, keycaps, "co-op prompt");
    if (!keycaps) return;
    std::lock_guard lock(icons_mutex);
    Overlay(coop_icon, offset, data);
  }
}

// The button icons' places in the menu archive (the copy the game reads: its
// menu text is patched, so entries can sit elsewhere than in the retail file).
void IndexMenuIcons(const std::filesystem::path& archive) {
  static constexpr std::pair<const char*, PadButton> kIcons[] = {
      {"A.png", PadButton::kA},
      {"B.png", PadButton::kB},
      {"X.png", PadButton::kX},
      {"Y.png", PadButton::kY},
      {"Start.png", PadButton::kStart},
      {"LB.png", PadButton::kLeftShoulder},
      {"RB.png", PadButton::kRightShoulder},
      {"LT.png", PadButton::kLeftTrigger},
      {"rt.png", PadButton::kRightTrigger},
  };
  std::ifstream in(archive, std::ios::binary);
  std::vector<uint8_t> header(0x16);
  if (!in.read(reinterpret_cast<char*>(header.data()), std::streamsize(header.size())) ||
      std::memcmp(header.data(), "XUIZ", 4) != 0) {
    REXLOG_WARN("[keycap] {} is not a menu archive", archive.filename().string());
    return;
  }
  const uint32_t table_size = ReadU32(&header[0x10]);
  const uint32_t count = (uint32_t(header[0x14]) << 8) | header[0x15];
  std::vector<uint8_t> table(table_size);
  if (table_size > (1u << 20) || !in.read(reinterpret_cast<char*>(table.data()), std::streamsize(table_size))) {
    return;
  }
  const uint64_t data_start = 0x16 + uint64_t(table_size);
  size_t at = 0;
  for (uint32_t i = 0; i < count && at + 9 <= table.size(); ++i) {
    const uint32_t size = ReadU32(&table[at]);
    const uint32_t offset = ReadU32(&table[at + 4]);
    const size_t name_length = table[at + 8];
    if (at + 9 + name_length * 2 > table.size()) break;
    std::string name;
    for (size_t k = 0; k < name_length; ++k) {
      const uint16_t ch = uint16_t(table[at + 9 + k * 2] << 8) | table[at + 10 + k * 2];
      name += ch < 128 ? char(ch) : '?';
    }
    at += 9 + name_length * 2;
    for (const auto& [icon_name, button] : kIcons) {
      if (name != icon_name) continue;
      uint8_t ihdr[24];
      in.clear();
      in.seekg(std::streamoff(data_start + offset));
      if (!in.read(reinterpret_cast<char*>(ihdr), sizeof(ihdr)) || ihdr[1] != 'P' || ihdr[12] != 'I') break;
      Icon icon{button, name, data_start + offset, size, int(ReadU32(&ihdr[16])), int(ReadU32(&ihdr[20])), {}, {}};
      if (icon.width > 0 && icon.height > 0 && icon.width <= 256 && icon.height <= 256) {
        menu_icons.push_back(std::move(icon));
      }
    }
  }
}

}  // namespace

void InstallKeycapPrompts() {
  auto* runtime = AegisWingApp::GetRuntime();
  auto* vfs = runtime ? runtime->file_system() : nullptr;
  if (!vfs) return;
  {
    std::ifstream font(AssetsPath() / "Media" / "ERASBD.ttf", std::ios::binary);
    font_data.assign(std::istreambuf_iterator<char>(font), std::istreambuf_iterator<char>());
  }
  IndexMenuIcons(AssetsPath() / "Media" / "Wingmen.xzp");
  std::error_code error;
  const auto coop_size = std::filesystem::file_size(AssetsPath() / "Media" / "Textures" / "X.png", error);
  if (!error && coop_size > 0 && coop_size < (1u << 20)) {
    coop_icon.size = uint32_t(coop_size);
    coop_known = true;
  }
  {
    // Made now so a problem shows in the log at start; remade if a key changes.
    std::lock_guard lock(icons_mutex);
    for (Icon& icon : menu_icons) RenderIconLocked(icon, LabelFor(icon.button));
    if (coop_known) RenderIconLocked(coop_icon, LabelFor(PadButton::kX));
  }
  vfs->SetReadFilter(ReadFilter);
  REXLOG_INFO("[keycap] ready: {} menu icons{}", menu_icons.size(), coop_known ? " and the co-op prompt" : "");
}

float DrawButtonHint(ImDrawList* draw_list, ImFont* bold_font, ImVec2 center, float scale,
                     PadButton button, ImU32 circle_color, const char* letter) {
  const KeyLabel label = GamepadConnected() ? KeyLabel{} : LabelFor(button);
  if (label.empty()) {
    draw_list->AddCircleFilled(center, 15.0f * scale, circle_color);
    const float size = 20.0f * scale;
    const ImVec2 text = bold_font->CalcTextSizeA(size, FLT_MAX, 0.0f, letter);
    draw_list->AddText(bold_font, size, ImVec2(center.x - text.x * 0.5f, center.y - text.y * 0.5f),
                       IM_COL32_WHITE, letter);
    return 0.0f;
  }
  const char* text = label.hint_text.c_str();
  const float size = 17.0f * scale;
  const ImVec2 text_size = bold_font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
  const float h = 30.0f * scale;
  const float w = std::max(h, text_size.x + 16.0f * scale);
  const float x0 = center.x - 15.0f * scale, y0 = center.y - h * 0.5f;
  const float s = scale;
  draw_list->AddRectFilled(ImVec2(x0 + 1.0f * s, y0 + 2.0f * s), ImVec2(x0 + w + 1.0f * s, y0 + h + 2.0f * s),
                           IM_COL32(0, 0, 0, 110), 7.0f * s);
  draw_list->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), IM_COL32(26, 28, 33, 255), 7.0f * s);
  draw_list->AddRectFilled(ImVec2(x0 + 1.5f * s, y0 + 1.5f * s), ImVec2(x0 + w - 1.5f * s, y0 + h - 1.5f * s),
                           IM_COL32(118, 126, 136, 255), 6.0f * s);
  const ImVec2 face0(x0 + 3.5f * s, y0 + 2.5f * s), face1(x0 + w - 3.5f * s, y0 + h - 6.0f * s);
  draw_list->AddRectFilled(face0, face1, IM_COL32(236, 239, 243, 255), 4.5f * s);
  draw_list->AddText(bold_font, size,
                     ImVec2((face0.x + face1.x - text_size.x) * 0.5f, (face0.y + face1.y - text_size.y) * 0.5f),
                     IM_COL32(26, 30, 38, 255), text);
  return (w - h) / scale;
}

float ButtonHintExtra(ImFont* bold_font, PadButton button) {
  const KeyLabel label = GamepadConnected() ? KeyLabel{} : LabelFor(button);
  if (label.empty()) return 0.0f;
  // As DrawButtonHint at scale 1 (text widths scale with the font size).
  const float text = bold_font->CalcTextSizeA(17.0f, FLT_MAX, 0.0f, label.hint_text.c_str()).x;
  return std::max(30.0f, text + 16.0f) - 30.0f;
}

}  // namespace aegis_wing
