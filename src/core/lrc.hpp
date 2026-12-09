#pragma once
// LRC parser. Handles multiple timestamps per line, [offset:], enhanced <mm:ss.xx> tags and CRLF.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>
namespace sky {
struct Word { double t{}, d{}; std::string text; };   // text keeps its trailing space; times in seconds
struct LrcLine { double t{}; std::string text; std::vector<Word> words; };   // words empty => line-synced only
struct Lyrics { std::vector<LrcLine> lines; bool synced{false}; };

inline std::string trimCopy(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
  return std::string(s.substr(a, b - a));
}
// "mm:ss", "mm:ss.xx", "mm:ss:xx" -> seconds; returns false when not a timestamp.
inline bool parseTimestamp(std::string_view s, double& out) {
  size_t colon = s.find(':');
  if (colon == std::string_view::npos || colon == 0) return false;
  for (size_t i = 0; i < colon; ++i) if (s[i] < '0' || s[i] > '9') return false;
  double minutes = std::strtod(std::string(s.substr(0, colon)).c_str(), nullptr);
  auto rest = s.substr(colon + 1);
  if (rest.empty()) return false;
  for (char c : rest) if (!((c >= '0' && c <= '9') || c == '.' || c == ':')) return false;
  std::string r(rest);
  for (auto& c : r) if (c == ':') c = '.';
  out = minutes * 60.0 + std::strtod(r.c_str(), nullptr);
  return true;
}
inline std::string stripEnhancedTags(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '<') {
      size_t e = s.find('>', i);
      double tmp;
      if (e != std::string_view::npos && parseTimestamp(s.substr(i + 1, e - i - 1), tmp)) { i = e + 1; continue; }
    }
    out.push_back(s[i++]);
  }
  return out;
}
inline Lyrics parseLrc(std::string_view src) {
  Lyrics out;
  double offsetSec = 0;
  size_t pos = 0;
  while (pos <= src.size()) {
    size_t nl = src.find('\n', pos);
    auto line = src.substr(pos, nl == std::string_view::npos ? std::string_view::npos : nl - pos);
    pos = nl == std::string_view::npos ? src.size() + 1 : nl + 1;
    std::vector<double> times;
    size_t i = 0;
    while (i < line.size() && line[i] == '[') {
      size_t close = line.find(']', i);
      if (close == std::string_view::npos) break;
      auto tag = line.substr(i + 1, close - i - 1);
      double t;
      if (parseTimestamp(tag, t)) times.push_back(t);
      else if (tag.rfind("offset:", 0) == 0) offsetSec = std::strtod(std::string(tag.substr(7)).c_str(), nullptr) / 1000.0;
      i = close + 1;
    }
    if (times.empty()) continue;
    auto text = trimCopy(stripEnhancedTags(line.substr(i)));
    for (double t : times) out.lines.push_back({t, text, {}});
  }
  if (offsetSec != 0) for (auto& l : out.lines) l.t -= offsetSec;
  std::stable_sort(out.lines.begin(), out.lines.end(), [](auto const& a, auto const& b) { return a.t < b.t; });
  out.synced = !out.lines.empty();
  return out;
}
// Index of the last line whose time <= t; -1 before the first line.
inline int currentIndex(std::vector<LrcLine> const& lines, double t) {
  int lo = 0, hi = static_cast<int>(lines.size()) - 1, ans = -1;
  while (lo <= hi) { int mid = (lo + hi) / 2; if (lines[mid].t <= t) { ans = mid; lo = mid + 1; } else hi = mid - 1; }
  return ans;
}
}  // namespace sky
