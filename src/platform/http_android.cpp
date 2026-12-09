#include "platform/http.hpp"
#include <jni.h>
#include "platform/log.hpp"
namespace sky {
namespace {
struct Attach {
  JavaVM* vm; JNIEnv* env{nullptr}; bool attached{false};
  explicit Attach(JavaVM* v) : vm(v) {
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_EDETACHED) {
#ifdef __ANDROID__
      if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) attached = true; else env = nullptr;
#else
      if (vm->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) == JNI_OK) attached = true; else env = nullptr;
#endif
    }
  }
  ~Attach() { if (attached) vm->DetachCurrentThread(); }
};
}  // namespace

HttpResult httpGet(JavaVM* vm, std::string const& url, int timeoutMs, std::string const& extraHeader) {
  HttpResult r;
  if (!vm) { r.error = "no JavaVM"; return r; }
  Attach at(vm);
  JNIEnv* env = at.env;
  if (!env) { r.error = "attach failed"; return r; }
  env->PushLocalFrame(32);
  auto fail = [&](char const* what) {
    if (env->ExceptionCheck()) env->ExceptionClear();
    r.error = what; env->PopLocalFrame(nullptr); return r;
  };
  jclass urlC = env->FindClass("java/net/URL");
  jclass connC = env->FindClass("java/net/HttpURLConnection");
  jclass isC = env->FindClass("java/io/InputStream");
  if (!urlC || !connC || !isC) return fail("class lookup");
  jmethodID urlInit = env->GetMethodID(urlC, "<init>", "(Ljava/lang/String;)V");
  jmethodID openConn = env->GetMethodID(urlC, "openConnection", "()Ljava/net/URLConnection;");
  jmethodID setCT = env->GetMethodID(connC, "setConnectTimeout", "(I)V");
  jmethodID setRT = env->GetMethodID(connC, "setReadTimeout", "(I)V");
  jmethodID setProp = env->GetMethodID(connC, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V");
  jmethodID getCode = env->GetMethodID(connC, "getResponseCode", "()I");
  jmethodID getIn = env->GetMethodID(connC, "getInputStream", "()Ljava/io/InputStream;");
  jmethodID getErr = env->GetMethodID(connC, "getErrorStream", "()Ljava/io/InputStream;");
  jmethodID disconnect = env->GetMethodID(connC, "disconnect", "()V");
  jmethodID readM = env->GetMethodID(isC, "read", "([B)I");
  jmethodID closeM = env->GetMethodID(isC, "close", "()V");
  if (!urlInit || !openConn || !setCT || !setRT || !setProp || !getCode || !getIn || !getErr || !disconnect || !readM || !closeM) return fail("method lookup");
  jstring jurl = env->NewStringUTF(url.c_str());
  jobject urlObj = env->NewObject(urlC, urlInit, jurl);
  if (env->ExceptionCheck() || !urlObj) return fail("bad url");
  jobject conn = env->CallObjectMethod(urlObj, openConn);
  if (env->ExceptionCheck() || !conn) return fail("open failed");
  env->CallVoidMethod(conn, setCT, static_cast<jint>(timeoutMs));
  env->CallVoidMethod(conn, setRT, static_cast<jint>(timeoutMs));
  env->CallVoidMethod(conn, setProp, env->NewStringUTF("User-Agent"), env->NewStringUTF("SkyLyricsLevi/0.1 (Minecraft Bedrock mod; LRCLIB client)"));
  env->CallVoidMethod(conn, setProp, env->NewStringUTF("Accept"), env->NewStringUTF("application/json"));
  if (auto colon = extraHeader.find(':'); colon != std::string::npos && colon > 0) {   // user-configured header, applied last so it can override User-Agent
    auto trim = [](std::string v) { size_t a = v.find_first_not_of(" \t"), b = v.find_last_not_of(" \t\r\n"); return a == std::string::npos ? std::string() : v.substr(a, b - a + 1); };
    std::string name = trim(extraHeader.substr(0, colon)), value = trim(extraHeader.substr(colon + 1));
    if (!name.empty()) env->CallVoidMethod(conn, setProp, env->NewStringUTF(name.c_str()), env->NewStringUTF(value.c_str()));
  }
  if (env->ExceptionCheck()) return fail("header failed");
  jint code = env->CallIntMethod(conn, getCode);
  if (env->ExceptionCheck()) { env->ExceptionClear(); env->CallVoidMethod(conn, disconnect); env->ExceptionClear(); r.error = "network error"; env->PopLocalFrame(nullptr); return r; }
  r.status = code;
  jobject in = env->CallObjectMethod(conn, code >= 400 ? getErr : getIn);
  if (env->ExceptionCheck()) { env->ExceptionClear(); in = nullptr; }
  if (in) {
    jbyteArray buf = env->NewByteArray(8192);
    char tmp[8192];
    for (;;) {
      jint n = env->CallIntMethod(in, readM, buf);
      if (env->ExceptionCheck()) { env->ExceptionClear(); r.error = "read error"; break; }
      if (n < 0) break;
      if (n > 0) { env->GetByteArrayRegion(buf, 0, n, reinterpret_cast<jbyte*>(tmp)); r.body.append(tmp, static_cast<size_t>(n)); }
      if (r.body.size() > (8u << 20)) { r.error = "response too large"; break; }
    }
    env->CallVoidMethod(in, closeM); env->ExceptionClear();
  }
  env->CallVoidMethod(conn, disconnect); env->ExceptionClear();
  env->PopLocalFrame(nullptr);
  return r;
}
}  // namespace sky
