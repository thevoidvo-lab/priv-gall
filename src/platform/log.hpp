#pragma once
#include <android/log.h>
#include <cstdarg>
#include <cstdio>
namespace sky {
inline void slog(int prio, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
inline void slog(int prio, const char* fmt, ...) {
  char buf[1024]; va_list ap; va_start(ap, fmt); std::vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  __android_log_print(prio, "SkyLyrics", "%s", buf);
}
}  // namespace sky
#define SKY_LOGI(...) ::sky::slog(ANDROID_LOG_INFO, __VA_ARGS__)
#define SKY_LOGW(...) ::sky::slog(ANDROID_LOG_WARN, __VA_ARGS__)
#define SKY_LOGE(...) ::sky::slog(ANDROID_LOG_ERROR, __VA_ARGS__)
