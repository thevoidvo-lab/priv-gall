#pragma once
// Client for the SkyLyrics Companion app: it listens on 127.0.0.1:<port> and pushes one JSON line (see NowPlaying.hpp)
// every ~500 ms. poll() never blocks for long: it reconnects every 2 s and returns the newest complete message, if any.
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include "mod/NowPlaying.hpp"
namespace sky {
class NowPlayingSocket {
 public:
  explicit NowPlayingSocket(uint16_t port = 43817) : port_(port) {}
  ~NowPlayingSocket() { close(); }
  NowPlayingSocket(NowPlayingSocket const&) = delete;
  NowPlayingSocket& operator=(NowPlayingSocket const&) = delete;
  std::optional<NowPlaying> poll();
  bool connected() const { return fd_ >= 0; }
  void close();
 private:
  bool tryConnect();
  uint16_t port_;
  int fd_{-1};
  std::string buf_;
  std::chrono::steady_clock::time_point nextTry_{};
};
}  // namespace sky
