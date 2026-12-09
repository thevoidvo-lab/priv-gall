package org.levimc.skylyrics;

import android.app.Activity;
import android.content.Context;
import android.media.MediaMetadata;
import android.media.session.MediaController;
import android.media.session.MediaSessionManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import androidx.annotation.RequiresApi;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.IOException;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import okhttp3.Call;
import okhttp3.Callback;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;

public class MediaBridge {
    private static final String TAG = "SkyLyrics-MediaBridge";
    private static final String LRCLIB_API = "https://lrclib.net/api/search";
    private static final String NETEASE_API = "http://music.163.com/api/search/get";
    
    private static MediaBridge instance;
    private static Activity activity;
    private static MediaController mediaController;
    private static MediaSessionManager sessionManager;
    private static OkHttpClient httpClient;
    private static ExecutorService executor;
    private static Handler mainHandler;
    
    // Native callbacks
    private static native void onSongChanged(String title, String artist, String albumArtUrl, double duration);
    private static native void onLyricsFetched(String lyricsJson);
    private static native void onPlaybackStateChanged(int state);
    private static native void scheduleWeb(int action);

    static {
        System.loadLibrary("skylyrics");
    }

    private MediaBridge() {
        httpClient = new OkHttpClient();
        executor = Executors.newSingleThreadExecutor();
        mainHandler = new Handler(Looper.getMainLooper());
    }

    public static synchronized MediaBridge getInstance(Activity act) {
        if (instance == null) {
            instance = new MediaBridge();
        }
        activity = act;
        return instance;
    }

    public void initialize() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
            sessionManager = (MediaSessionManager) activity.getSystemService(Context.MEDIA_SESSION_SERVICE);
            // Request media controller for the active session
            // Note: Requires MEDIA_CONTENT_CONTROL permission or user grant
            requestMediaController();
        }
    }

    @RequiresApi(api = Build.VERSION_CODES.LOLLIPOP)
    private void requestMediaController() {
        // On Android 10+, we can use MediaControllerCompat
        // For simplicity, we'll poll for active session
        executor.execute(() -> {
            try {
                Thread.sleep(1000);
            } catch (InterruptedException ignored) {}
            mainHandler.post(this::pollMediaSession);
        });
    }

    @RequiresApi(api = Build.VERSION_CODES.LOLLIPOP)
    private void pollMediaSession() {
        if (sessionManager == null) return;
        
        try {
            var sessions = sessionManager.getActiveSessions(null);
            if (sessions != null && !sessions.isEmpty()) {
                MediaController controller = sessions.get(0);
                if (controller != mediaController) {
                    mediaController = controller;
                    registerCallback(controller);
                }
            }
        } catch (SecurityException e) {
            Log.w(TAG, "No permission to access media sessions", e);
        }
        
        // Poll again in 5 seconds
        mainHandler.postDelayed(this::pollMediaSession, 5000);
    }

    @RequiresApi(api = Build.VERSION_CODES.LOLLIPOP)
    private void registerCallback(MediaController controller) {
        controller.registerCallback(new MediaController.Callback() {
            @Override
            public void onMetadataChanged(MediaMetadata metadata) {
                if (metadata == null) return;
                
                String title = metadata.getString(MediaMetadata.METADATA_KEY_TITLE);
                String artist = metadata.getString(MediaMetadata.METADATA_KEY_ARTIST);
                String albumArt = metadata.getString(MediaMetadata.METADATA_KEY_ALBUM_ART_URI);
                long duration = metadata.getLong(MediaMetadata.METADATA_KEY_DURATION);
                
                if (title != null && artist != null) {
                    mainHandler.post(() -> {
                        onSongChanged(title, artist, albumArt != null ? albumArt : "", duration / 1000.0);
                        fetchLyrics(title, artist);
                    });
                }
            }

            @Override
            public void onPlaybackStateChanged(android.media.session.PlaybackState state) {
                if (state != null) {
                    onPlaybackStateChanged(state.getState());
                }
            }
        }, null);
    }

    public static String getNowPlaying() {
        if (mediaController == null) return "{}";
        
        try {
            MediaMetadata metadata = mediaController.getMetadata();
            if (metadata == null) return "{}";
            
            JSONObject json = new JSONObject();
            json.put("title", metadata.getString(MediaMetadata.METADATA_KEY_TITLE) != null ? metadata.getString(MediaMetadata.METADATA_KEY_TITLE) : "");
            json.put("artist", metadata.getString(MediaMetadata.METADATA_KEY_ARTIST) != null ? metadata.getString(MediaMetadata.METADATA_KEY_ARTIST) : "");
            json.put("albumArtUrl", metadata.getString(MediaMetadata.METADATA_KEY_ALBUM_ART_URI) != null ? metadata.getString(MediaMetadata.METADATA_KEY_ALBUM_ART_URI) : "");
            json.put("duration", metadata.getLong(MediaMetadata.METADATA_KEY_DURATION) / 1000.0);
            json.put("position", mediaController.getPlaybackState() != null ? mediaController.getPlaybackState().getPosition() / 1000.0 : 0);
            json.put("playing", mediaController.getPlaybackState() != null && mediaController.getPlaybackState().getState() == android.media.session.PlaybackState.STATE_PLAYING);
            
            return json.toString();
        } catch (Exception e) {
            Log.e(TAG, "Error getting now playing", e);
            return "{}";
        }
    }

    public static void sendMediaCommand(int command) {
        if (mediaController == null) return;
        
        try {
            switch (command) {
                case 0: // Play/Pause
                    var state = mediaController.getPlaybackState();
                    if (state != null && state.getState() == android.media.session.PlaybackState.STATE_PLAYING) {
                        mediaController.getTransportControls().pause();
                    } else {
                        mediaController.getTransportControls().play();
                    }
                    break;
                case 1: // Next
                    mediaController.getTransportControls().skipToNext();
                    break;
                case 2: // Previous
                    mediaController.getTransportControls().skipToPrevious();
                    break;
            }
        } catch (Exception e) {
            Log.e(TAG, "Error sending media command", e);
        }
    }

    public static void fetchLyrics(String title, String artist) {
        executor.execute(() -> {
            // Try LRCLIB first
            String lyrics = searchLRCLIB(title, artist);
            if (lyrics != null && !lyrics.isEmpty()) {
                mainHandler.post(() -> onLyricsFetched(lyrics));
                return;
            }
            
            // Fallback to NetEase
            lyrics = searchNetEase(title, artist);
            if (lyrics != null && !lyrics.isEmpty()) {
                mainHandler.post(() -> onLyricsFetched(lyrics));
            }
        });
    }

    private static String searchLRCLIB(String title, String artist) {
        try {
            String query = URLEncoder.encode(title, StandardCharsets.UTF_8) + "+" + URLEncoder.encode(artist, StandardCharsets.UTF_8);
            String url = LRCLIB_API + "?q=" + query;
            
            Request request = new Request.Builder()
                .url(url)
                .header("User-Agent", "SkyLyrics/1.0")
                .build();
            
            Response response = httpClient.newCall(request).execute();
            if (!response.isSuccessful()) return null;
            
            String body = response.body().string();
            JSONArray results = new JSONArray(body);
            
            if (results.length() > 0) {
                JSONObject best = results.getJSONObject(0);
                String syncedLyrics = best.optString("syncedLyrics", "");
                if (!syncedLyrics.isEmpty()) {
                    return formatLyricsResponse(title, artist, syncedLyrics, best.optDouble("duration", 0));
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "LRCLIB search failed", e);
        }
        return null;
    }

    private static String searchNetEase(String title, String artist) {
        try {
            String query = URLEncoder.encode(title + " " + artist, StandardCharsets.UTF_8);
            String url = NETEASE_API + "?s=" + query + "&type=1&limit=1";
            
            Request request = new Request.Builder()
                .url(url)
                .header("User-Agent", "Mozilla/5.0")
                .header("Referer", "http://music.163.com")
                .build();
            
            Response response = httpClient.newCall(request).execute();
            if (!response.isSuccessful()) return null;
            
            String body = response.body().string();
            JSONObject json = new JSONObject(body);
            JSONObject result = json.optJSONObject("result");
            if (result == null) return null;
            
            JSONArray songs = result.optJSONArray("songs");
            if (songs == null || songs.length() == 0) return null;
            
            JSONObject song = songs.getJSONObject(0);
            long songId = song.optLong("id", 0);
            if (songId == 0) return null;
            
            // Fetch lyrics by song ID
            return fetchNetEaseLyrics(songId, title, artist);
        } catch (Exception e) {
            Log.w(TAG, "NetEase search failed", e);
        }
        return null;
    }

    private static String fetchNetEaseLyrics(long songId, String title, String artist) {
        try {
            String url = "http://music.163.com/api/song/lyric?id=" + songId + "&lv=1&kv=1&tv=-1";
            
            Request request = new Request.Builder()
                .url(url)
                .header("User-Agent", "Mozilla/5.0")
                .header("Referer", "http://music.163.com")
                .build();
            
            Response response = httpClient.newCall(request).execute();
            if (!response.isSuccessful()) return null;
            
            String body = response.body().string();
            JSONObject json = new JSONObject(body);
            JSONObject lrc = json.optJSONObject("lrc");
            if (lrc == null) return null;
            
            String lyric = lrc.optString("lyric", "");
            if (lyric.isEmpty()) return null;
            
            return formatLyricsResponse(title, artist, lyric, 0);
        } catch (Exception e) {
            Log.w(TAG, "NetEase lyrics fetch failed", e);
        }
        return null;
    }

    private static String formatLyricsResponse(String title, String artist, String rawLyrics, double duration) {
        try {
            JSONObject json = new JSONObject();
            json.put("title", title);
            json.put("artist", artist);
            json.put("duration", duration);
            
            JSONArray lines = new JSONArray();
            
            // Parse LRC format: [mm:ss.xx]text
            String[] split = rawLyrics.split("\n");
            for (String line : split) {
                line = line.trim();
                if (line.isEmpty()) continue;
                
                // Extract timestamp and text
                int bracketEnd = line.indexOf(']');
                if (bracketEnd > 0 && line.charAt(0) == '[') {
                    String timeStr = line.substring(1, bracketEnd);
                    String text = line.substring(bracketEnd + 1).trim();
                    
                    double time = parseTime(timeStr);
                    if (time >= 0) {
                        JSONObject lineObj = new JSONObject();
                        lineObj.put("text", text);
                        lineObj.put("start", time);
                        // Estimate end time
                        lines.put(lineObj);
                    }
                }
            }
            
            // Calculate end times
            for (int i = 0; i < lines.length(); i++) {
                JSONObject line = lines.getJSONObject(i);
                double start = line.getDouble("start");
                double end = (i + 1 < lines.length()) ? lines.getJSONObject(i + 1).getDouble("start") : start + 5;
                line.put("end", end);
            }
            
            json.put("lines", lines);
            return json.toString();
        } catch (Exception e) {
            Log.e(TAG, "Error formatting lyrics", e);
            return "{}";
        }
    }

    private static double parseTime(String timeStr) {
        try {
            // Format: mm:ss.xx or mm:ss
            String[] parts = timeStr.split(":");
            if (parts.length != 2) return -1;
            int minutes = Integer.parseInt(parts[0]);
            double seconds = Double.parseDouble(parts[1]);
            return minutes * 60 + seconds;
        } catch (Exception e) {
            return -1;
        }
    }

    public static void showToast(String message) {
        mainHandler.post(() -> {
            android.widget.Toast.makeText(activity, message, android.widget.Toast.LENGTH_SHORT).show();
        });
    }

    public static void scheduleWeb(int action) {
        // 1 = open editor web view, 2 = close
        mainHandler.post(() -> {
            // Delegate to native
            scheduleWeb(action);
        });
    }

    public void shutdown() {
        if (mediaController != null) {
            mediaController.unregisterCallback(null);
        }
        executor.shutdown();
    }
}