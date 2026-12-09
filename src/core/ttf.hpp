#pragma once
// Minimal TrueType advance-width measurer (cmap format 4/12 + hmtx; no kerning).
// Used so the overlay can centre text and highlight words without a native measure API.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace sky {
inline void forEachCodepoint(std::string_view s, auto&& fn) {
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    uint32_t cp = 0xFFFD; size_t n = 1;
    if (c < 0x80) { cp = c; }
    else if ((c >> 5) == 6 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); n = 2; }
    else if ((c >> 4) == 14 && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); n = 3; }
    else if ((c >> 3) == 30 && i + 3 < s.size()) { cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); n = 4; }
    fn(cp); i += n;
  }
}
class TtfMetrics {
  std::vector<uint8_t> d_;
  uint32_t cmap_{}, hmtx_{};
  uint16_t unitsPerEm_{1000}, numHM_{}, numGlyphs_{};
  struct Sub { uint32_t off{}; uint16_t fmt{}; } sub_;
  uint16_t u16(size_t o) const { return o + 2 <= d_.size() ? uint16_t((d_[o] << 8) | d_[o + 1]) : 0; }
  uint32_t u32(size_t o) const { return (uint32_t(u16(o)) << 16) | u16(o + 2); }
  uint32_t table(const char* tag, uint32_t base) const {
    uint16_t n = u16(base + 4);
    for (uint16_t i = 0; i < n; ++i) {
      size_t r = base + 12 + size_t(i) * 16;
      if (r + 16 <= d_.size() && d_[r] == tag[0] && d_[r + 1] == tag[1] && d_[r + 2] == tag[2] && d_[r + 3] == tag[3]) return u32(r + 8);
    }
    return 0;
  }
  uint32_t glyph(uint32_t cp) const {
    if (!sub_.off) return 0;
    size_t o = sub_.off;
    if (sub_.fmt == 4) {
      if (cp > 0xFFFF) return 0;
      uint16_t segX2 = u16(o + 6), segs = segX2 / 2;
      size_t endC = o + 14, startC = endC + segX2 + 2, delta = startC + segX2, range = delta + segX2;
      for (uint16_t i = 0; i < segs; ++i) {
        if (cp > u16(endC + i * 2)) continue;
        uint16_t st = u16(startC + i * 2);
        if (cp < st) return 0;
        uint16_t ro = u16(range + i * 2);
        if (ro == 0) return (cp + u16(delta + i * 2)) & 0xFFFF;
        uint16_t g = u16(range + i * 2 + ro + (cp - st) * 2);
        return g ? ((g + u16(delta + i * 2)) & 0xFFFF) : 0;
      }
    } else if (sub_.fmt == 12) {
      uint32_t groups = u32(o + 12);
      for (uint32_t i = 0; i < groups; ++i) {
        size_t g = o + 16 + size_t(i) * 12;
        uint32_t s = u32(g), e = u32(g + 4);
        if (cp >= s && cp <= e) return u32(g + 8) + (cp - s);
      }
    }
    return 0;
  }
 public:
  bool load(std::vector<uint8_t> bytes) {
    d_ = std::move(bytes);
    if (d_.size() < 12) return false;
    uint32_t base = 0;
    if (d_[0] == 't' && d_[1] == 't' && d_[2] == 'c' && d_[3] == 'f') base = u32(12);
    uint32_t head = table("head", base), hhea = table("hhea", base), maxp = table("maxp", base);
    cmap_ = table("cmap", base); hmtx_ = table("hmtx", base);
    if (!head || !hhea || !maxp || !cmap_ || !hmtx_) { d_.clear(); return false; }
    unitsPerEm_ = u16(head + 18); if (!unitsPerEm_) unitsPerEm_ = 1000;
    numHM_ = u16(hhea + 34); numGlyphs_ = u16(maxp + 4);
    if (!numHM_) { d_.clear(); return false; }
    uint16_t n = u16(cmap_ + 2); int best = -1;
    for (uint16_t i = 0; i < n; ++i) {
      size_t r = cmap_ + 4 + size_t(i) * 8;
      uint16_t plat = u16(r), enc = u16(r + 2); uint32_t off = cmap_ + u32(r + 4); uint16_t fmt = u16(off);
      int score = (plat == 3 && enc == 10 && fmt == 12) ? 4 : (plat == 0 && fmt == 12) ? 3 : (plat == 3 && enc == 1 && fmt == 4) ? 2 : (plat == 0 && fmt == 4) ? 1 : 0;
      if (score > best) { best = score; sub_ = {off, fmt}; }
    }
    if (best <= 0) { d_.clear(); return false; }
    return true;
  }
  bool ok() const { return !d_.empty(); }
  float advance(uint32_t cp) const {
    uint32_t g = glyph(cp);
    if (g >= numGlyphs_) g = 0;
    size_t idx = g < numHM_ ? g : numHM_ - 1;
    return float(u16(hmtx_ + idx * 4)) / float(unitsPerEm_);
  }
  float width(std::string_view utf8, float size) const {
    float w = 0; forEachCodepoint(utf8, [&](uint32_t cp) { w += advance(cp); });
    return w * size;
  }
};
}  // namespace sky
