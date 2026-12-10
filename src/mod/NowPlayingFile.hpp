#pragma once
// Fallback bridge for scripts: the mod follows <modRoot>/data/now_playing.json (same JSON as the companion app's socket).
#include <filesystem>
#include <optional>
#include "mod/NowPlaying.hpp"
namespace sky {
class NowPlayingFile {
  std::filesystem::path path_;
  std::filesystem::file_time_type last_{};
  bool seen_{false};
 public:
  explicit NowPlayingFile(std::filesystem::path p) : path_(std::move(p)) {}
  std::optional<NowPlaying> poll();   // only when the file changed since the last call
};
}  // namespace sky
