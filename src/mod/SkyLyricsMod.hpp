#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <pl/Mod.hpp>
#include "core/lrc.hpp"
#include "core/playback.hpp"
#include "core/settings.hpp"
#include "core/ttf.hpp"
#include "mod/NowPlayingFile.hpp"
#include "mod/NowPlayingSocket.hpp"

namespace sky {
class Research3D;
class SkyLyricsMod {
 public:
  static SkyLyricsMod& instance();
  bool load(pl::mod::ModContext& ctx);
  bool enable(pl::mod::ModContext& ctx);
  bool disable(pl::mod::ModContext& ctx);
  bool unload(pl::mod::ModContext& ctx);
  ~SkyLyricsMod();

 private:
  enum class Status { Idle, Searching, Ready, NotFound, Error };
  struct FetchJob { std::thread th; std::shared_ptr<std::atomic<bool>> done; };

  void tickLoop();
  void registerUi();
  void unregisterUi();
  void onConfig(std::string_view key, std::string_view value);
  void onButton(std::string_view id);
  void startFetch();              // caller must NOT hold mMutex
  void applyResult(uint64_t gen, std::optional<Lyrics> ly, Status st, std::string msg, double duration);
  void saveSoon();
  std::string statusText() const;  // caller holds mMutex
  void loadFont();

  std::string mModId, mModuleId{"skylyrics"};
  JavaVM* mVm{};
  std::filesystem::path mRoot, mDataDir, mResDir;
  mutable std::mutex mMutex;
  Store mStore;
  std::string mTitle, mArtist;
  double mDuration{0}, mSongOffset{0};
  Lyrics mLyrics; Status mStatus{Status::Idle}; std::string mStatusMsg;
  Clock mClock;
  uint64_t mGen{0};
  std::chrono::steady_clock::time_point mFetchAt{};   // debounce for typed title/artist
  bool mFetchPending{false};
  bool mDirty{false};
  std::chrono::steady_clock::time_point mDirtyAt{};

  TtfMetrics mTtf; std::string mFontId;
  std::unique_ptr<NowPlayingFile> mNowPlaying;
  NowPlayingSocket mCompanion;
  std::chrono::steady_clock::time_point mCompanionSeen{};   // last message from the companion app
  void applyNowPlaying(NowPlaying const& np, bool fromCompanion);
  std::chrono::steady_clock::time_point mLastPoll{};

  std::thread mTick; std::atomic<bool> mStop{false};
  std::mutex mJobsMutex;
  std::vector<FetchJob> mJobs;
  std::unique_ptr<Research3D> mResearch;
  bool mEnabled{false};
};
}  // namespace sky
