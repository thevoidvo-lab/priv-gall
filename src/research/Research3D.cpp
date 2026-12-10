#include "research/Research3D.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <utility>
#include <pl/ModMenu.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>
#include <pl/memory/Vtable.hpp>
#include "platform/log.hpp"
#include "research/sigs_1_26_70.hpp"

namespace sky {
namespace {
constexpr char kModule[] = "libminecraftpe.so";
constexpr char kModuleId[] = "skylyrics.research";

struct Region { uintptr_t lo, hi; bool r, x; uintptr_t off; };
std::vector<Region> mapsOf(char const* lib) {   // lib == nullptr => every mapping
  std::vector<Region> v; std::ifstream f("/proc/self/maps"); std::string line;
  while (std::getline(f, line)) {
    if (lib && line.find(lib) == std::string::npos) continue;
    unsigned long lo, hi, off; char perm[8];
    if (std::sscanf(line.c_str(), "%lx-%lx %7s %lx", &lo, &hi, perm, &off) == 4) v.push_back({lo, hi, perm[0] == 'r', perm[2] == 'x', off});
  }
  return v;
}
uintptr_t moduleBase() {
  uintptr_t best = 0;
  for (auto const& r : mapsOf(kModule)) if (r.off == 0 && (best == 0 || r.lo < best)) best = r.lo;
  return best;
}
bool readable(uintptr_t a, size_t n) {
  for (auto const& r : mapsOf(nullptr)) if (r.r && a >= r.lo && a + n <= r.hi) return true;
  return false;
}
std::string buildIdAt(uintptr_t base) {   // walk the in-memory ELF: PT_NOTE -> NT_GNU_BUILD_ID
  if (!base || !readable(base, 64)) return {};
  auto const* eh = reinterpret_cast<unsigned char const*>(base);
  if (std::memcmp(eh, "\x7f""ELF", 4) != 0 || eh[4] != 2) return {};
  uint64_t phoff; uint16_t phentsize, phnum;
  std::memcpy(&phoff, eh + 32, 8); std::memcpy(&phentsize, eh + 54, 2); std::memcpy(&phnum, eh + 56, 2);
  for (uint16_t i = 0; i < phnum; ++i) {
    uintptr_t ph = base + phoff + size_t(i) * phentsize;
    if (!readable(ph, 56)) return {};
    uint32_t type; uint64_t vaddr, filesz; std::memcpy(&type, (void*)ph, 4); std::memcpy(&vaddr, (void*)(ph + 16), 8); std::memcpy(&filesz, (void*)(ph + 32), 8);
    if (type != 4 || filesz > 4096 || !readable(base + vaddr, filesz)) continue;
    auto const* n = reinterpret_cast<unsigned char const*>(base + vaddr);
    for (size_t off = 0; off + 12 <= filesz;) {
      uint32_t namesz, descsz, ntype; std::memcpy(&namesz, n + off, 4); std::memcpy(&descsz, n + off + 4, 4); std::memcpy(&ntype, n + off + 8, 4);
      size_t desc = off + 12 + ((namesz + 3) & ~3u);
      if (ntype == 3 && desc + descsz <= filesz) { std::string s; char b[3]; for (uint32_t k = 0; k < descsz; ++k) { std::snprintf(b, 3, "%02x", n[desc + k]); s += b; } return s; }
      off = desc + ((descsz + 3) & ~3u);
    }
  }
  return {};
}
bool inExecutable(uintptr_t a) { for (auto const& r : mapsOf(kModule)) if (r.x && a >= r.lo && a + 4 <= r.hi) return true; return false; }

// ---- probe hooks: up to 8 independent detours generated from a template ----------------------------------------
using Fn6 = uintptr_t (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
constexpr int kMaxProbes = 8;
struct ProbeSlot { uintptr_t target{}; uintptr_t rva{}; Fn6 orig{}; std::atomic<uint64_t> calls{0}; std::atomic<int> logged{0}; bool installed{false}; };
std::array<ProbeSlot, kMaxProbes> gProbes;
uintptr_t gBase = 0;
// "vt=0x..." when p points to an object whose first word is a vtable inside libminecraftpe.so (compare with tools/find_vtables.py)
std::string vtOf(uintptr_t p) {
  if (!p || !readable(p, 8)) return "-";
  uintptr_t v = *reinterpret_cast<uintptr_t*>(p);
  if (gBase && v > gBase && v < gBase + 0x14500000) { char b[32]; std::snprintf(b, sizeof b, "vt=0x%lx", (unsigned long)(v - gBase)); return b; }
  return "-";
}
void hexdump(uintptr_t p, size_t n, std::string& out) {
  if (!p || !readable(p, n)) { out += "    <unreadable>\n"; return; }
  char b[8];
  for (size_t i = 0; i < n; i += 16) {
    char hdr[32]; std::snprintf(hdr, sizeof hdr, "    +%03zx:", i); out += hdr;
    for (size_t k = i; k < i + 16 && k < n; ++k) { std::snprintf(b, sizeof b, " %02x", reinterpret_cast<unsigned char*>(p)[k]); out += b; }
    out += "\n";
  }
}
template <int N> uintptr_t probeDetour(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5) {
  auto& s = gProbes[N];
  s.calls.fetch_add(1, std::memory_order_relaxed);
  if (s.logged.load(std::memory_order_relaxed) < 3 && s.logged.fetch_add(1) < 3) {   // first 3 calls: args + 0x60 bytes behind x0
    char b[256]; std::snprintf(b, sizeof b, "probe[%d] rva=0x%lx call#%d args x0..x5 = %lx %lx %lx %lx %lx %lx\n", N, (unsigned long)s.rva, s.logged.load(), (unsigned long)a0, (unsigned long)a1, (unsigned long)a2, (unsigned long)a3, (unsigned long)a4, (unsigned long)a5);
    std::string out = b; out += "    object class: x0 " + vtOf(a0) + ", x1 " + vtOf(a1) + ", x2 " + vtOf(a2) + "\n"; hexdump(a0, 0x60, out); SKY_LOGI("%s", out.c_str());
  }
  return s.orig(a0, a1, a2, a3, a4, a5);
}
template <int... I> constexpr std::array<Fn6, sizeof...(I)> makeDetours(std::integer_sequence<int, I...>) { return {&probeDetour<I>...}; }
constexpr auto kDetours = makeDetours(std::make_integer_sequence<int, kMaxProbes>{});
}  // namespace

Research3D::Research3D(std::string modId, std::filesystem::path dataDir) : mModId(std::move(modId)), mDir(std::move(dataDir)) {}

void Research3D::report(std::string const& line) {
  SKY_LOGI("[research] %s", line.c_str());
  std::ofstream f(mDir / "research.txt", std::ios::app); if (f) f << line << "\n";
}

void Research3D::registerUi() {
  namespace mm = pl::modmenu;
  mm::ModuleBuilder b(kModuleId, "SkyLyrics 3D research");
  b.description("Developer tools for the 3D port (signature audit, vtable dump, probe hooks). Output: logcat 'SkyLyrics' and data/research.txt. Keep OFF for normal play.")
   .modId(mModId).defaultEnabled(false)
   .onConfigChanged([this](std::string_view, std::string_view k, std::string_view v) { onConfig(k, v); });
  b.config("audit", "Run signature audit (flip to run)", mm::ConfigType::Toggle, "false");
  b.config("vt_type", "Vtable: RVA (0x13BE4468) or RTTI name (most classes have none)", mm::ConfigType::Text, mVtType);
  b.config("vt_slots", "Vtable slots to dump", mm::ConfigType::SliderInt, std::to_string(mVtSlots), "16", "400");
  b.config("vt_dump", "Dump vtable (flip to run)", mm::ConfigType::Toggle, "false");
  b.config("probe_list", "Probe RVAs (hex, comma separated, max 8)", mm::ConfigType::Text, "");
  b.config("probe_on", "Install probe hooks (RISKY - can crash)", mm::ConfigType::Toggle, "false");
  mRegistered = b.registerModule();
}
void Research3D::unregisterUi() { if (mRegistered) pl::modmenu::unregisterModule(kModuleId); mRegistered = false; }
void Research3D::shutdown() { removeProbes(); }

void Research3D::onConfig(std::string_view key, std::string_view v) {
  bool on = v == "true" || v == "1";
  if (key == "vt_type") { std::lock_guard l(mMutex); mVtType = std::string(v); }
  else if (key == "vt_slots") { try { std::lock_guard l(mMutex); mVtSlots = std::clamp(std::stoi(std::string(v)), 1, 1000); } catch (...) {} }
  else if (key == "probe_list") { std::lock_guard l(mMutex); mProbeList = std::string(v); }
  else if (key == "audit") audit();                 // any flip runs it (read-only)
  else if (key == "vt_dump") dumpVtable();          // read-only
  else if (key == "probe_on") { if (on) applyProbes(); else removeProbes(); }
}

void Research3D::audit() {
  uintptr_t base = moduleBase();
  std::string id = buildIdAt(base);
  report(std::string("== audit: running build id ") + (id.empty() ? "<unreadable>" : id) + " | table is for " + sigs::kBuild + " (" + sigs::kBuildId + ") | base=" + [&] { char b[32]; std::snprintf(b, sizeof b, "0x%lx", (unsigned long)base); return std::string(b); }());
  if (id != sigs::kBuildId) report("!! build id differs from the table: RVAs below will not match; regenerate with tools/port_signatures.py");
  int ok = 0, bad = 0;
  for (auto const& s : sigs::kTable) {
    uintptr_t a = pl::memory::resolveSignature(s.pattern, kModule);
    char b[200];
    if (!a) { std::snprintf(b, sizeof b, "%-18s NOT FOUND (expected rva 0x%lx, %s)", s.name, (unsigned long)s.rva, s.confidence); ++bad; }
    else if (a - base == s.rva) { std::snprintf(b, sizeof b, "%-18s OK       rva 0x%lx (%s)", s.name, (unsigned long)s.rva, s.confidence); ++ok; }
    else { std::snprintf(b, sizeof b, "%-18s MISMATCH found rva 0x%lx, expected 0x%lx", s.name, (unsigned long)(a - base), (unsigned long)s.rva); ++bad; }
    report(b);
  }
  report("== audit done: " + std::to_string(ok) + " ok, " + std::to_string(bad) + " problems");
}

void Research3D::dumpVtable() {
  std::string type; int slots;
  { std::lock_guard l(mMutex); type = mVtType; slots = mVtSlots; }
  uintptr_t base = moduleBase();
  if (type.rfind("0x", 0) == 0) {   // vtable given as an RVA (from tools/find_vtables.py): read the slots straight from memory
    uintptr_t rva = 0; try { rva = std::stoul(type, nullptr, 16); } catch (...) { report("bad vtable rva"); return; }
    std::ostringstream o; o << "== vtable at rva " << type << " (slot -> function rva)\n";
    for (int i = 0; i < slots; ++i) {
      uintptr_t at = base + rva + size_t(i) * 8;
      if (!readable(at, 8)) { o << i << ": <unreadable>\n"; break; }
      uintptr_t fn = *reinterpret_cast<uintptr_t*>(at); char b[48];
      if (fn > base && fn < base + 0x14500000) std::snprintf(b, sizeof b, "%3d: 0x%lx\n", i, (unsigned long)(fn - base)); else std::snprintf(b, sizeof b, "%3d: (0x%lx)\n", i, (unsigned long)fn);
      o << b;
    }
    std::ofstream f(mDir / ("research_vtable_" + type + ".txt")); if (f) f << o.str();
    report("vtable rva " + type + " dumped -> data/research_vtable_" + type + ".txt"); return;
  }
  std::ostringstream o; o << "== vtable " << type << " (rva per slot; '-' = unresolved)\n";
  int found = 0;
  for (int i = 0; i < slots; ++i) {
    uintptr_t a = pl::memory::resolveVtableFunction(type, size_t(i), kModule);
    if (a) { ++found; char b[48]; std::snprintf(b, sizeof b, "%3d: 0x%lx\n", i, (unsigned long)(a - base)); o << b; } else o << i << ": -\n";
  }
  std::ofstream f(mDir / ("research_vtable_" + type + ".txt")); if (f) f << o.str();
  report("vtable " + type + ": " + std::to_string(found) + "/" + std::to_string(slots) + " slots resolved -> data/research_vtable_" + type + ".txt");
}

void Research3D::applyProbes() {
  removeProbes();
  uintptr_t base = moduleBase(); gBase = base;
  if (buildIdAt(base) != sigs::kBuildId) { report("probe refused: running build does not match the RVA table (a wrong address would crash the game)"); return; }
  std::string list; { std::lock_guard l(mMutex); list = mProbeList; }
  std::stringstream ss(list); std::string tok; int n = 0;
  while (std::getline(ss, tok, ',') && n < kMaxProbes) {
    tok.erase(std::remove_if(tok.begin(), tok.end(), [](unsigned char c) { return std::isspace(c); }), tok.end());
    if (tok.empty()) continue;
    uintptr_t rva = 0; try { rva = std::stoul(tok, nullptr, 16); } catch (...) { report("bad rva '" + tok + "'"); continue; }
    uintptr_t addr = base + rva;
    if (rva % 4 != 0 || !inExecutable(addr)) { report("rejected rva " + tok + " (not 4-aligned or outside executable code)"); continue; }
    auto& s = gProbes[n]; s.target = addr; s.rva = rva; s.calls = 0; s.logged = 0; s.orig = nullptr;
    int rc = pl::memory::hook(reinterpret_cast<pl::memory::FuncPtr>(addr), reinterpret_cast<pl::memory::FuncPtr>(kDetours[n]), reinterpret_cast<pl::memory::FuncPtr*>(&s.orig));
    s.installed = rc == 0 && s.orig;
    report(std::string("probe[") + std::to_string(n) + "] rva 0x" + tok + (s.installed ? " installed" : " FAILED"));
    ++n;
  }
  if (n == 0) return;
  mProbeOn = true; mReporterStop = false;
  mReporter = std::thread([this] {
    std::array<uint64_t, kMaxProbes> last{};
    while (!mReporterStop) {
      for (int i = 0; i < 20 && !mReporterStop; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
      std::string line = "probe rates/s:";
      bool any = false;
      for (int i = 0; i < kMaxProbes; ++i) if (gProbes[i].installed) {
        uint64_t c = gProbes[i].calls.load(); char b[64]; std::snprintf(b, sizeof b, " [%d]0x%lx=%llu", i, (unsigned long)gProbes[i].rva, (unsigned long long)(c - last[i]));
        line += b; last[i] = c; any = true;
      }
      if (any) report(line);
    }
  });
}

void Research3D::removeProbes() {
  mReporterStop = true; if (mReporter.joinable()) mReporter.join();
  for (auto& s : gProbes) if (s.installed) {
    pl::memory::unhook(reinterpret_cast<pl::memory::FuncPtr>(s.target), reinterpret_cast<pl::memory::FuncPtr>(kDetours[&s - gProbes.data()]));
    s.installed = false;
  }
  mProbeOn = false;
}
}  // namespace sky
