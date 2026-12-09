#pragma once
#include <string>
#include <jni.h>
namespace sky {
struct HttpResult { int status{0}; std::string body; std::string error; };
// Blocking HTTPS GET through java.net.HttpURLConnection (call from a worker thread, never the render thread).
// extraHeader: optional "Name: value" (API key, approved User-Agent, ...).
HttpResult httpGet(JavaVM* vm, std::string const& url, int timeoutMs, std::string const& extraHeader = {});
}  // namespace sky
