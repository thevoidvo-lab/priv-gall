#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>
namespace sky {
struct NowPlaying { std::string title, artist; double duration{0}, position{0}; bool playing{true}; bool hasPosition{false}; };
// {"title":"Song","artist":"Band","duration":215.0,"position":12.3,"playing":true}  (seconds; every field optional)
inline std::optional<NowPlaying> parseNowPlaying(std::string_view text) {
  auto j = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
  if (!j.is_object()) return std::nullopt;
  NowPlaying np;
  auto str = [&](char const* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string(); };
  auto num = [&](char const* k, double d) { return j.contains(k) && j[k].is_number() ? j[k].get<double>() : d; };
  np.title = str("title"); np.artist = str("artist"); np.duration = num("duration", 0);
  np.hasPosition = j.contains("position") && j["position"].is_number();
  np.position = num("position", 0);
  np.playing = j.contains("playing") && j["playing"].is_boolean() ? j["playing"].get<bool>() : true;
  return np;
}
}  // namespace sky
