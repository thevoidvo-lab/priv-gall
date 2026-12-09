#pragma once
#include <chrono>
namespace sky {
// Wall-clock based playback position. Not thread-safe: guard with the caller's mutex.
class Clock {
  using SC = std::chrono::steady_clock;
  double base_{0};
  bool playing_{false};
  SC::time_point since_{SC::now()};
  double elapsed() const { return std::chrono::duration<double>(SC::now() - since_).count(); }
 public:
  double position() const { return base_ + (playing_ ? elapsed() : 0.0); }
  bool playing() const { return playing_; }
  void play() { if (!playing_) { since_ = SC::now(); playing_ = true; } }
  void pause() { if (playing_) { base_ += elapsed(); playing_ = false; } }
  void seek(double s) { base_ = s < 0 ? 0 : s; since_ = SC::now(); }
  void toggle() { playing_ ? pause() : play(); }
};
}  // namespace sky
