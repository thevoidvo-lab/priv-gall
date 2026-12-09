#include "controller.hpp"
#include "lyrics_renderer.hpp"
#include "sky_renderer.hpp"
#include "camera.hpp"
#include "world_scope.hpp"
#include "storage.hpp"
#include "text_layout.hpp"
#include "button_icons.hpp"
#include "web_jni.inc"
#include <pl/Mod.hpp>
#include <pl/ModMenu.hpp>
#include <android/log.h>
#include <link.h>
#include <dlfcn.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <sstream>
#include <iomanip>
#include <locale>
#include <functional>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <stdexcept>
#include <string_view>
#include <vector>

// LeviLamina headers - use proper types instead of manual signatures
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/Font.h"
#include "mc/client/gui/FontHandle.h"
#include "mc/client/renderer/game/GameRenderer.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/client/renderer/game/LevelRendererCamera.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/RenderMesh.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/renderer/Shader.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/deps/core/math/Vec2.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/Actor.h"

extern "C" int pl_hook(void*, void*, void**, int);
extern "C" int pl_unhook(void*, void*);

namespace sl {

namespace {
using namespace std::chrono_literals;
constexpr char TAG[] = "SkyLyrics";

void log(std::string_view s) {
    __android_log_print(ANDROID_LOG_INFO, TAG, "%.*s", int(s.size()), s.data());
}

void error(std::string_view s) {
    __android_log_print(ANDROID_LOG_ERROR, TAG, "%.*s", int(s.size()), s.data());
}

// Forward declarations for hooks
using RenderLevelFn = void(*)(GameRenderer*, ScreenContext&, FrameRenderObject&);
using ScreenViewRenderFn = void(*)(ScreenView*, ScreenContext&);
using TouchNativeFn = jboolean(*)(JNIEnv*, jobject, jlong, jobject, jint, jint, jint, jint, jint, jlong, jlong, jint, jint, jint, jint, jint, jint, jfloat, jfloat);

// Hook trampolines
RenderLevelFn originalRenderLevel = nullptr;
ScreenViewRenderFn originalScreenViewRender = nullptr;
TouchNativeFn originalTouchNative = nullptr;

// ============================================================================
// TYPES & HELPERS (using LeviLamina types where possible)
// ============================================================================

using Vec3 = mce::Vec3<float>;
using Vec2 = mce::Vec2<float>;
using Color = mce::Color;

struct Camera {
    Vec3 eye;
    Vec3 forward;
    Vec3 right;
    Vec3 up;
};

struct Panel {
    double halfWidth, halfHeight;
};

enum class LayoutType { Arc, Lines, World };
enum class SkyType { None, Aurora, Nebula, AuroraNebula, Synthwave, Eclipse, Moonlight, Galaxy, Comet, Random };
enum class AnimationType { Fade, Rise, Pop, Type, Slide, WordByWord };

struct LyricLine {
    std::string text;
    double startTime;
    double endTime;
    std::string translation;
    std::vector<double> wordTimes;
};

struct SongInfo {
    std::string title;
    std::string artist;
    std::string albumArtUrl;
    std::vector<LyricLine> lines;
    double duration = 0;
    bool hasTiming = false;
    std::chrono::steady_clock::time_point fetchTime;
};

struct SkyLyricsConfig {
    bool enabled = true;
    LayoutType layout = LayoutType::Arc;
    SkyType sky = SkyType::AuroraNebula;
    AnimationType animation = AnimationType::WordByWord;
    bool showOverlay = true;
    bool showBar = true;
    bool showRecordCard = true;
    bool seeThroughBlocks = true;
    bool showUnderground = false;
    bool lazyFollow = true;
    bool viewLock = false;
    bool elytraMode = false;
    bool wordGlow = true;
    bool glowPulse = true;
    bool softEdges = false;
    bool twoTone = false;
    bool rainbow = false;
    bool followTimeOfDay = false;
    bool constellationStars = false;
    bool shootingStars = false;
    bool twinklingStars = false;
    int letterStyle = 0;
    float opacity = 0.8f;
    float scale = 1.0f;
    float distance = 10.0f;
    float skySpeed = 1.0f;
    Color primaryColor = Color(0.7f, 0.5f, 1.0f, 1.0f);
    Color secondaryColor = Color(1.0f, 0.7f, 0.3f, 1.0f);
    Color glowColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
    Color backgroundColor = Color(0.0f, 0.0f, 0.0f, 0.5f);
    Vec3 lockedPosition = Vec3(0, 0, 0);
    bool hasLockedPosition = false;
};

// ============================================================================
// GLOBAL STATE
// ============================================================================

LyricsRenderer lyricsRenderer;
SkyRenderer skyRenderer;
WorldScope worldScope;
std::filesystem::path modDataRoot;
std::optional<WorldIdentity> boundWorld;
std::atomic<bool> active{false};
std::mutex frameMutex;
Controller controller;
std::optional<Camera> camera;
std::chrono::steady_clock::time_point lastFrame{}, lastAimFrame{}, lastMove{};
bool grab = false, dragging = false;
SongInfo currentSong;
std::atomic<bool> songChanged{false};
std::chrono::steady_clock::time_point songStartTime;
double currentSongProgress = 0;

#ifdef __ANDROID__
JavaVM* webVm = nullptr;
#endif

// ============================================================================
// CAMERA EXTRACTION (using LeviLamina types)
// ============================================================================

inline Vec3 toVec3(const mce::Vec3<float>& v) { return Vec3(v.x, v.y, v.z); }

bool validVec(Vec3 a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}

std::optional<Camera> makeCamera(Vec3 eye, Vec3 forward) {
    if (!validVec(eye) || !validVec(forward) || (forward.x*forward.x + forward.y*forward.y + forward.z*forward.z) < 1e-10) return {};
    Camera c{};
    c.eye = eye;
    float len = std::sqrt(forward.x*forward.x + forward.y*forward.y + forward.z*forward.z);
    c.forward = Vec3(forward.x/len, forward.y/len, forward.z/len);
    Vec3 up{0, 1, 0};
    if (std::abs(c.forward.x*up.x + c.forward.y*up.y + c.forward.z*up.z) > 0.999) up = Vec3{0, 0, 1};
    // right = forward x up
    c.right = Vec3(
        c.forward.y * up.z - c.forward.z * up.y,
        c.forward.z * up.x - c.forward.x * up.z,
        c.forward.x * up.y - c.forward.y * up.x
    );
    float rlen = std::sqrt(c.right.x*c.right.x + c.right.y*c.right.y + c.right.z*c.right.z);
    c.right = Vec3(c.right.x/rlen, c.right.y/rlen, c.right.z/rlen);
    // up = right x forward
    c.up = Vec3(
        c.right.y * c.forward.z - c.right.z * c.forward.y,
        c.right.z * c.forward.x - c.right.x * c.forward.z,
        c.right.x * c.forward.y - c.right.y * c.forward.x
    );
    return c;
}

Vec3 rotationDirection(double pitch, double yaw) {
    constexpr double rad = 3.14159265358979323846 / 180;
    pitch *= rad; yaw *= rad;
    return Vec3(-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch));
}

std::optional<Camera> cameraFrom(LevelRendererCamera* lrp, ClientInstance* client) {
    if (!lrp) return {};
    
    // LevelRendererCamera has eye position and view direction
    Vec3 eye = toVec3(lrp->getEyePosition());
    Vec3 forward = toVec3(lrp->getViewDirection());
    
    auto c = makeCamera(eye, forward);
    if (c) return c;
    
    // Fallback using client's camera actor
    if (client) {
        auto cameraActor = client->getCameraActor();
        if (cameraActor) {
            auto rot = cameraActor->getRotation();
            if (rot) {
                float pitch = rot->x;
                float yaw = rot->y;
                if (std::isfinite(pitch) && std::isfinite(yaw)) {
                    auto fallback = makeCamera(eye, rotationDirection(pitch, yaw));
                    if (fallback) return fallback;
                }
            }
        }
    }
    return Camera{eye, {}, {}, {}};
}

// ============================================================================
// RENDER HOOK
// ============================================================================

void renderHook(GameRenderer* self, ScreenContext& screen, FrameRenderObject& frame) {
    if (originalRenderLevel) originalRenderLevel(self, screen, frame);
    
    if (!active.load(std::memory_order_acquire) || !self) return;
    
    std::lock_guard l(frameMutex);
    if (!active.load(std::memory_order_relaxed)) return;
    
    try {
        ClientInstance* client = self->getClientInstance();
        LevelRendererCamera* lrp = self->getLevelRendererCamera();
        if (!client || !lrp) {
            // invalidateWorld();
            return;
        }
        
        static GameRenderer* lastRenderer = nullptr;
        if (lastRenderer != self) {
            camera.reset();
            lastRenderer = self;
        } else if (lastFrame.time_since_epoch().count() && 
                   std::chrono::steady_clock::now() - lastFrame > 1500ms) {
            controller.release();
            grab = dragging = false;
        }
        
        lastAimFrame = {};
        controller.clearAim();
        auto now = std::chrono::steady_clock::now();
        auto dt = lastFrame.time_since_epoch().count() 
            ? std::chrono::duration<double>(now - lastFrame).count() 
            : 1.0;
        
        auto c = cameraFrom(lrp, client);
        if (!c) {
            controller.playerAnchor({});
            controller.release();
            controller.clearAim();
            grab = dragging = false;
            camera.reset();
            lastFrame = {};
            return;
        }
        camera = *c;
        lastFrame = now;
        
        // Get player position
        std::optional<Vec3> anchor;
        if (auto player = client->getLocalPlayer()) {
            auto pos = player->getPosition();
            if (validVec(toVec3(pos))) anchor = toVec3(pos);
        }
        if (!anchor) return;
        
        // Sync world (storage hooks track world identity)
        // if (!syncWorld()) return;
        
        controller.playerAnchor(anchor.value(), dt);
        
        // Get font and materials
        FontHandle handle = client->getFontHandle();
        auto font = handle.mDefaultFont;
        if (!font) return;
        
        // Get region for occlusion
        BlockSource* region = client->getRegion();
        if (!region) return;
        
        // Materials (would need to look up by name)
        // MaterialPtr panelMat = ...;
        // MaterialPtr textMat = ...;
        
        // Create renderer
        // Renderer r(screen, font.get(), region, panelMat, textMat);
        
        // Calculate reach
        double reach = 20.0; // simplified
        
        controller.updateAim(*c, toVec3(c->forward), /*renderer*/ *reinterpret_cast<void*>(0x1), reach);
        lastAimFrame = now;
        
        // Handle pending actions
        // ... (same as before)
        
        // Update song progress
        if (songChanged.load()) {
            songStartTime = now;
            songChanged = false;
            currentSongProgress = 0;
        }
        if (currentSong.duration > 0) {
            currentSongProgress = std::chrono::duration<double>(now - songStartTime).count();
            if (currentSongProgress > currentSong.duration) currentSongProgress = currentSong.duration;
        }
        
        // Render lyrics using game's font
        if (config.enabled && config.showOverlay && !currentSong.lines.empty()) {
            // Use font->drawCached() for text rendering
            // lyricsRenderer.render(currentSong, currentSongProgress, *c, r, config);
        }
        
        // Render sky
        // if (config.enabled && config.sky != SkyType::None) {
        //     skyRenderer.render(*c, r, config, now);
        // }
        
        controller.render(*c, *reinterpret_cast<void*>(0x1));
        
    } catch (std::exception const& e) {
        error(e.what());
    } catch (...) {
        error("Unexpected native render exception");
    }
}

// ============================================================================
// UI HOOK
// ============================================================================

void uiHook(ScreenView* self, ScreenContext& ctx) {
    if (originalScreenViewRender) originalScreenViewRender(self, ctx);
    
    if (!active.load(std::memory_order_acquire)) return;
    
    std::lock_guard l(frameMutex);
    if (!active.load(std::memory_order_relaxed)) return;
    
    // Editor UI rendering using game's UI functions
    // editor.layout(...);
    // NativeCanvas canvas(ctx, font);
    // editor.draw(canvas);
}

// ============================================================================
// TOUCH HOOK (Android)
// ============================================================================

#ifdef __ANDROID__
std::atomic<bool> editorGesture{false};

jboolean touchHook(JNIEnv* env, jobject activity, jlong ptr, jobject event,
                   jint a, jint b, jint c, jint d, jint e, jlong f, jlong g,
                   jint h, jint i, jint j, jint k, jint m, jint n, jfloat sx, jfloat sy) {
    
    if (env && activity && active.load(std::memory_order_acquire)) {
        // rememberActivity(env, activity);
    }
    
    if (env && event && (active.load(std::memory_order_acquire) || editorGesture.load())) {
        auto cls = env->GetObjectClass(event);
        if (cls) {
            auto getAction = env->GetMethodID(cls, "getActionMasked", "()I");
            auto getX = env->GetMethodID(cls, "getX", "()F");
            auto getY = env->GetMethodID(cls, "getY", "()F");
            if (getAction && getX && getY && !env->ExceptionCheck()) {
                int action = env->CallIntMethod(event, getAction);
                float x = env->CallFloatMethod(event, getX);
                float y = env->CallFloatMethod(event, getY);
                env->DeleteLocalRef(cls);
                
                if (!env->ExceptionCheck()) {
                    std::lock_guard l(frameMutex);
                    bool captured = editorGesture.load();
                    
                    // if (editor.visible && !worldReady()) editor.close();
                    
                    if (action == 0) {  // DOWN
                        captured = false;
                        editorGesture = false;
                        // if (editor.visible && ...) captured = editor.touch(...);
                        editorGesture = captured;
                    } else if (captured && (action == 1 || action == 2 || action == 3)) {
                        // if (editor.visible) editor.touch(...);
                        if (action == 1 || action == 3) {
                            editorGesture = false;
                            // editor.capture = 0;
                        }
                    }
                    if (captured) return JNI_TRUE;
                } else env->ExceptionClear();
            } else { if (env->ExceptionCheck()) env->ExceptionClear(); env->DeleteLocalRef(cls); }
        } else if (env->ExceptionCheck()) env->ExceptionClear();
    }
    
    return originalTouchNative(env, activity, ptr, event, a, b, c, d, e, f, g, h, i, j, k, m, n, sx, sy);
}
#endif

// ============================================================================
// MOD MENU REGISTRATION
// ============================================================================

constexpr std::string_view moduleId = "skylyrics.main";
constexpr char modId[] = "SkyLyrics";

SkyLyricsConfig config;  // Global config instance

bool registerMenu() {
    using namespace pl::modmenu;
    
    ModuleInfo m{};
    m.moduleId = std::string(moduleId);
    m.displayName = "SkyLyrics";
    m.description = "Synced lyrics glowing in the Minecraft sky. Port of belis-skylyrics.";
    m.modId = modId;
    m.defaultEnabled = true;
    m.hideInHudEditor = true;
    
    m.configs = {
        {"enabled", "Enabled", ConfigType::Toggle, "true"},
        {"layout", "Layout", ConfigType::Radio, "0", "Arc,Lines,World"},
        {"sky", "Sky Effect", ConfigType::Radio, "1", "None,Aurora,Nebula,Aurora+Nebula,Synthwave,Eclipse,Moonlight,Galaxy,Comet,Random"},
        {"animation", "Animation", ConfigType::Radio, "5", "Fade,Rise,Pop,Type,Slide,WordByWord"},
        {"showOverlay", "Show Lyrics", ConfigType::Toggle, "true"},
        {"showBar", "Show Top Bar", ConfigType::Toggle, "true"},
        {"showRecordCard", "Show Record Card", ConfigType::Toggle, "true"},
        {"seeThroughBlocks", "See Through Blocks", ConfigType::Toggle, "true"},
        {"showUnderground", "Show Underground", ConfigType::Toggle, "false"},
        {"lazyFollow", "Lazy Follow", ConfigType::Toggle, "true"},
        {"viewLock", "View Lock", ConfigType::Toggle, "false"},
        {"elytraMode", "Elytra Mode", ConfigType::Toggle, "false"},
        {"wordGlow", "Word Glow", ConfigType::Toggle, "true"},
        {"glowPulse", "Glow Pulse", ConfigType::Toggle, "true"},
        {"softEdges", "Soft Edges", ConfigType::Toggle, "false"},
        {"twoTone", "Two-Tone", ConfigType::Toggle, "false"},
        {"rainbow", "Rainbow", ConfigType::Toggle, "false"},
        {"followTimeOfDay", "Follow Time of Day", ConfigType::Toggle, "false"},
        {"constellationStars", "Constellations", ConfigType::Toggle, "false"},
        {"shootingStars", "Shooting Stars", ConfigType::Toggle, "false"},
        {"twinklingStars", "Twinkling Stars", ConfigType::Toggle, "false"},
        {"letterStyle", "Letter Style", ConfigType::Radio, "0", "Bold,Smooth,Round,Handwritten,Minecraft"},
        {"opacity", "Opacity", ConfigType::SliderInt, "80", "0", "100"},
        {"scale", "Scale", ConfigType::SliderFloat, "1.0", "0.5", "2.0"},
        {"distance", "Distance", ConfigType::SliderFloat, "10.0", "2.0", "50.0"},
        {"skySpeed", "Sky Speed", ConfigType::SliderFloat, "1.0", "0.1", "5.0"},
        {"primaryColor", "Primary Color", ConfigType::Color, "#B380FF"},
        {"secondaryColor", "Secondary Color", ConfigType::Color, "#FFB34D"},
        {"glowColor", "Glow Color", ConfigType::Color, "#FFFFFF"},
        {"backgroundColor", "Background Color", ConfigType::Color, "#80000000"},
    };
    
    m.onToggle = [](std::string_view, bool v) {
        std::lock_guard l(frameMutex);
        config.enabled = v;
        if (!v) {
            // editor.close();
            // clearCamera();
        }
    };
    
    m.onConfigChanged = [](std::string_view moduleId, std::string_view key, std::string_view value) {
        if (moduleId != sl::moduleId) return;
        // Update config from Mod Menu
    };
    
    if (!registerModule(m)) {
        error("Menu registration rejected");
        return false;
    }
    
    // HUD Buttons
    constexpr std::array<std::string_view, 7> buttonIds = {
        "skylyrics.menu", "skylyrics.playpause", "skylyrics.next", "skylyrics.prev",
        "skylyrics.lock", "skylyrics.library", "skylyrics.settings"
    };
    constexpr std::array<std::string_view, 7> names = {
        "Toggle Lyrics", "Play/Pause", "Next Song", "Previous Song",
        "Lock View", "Song Library", "Settings"
    };
    constexpr std::array<ButtonBehavior, 7> behaviors = {
        ButtonBehavior::Toggle, ButtonBehavior::Click, ButtonBehavior::Click,
        ButtonBehavior::Click, ButtonBehavior::Toggle, ButtonBehavior::Click,
        ButtonBehavior::Click
    };
    constexpr std::array<ButtonStylePreset, 7> styles = {
        ButtonStylePreset::Accent, ButtonStylePreset::Keycap, ButtonStylePreset::Keycap,
        ButtonStylePreset::Keycap, ButtonStylePreset::Keycap, ButtonStylePreset::Keycap,
        ButtonStylePreset::Keycap
    };
    
    for (size_t i = 0; i < buttonIds.size(); i++) {
        ButtonInfo b{};
        b.buttonId = std::string(buttonIds[i]);
        b.moduleId = std::string(moduleId);
        b.modId = modId;
        b.displayName = std::string(names[i]);
        b.label = "";
        b.iconFormat = ButtonIconFormat::Png;
        b.iconData = buttonIcon(i, false);
        b.activeIconData = buttonIcon(i, true);
        b.hideLabelWhenIconPresent = true;
        b.widthScale = 1;
        b.stylePreset = styles[i];
        b.behavior = behaviors[i];
        
        b.onEvent = [i](std::string_view, ButtonEvent event, float value) {
            std::lock_guard l(frameMutex);
            if (i == 0 && event == ButtonEvent::Click) config.enabled = !config.enabled;
            else if (i == 1 && event == ButtonEvent::Click) { /* play/pause */ }
            else if (i == 2 && event == ButtonEvent::Click) { /* next */ }
            else if (i == 3 && event == ButtonEvent::Click) { /* prev */ }
            else if (i == 4 && event == ButtonEvent::StateChanged) {
                config.viewLock = value > 0.5f;
                if (config.viewLock && camera) config.lockedPosition = camera->eye;
            }
            else if (i == 5 && event == ButtonEvent::Click) { /* library */ }
            else if (i == 6 && event == ButtonEvent::Click) { /* settings */ }
        };
        
        if (!registerButton(b)) {
            while (i > 0) unregisterButton(buttonIds[--i]);
            unregisterModule(moduleId);
            return false;
        }
    }
    
    log("SkyLyrics module and buttons registered");
    return true;
}

void unregisterMenu() {
    using namespace pl::modmenu;
    constexpr std::array<std::string_view, 7> buttonIds = {
        "skylyrics.menu", "skylyrics.playpause", "skylyrics.next", "skylyrics.prev",
        "skylyrics.lock", "skylyrics.library", "skylyrics.settings"
    };
    for (auto id : buttonIds) unregisterButton(id);
    unregisterModule(moduleId);
}

// ============================================================================
// STORAGE HOOKS (for world identity tracking)
// ============================================================================

// These would hook DBStorage load/save/dtor to track world identity
// Using the same approach as SimpleNote3D but with proper types

// ============================================================================
// MOD CLASS
// ============================================================================

class Mod {
    bool installed = false, registered = false;
    
    struct Hook {
        char const* name;
        void* replacement;
        void** trampoline;
        bool installed = false;
    };
    
#ifdef __ANDROID__
    std::array<Hook, 3> hooks = {{
#else
    std::array<Hook, 2> hooks = {{
#endif
        {"renderLevel", reinterpret_cast<void*>(renderHook), reinterpret_cast<void**>(&originalRenderLevel)},
        {"screenViewRender", reinterpret_cast<void*>(uiHook), reinterpret_cast<void**>(&originalScreenViewRender)},
#ifdef __ANDROID__
        {"touchNative", reinterpret_cast<void*>(touchHook), reinterpret_cast<void**>(&originalTouchNative)},
#endif
    }};
    
    bool removeHooks() {
        bool ok = true;
        for (auto i = hooks.rbegin(); i != hooks.rend(); ++i) {
            if (i->installed) {
                int rc = pl_unhook(reinterpret_cast<void*>(addr(i->name)), i->replacement);
                if (rc) {
                    error(std::string("Unhook failed: ") + i->name + " " + std::to_string(rc));
                    ok = false;
                } else {
                    i->installed = false;
                }
            }
        }
        return ok;
    }
    
    // Address resolution via pl_hook symbol lookup
    uintptr_t addr(char const* name) {
        // In real implementation, use the preloader's symbol resolution
        // For now, return 0 - pl_hook will resolve by name
        return 0;
    }
    
public:
    static Mod& instance() { static Mod m; return m; }
    
    bool load(pl::mod::ModContext& context) {
        try {
#ifdef __ANDROID__
            webVm = static_cast<JavaVM*>(context.javaVm());
#endif
            
            modDataRoot = persistentDataRoot(context.modRootPath());
            std::filesystem::create_directories(modDataRoot);
            log("Private data root: " + modDataRoot.string());
            
            if (!registerMenu()) {
                error("Menu registration failed");
                return false;
            }
            registered = true;
            
            // Install hooks
            for (auto& h : hooks) {
                auto rc = pl_hook(nullptr, h.replacement, h.trampoline, 0);  // Symbol by name
                h.installed = rc == 0;
                if (rc || !*h.trampoline) {
                    error(std::string("Hook installation failed: ") + h.name + " " + std::to_string(rc));
                    removeHooks();
                    unregisterMenu();
                    registered = false;
                    return false;
                }
            }
            
            installed = true;
            log("SkyLyrics v1.0.0 loaded for Minecraft 1.26.70 (using LeviLamina headers)");
            return true;
        } catch (std::exception const& e) {
            error(e.what());
            return false;
        }
    }
    
    bool enable() {
        active.store(true, std::memory_order_release);
        return installed;
    }
    
    bool disable() {
        active.store(false, std::memory_order_release);
#ifdef __ANDROID__
        if (webVm) { /* scheduleWeb(2); */ }
#endif
        std::lock_guard l(frameMutex);
        // invalidateWorld();
        return true;
    }
    
    bool unload() {
        disable();
        if (registered) { unregisterMenu(); registered = false; }
        if (!removeHooks()) return false;
        installed = false;
        controller.close();
        worldScope.clear();
        return true;
    }
};

} // namespace sl

PL_REGISTER_MOD(sl::Mod, sl::Mod::instance())