#pragma once
// Read-only-by-default research helpers for the 3D renderer port (disabled until the user turns the module on):
//   * signature audit   - resolves every known signature through the launcher's scanner and compares with the offline RVA
//   * vtable dump       - lists the function RVAs of a class vtable (by RTTI name) so slots can be diffed between builds
//   * probe hooks       - OPTIONAL: counts calls / calls-per-second and dumps arguments of up to 8 candidate functions,
//                         used to find per-frame render functions. Only allowed when the running build matches the table.
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace sky {
class Research3D {
 public:
  Research3D(std::string modId, std::filesystem::path dataDir);
  void registerUi();
  void unregisterUi();
  void shutdown();   // removes probes, stops the reporter thread
 private:
  void onConfig(std::string_view key, std::string_view value);
  void audit();
  void dumpVtable();
  void applyProbes();
  void removeProbes();
  void report(std::string const& line);   // logcat + data/research.txt
  std::string mModId; std::filesystem::path mDir;
  std::mutex mMutex;
  std::string mVtType{"14ClientInstance"}, mProbeList;
  int mVtSlots{128};
  bool mProbeOn{false}, mRegistered{false};
  std::atomic<bool> mReporterStop{true};
  std::thread mReporter;
};
}  // namespace sky
