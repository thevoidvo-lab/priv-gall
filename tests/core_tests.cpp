#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "core/lrc.hpp"
#include "core/lrclib.hpp"
#include "core/playback.hpp"
#include "core/providers.hpp"
#include "core/settings.hpp"
#include "core/ttf.hpp"
#include "core/view.hpp"
using namespace sky;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
  // LRC
  auto ly = parseLrc("[ar:Someone]\r\n[offset:500]\r\n[00:10.50]Hello <00:11.00>world\r\n[00:05.00][00:20.00]Chorus\r\n[01:02:50]Late\r\n[bad\r\n");
  CHECK(ly.synced && ly.lines.size() == 4);
  CHECK(std::fabs(ly.lines[0].t - 4.5) < 1e-6 && ly.lines[0].text == "Chorus");   // offset applied, sorted
  CHECK(ly.lines[1].text == "Hello world");                                       // enhanced tag stripped
  CHECK(std::fabs(ly.lines[3].t - 62.0) < 1e-6);                                   // mm:ss:xx = 62.50 - 0.5
  CHECK(currentIndex(ly.lines, 0) == -1 && currentIndex(ly.lines, 4.5) == 0 && currentIndex(ly.lines, 15) == 1 && currentIndex(ly.lines, 999) == 3);
  // clock
  Clock c; CHECK(!c.playing() && c.position() == 0); c.seek(12); CHECK(std::fabs(c.position() - 12) < 1e-3); c.play(); c.toggle(); CHECK(!c.playing());
  // LRCLIB pick: nulls, duration closeness
  std::string body = R"([{"trackName":"A","artistName":"X","duration":200,"syncedLyrics":null,"plainLyrics":"p"},
    {"trackName":"A","artistName":"X","duration":180,"syncedLyrics":"[00:01.00]one\n[00:02.00]two"},
    {"trackName":"A","artistName":"X","duration":201,"syncedLyrics":"[00:01.00]uno\n[00:02.00]dos"}])";
  auto p = pickBest(body, 200); CHECK(p && p->lyrics.lines[0].text == "uno");
  auto p2 = pickBest(body, 0); CHECK(p2 && p2->lyrics.lines[0].text == "one");   // first synced when duration unknown
  CHECK(!pickBest("not json", 0) && !pickBest("[]", 0) && !pickBest(R"({"syncedLyrics":null})", 0));
  CHECK(pickBest(R"({"trackName":null,"syncedLyrics":"[00:01.00]x"})", 0).has_value());
  CHECK(urlEncode("a b&c/é") == "a%20b%26c%2F%C3%A9");
  // TTF
  std::ifstream f("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), {});
  TtfMetrics tm; CHECK(tm.load(bytes));
  float wi = tm.width("i", 100), wm = tm.width("M", 100), wsp = tm.width(" ", 100);
  std::printf("DejaVu widths @100: i=%.1f M=%.1f space=%.1f 'Hello'=%.1f\n", wi, wm, wsp, tm.width("Hello", 100));
  CHECK(wi > 20 && wi < 40 && wm > 80 && wm < 105 && wsp > 25 && wsp < 40);
  CHECK(tm.width("é", 100) > 50);   // non-ASCII resolves through cmap
  // View
  Settings s; TtfMeasure meas(tm);
  Lyrics L = parseLrc("[00:01.00]first line here\n[00:05.00]second line here\n[00:09.00]third\n");
  ViewInput in; in.lyrics = &L; in.W = 1920; in.H = 1080; in.s = &s; in.measure = &meas; in.title = "T"; in.artist = "A";
  for (int mode = 0; mode < 3; ++mode) {
    s.layout = mode; in.t = 6.5;
    auto d = buildView(in);
    CHECK(!d.empty());
    for (auto& x : d) { CHECK(std::isfinite(x.x) && std::isfinite(x.y) && x.size >= 0); CHECK((x.color >> 24) <= 255); }
    std::printf("layout %d @6.5s -> %zu cmds\n", mode, d.size());
  }
  s.layout = 2; in.t = 5.0 + 1.0; auto kd = buildView(in);
  int lit = 0; for (auto& x : kd) if ((x.color & 0xFFFFFF) == (s.litColor & 0xFFFFFF) && x.text == "second") ++lit;
  CHECK(lit == 1);                                    // first word fading in (partial alpha)
  in.t = 8.0; kd = buildView(in); bool prefix = false;
  for (auto& x : kd) if (x.color == s.litColor && x.text == "second line ") prefix = true;
  CHECK(prefix);                                      // earlier words fully lit, drawn as one prefix
  in.t = 0.2; CHECK(!buildView(in).empty());          // before first line: upcoming line shown dim
  in.lyrics = nullptr; in.status = "Searching..."; CHECK(buildView(in).size() == 1);
  s.enabled = false; CHECK(buildView(in).empty()); s.enabled = true;
  in.W = 0; CHECK(buildView(in).empty());
  // dedup friendliness: same input => identical output
  in.lyrics = &L; in.W = 1920; in.t = 6.5; CHECK(buildView(in) == buildView(in));
  // settings roundtrip + corrupt file
  Store st; st.s.fontSize = 50; st.s.color = 0xFF112233; st.offsets["A - T"] = -0.75;
  CHECK(saveStore("/tmp/skl/settings.json", st));
  auto back = loadStore("/tmp/skl/settings.json");
  CHECK(back.s.fontSize == 50 && back.s.color == 0xFF112233 && std::fabs(back.offsets["A - T"] + 0.75) < 1e-9);
  { std::ofstream o("/tmp/skl/bad.json"); o << R"({"fontSize":"huge","layout":9})"; }
  auto bad = loadStore("/tmp/skl/bad.json"); CHECK(bad.s.fontSize == Settings{}.fontSize);
  { std::ofstream o("/tmp/skl/bad2.json"); o << "{{{"; } CHECK(loadStore("/tmp/skl/bad2.json").s.layout == Settings{}.layout);

  // ---- providers ----
  std::string kp = R"({"timing_mode":"Word","metadata":{"title":"T","artist":"A"},"lyrics":[
    {"timestamp":1000,"duration":2000,"main_lyric":[{"text":"Hel","timestamp":1000,"duration":400,"is_part":true},{"text":"lo","timestamp":1400,"duration":600},{"text":"world","timestamp":2000,"duration":900}],"background_lyric":[]},
    {"timestamp":4000,"duration":1500,"main_lyric":[{"text":"Bye","timestamp":4000,"duration":700},{"text":"now","timestamp":4700,"duration":800}],"background_lyric":[]}]})";
  auto kpp = parseKpoe(kp);
  CHECK(kpp && kpp->lyrics.lines.size() == 2 && kpp->lyrics.lines[0].text == "Hello world");
  CHECK(kpp->lyrics.lines[0].words.size() == 3 && kpp->lyrics.lines[0].words[0].text == "Hel" && kpp->lyrics.lines[0].words[1].text == "lo " && kpp->lyrics.lines[0].words[2].text == "world");
  CHECK(std::fabs(kpp->lyrics.lines[1].t - 4.0) < 1e-9 && std::fabs(kpp->lyrics.lines[0].words[2].d - 0.9) < 1e-9);
  CHECK(kpp->title == "T");
  auto lm = parseKpoe(R"({"timing_mode":"Line","lyrics":[{"timestamp":500,"duration":900,"main_lyric":[{"text":"one line","timestamp":500,"duration":900}]}]})");
  CHECK(lm && lm->lyrics.lines[0].words.empty() && lm->lyrics.lines[0].text == "one line");
  auto ns = parseKpoe(R"({"lyrics":[{"time":2000,"duration":1000,"text":"Hi you","syllabus":[{"time":2000,"duration":400,"text":"Hi "},{"time":2400,"duration":600,"text":"you"}]}]})");
  CHECK(ns && ns->lyrics.lines[0].words.size() == 2 && ns->lyrics.lines[0].words[0].text == "Hi ");
  CHECK(!parseKpoe("garbage") && !parseKpoe(R"({"lyrics":[]})") && !parseKpoe(R"({"lyrics":[{"timestamp":"x"}]})"));
  std::string search = R"J({"results":[
    {"name":"Song (Live)","artistName":"Band","durationInMillis":200000,"playParams":{"id":"111"}},
    {"name":"Song","artistName":"Band","albumName":"Alb","durationInMillis":201000,"playParams":{"id":"222"}},
    {"name":"Other","artistName":"Band","playParams":{"id":"333"}}]})J";
  auto hit = pickAppleHit(search, {"Song", "Band", "Alb", 200}); CHECK(hit && hit->id == "222");
  CHECK(!pickAppleHit(search, {"Nope", "Nobody", "", 0}) && !pickAppleHit("{}", {"a", "b", "", 0}));
  // order + fallback with a fake network
  std::vector<std::string> urls; ProviderCfg cfg; cfg.order = "kpoe, LRCLIB ,paxsenix";
  Fetch fake = [&](std::string const& u) -> Reply {
    urls.push_back(u);
    if (u.find("/v2/lyrics/get") != std::string::npos) return {404, ""};
    if (u.find("/api/search?track_name") != std::string::npos) return {200, R"([{"duration":200,"syncedLyrics":"[00:01.00]from lrclib"}])"};
    return {500, ""};
  };
  std::string used; auto fl = findLyrics({"Song", "Band", "", 200}, cfg, fake, &used);
  CHECK(fl && used == "lrclib" && fl->lyrics.lines[0].text == "from lrclib");
  CHECK(urls.size() == 2 && urls[0].find("https://lyricsplus.prjktla.workers.dev/v2/lyrics/get?title=Song&artist=Band&duration=200&source=") == 0);
  CHECK(urls[1].rfind("https://lrclib.net/api/search?track_name=Song&artist_name=Band", 0) == 0);
  cfg.lrclibUrl = "https://mirror.example/"; urls.clear(); findLyrics({"Song", "Band", "", 0}, cfg, fake, &used);
  CHECK(urls.size() >= 2 && urls[1].rfind("https://mirror.example/api/search?track_name=Song", 0) == 0);   // user-set base URL is honoured
  cfg.order = "paxsenix"; urls.clear();
  Fetch pax = [&](std::string const& u) -> Reply {
    urls.push_back(u);
    if (u.find("/search?q=") != std::string::npos) return {200, search};
    if (u.find("?id=222") != std::string::npos) return {200, kp};
    return {404, ""};
  };
  auto pl = findLyrics({"Song", "Band", "Alb", 200}, cfg, pax, &used);
  CHECK(pl && used == "paxsenix" && urls.size() == 2 && urls[1] == "https://lyrics.paxsenix.org/apple-music/lyrics?id=222");
  cfg.order = "custom"; cfg.customUrl = "https://x.test/l?t={title}&a={artist}&d={duration}"; cfg.customFormat = "lrc"; urls.clear();
  Fetch cu = [&](std::string const& u) -> Reply { urls.push_back(u); return {200, "[00:02.00]custom line"}; };
  auto cl = findLyrics({"A B", "C", "", 187.4}, cfg, cu, &used);
  CHECK(cl && urls[0] == "https://x.test/l?t=A%20B&a=C&d=187" && cl->lyrics.lines[0].text == "custom line");
  cfg.order = "custom,unknown"; cfg.customUrl.clear(); CHECK(!findLyrics({"a", "b", "", 0}, cfg, cu, &used));
  // karaoke with real word timing: at 1.6s "Hel" and "lo " are done, "world" not started
  { Settings ks; ks.layout = 2; ApproxMeasure am; Lyrics wl = kpp->lyrics;
    ViewInput vi; vi.lyrics = &wl; vi.W = 1920; vi.H = 1080; vi.s = &ks; vi.measure = &am; vi.t = 2.45;
    auto d = buildView(vi); bool doneLit = false, curLit = false;
    for (auto& x : d) { if (x.color == ks.litColor && x.text == "Hello ") doneLit = true; if (x.text == "world" && (x.color & 0xFFFFFF) == (ks.litColor & 0xFFFFFF)) curLit = true; }
    CHECK(doneLit && curLit); }
  std::printf(fails ? "%d FAILURES\n" : "ALL PASS\n", fails);
  return fails != 0;
}
