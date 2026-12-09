// JNI bridge for Java/C++ communication
// This file is included in native.cpp under __ANDROID__

#ifdef __ANDROID__

#include <jni.h>
#include <android/log.h>
#include <string>
#include <mutex>
#include <atomic>

namespace sl {

// Java VM reference
extern JavaVM* webVm;

// Java class/method IDs (cached)
static jclass mediaBridgeClass = nullptr;
static jmethodID getNowPlayingMethod = nullptr;
static jmethodID fetchLyricsMethod = nullptr;
static jmethodID sendMediaCommandMethod = nullptr;
static jmethodID showToastMethod = nullptr;

// Activity reference for UI operations
static jobject activityRef = nullptr;
static std::mutex activityMutex;

inline void rememberActivity(JNIEnv* env, jobject activity) {
    std::lock_guard lock(activityMutex);
    if (activityRef) env->DeleteGlobalRef(activityRef);
    activityRef = env->NewGlobalRef(activity);
    
    // Cache class and method IDs
    if (!mediaBridgeClass) {
        jclass localClass = env->FindClass("org/levimc/skylyrics/MediaBridge");
        if (localClass) {
            mediaBridgeClass = (jclass)env->NewGlobalRef(localClass);
            getNowPlayingMethod = env->GetStaticMethodID(mediaBridgeClass, "getNowPlaying", "()Ljava/lang/String;");
            fetchLyricsMethod = env->GetStaticMethodID(mediaBridgeClass, "fetchLyrics", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
            sendMediaCommandMethod = env->GetStaticMethodID(mediaBridgeClass, "sendMediaCommand", "(I)V");
            showToastMethod = env->GetStaticMethodID(mediaBridgeClass, "showToast", "(Ljava/lang/String;)V");
            env->DeleteLocalRef(localClass);
        }
    }
}

// Called from Java to update current song
extern "C" JNIEXPORT void JNICALL
Java_org_levimc_skylyrics_MediaBridge_onSongChanged(JNIEnv* env, jclass, jstring title, jstring artist, jstring albumArtUrl, jdouble duration) {
    // Parse JSON from Java and update currentSong
    // This is called when media session metadata changes
}

// Called from Java with fetched lyrics
extern "C" JNIEXPORT void JNICALL
Java_org_levimc_skylyrics_MediaBridge_onLyricsFetched(JNIEnv* env, jclass, jstring lyricsJson) {
    // Parse lyrics JSON and update currentSong.lines
}

// Send media command (play/pause/next/prev)
inline void sendMediaCommand(int command) {
    // 0=play/pause, 1=next, 2=prev
    if (!webVm) return;
    JNIEnv* env;
    if (webVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    
    std::lock_guard lock(activityMutex);
    if (mediaBridgeClass && sendMediaCommandMethod) {
        env->CallStaticVoidMethod(mediaBridgeClass, sendMediaCommandMethod, command);
    }
    webVm->DetachCurrentThread();
}

// Request lyrics fetch for current song
inline void requestLyricsFetch(std::string const& title, std::string const& artist) {
    if (!webVm) return;
    JNIEnv* env;
    if (webVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    
    std::lock_guard lock(activityMutex);
    if (mediaBridgeClass && fetchLyricsMethod) {
        jstring jTitle = env->NewStringUTF(title.c_str());
        jstring jArtist = env->NewStringUTF(artist.c_str());
        env->CallStaticObjectMethod(mediaBridgeClass, fetchLyricsMethod, jTitle, jArtist);
        env->DeleteLocalRef(jTitle);
        env->DeleteLocalRef(jArtist);
    }
    webVm->DetachCurrentThread();
}

// Show toast message
inline void showToast(std::string const& message) {
    if (!webVm) return;
    JNIEnv* env;
    if (webVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    
    std::lock_guard lock(activityMutex);
    if (mediaBridgeClass && showToastMethod) {
        jstring jMsg = env->NewStringUTF(message.c_str());
        env->CallStaticVoidMethod(mediaBridgeClass, showToastMethod, jMsg);
        env->DeleteLocalRef(jMsg);
    }
    webVm->DetachCurrentThread();
}

// Schedule web view (for editor)
extern "C" JNIEXPORT void JNICALL
Java_org_levimc_skylyrics_MediaBridge_scheduleWeb(JNIEnv* env, jclass, jint action) {
    // 1=open, 2=close
    // Handle web view for editor
}

// Get current song info from media session
inline std::string getNowPlayingJson() {
    if (!webVm) return "{}";
    JNIEnv* env;
    if (webVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return "{}";
    
    std::string result = "{}";
    std::lock_guard lock(activityMutex);
    if (mediaBridgeClass && getNowPlayingMethod) {
        jstring jResult = (jstring)env->CallStaticObjectMethod(mediaBridgeClass, getNowPlayingMethod);
        if (jResult) {
            const char* chars = env->GetStringUTFChars(jResult, nullptr);
            if (chars) {
                result = chars;
                env->ReleaseStringUTFChars(jResult, chars);
            }
            env->DeleteLocalRef(jResult);
        }
    }
    webVm->DetachCurrentThread();
    return result;
}

} // namespace sl

#endif // __ANDROID__