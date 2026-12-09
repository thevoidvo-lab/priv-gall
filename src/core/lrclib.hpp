#pragma once
// LRCLIB helpers: URL building and picking the best synced result from a /api/search (array) or /api/get (object) reply.
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>
#include "lrc.hpp"
namespace sky {
inline std::string urlEncode(std::string_view s) {
  static const char* hex = "0123456789ABCDEF"; std::string o;
  for (unsigned char c : s) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') o.push_back(char(c));
    else { o.push_back('%'); o.push_back(hex[c >> 4]); o.push_back(hex[c & 15]); }
  }
  return o;
}
inline std::string searchUrl(std::string_view title, std::string_view artist) {
  std::string u = "https://lrclib.net/api/search?track_name=" + urlEncode(title);
  if (!artist.empty()) u += "&artist_name=" + urlEncode(artist);
  return u;
}
inline std::string queryUrl(std::string_view title, std::string_view artist) {
  std::string q(artist); if (!q.empty()) q += ' '; q += title;
  return "https://lrclib.net/api/search?q=" + urlEncode(q);
}
inline std::string safeStr(nlohmann::json const& o, char const* k) {
  return o.contains(k) && o[k].is_string() ? o[k].get<std::string>() : std::string();
}
struct Picked { Lyrics lyrics; std::string title, artist; double duration{}; };
inline std::optional<Picked> pickBest(std::string const& body, double wantDuration) {
  auto j = nlohmann::json::parse(body, nullptr, false);
  if (j.is_discarded()) return std::nullopt;
  nlohmann::json single = nlohmann::json::array();
  if (j.is_object()) single.push_back(j);
  auto const& arr = j.is_array() ? j : single;
  double bestScore = -1e18; std::optional<Picked> best;
  for (size_t i = 0; i < arr.size(); ++i) {
    auto const& o = arr[i];
    if (!o.is_object()) continue;
    if (!o.contains("syncedLyrics") || !o["syncedLyrics"].is_string()) continue;  // LRCLIB sends null when absent
    auto sl = o["syncedLyrics"].get<std::string>();
    if (sl.empty()) continue;
    double dur = o.contains("duration") && o["duration"].is_number() ? o["duration"].get<double>() : 0.0;
    double score = -double(i) * 0.01;
    if (wantDuration > 0 && dur > 0) score -= std::fabs(dur - wantDuration);
    if (score > bestScore) {
      auto ly = parseLrc(sl);
      if (!ly.synced) continue;
      bestScore = score;
      best = Picked{std::move(ly), safeStr(o, "trackName"), safeStr(o, "artistName"), dur};
    }
  }
  return best;
}
}  // namespace sky
