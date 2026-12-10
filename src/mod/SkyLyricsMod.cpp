#include "mod/SkyLyricsMod.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <pl/ModMenu.hpp>
#include "core/providers.hpp"
#include "core/view.hpp"
#include "platform/http.hpp"
#include "platform/log.hpp"
#include "research/Research3D.hpp"

namespace sky {
namespace {
namespace mm = pl::modmenu;
uint32_t parseColor(std::string_view s, uint32_t fallback) {   // "#RRGGBB" or "#AARRGGBB" (Android Color.parseColor)
  if (!s.empty() && s[0] == '#') s.remove_prefix(1);
  if (s.size() != 6 && s.size() != 8) return fallback;
  uint32_t v = 0;
  for (char c : s) {
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return fallback;
    v = (v << 4) | uint32_t(d);
  }
  return s.size() == 6 ? (0xFF000000u | v) : v;
}
std::string colorToHex(uint32_t c) { char b[16]; std::snprintf(b, sizeof b, "#%08X", c); return b; }
float toFloat(std::string_view v, float d) { try { return std::stof(std::string(v)); } catch (...) { return d; } }
int toInt(std::string_view v, int d) { try { return std::stoi(std::string(v)); } catch (...) { return d; } }
}  // namespace

SkyLyricsMod& SkyLyricsMod::instance() { static SkyLyricsMod m; return m; }
SkyLyricsMod::~SkyLyricsMod() = default;

bool SkyLyricsMod::load(pl::mod::ModContext& ctx) {
  mModId = ctx.id(); mVm = ctx.javaVm(); mRoot = ctx.modRootPath();
  mDataDir = ctx.dataDir(); mResDir = ctx.resourceDir();
  mStore = loadStore(mDataDir / "settings.json");
  mNowPlaying = std::make_unique<NowPlayingFile>(mDataDir / "now_playing.json");
  mResearch = std::make_unique<Research3D>(mModId, mDataDir);
  SKY_LOGI("loaded (data dir %s)", mDataDir.c_str());
  return true;
}

void SkyLyricsMod::loadFont() {
  std::error_code ec; auto dir = mResDir / "fonts";
  std::filesystem::path pick;
  if (!mStore.s.fontFile.empty() && std::filesystem::exists(dir / mStore.s.fontFile, ec)) pick = dir / mStore.s.fontFile;
  else if (std::filesystem::is_directory(dir, ec)) {
    std::vector<std::filesystem::path> all;
    for (auto const& e : std::filesystem::directory_iterator(dir, ec)) if (e.path().extension() == ".ttf" || e.path().extension() == ".TTF") all.push_back(e.path());
    std::sort(all.begin(), all.end()); if (!all.empty()) pick = all.front();
  }
  if (pick.empty()) { mFontId.clear(); return; }
  std::ifstream f(pick, std::ios::binary);
  std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), {});
  if (bytes.empty() || bytes.size() > (16u << 20)) return;
  if (!mTtf.load(std::vector<uint8_t>(bytes.begin(), bytes.end()))) { SKY_LOGW("font %s: unsupported cmap/hmtx; using default typeface", pick.c_str()); return; }
  if (mm::registerFont("skylyrics.font", bytes)) { mFontId = "skylyrics.font"; SKY_LOGI("font loaded: %s", pick.filename().c_str()); }
}

void SkyLyricsMod::registerUi() {
  auto const& s = mStore.s;
  mm::ModuleBuilder b(mModuleId, "SkyLyrics");
  b.description("Synced lyrics (LRCLIB) on the HUD. Type a title/artist, or let a companion write data/now_playing.json.")
   .modId(mModId).defaultEnabled(s.enabled)
   .onToggle([this](std::string_view, bool on) { { std::lock_guard l(mMutex); mStore.s.enabled = on; } saveSoon(); })
   .onConfigChanged([this](std::string_view, std::string_view k, std::string_view v) { onConfig(k, v); });
  b.config("title", "Song title", mm::ConfigType::Text, mTitle);
  b.config("artist", "Artist", mm::ConfigType::Text, mArtist);
  b.config("layout", "Style", mm::ConfigType::Radio, std::to_string(s.layout), "Lines,Single line,Karaoke");
  b.config("fontSize", "Text size", mm::ConfigType::SliderInt, std::to_string(int(s.fontSize)), "16", "90");
  b.config("anchorY", "Vertical position (%)", mm::ConfigType::SliderInt, std::to_string(int(s.anchorY * 100)), "10", "95");
  b.config("color", "Text color", mm::ConfigType::Color, colorToHex(s.color));
  b.config("litColor", "Highlight color", mm::ConfigType::Color, colorToHex(s.litColor));
  b.config("fade", "Line fade (s)", mm::ConfigType::SliderFloat, std::to_string(s.fadeSec), "0", "1.5");
  b.config("panel", "Background darkness", mm::ConfigType::SliderInt, std::to_string(s.panelAlpha), "0", "255");
  b.config("showTitle", "Show song name", mm::ConfigType::Toggle, s.showTitle ? "true" : "false");
  b.config("companion", "Follow SkyLyrics Companion app", mm::ConfigType::Toggle, s.useCompanion ? "true" : "false");
  b.config("timing", "Timing offset for this song (s)", mm::ConfigType::SliderFloat, std::to_string(mSongOffset), "-5", "5");
  // ---- API / providers (everything user-editable: public lyrics APIs change often) ----
  auto const& pc = mStore.prov;
  b.config("providers", "Providers in order (kpoe,lrclib,paxsenix,custom)", mm::ConfigType::Text, pc.order);
  b.config("kpoeUrl", "KPoe server URL", mm::ConfigType::Text, pc.kpoeUrl);
  b.config("kpoeSources", "KPoe source order", mm::ConfigType::Text, pc.kpoeSources);
  b.config("lrclibUrl", "LRCLIB server URL", mm::ConfigType::Text, pc.lrclibUrl);
  b.config("paxSearchUrl", "Paxsenix Apple search URL", mm::ConfigType::Text, pc.paxSearchUrl);
  b.config("paxLyricsUrl", "Paxsenix Apple lyrics URL", mm::ConfigType::Text, pc.paxLyricsUrl);
  b.config("customUrl", "Custom URL ({title} {artist} {album} {duration})", mm::ConfigType::Text, pc.customUrl);
  b.config("customFormat", "Custom answer format", mm::ConfigType::Radio, pc.customFormat == "kpoe" ? "2" : pc.customFormat == "lrclib" ? "1" : "0", "lrc,lrclib,kpoe");
  b.config("extraHeader", "Extra header (Name: value, e.g. API key)", mm::ConfigType::Text, pc.extraHeader);
  if (!b.registerModule()) SKY_LOGW("registerModule failed");
  auto addBtn = [&](char const* id, char const* name, char const* label) {
    bool ok = mm::ButtonBuilder(id, name).moduleId(mModuleId).modId(mModId).label(label)
      .behavior(mm::ButtonBehavior::Click).stylePreset(mm::ButtonStylePreset::Keycap)
      .onEvent([this](std::string_view bid, mm::ButtonEvent ev, float) { if (ev == mm::ButtonEvent::Click) onButton(bid); }).registerButton();
    if (!ok) SKY_LOGW("registerButton %s failed", id);
  };
  addBtn("skylyrics.play", "Lyrics play/pause", "PLAY");
  addBtn("skylyrics.restart", "Lyrics restart", "0:00");
  addBtn("skylyrics.later", "Lyrics later (-0.2s)", "-.2s");
  addBtn("skylyrics.earlier", "Lyrics earlier (+0.2s)", "+.2s");
  addBtn("skylyrics.find", "Search lyrics again", "FIND");
}
void SkyLyricsMod::unregisterUi() {
  for (auto id : {"skylyrics.play", "skylyrics.restart", "skylyrics.later", "skylyrics.earlier", "skylyrics.find"}) mm::unregisterButton(id);
  mm::unregisterModule(mModuleId);
}

bool SkyLyricsMod::enable(pl::mod::ModContext&) {
  loadFont();
  registerUi();
  if (mResearch) mResearch->registerUi();
  mStop = false; mEnabled = true;
  mTick = std::thread([this] { tickLoop(); });
  SKY_LOGI("enabled");
  return true;
}
bool SkyLyricsMod::disable(pl::mod::ModContext&) {
  mStop = true; if (mTick.joinable()) mTick.join();
  mm::submitDrawCommands(mModuleId, {});
  { std::lock_guard jl(mJobsMutex); for (auto& j : mJobs) if (j.th.joinable()) j.th.join(); mJobs.clear(); }
  if (mResearch) { mResearch->shutdown(); mResearch->unregisterUi(); }
  unregisterUi();
  { std::lock_guard l(mMutex); saveStore(mDataDir / "settings.json", mStore); }
  mEnabled = false;
  return true;
}
bool SkyLyricsMod::unload(pl::mod::ModContext& ctx) { if (mEnabled) disable(ctx); return true; }

void SkyLyricsMod::saveSoon() { std::lock_guard l(mMutex); mDirty = true; mDirtyAt = std::chrono::steady_clock::now(); }

void SkyLyricsMod::onConfig(std::string_view key, std::string_view v) {
  bool refetch = false;
  {
    std::lock_guard l(mMutex);
    auto& s = mStore.s;
    if (key == "title") { mTitle = std::string(v); refetch = true; }
    else if (key == "artist") { mArtist = std::string(v); refetch = true; }
    else if (key == "layout") s.layout = std::clamp(toInt(v, s.layout), 0, 2);
    else if (key == "fontSize") s.fontSize = std::clamp(toFloat(v, s.fontSize), 12.f, 120.f);
    else if (key == "anchorY") s.anchorY = std::clamp(toFloat(v, s.anchorY * 100) / 100.f, 0.1f, 0.95f);
    else if (key == "color") s.color = parseColor(v, s.color);
    else if (key == "litColor") s.litColor = parseColor(v, s.litColor);
    else if (key == "fade") s.fadeSec = std::clamp(toFloat(v, s.fadeSec), 0.f, 2.f);
    else if (key == "panel") s.panelAlpha = std::clamp(toInt(v, s.panelAlpha), 0, 255);
    else if (key == "showTitle") s.showTitle = v == "true" || v == "1";
    else if (key == "companion") s.useCompanion = v == "true" || v == "1";
    else if (key == "providers") mStore.prov.order = std::string(v);
    else if (key == "kpoeUrl") mStore.prov.kpoeUrl = std::string(v);
    else if (key == "kpoeSources") mStore.prov.kpoeSources = std::string(v);
    else if (key == "lrclibUrl") mStore.prov.lrclibUrl = std::string(v);
    else if (key == "paxSearchUrl") mStore.prov.paxSearchUrl = std::string(v);
    else if (key == "paxLyricsUrl") mStore.prov.paxLyricsUrl = std::string(v);
    else if (key == "customUrl") mStore.prov.customUrl = std::string(v);
    else if (key == "customFormat") mStore.prov.customFormat = v == "2" ? "kpoe" : v == "1" ? "lrclib" : "lrc";
    else if (key == "extraHeader") mStore.prov.extraHeader = std::string(v);
    else if (key == "timing") { mSongOffset = std::clamp(double(toFloat(v, float(mSongOffset))), -5.0, 5.0); if (!mTitle.empty()) mStore.offsets[songKey(mArtist, mTitle)] = mSongOffset; }
    if (refetch) { mFetchPending = !mTitle.empty(); mFetchAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500); }
    mDirty = true; mDirtyAt = std::chrono::steady_clock::now();
  }
}

void SkyLyricsMod::onButton(std::string_view id) {
  bool find = false;
  {
    std::lock_guard l(mMutex);
    auto nudge = [&](double d) { mSongOffset = std::clamp(mSongOffset + d, -10.0, 10.0); if (!mTitle.empty()) mStore.offsets[songKey(mArtist, mTitle)] = mSongOffset; mDirty = true; mDirtyAt = std::chrono::steady_clock::now(); };
    if (id == "skylyrics.play") mClock.toggle();
    else if (id == "skylyrics.restart") { mClock.seek(0); mClock.play(); }
    else if (id == "skylyrics.later") nudge(-0.2);
    else if (id == "skylyrics.earlier") nudge(+0.2);
    else if (id == "skylyrics.find") find = true;
  }
  if (find) startFetch();
}

void SkyLyricsMod::applyResult(uint64_t gen, std::optional<Lyrics> ly, Status st, std::string msg, double duration) {
  std::lock_guard l(mMutex);
  if (gen != mGen) return;   // a newer search superseded this one
  mStatus = st; mStatusMsg = std::move(msg);
  if (ly) {
    mLyrics = std::move(*ly); mDuration = duration;
    bool companionFresh = mStore.s.useCompanion && std::chrono::steady_clock::now() - mCompanionSeen < std::chrono::seconds(3);
    if (!companionFresh) { mClock.seek(0); mClock.play(); }   // manual mode: starts now, "0:00" re-syncs
  }
}

void SkyLyricsMod::startFetch() {
  std::string title, artist; double dur; uint64_t gen; ProviderCfg cfg;
  {
    std::lock_guard l(mMutex);
    if (mTitle.empty()) return;
    title = mTitle; artist = mArtist; dur = mDuration; gen = ++mGen; cfg = mStore.prov;
    mStatus = Status::Searching; mLyrics = {};
    auto it = mStore.offsets.find(songKey(mArtist, mTitle)); mSongOffset = it == mStore.offsets.end() ? 0.0 : it->second;
  }
  std::lock_guard jl(mJobsMutex);
  for (auto it = mJobs.begin(); it != mJobs.end();) { if (it->done->load()) { if (it->th.joinable()) it->th.join(); it = mJobs.erase(it); } else ++it; }
  auto done = std::make_shared<std::atomic<bool>>(false);
  JavaVM* vm = mVm;
  mJobs.push_back({std::thread([this, vm, title, artist, dur, gen, cfg, done] {
    std::string err;
    Fetch fetch = [&](std::string const& url) -> Reply {
      if (mStop) return {};
      auto r = httpGet(vm, url, 8000, cfg.extraHeader);
      if (r.status != 200 && !r.error.empty()) err = r.error;
      return {r.status, std::move(r.body)};
    };
    std::string used;
    auto pick = findLyrics({title, artist, "", dur}, cfg, fetch, &used);
    if (pick) { SKY_LOGI("lyrics from %s: %zu lines", used.c_str(), pick->lyrics.lines.size()); applyResult(gen, std::move(pick->lyrics), Status::Ready, used, pick->duration); }
    else if (!err.empty()) applyResult(gen, std::nullopt, Status::Error, err, 0);
    else applyResult(gen, std::nullopt, Status::NotFound, "", 0);
    done->store(true);
  }), done});
}

std::string SkyLyricsMod::statusText() const {
  switch (mStatus) {
    case Status::Idle: return mTitle.empty() ? "SkyLyrics: set a song in the mod menu" : "";
    case Status::Searching: return "Searching lyrics...";
    case Status::NotFound: return "No synced lyrics found";
    case Status::Error: return "Lyrics error: " + mStatusMsg;
    default: return "";
  }
}

void SkyLyricsMod::applyNowPlaying(NowPlaying const& np, bool fromCompanion) {
  bool newSong = false;
  {
    std::lock_guard l(mMutex);
    if (fromCompanion) mCompanionSeen = std::chrono::steady_clock::now();
    if (!np.title.empty() && (np.title != mTitle || np.artist != mArtist)) { mTitle = np.title; mArtist = np.artist; newSong = true; }
    if (np.duration > 0) mDuration = np.duration;
    if (np.hasPosition && (newSong || std::fabs(mClock.position() - np.position) > 0.5)) mClock.seek(np.position);
    if (np.playing) mClock.play(); else mClock.pause();
  }
  if (newSong) startFetch();
}

void SkyLyricsMod::tickLoop() {
  using namespace std::chrono;
  while (!mStop) {
    std::this_thread::sleep_for(milliseconds(33));
    auto now = steady_clock::now();
    // companion app (socket, polled every tick; non-blocking) and file bridge (every 500 ms)
    {
      bool useCompanion; { std::lock_guard l(mMutex); useCompanion = mStore.s.useCompanion; }
      if (useCompanion) { if (auto np = mCompanion.poll()) applyNowPlaying(*np, true); } else if (mCompanion.connected()) mCompanion.close();
    }
    if (mNowPlaying && now - mLastPoll > milliseconds(500)) {
      mLastPoll = now;
      if (auto np = mNowPlaying->poll()) applyNowPlaying(*np, false);
    }
    bool doFetch = false;
    {
      std::lock_guard l(mMutex);
      if (mFetchPending && now >= mFetchAt) { mFetchPending = false; doFetch = true; }
      if (mDirty && now - mDirtyAt > seconds(2)) { mDirty = false; saveStore(mDataDir / "settings.json", mStore); }
    }
    if (doFetch) startFetch();
    auto surface = mm::getHudSurfaceSize();
    std::vector<mm::DrawCommand> cmds;
    {
      std::lock_guard l(mMutex);
      TtfMeasure ttf(mTtf); ApproxMeasure approx;
      ViewInput in; in.lyrics = mLyrics.synced ? &mLyrics : nullptr;
      in.t = mClock.position() + mSongOffset; in.W = surface.width; in.H = surface.height; in.s = &mStore.s;
      in.measure = mTtf.ok() ? static_cast<Measure const*>(&ttf) : static_cast<Measure const*>(&approx);
      in.title = mTitle; in.artist = mStatus == Status::Ready && !mStatusMsg.empty() ? mArtist + " (" + mStatusMsg + ")" : mArtist; in.status = statusText(); in.playing = mClock.playing(); in.fontId = mFontId;
      for (auto& d : buildView(in)) {
        mm::DrawCommand c; c.type = static_cast<mm::DrawCommandType>(d.type); c.x = d.x; c.y = d.y; c.w = d.w; c.h = d.h;
        c.x3 = d.x3; c.y3 = d.y3; c.color = d.color; c.size = d.size; c.text = std::move(d.text); c.fontId = std::move(d.fontId);
        cmds.push_back(std::move(c));
      }
    }
    mm::submitDrawCommands(mModuleId, cmds);   // launcher de-duplicates identical lists, so idle frames are cheap
  }
}
}  // namespace sky
