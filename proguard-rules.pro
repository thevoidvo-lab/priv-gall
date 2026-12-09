# SkyLyrics ProGuard Rules

# Keep native methods
-keepclasseswithmembers class * {
    native <methods>;
}

# Keep JNI bridge class
-keep class org.levimc.skylyrics.MediaBridge {
    *;
}

# Keep OkHttp
-keep class okhttp3.** { *; }
-keep interface okhttp3.** { *; }
-dontwarn okhttp3.**

# Keep Kotlin serialization
-keep class kotlinx.serialization.** { *; }

# Keep Android media classes
-keep class android.media.session.** { *; }
-keep class androidx.media.** { *; }

# Keep native library
-keep class java.lang.System {
    static void loadLibrary(java.lang.String);
}