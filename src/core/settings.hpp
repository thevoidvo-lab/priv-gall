#pragma once
// Persistent settings + per-song timing offsets, stored as JSON in the mod data dir.
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <nlohmann/json.hpp>
#include "providers.hpp"
#include "view.hpp"
namespace sky {
struct Store { Settings s; ProviderCfg prov; std::map<std::string, double> offsets; };
inline std::string songKey(std::string const& artist, std::string const& title) { return artist + " - " + title; }
inline Store loadStore(std::filesystem::path const& file) {
  Store st;
  std::ifstream in(file); if (!in) return st;
  auto j = nlohmann::json::parse(in, nullptr, false);
  if (!j.is_object()) return st;
  try {
  auto& s = st.s;
  s.enabled = j.value("enabled", s.enabled); s.layout = std::clamp(j.value("layout", s.layout), 0, 2);
  s.fontSize = std::clamp(j.value("fontSize", s.fontSize), 12.f, 120.f);
  s.anchorY = std::clamp(j.value("anchorY", s.anchorY), 0.1f, 0.95f);
  s.color = j.value("color", s.color); s.litColor = j.value("litColor", s.litColor);
  s.fadeSec = std::clamp(j.value("fadeSec", s.fadeSec), 0.f, 2.f);
  s.panelAlpha = std::clamp(j.value("panelAlpha", s.panelAlpha), 0, 255);
  s.showTitle = j.value("showTitle", s.showTitle); s.useCompanion = j.value("useCompanion", s.useCompanion); s.fontFile = j.value("fontFile", s.fontFile);
  if (j.contains("providers") && j["providers"].is_object()) {
    auto const& pj = j["providers"]; auto& pc = st.prov;
    auto get = [&](char const* k, std::string& dst) { if (pj.contains(k) && pj[k].is_string()) dst = pj[k].get<std::string>(); };
    get("order", pc.order); get("lrclibUrl", pc.lrclibUrl); get("kpoeUrl", pc.kpoeUrl); get("kpoeSources", pc.kpoeSources);
    get("paxSearchUrl", pc.paxSearchUrl); get("paxLyricsUrl", pc.paxLyricsUrl); get("customUrl", pc.customUrl);
    get("customFormat", pc.customFormat); get("extraHeader", pc.extraHeader);
  }
  if (j.contains("offsets") && j["offsets"].is_object())
    for (auto& [k, v] : j["offsets"].items()) if (v.is_number()) st.offsets[k] = v.get<double>();
  } catch (...) { return Store{}; }  // wrong-typed field: fall back to defaults
  return st;
}
inline bool saveStore(std::filesystem::path const& file, Store const& st) {
  nlohmann::json j; auto const& s = st.s;
  j["enabled"] = s.enabled; j["layout"] = s.layout; j["fontSize"] = s.fontSize; j["anchorY"] = s.anchorY;
  j["color"] = s.color; j["litColor"] = s.litColor; j["fadeSec"] = s.fadeSec; j["panelAlpha"] = s.panelAlpha;
  j["showTitle"] = s.showTitle; j["useCompanion"] = s.useCompanion; j["fontFile"] = s.fontFile; j["offsets"] = st.offsets;
  auto const& pc = st.prov;
  j["providers"] = {{"order", pc.order}, {"lrclibUrl", pc.lrclibUrl}, {"kpoeUrl", pc.kpoeUrl}, {"kpoeSources", pc.kpoeSources},
                    {"paxSearchUrl", pc.paxSearchUrl}, {"paxLyricsUrl", pc.paxLyricsUrl}, {"customUrl", pc.customUrl},
                    {"customFormat", pc.customFormat}, {"extraHeader", pc.extraHeader}};
  std::error_code ec; std::filesystem::create_directories(file.parent_path(), ec);
  auto tmp = file; tmp += ".tmp";
  { std::ofstream out(tmp, std::ios::trunc); if (!out) return false; out << j.dump(2); if (!out) return false; }
  std::filesystem::rename(tmp, file, ec);
  return !ec;
}
}  // namespace sky
