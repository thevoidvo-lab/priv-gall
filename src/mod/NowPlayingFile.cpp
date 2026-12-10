#include "mod/NowPlayingFile.hpp"
#include <fstream>
#include <iterator>
namespace sky {
std::optional<NowPlaying> NowPlayingFile::poll() {
  std::error_code ec;
  auto t = std::filesystem::last_write_time(path_, ec);
  if (ec) { seen_ = false; return std::nullopt; }
  if (seen_ && t == last_) return std::nullopt;
  std::ifstream in(path_);
  if (!in) return std::nullopt;
  std::string text((std::istreambuf_iterator<char>(in)), {});
  auto np = parseNowPlaying(text);
  if (!np) return std::nullopt;   // half-written file: retry on the next poll
  seen_ = true; last_ = t;
  return np;
}
}  // namespace sky
