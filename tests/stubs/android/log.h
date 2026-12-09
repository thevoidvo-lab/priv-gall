#pragma once
// Host-only stand-in so the mod sources can be syntax-checked without the NDK.
enum { ANDROID_LOG_UNKNOWN = 0, ANDROID_LOG_DEFAULT, ANDROID_LOG_VERBOSE, ANDROID_LOG_DEBUG, ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL };
#include <cstdarg>
#include <cstdio>
inline int __android_log_print(int, const char* tag, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
inline int __android_log_print(int, const char* tag, const char* fmt, ...) {
  std::fprintf(stderr, "[%s] ", tag); va_list ap; va_start(ap, fmt); std::vfprintf(stderr, fmt, ap); va_end(ap); std::fprintf(stderr, "\n"); return 0;
}
