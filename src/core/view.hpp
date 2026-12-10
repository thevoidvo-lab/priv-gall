#pragma once
// Builds the 2D overlay draw list. Pure logic (no Android / Preloader types) so it is host-testable.
// Semantics follow LeviLaunchroid's HudOverlay: ARGB colors, text y is the BASELINE, text w: 0 left, -1 right, -2 centre.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "lrc.hpp"
#include "ttf.hpp"
namespace sky {
enum DrawType : int { DText = 0, DRect = 1, DLine = 2, DRectFilled = 3, DCircle = 4, DTri = 5, DImage = 6 };
struct Draw {
  int type{DText};
  float x{}, y{}, w{}, h{}, x3{}, y3{};
  uint32_t color{};
  float size{};
  std::string text, fontId;
  bool operator==(Draw const&) const = default;
};
enum class Layout : int { Lines = 0, Single = 1, Karaoke = 2 };
struct Settings {
  bool enabled{true};
  int layout{2};               // Layout
  float fontSize{34};          // px of the current line
  float anchorY{0.80f};        // baseline of the current line, fraction of HUD height
  uint32_t color{0xFFB8B8FF};  // soft periwinkle
  uint32_t litColor{0xFFFFFFFF};
  float fadeSec{0.35f};
  int panelAlpha{0};           // 0..255 background behind the block
  bool showTitle{true};
  bool useCompanion{true};     // follow the SkyLyrics Companion app on 127.0.0.1:43817
  std::string fontFile;        // file name inside resources/fonts (optional)
};
struct Measure { virtual ~Measure() = default; virtual float width(std::string_view s, float size) const = 0; };
struct ApproxMeasure final : Measure {
  float width(std::string_view s, float size) const override { float n = 0; forEachCodepoint(s, [&](uint32_t) { n += 1; }); return n * size * 0.52f; }
};
struct TtfMeasure final : Measure {
  TtfMetrics const& m;
  explicit TtfMeasure(TtfMetrics const& mm) : m(mm) {}
  float width(std::string_view s, float size) const override { return m.width(s, size); }
};
struct ViewInput {
  Lyrics const* lyrics{};      // may be null
  double t{};                  // playback position (already includes timing offset)
  float W{}, H{};              // HUD surface size
  Settings const* s{};
  Measure const* measure{};
  std::string title, artist, status;  // status shown when there are no lyrics
  bool playing{true};
  std::string fontId;
};
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float easeOut(float x) { x = clamp01(x); float a = 1 - x; return 1 - a * a * a; }
inline uint32_t withAlpha(uint32_t argb, float a) {
  uint32_t base = argb >> 24; uint32_t na = uint32_t(std::lround(clamp01(a) * float(base)));
  return (na << 24) | (argb & 0x00FFFFFF);
}
// Split into alternating words / whitespace runs (UTF-8 safe because separators are ASCII).
inline std::vector<std::pair<std::string, bool>> tokenize(std::string const& s) {
  std::vector<std::pair<std::string, bool>> out; size_t i = 0;
  while (i < s.size()) {
    bool sp = s[i] == ' '; size_t j = i;
    while (j < s.size() && (s[j] == ' ') == sp) ++j;
    out.emplace_back(s.substr(i, j - i), !sp); i = j;
  }
  return out;
}
inline Draw textCmd(std::string text, float x, float y, float size, uint32_t color, float align, std::string const& font) {
  Draw d; d.type = DText; d.x = x; d.y = y; d.w = align; d.size = size; d.color = color; d.text = std::move(text); d.fontId = font; return d;
}
inline std::vector<Draw> buildView(ViewInput const& in) {
  std::vector<Draw> out;
  if (!in.s || !in.measure || in.W < 8 || in.H < 8 || !in.s->enabled) return out;
  auto const& s = *in.s; auto const& m = *in.measure;
  float cx = in.W / 2, baseY = in.H * s.anchorY, size = s.fontSize, gap = size * 1.5f;
  if (!in.lyrics || in.lyrics->lines.empty()) {
    if (!in.status.empty()) out.push_back(textCmd(in.status, cx, baseY, size * 0.6f, withAlpha(s.color, 0.8f), -2, in.fontId));
    return out;
  }
  auto const& L = in.lyrics->lines;
  int idx = currentIndex(L, in.t);
  float since = idx >= 0 ? float(in.t - L[idx].t) : 0.f;
  float e = s.fadeSec > 0.01f ? easeOut(since / s.fadeSec) : 1.f;
  if (idx < 0) e = 1.f;
  Layout mode = static_cast<Layout>(std::clamp(s.layout, 0, 2));
  int from = mode == Layout::Single ? idx : idx - 2, to = mode == Layout::Single ? idx : idx + 3;
  // optional panel behind the block
  if (s.panelAlpha > 0) {
    float maxW = 0;
    for (int j = std::max(from, 0); j <= std::min(to, int(L.size()) - 1); ++j) maxW = std::max(maxW, m.width(L[j].text, size));
    float pw = maxW + size * 1.6f, ph = (mode == Layout::Single ? 1.f : 3.f) * gap + size * 0.6f;
    Draw p; p.type = DRectFilled; p.x = cx - pw / 2; p.y = baseY - (mode == Layout::Single ? size : gap + size) ;
    p.w = pw; p.h = ph; p.x3 = size * 0.4f; p.color = uint32_t(std::clamp(s.panelAlpha, 0, 255)) << 24; out.push_back(p);
  }
  if (s.showTitle && !in.title.empty()) {
    std::string cap = in.artist.empty() ? in.title : in.title + " - " + in.artist;
    out.push_back(textCmd(cap, cx, baseY - (mode == Layout::Single ? size * 1.5f : gap * 2.4f), size * 0.42f, withAlpha(s.color, 0.55f), -2, in.fontId));
  }
  for (int j = from; j <= to; ++j) {
    if (j < 0 || j >= int(L.size()) || L[j].text.empty()) continue;
    float slot = mode == Layout::Single ? 0.f : float(j - idx) + (1.f - e);
    float absSlot = std::fabs(slot);
    float alpha = mode == Layout::Single ? e : clamp01(1.f - absSlot * 0.55f);
    if (idx < 0) alpha = clamp01(1.f - float(j + 1) * 0.55f);
    if (alpha <= 0.01f) continue;
    float fs = size * (1.f - 0.18f * std::min(absSlot, 1.f));
    float y = baseY + slot * gap;
    bool isCur = j == idx;
    if (mode == Layout::Karaoke && isCur) {
      float full = m.width(L[j].text, fs), left = cx - full / 2;
      out.push_back(textCmd(L[j].text, left, y, fs, withAlpha(s.color, alpha * 0.75f), 0, in.fontId));
      std::string done, cur; float frac = 0.f;
      if (!L[j].words.empty()) {                       // real per-word timing (KPoe / Apple style)
        for (auto const& w : L[j].words) {
          if (in.t >= w.t + w.d) { done += w.text; continue; }
          if (in.t >= w.t) { cur = w.text; frac = clamp01(float((in.t - w.t) / std::max(0.05, w.d))); }
          break;
        }
      } else {                                         // estimate from character counts
        double end = j + 1 < int(L.size()) ? L[j + 1].t : L[j].t + 5.0;
        float p = clamp01(float((in.t - L[j].t) / std::max(0.2, (end - L[j].t) * 0.92)));
        auto toks = tokenize(L[j].text);
        size_t totalChars = 0; forEachCodepoint(L[j].text, [&](uint32_t) { ++totalChars; });
        float target = p * float(totalChars), run = 0;
        for (auto const& [tok, isWord] : toks) {
          size_t n = 0; forEachCodepoint(tok, [&](uint32_t) { ++n; });
          if (run + float(n) <= target) { done += tok; run += float(n); continue; }
          if (isWord) { cur = tok; frac = n ? clamp01((target - run) / float(n)) : 0.f; }
          break;
        }
      }
      if (!done.empty()) out.push_back(textCmd(done, left, y, fs, withAlpha(s.litColor, alpha), 0, in.fontId));
      if (!cur.empty() && frac > 0.01f) out.push_back(textCmd(cur, left + m.width(done, fs), y, fs, withAlpha(s.litColor, alpha * frac), 0, in.fontId));
    } else {
      out.push_back(textCmd(L[j].text, cx, y, fs, withAlpha(isCur ? s.litColor : s.color, alpha), -2, in.fontId));
    }
  }
  if (!in.playing) out.push_back(textCmd("paused", cx, baseY + gap * 2.2f, size * 0.4f, withAlpha(s.color, 0.5f), -2, in.fontId));
  return out;
}
}  // namespace sky
