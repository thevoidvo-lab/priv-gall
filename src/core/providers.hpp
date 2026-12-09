#pragma once
// Lyrics providers. Every URL / header / order below is user-configurable (menu -> SkyLyrics -> "Providers"),
// because public lyrics APIs move around. The network layer is injected (Fetch) so everything here is host-testable.
//   lrclib    - LRCLIB search (line-synced)
//   kpoe      - "KPoe" v2 servers used by YouLy+ (/v2/lyrics/get; word-synced when available; ordered sources)
//   paxsenix  - Apple Music lyrics through Paxsenix: search -> track id -> lyrics (word-synced)
//   custom    - any endpoint: URL template with {title} {artist} {album} {duration}, answer format lrc | lrclib | kpoe
#include <algorithm>
#include <cctype>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "lrclib.hpp"

namespace sky {
struct Query { std::string title, artist, album; double duration{0}; };
struct ProviderCfg {
  std::string order{"kpoe,lrclib,paxsenix"};
  std::string lrclibUrl{"https://lrclib.net"};
  std::string kpoeUrl{"https://lyricsplus.prjktla.workers.dev"};
  std::string kpoeSources{"apple,lyricsplus,musixmatch,spotify,musixmatch-word"};
  std::string paxSearchUrl{"https://api.paxsenix.biz.id/apple-music/search"};
  std::string paxLyricsUrl{"https://lyrics.paxsenix.org/apple-music/lyrics"};
  std::string customUrl;                 // e.g. https://my.server/lyrics?title={title}&artist={artist}
  std::string customFormat{"lrc"};       // lrc | lrclib | kpoe
  std::string extraHeader;               // "Name: value" sent with every request (API keys, approved User-Agent, ...)
};
struct Reply { int status{0}; std::string body; };
using Fetch = std::function<Reply(std::string const& url)>;

inline std::string trimSlash(std::string s) { while (!s.empty() && s.back() == '/') s.pop_back(); return s; }
inline std::string lower(std::string s) { for (auto& c : s) c = char(std::tolower((unsigned char)c)); return s; }
inline std::string fmtDuration(double d) { std::ostringstream o; o << long(d + 0.5); return o.str(); }
inline std::vector<std::string> splitList(std::string const& s) {
  std::vector<std::string> out; std::stringstream ss(s); std::string t;
  while (std::getline(ss, t, ',')) { t = trimCopy(t); if (!t.empty()) out.push_back(lower(t)); }
  return out;
}
inline std::string fillTemplate(std::string t, Query const& q) {
  auto rep = [&](std::string const& k, std::string const& v) { for (size_t p = 0; (p = t.find(k, p)) != std::string::npos; p += v.size()) t.replace(p, k.size(), v); };
  rep("{title}", urlEncode(q.title)); rep("{artist}", urlEncode(q.artist)); rep("{album}", urlEncode(q.album)); rep("{duration}", fmtDuration(q.duration));
  return t;
}
namespace detail {
inline double numOf(nlohmann::json const& o, char const* k, double d = 0) { return o.contains(k) && o[k].is_number() ? o[k].get<double>() : d; }
inline bool boolOf(nlohmann::json const& o, char const* k) { return o.contains(k) && o[k].is_boolean() && o[k].get<bool>(); }
}  // namespace detail

// KPoe / Apple style: {"timing_mode":"Word|Line","lyrics":[{"timestamp":ms,"duration":ms,"main_lyric":[{"text","timestamp","duration","is_part"}]}]}
// Also tolerates {"time","text","syllabus":[{"time","duration","text"}]}. All times in milliseconds.
inline std::optional<Picked> parseKpoe(std::string const& body) {
  using detail::numOf; using detail::boolOf;
  auto j = nlohmann::json::parse(body, nullptr, false);
  if (j.is_discarded()) return std::nullopt;
  nlohmann::json const* arr = nullptr;
  if (j.is_object() && j.contains("lyrics") && j["lyrics"].is_array()) arr = &j["lyrics"];
  else if (j.is_array()) arr = &j;
  if (!arr || arr->empty()) return std::nullopt;
  bool lineMode = j.is_object() && j.contains("timing_mode") && j["timing_mode"].is_string() && lower(j["timing_mode"].get<std::string>()) == "line";
  Picked p;
  for (auto const& item : *arr) {
    if (!item.is_object()) continue;
    LrcLine line; line.t = (item.contains("timestamp") ? numOf(item, "timestamp") : numOf(item, "time")) / 1000.0;
    nlohmann::json const* syl = nullptr; bool nativeSyllabus = false;
    if (item.contains("main_lyric") && item["main_lyric"].is_array()) syl = &item["main_lyric"];
    else if (item.contains("syllabus") && item["syllabus"].is_array()) { syl = &item["syllabus"]; nativeSyllabus = true; }
    if (syl) for (size_t i = 0; i < syl->size(); ++i) {
      auto const& s = (*syl)[i]; if (!s.is_object() || !s.contains("text") || !s["text"].is_string()) continue;
      Word w; w.text = s["text"].get<std::string>();
      w.t = (s.contains("timestamp") ? numOf(s, "timestamp") : numOf(s, "time")) / 1000.0; w.d = numOf(s, "duration") / 1000.0;
      bool last = i + 1 == syl->size();
      if (!nativeSyllabus && !last && !boolOf(s, "is_part")) w.text += " ";   // main_lyric words carry no spacing
      line.words.push_back(std::move(w));
    }
    if (item.contains("text") && item["text"].is_string()) line.text = trimCopy(item["text"].get<std::string>());
    else { std::string t; for (auto const& w : line.words) t += w.text; line.text = trimCopy(t); }
    if (lineMode) line.words.clear();            // one big "word" per line would fade in instead of sweeping
    if (!line.words.empty()) {                   // keep prefix/measure maths consistent: last word has no trailing space
      auto& lw = line.words.back().text; while (!lw.empty() && lw.back() == ' ') lw.pop_back();
      std::string joined; for (auto const& w : line.words) joined += w.text;
      if (joined != line.text) line.words.clear();   // text and words disagree: fall back to estimated karaoke
    }
    p.lyrics.lines.push_back(std::move(line));
  }
  if (std::none_of(p.lyrics.lines.begin(), p.lyrics.lines.end(), [](auto const& l) { return !l.text.empty(); })) return std::nullopt;   // empty-text lines alone are gaps, not lyrics
  std::stable_sort(p.lyrics.lines.begin(), p.lyrics.lines.end(), [](auto const& a, auto const& b) { return a.t < b.t; });
  p.lyrics.synced = true;
  if (j.is_object() && j.contains("metadata") && j["metadata"].is_object()) {
    auto const& m = j["metadata"];
    p.title = safeStr(m, "title"); p.artist = safeStr(m, "artist");
  }
  return p;
}

struct AppleHit { std::string id; double score{0}; };
// Port of YouLy+'s match scoring: both title and artist must overlap; bonuses for exact match, album and duration.
inline std::optional<AppleHit> pickAppleHit(std::string const& body, Query const& q) {
  auto j = nlohmann::json::parse(body, nullptr, false);
  if (j.is_discarded() || !j.is_object() || !j.contains("results") || !j["results"].is_array()) return std::nullopt;
  std::optional<AppleHit> best; auto qn = lower(trimCopy(q.title)), qa = lower(trimCopy(q.artist)), qb = lower(trimCopy(q.album));
  for (auto const& t : j["results"]) {
    if (!t.is_object()) continue;
    auto tn = lower(trimCopy(safeStr(t, "name"))), ta = lower(trimCopy(safeStr(t, "artistName"))), tb = lower(trimCopy(safeStr(t, "albumName")));
    if (tn.find(qn) == std::string::npos || ta.find(qa) == std::string::npos) continue;
    double s = (tn == qn ? 10 : 5) + (ta == qa ? 8 : 4);
    if (!qb.empty() && tb.find(qb) != std::string::npos) s += 5;
    if (q.duration > 0 && std::fabs(detail::numOf(t, "durationInMillis") / 1000.0 - q.duration) <= 5) s += 3;
    for (char const* kw : {"remix", "mixed", "live", "acoustic", "extended", "edit", "version"})
      if (tn.find(kw) != std::string::npos && qn.find(kw) == std::string::npos) { s -= 4; break; }
    if (safeStr(t, "contentRating") == "explicit") s += 1;
    std::string id = t.contains("playParams") && t["playParams"].is_object() ? safeStr(t["playParams"], "id") : "";
    if (id.empty() && t.contains("playParams") && t["playParams"].is_object() && t["playParams"].contains("id") && t["playParams"]["id"].is_number()) id = std::to_string(t["playParams"]["id"].get<long long>());
    if (id.empty() || s <= 0) continue;
    if (!best || s > best->score) best = AppleHit{id, s};
  }
  return best;
}

inline std::optional<Picked> runProvider(std::string const& name, Query const& q, ProviderCfg const& c, Fetch const& fetch) {
  if (name == "lrclib") {
    auto base = trimSlash(c.lrclibUrl);
    for (auto url : {base + searchUrl(q.title, q.artist).substr(std::string("https://lrclib.net").size()), base + queryUrl(q.title, q.artist).substr(std::string("https://lrclib.net").size())}) {
      auto r = fetch(url);
      if (r.status == 200) if (auto p = pickBest(r.body, q.duration)) return p;
    }
    return std::nullopt;
  }
  if (name == "kpoe") {
    std::string url = trimSlash(c.kpoeUrl) + "/v2/lyrics/get?title=" + urlEncode(q.title) + "&artist=" + urlEncode(q.artist);
    if (!q.album.empty()) url += "&album=" + urlEncode(q.album);
    if (q.duration > 0) url += "&duration=" + fmtDuration(q.duration);
    if (!c.kpoeSources.empty()) url += "&source=" + urlEncode(c.kpoeSources);
    auto r = fetch(url); return r.status == 200 ? parseKpoe(r.body) : std::nullopt;
  }
  if (name == "paxsenix") {
    auto r = fetch(c.paxSearchUrl + (c.paxSearchUrl.find('?') == std::string::npos ? "?q=" : "&q=") + urlEncode(q.title + " " + q.artist));
    if (r.status != 200) return std::nullopt;
    auto hit = pickAppleHit(r.body, q); if (!hit) return std::nullopt;
    auto l = fetch(c.paxLyricsUrl + (c.paxLyricsUrl.find('?') == std::string::npos ? "?id=" : "&id=") + urlEncode(hit->id));
    return l.status == 200 ? parseKpoe(l.body) : std::nullopt;
  }
  if (name == "custom") {
    if (c.customUrl.empty()) return std::nullopt;
    auto r = fetch(fillTemplate(c.customUrl, q)); if (r.status != 200) return std::nullopt;
    auto f = lower(c.customFormat);
    if (f == "kpoe") return parseKpoe(r.body);
    if (f == "lrclib") return pickBest(r.body, q.duration);
    Picked p; p.lyrics = parseLrc(r.body); if (!p.lyrics.synced) return std::nullopt; return p;
  }
  return std::nullopt;
}
// Tries providers in the configured order; `used` receives the winner's name.
inline std::optional<Picked> findLyrics(Query const& q, ProviderCfg const& c, Fetch const& fetch, std::string* used = nullptr) {
  for (auto const& name : splitList(c.order)) if (auto p = runProvider(name, q, c, fetch)) { if (used) *used = name; return p; }
  return std::nullopt;
}
}  // namespace sky
