# SkyLyrics for LeviLauncher (Android)

Synced lyrics on the Minecraft HUD, built as a **Preloader native mod** (`.levipack`) for LeviLaunchroid.
It is a fresh C++ implementation of the idea behind the Java "SkyLyrics" Fabric mod (no code copied).

* **Stage 1 (this repo): 2D HUD overlay** through the launcher's `submitDrawCommands` API. No game-memory hooks, so it does not depend on the Minecraft build.
* **Stage 2 (research tools included): 3D "sky" text.** Needs engine hooks; see *3D research* below.

## Install
1. Push this folder to a GitHub repo -> Actions -> **Build** -> download artifacts `skylyrics-levipack` (mod) and `skylyrics-companion-apk` (app). Pushing a tag like `v0.1.0` also attaches both to a GitHub Release.
2. Import the `.levipack` in LeviLauncher, enable the mod, start the game.
3. Open the Mod Menu -> **SkyLyrics**: type *Song title* and *Artist*. Lyrics are searched on LRCLIB ~1.5 s after you stop typing.
4. Without the companion app: start your music and press **0:00** (restart) at the same moment. With it, nothing to press. **PLAY** pauses/resumes, **-.2s / +.2s** nudge timing (saved per song), **FIND** searches again.

Styles: *Lines* (previous/current/next with slide), *Single line*, *Karaoke* (words light up). Colors, size, position, fade, background darkness are in the menu. Settings live in `<mod root>/data/settings.json`.

## Providers (all editable in the menu)
Tried in the order of *Providers* (default `kpoe,lrclib,paxsenix`); the first that returns synced lyrics wins and its name is shown next to the artist.

| name | what | word-synced |
|---|---|---|
| `kpoe` | YouLy+ "KPoe" v2 server: `<url>/v2/lyrics/get?title&artist&duration&source=` (source order is editable) | yes |
| `lrclib` | LRCLIB search; URL editable (mirrors) | no |
| `paxsenix` | Apple Music via Paxsenix: search -> track id -> `<lyrics url>?id=` | yes |
| `custom` | any API: URL template with `{title} {artist} {album} {duration}`, answer format `lrc`, `lrclib` or `kpoe` | depends |

*Extra header* (`Name: value`) is sent with every request, for API keys or an approved User-Agent (Paxsenix restricted endpoints need one; ask the owner).
**Not built in yet:** BetterLyrics, Unison, SimpMusic, direct KuGou/NetEase/QQ/Musixmatch/Spotify routes - I have no verified API docs for them. Anything that answers with LRC text, LRCLIB JSON or KPoe JSON already works through `custom`.
Unverified against live servers (no network from the build sandbox): the KPoe/Paxsenix JSON shapes were taken from the YouLy+ extension source, and the default Paxsenix search URL is the old `api.paxsenix.biz.id` one.

## Auto song detection: SkyLyrics Companion app
Android only lets apps with *Notification access* read the media session, so a tiny companion app does it
(`companion/`, Kotlin, no dependencies). It reads title, artist, **duration and playback position** of whatever
you are playing (Spotify, YouTube Music, ...) and serves them as one JSON line every 500 ms on `127.0.0.1:43817` (this phone only).
The mod connects by itself, searches lyrics when the song changes, follows pause/seek, and no longer needs the **0:00** button.

1. Install `skylyrics-companion-apk`, open it, tap *Open notification access settings* and enable **SkyLyrics Companion**.
2. Exclude the app from battery optimization (so Android keeps it alive while you play).
3. Play music, start Minecraft with the mod. The menu toggle *Follow SkyLyrics Companion app* is on by default; the app shows "the mod is connected".

Line format (also usable by your own script, either as the socket reply or by writing `<mod root>/data/now_playing.json`):
```json
{"title":"Song","artist":"Band","duration":215.0,"position":12.3,"playing":true}
```
Typing a title/artist in the menu still works when no companion is running.

## Fonts
Drop a `.ttf` into `resources/fonts/` before building (it is packaged into the `.levipack`) or into `<mod root>/resources/fonts/` on the device.
With a TTF the mod measures text exactly (centering, word highlight). Without one it uses the default typeface and an estimated width.

## 3D research (module "SkyLyrics 3D research", off by default)
SimpleNote3D's 28 engine addresses are pinned to Minecraft 1.26.66.1. For **1.26.70**:

| tool | result |
|---|---|
| `tools/port_signatures.py` | located 17/28 functions in the 1.26.70 `libminecraftpe.so` (9 exact, 8 weaker prefix matches) and generated `src/research/sigs_1_26_70.hpp`. **`renderLevel` (the 3D hook), `fontHandle`, `cameraActor`, `matrixPop`, ... are unresolved.** |
| `tools/find_vtables.py` | Bedrock has **no RTTI names** for most classes (confirmed: `14ClientInstance` is not in the binary), so RTTI vtable lookup returns 0 slots. This tool finds vtables from the ELF relocations instead: which vtable holds a function and at which slot, or `--dump <vtable rva>`. |
| `tools/find_string_xrefs.py` | finds code that references a string. First lead: both `name_tag_depth_tested_with_backface` and `name_text_depth_tested_with_backface` are used by the function near `0xA27927C`. |
| in-game *Run signature audit* | resolves every table entry through the launcher's scanner and compares with the offline RVA; also prints the running build id. |
| in-game *Dump vtable* | writes RVAs of vtable slots by RTTI name (e.g. `14ClientInstance`, `4Font`) to `data/research_vtable_<name>.txt`, to diff slot numbers against the old build. |
| in-game *Probe hooks* | hooks up to 8 RVAs, logs call rates per second (per-frame functions show ~60/s) and the first arguments. **Can crash the game.** Refused unless the running build id equals the table's. Probes forward integer/pointer arguments only (no float args). |

Output goes to `logcat` (tag `SkyLyrics`) and `<mod root>/data/research.txt`.

Regenerate for another build: `python3 tools/port_signatures.py <old engine_signatures.hpp> <new libminecraftpe.so> src/research/sigs_<ver>.hpp --version <ver>` (needs numpy and `readelf`).

## Status / honesty notes
* Host tests (`tests/run.sh`) pass: LRC parsing, provider parsing/ordering, TTF measuring, layout, settings, and the companion socket client against a loopback server. The companion app's Kotlin sources compile against the API 34 `android.jar`; Gradle/AGP packaging is done by CI and was not run here. The Android code was only syntax-checked against the real Preloader SDK headers; **it has not been run on a device** and the Android build is done by CI.
* Draw semantics (ARGB colors, text y = baseline, `w` = 0 left / -1 right / -2 centre) were read from LeviLaunchroid's `HudOverlay.java`; the launcher adds a small black text shadow.
* Pinned SDK: `LiteLDev/preloader-android@cc08b40` (matches the exports of the launcher's `libpreloader.so`). If the launcher updates its ABI, bump `GIT_TAG` in `CMakeLists.txt`.
* LRCLIB asks clients to send a User-Agent; the mod does. Lyrics belong to their rights holders - this is a personal-use display tool.
