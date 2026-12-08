// Test runs only (aw_test_script "Shot:<name>"): the game's own picture as a
// PNG, so a test needs no screen capture from the desktop (the Steam Deck rig
// runs over SSH, where desktop capture is not allowed). The port's ImGui
// screens (Settings, High Scores) are not in it: they are drawn on top later.
#include "aegis_wing_test_capture.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <vector>

#include <rex/logging.h>
#include <rex/ui/presenter.h>

namespace aegis_wing {
namespace {

uint32_t Crc32(const uint8_t* data, size_t size, uint32_t crc = 0) {
  static uint32_t table[256] = {};
  if (!table[1]) {
    for (uint32_t n = 0; n < 256; ++n) {
      uint32_t c = n;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[n] = c;
    }
  }
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void PutBE32(std::vector<uint8_t>& out, uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) out.push_back(uint8_t(value >> shift));
}

void Chunk(std::vector<uint8_t>& png, const char type[4], const std::vector<uint8_t>& data) {
  PutBE32(png, uint32_t(data.size()));
  const size_t start = png.size();
  png.insert(png.end(), type, type + 4);
  png.insert(png.end(), data.begin(), data.end());
  PutBE32(png, Crc32(png.data() + start, png.size() - start));
}

// An RGB PNG with uncompressed (stored) deflate blocks: larger than a real
// encoder's, but needs nothing else.
std::vector<uint8_t> EncodePng(const rex::ui::RawImage& image) {
  std::vector<uint8_t> raw;
  raw.reserve(size_t(image.height) * (image.width * 3 + 1));
  for (uint32_t y = 0; y < image.height; ++y) {
    raw.push_back(0);  // filter: none
    const uint8_t* row = image.data.data() + y * image.stride;
    for (uint32_t x = 0; x < image.width; ++x) raw.insert(raw.end(), row + x * 4, row + x * 4 + 3);
  }
  std::vector<uint8_t> zlib = {0x78, 0x01};
  for (size_t at = 0; at < raw.size() || at == 0;) {
    const size_t take = std::min<size_t>(raw.size() - at, 65535);
    const bool last = at + take == raw.size();
    zlib.push_back(last ? 1 : 0);
    zlib.push_back(uint8_t(take));
    zlib.push_back(uint8_t(take >> 8));
    zlib.push_back(uint8_t(~take));
    zlib.push_back(uint8_t(~take >> 8));
    zlib.insert(zlib.end(), raw.begin() + at, raw.begin() + at + take);
    at += take;
    if (last) break;
  }
  uint32_t a = 1, b = 0;
  for (uint8_t byte : raw) {
    a = (a + byte) % 65521;
    b = (b + a) % 65521;
  }
  PutBE32(zlib, (b << 16) | a);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> header;
  PutBE32(header, image.width);
  PutBE32(header, image.height);
  header.insert(header.end(), {8, 2, 0, 0, 0});  // 8-bit RGB
  Chunk(png, "IHDR", header);
  Chunk(png, "IDAT", zlib);
  Chunk(png, "IEND", {});
  return png;
}

}  // namespace

bool SaveGuestScreenshot(rex::ui::Presenter* presenter, const std::filesystem::path& path) {
  rex::ui::RawImage image;
  if (!presenter || !presenter->CaptureGuestOutput(image) || image.width == 0 || image.height == 0 ||
      image.data.size() < size_t(image.height - 1) * image.stride + size_t(image.width) * 4) {
    REXLOG_WARN("[test-script] no picture to capture yet");
    return false;
  }
  const std::vector<uint8_t> png = EncodePng(image);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
  return static_cast<bool>(out);
}

}  // namespace aegis_wing
