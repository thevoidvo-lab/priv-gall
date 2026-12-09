#include "controller.hpp"
#include "lyrics_renderer.hpp"
#include "sky_renderer.hpp"
#include "camera.hpp"
#include "world_scope.hpp"
#include "storage.hpp"
#include "text_layout.hpp"
#include "button_icons.hpp"
#include "web_jni.inc"
#include "engine_signatures.hpp"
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

struct Binary {
    uintptr_t base = 0;
    uintptr_t execStart = 0;
    uintptr_t execEnd = 0;
    bool matched = false;
};

Binary binary;

// Build ID from your libminecraftpe.so: c49cfa3e05869104c8915406b8865945b9d9c8a7
constexpr std::array<unsigned char, 20> buildId = {
    0xc4, 0x9c, 0xfa, 0x3e, 0x05, 0x86, 0x91, 0x04,
    0xc8, 0x91, 0x54, 0x06, 0xb8, 0x86, 0x59, 0x45,
    0xb9, 0xd9, 0xc8, 0xa7
};

int locate(dl_phdr_info* p, size_t, void*) {
    std::string_view name = p->dlpi_name ? p->dlpi_name : "";
    if (!name.ends_with("/libminecraftpe.so") && name != "libminecraftpe.so") return 0;
    
    binary.base = p->dlpi_addr;
    for (unsigned i = 0; i < p->dlpi_phnum; i++) {
        auto const& h = p->dlpi_phdr[i];
        if (h.p_type == PT_LOAD && (h.p_flags & PF_X) && h.p_memsz > binary.execEnd - binary.execStart) {
            binary.execStart = binary.base + h.p_vaddr;
            binary.execEnd = binary.execStart + h.p_memsz;
        }
        if (h.p_type != PT_NOTE) continue;
        auto* q = reinterpret_cast<unsigned char const*>(binary.base + h.p_vaddr);
        auto* end = q + h.p_memsz;
        while (q + 12 <= end) {
            uint32_t n, d, t;
            memcpy(&n, q, 4);
            memcpy(&d, q + 4, 4);
            memcpy(&t, q + 8, 4);
            q += 12;
            size_t na = (size_t(n) + 3) & ~size_t(3);
            size_t da = (size_t(d) + 3) & ~size_t(3);
            if (na > size_t(end - q) || da > size_t(end - q) - na) break;
            if (t == NT_GNU_BUILD_ID && n == 4 && d == buildId.size() &&
                memcmp(q, "GNU", 4) == 0 && memcmp(q + na, buildId.data(), d) == 0) {
                binary.matched = true;
            }
            q += na + da;
        }
    }
    return 1;
}

int hex(char c) {
    return c <= '9' ? c - '0' : c - 'A' + 10;
}

bool verify(engine::Signature const& s) {
    auto p = binary.base + s.rva;
    auto n = (s.pattern.size() + 1) / 3;
    if (p < binary.execStart || p + n > binary.execEnd) return false;
    for (size_t i = 0; i < n; i++) {
        auto a = s.pattern[3 * i];
        if (a == '?') continue;
        if (reinterpret_cast<unsigned char const*>(p)[i] != (hex(a) * 16 + hex(s.pattern[3 * i + 1])))
            return false;
    }
    return true;
}

uintptr_t addr(std::string_view n) {
    for (auto const& s : engine::signatures) {
        if (n == s.name) return binary.base + s.rva;
    }
    throw std::logic_error("missing signature: " + std::string(n));
}

template <class T>
T at(void* p, size_t off) {
    T v;
    memcpy(&v, static_cast<unsigned char*>(p) + off, sizeof(T));
    return v;
}

uintptr_t vfn(void* p, size_t i) {
    if (!p) return 0;
    auto v = at<uintptr_t>(p, 0);
    if (!v) return 0;
    return reinterpret_cast<uintptr_t const*>(v)[i];
}

bool exec(uintptr_t p) {
    return p >= binary.execStart && p < binary.execEnd;
}

template <class T>
T fn(std::string_view n) {
    return reinterpret_cast<T>(addr(n));
}

struct FVec { float x, y, z; };

struct Vec {
    double x, y, z;
    Vec() = default;
    Vec(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    Vec operator+(Vec const& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec operator-(Vec const& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec operator-() const { return {-x, -y, -z}; }
};

inline Vec v3(FVec v) { return {v.x, v.y, v.z}; }

inline double dot3(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline Vec normalized(Vec a) {
    auto len = std::sqrt(dot3(a, a));
    if (!std::isfinite(len) || len < 1e-7) throw std::runtime_error("invalid camera vector");
    return a * (1 / len);
}

// FontHandle - matches Minecraft's FontHandle structure
struct alignas(8) FontHandle {
    unsigned char bytes[0x50];
    ~FontHandle() {
        if (at<uintptr_t>(this, 0) == binary.base + 0x138806e8)  // UPDATE THIS OFFSET
            fn<void(*)(void*)>("fontHandleDtor")(this);
    }
    void* font() const { return at<void*>(this, 0x30); }
};
static_assert(sizeof(FontHandle) == 0x50);

// MatrixGuard for RAII matrix stack
struct MatrixGuard {
    void* owner;
    float* top;
    ~MatrixGuard() {
        if (owner) fn<void(*)(void*)>("matrixPop")(this);
    }
};
static_assert(sizeof(MatrixGuard) == 16);

// Capture for drawCached - matches native callsite
struct alignas(8) Capture {
    unsigned char bytes[0x58] = {};
};

using DrawCached = void(*)(void*, void*, std::string_view, float, float, Color const&, bool, bool, bool, void const*, int, bool, float, Color const&, Color const&, float, float, Capture const&, bool);
using FontWidth = int(*)(void*, std::string_view, float, bool);
using Begin = void(*)(void*, void*, int, int, int);
using Vertex = void(*)(void*, float, float, float);
using Mesh = void(*)(void*, void*, void*, Capture const&);

struct Color {
    float r, g, b, a;
    bool operator==(Color const&) const = default;
};

inline Color rgba(uint32_t c) {
    return {float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255, float(c >> 24) / 255};
}

// MaterialPtr - holds shared_ptr
struct HashedString {
    uint64_t hash;
    std::string value;
    void const* last = nullptr;
    explicit HashedString(char const* v) : hash(0xcbf29ce484222325ULL), value(v) {
        for (unsigned char c : value) hash = (hash * 0x100000001b3ULL) ^ c;
    }
};

struct Material {
    std::shared_ptr<void> value;
    explicit Material(char const* name) {
        auto group = reinterpret_cast<void*>(binary.base + 0x14099380);  // UPDATE THIS OFFSET
        if (!exec(vfn(group, 2))) return;
        HashedString key(name);
        fn<void(*)(void*, void*, void const*)>("materialCtor")(&value, group, &key);
    }
    explicit operator bool() const { return bool(value); }
};

struct ShaderColorGuard {
    void* holder;
    void* darkHolder;
    Color old{}, oldDark{};
    explicit ShaderColorGuard(void* sc) : holder(at<void*>(sc, 0x30)), darkHolder(at<void*>(sc, 0x38)) {
        if (holder) old = at<Color>(holder, 0);
        if (darkHolder) oldDark = at<Color>(darkHolder, 0);
    }
    void set(Color c) {
        if (holder) fn<void(*)(void*, Color const&)>("shaderColorSet")(holder, c);
    }
    ~ShaderColorGuard() {
        set(old);
        if (darkHolder) fn<void(*)(void*, Color const&)>("shaderColorSet")(darkHolder, oldDark);
    }
};

struct Basis {
    Vec right, up, forward;
};

struct Camera {
    Vec eye;
    Vec forward;
    Vec right;
    Vec up;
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
    std::string translation;  // For romaji/pinyin
};

struct SongInfo {
    std::string title;
    std::string artist;
    std::string albumArtUrl;
    std::vector<LyricLine> lines;
    double duration = 0;
    bool hasTiming = false;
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
    int letterStyle = 0;  // 0=Bold, 1=Smooth, 2=Round, 3=Handwritten, 4=Minecraft
    float opacity = 0.8f;
    float scale = 1.0f;
    float distance = 10.0f;
    float skySpeed = 1.0f;
    Color primaryColor = {0.7f, 0.5f, 1.0f, 1.0f};  // Periwinkle
    Color secondaryColor = {1.0f, 0.7f, 0.3f, 1.0f};
    Color glowColor = {1.0f, 1.0f, 1.0f, 1.0f};
    Color backgroundColor = {0.0f, 0.0f, 0.0f, 0.5f};
    Vec lockedPosition = {0, 0, 0};
    bool hasLockedPosition = false;
};

// Global state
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

// Forward declarations
void invalidateWorld();
bool worldReady();
bool syncWorld();
void captureEditorSession();
void aimedAction(AimAction action);

// JNI bridge
#ifdef __ANDROID__
JavaVM* webVm = nullptr;
#endif

// ============================================================================
// CAMERA EXTRACTION
// ============================================================================

bool validVec(Vec a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}

std::optional<Camera> makeCamera(Vec eye, Vec forward) {
    if (!validVec(eye) || !validVec(forward) || dot3(forward, forward) < 1e-10) return {};
    Camera c{};
    c.eye = eye;
    c.forward = normalized(forward);
    Vec u{0, 1, 0};
    if (std::abs(dot3(c.forward, u)) > 0.999) u = {0, 0, 1};
    c.right = normalized(cross(c.forward, u));
    c.up = normalized(cross(c.right, c.forward));
    return c;
}

Vec rotationDirection(double pitch, double yaw) {
    constexpr double rad = 3.14159265358979323846 / 180;
    pitch *= rad;
    yaw *= rad;
    return {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}

std::optional<Camera> cameraFrom(void* lrp, void* client) {
    // LocalPlayerRenderParameters at offset 0x430 from GameRenderer
    auto eye = v3(at<FVec>(lrp, 0x614));
    auto c = makeCamera(eye, v3(at<FVec>(lrp, 0x620)) - eye);
    if (c) return c;
    
    // Fallback: use camera actor rotation
    if (!validVec(eye)) return {};
    if (vfn(client, 38) == addr("cameraActor")) {
        auto actor = fn<void*(*)(void*)>("cameraActor")(client);
        if (actor) {
            auto rot = fn<void*(*)(void*)>("actorRotation")(actor);
            if (rot) {
                auto pitch = at<float>(rot, 0);
                auto yaw = at<float>(rot, 4);
                if (std::isfinite(pitch) && std::isfinite(yaw) && std::abs(pitch) <= 180 && std::abs(yaw) <= 1e7) {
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

void renderHook(void* self, void* screen, void* frame) {
    // Call original first
    static RenderLevel original = nullptr;
    if (!original) original = fn<RenderLevel>("renderLevel");
    original(self, screen, frame);
    
    if (!active.load(std::memory_order_acquire) || !self || !screen) return;
    
    std::lock_guard l(frameMutex);
    if (!active.load(std::memory_order_relaxed)) return;
    
    try {
        // Get ClientInstance and LocalPlayerRenderParameters
        auto client = at<void*>(self, 0x3d8);
        auto lrp = at<void*>(self, 0x430);
        if (!client || !lrp) {
            invalidateWorld();
            return;
        }
        
        // Track renderer changes
        static void* lastRenderer = nullptr;
        if (lastRenderer != self) {
            // Clear camera state on renderer change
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
        
        // Get player position for world anchor
        std::optional<Vec> anchor;
        if (vfn(client, 31) == addr("localPlayer")) {
            auto player = fn<void*(*)(void*)>("localPlayer")(client);
            if (player) {
                auto state = fn<void*(*)(void*)>("actorStateVector")(player);
                if (state) {
                    auto p = v3(at<FVec>(state, 0));
                    if (validVec(p) && std::abs(p.x) < 4e7 && std::abs(p.y) < 4e7 && std::abs(p.z) < 4e7)
                        anchor = p;
                }
            }
        }
        if (!anchor) {
            invalidateWorld();
            return;
        }
        
        if (!syncWorld()) return;
        
        controller.playerAnchor(anchor.value(), dt);
        
        // Check if screen is valid for UI
        auto flag = at<unsigned char*>(screen, 0x90);
        if (!flag || !(*flag & 1) || !at<void*>(screen, 0xa0) || !at<void*>(screen, 0x18)) return;
        
        // Get font
        constexpr std::string_view getter = "fontHandle";
        if (vfn(client, 88) != addr(getter)) return;
        auto handle = fn<FontHandle(*)(void*)>(getter)(client);
        if (at<uintptr_t>(&handle, 0) != binary.base + 0x138806e8) return;  // UPDATE OFFSET
        auto font = handle.font();
        if (!font || vfn(font, 5) != addr("drawCached") || vfn(font, 7) != addr("fontWidth")) return;
        
        // Get region for occlusion
        if (vfn(client, 30) != addr("clientRegion")) {
            controller.clearAim();
            return;
        }
        auto region = fn<void*(*)(void*)>("clientRegion")(client);
        if (!region || vfn(region, 55) != addr("solidBlock")) {
            controller.clearAim();
            return;
        }
        
        // Materials
        Material panel("name_tag_depth_tested_with_backface");
        Material text("name_text_depth_tested_with_backface");
        if (!panel || !text) {
            controller.clearAim();
            return;
        }
        
        // Create renderers
        Renderer r(screen, font, region, panel, text);
        
        // Calculate reach for aiming
        double reach = 0;
        if (dot3(c->forward, c->forward) > 0.5) {
            reach = r.obstruction(c->eye, c->forward, 20.0);
            
            // Crosshair hit restriction
            if (vfn(client, 46) == addr("latestHit")) {
                auto hit = fn<void*(*)(void*)>("latestHit")(client);
                if (hit) {
                    int type = at<int>(hit, 24);
                    if (type == 0 || type == 1) {
                        auto d = v3(at<FVec>(hit, 44)) - c->eye;
                        double length = std::sqrt(dot3(d, d));
                        if (validVec(d) && length > .001 && dot3(d, c->forward) / length > .995)
                            reach = std::min(reach, length);
                    }
                }
            }
            controller.updateAim(*c, c->forward, r, reach);
            lastAimFrame = now;
        } else {
            controller.release();
            controller.clearAim();
            grab = dragging = false;
        }
        
        // Handle pending actions
        if (pendingAction != AimAction::None) {
            auto action = std::exchange(pendingAction, AimAction::None);
            if (now - pendingAt < 500ms) {
                try {
                    if (action == AimAction::Delete) controller.removeAimed();
                    else if (action == AimAction::Pin) controller.togglePin(true);
                    else if (action == AimAction::Star) controller.toggleStar(true);
                } catch (std::exception const& e) { error(e.what()); }
            }
        }
        
        // Handle grab/drag
        if (grab && !dragging) {
            dragging = controller.press(*c, c->forward, r, reach);
            if (!dragging) grab = false;
            lastMove = now;
        }
        if (grab && dragging && now - lastMove >= 100ms) {
            controller.move(*c, c->forward);
            lastMove = now;
        }
        if (!grab && dragging) {
            controller.move(*c, c->forward);
            controller.release();
            dragging = false;
        }
        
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
        
        // Render lyrics
        if (config.enabled && config.showOverlay && !currentSong.lines.empty()) {
            lyricsRenderer.render(currentSong, currentSongProgress, *c, r, config);
        }
        
        // Render sky
        if (config.enabled && config.sky != SkyType::None) {
            skyRenderer.render(*c, r, config, now);
        }
        
        controller.render(*c, r);
        
    } catch (std::exception const& e) {
        error(e.what());
    } catch (...) {
        error("Unexpected native render exception");
    }
}

// ============================================================================
// UI HOOK (for editor/settings overlay)
// ============================================================================

void uiHook(void* self, void* ctx) {
    static ScreenRender originalUI = nullptr;
    if (!originalUI) originalUI = fn<ScreenRender>("screenViewRender");
    originalUI(self, ctx);
    
    if (!ctx || !active.load(std::memory_order_acquire)) return;
    
    std::lock_guard l(frameMutex);
    if (!active.load(std::memory_order_relaxed)) return;
    
    try {
        // Verify UI context
        if (at<uintptr_t>(ctx, 0) != binary.base + 0x13a53ab8 ||  // UPDATE OFFSET
            vfn(ctx, 6) != addr("uiDrawText") ||
            vfn(ctx, 8) != addr("uiFlushText") ||
            vfn(ctx, 17) != addr("uiFill")) return;
        
        auto client = at<void*>(ctx, 8);
        auto screen = at<void*>(ctx, 0x10);
        if (!client || !screen) return;
        
        if (boundWorld && (!worldReady() || 
            (vfn(client, 31) == addr("localPlayer") && !fn<void*(*)(void*)>("localPlayer")(client)))) {
            invalidateWorld();
            return;
        }
        
        // Draw editor if visible
        if (!editor.visible) return;
        
        auto flag = at<unsigned char*>(screen, 0x90);
        auto gui = at<void*>(screen, 0xa0);
        if (!flag || !(*flag & 1) || !gui) return;
        
        float rw = at<float>(gui, 0x40), rh = at<float>(gui, 0x44);
        float w = at<float>(gui, 0x50), h = at<float>(gui, 0x54);
        if (!std::isfinite(w) || !std::isfinite(h) || !std::isfinite(rw) || !std::isfinite(rh) ||
            w < 80 || h < 60 || rw < w || rh < h || rw > 16384 || rh > 16384) return;
        
        if (vfn(client, 88) != addr("fontHandle")) return;
        auto handle = fn<FontHandle(*)(void*)>("fontHandle")(client);
        if (at<uintptr_t>(&handle, 0) != binary.base + 0x138806e8) return;  // UPDATE OFFSET
        auto font = handle.font();
        if (!font || vfn(font, 5) != addr("drawCached") || vfn(font, 7) != addr("fontWidth")) return;
        
        editor.layout(w, h, rw, rh);
        NativeCanvas canvas(ctx, font);
        editor.draw(canvas);
        canvas.flush();
        
    } catch (std::exception const& e) { error(e.what()); }
    catch (...) { error("Native editor draw failed"); }
}

// ============================================================================
// TOUCH HOOK (Android)
// ============================================================================

#ifdef __ANDROID__
using TouchNative = jboolean(*)(JNIEnv*, jobject, jlong, jobject, jint, jint, jint, jint, jint, jlong, jlong, jint, jint, jint, jint, jint, jint, jfloat, jfloat);
TouchNative originalTouch = nullptr;
std::atomic<bool> editorGesture{false};

jboolean touchHook(JNIEnv* env, jobject activity, jlong ptr, jobject event,
                   jint a, jint b, jint c, jint d, jint e, jlong f, jlong g,
                   jint h, jint i, jint j, jint k, jint m, jint n, jfloat sx, jfloat sy) {
    
    if (env && activity && active.load(std::memory_order_acquire))
        rememberActivity(env, activity);
    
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
                    
                    if (editor.visible && !worldReady()) editor.close();
                    
                    if (action == 0) {  // DOWN
                        captured = false;
                        editorGesture = false;
                        if (editor.visible && std::chrono::steady_clock::now() - lastEditorFrame < 750ms)
                            captured = editor.touch(action, x, y, controller, editorSession.placement, editorSession.facing);
                        editorGesture = captured;
                    } else if (captured && (action == 1 || action == 2 || action == 3)) {  // UP, MOVE, CANCEL
                        if (editor.visible)
                            editor.touch(action, x, y, controller, editorSession.placement, editorSession.facing);
                        if (action == 1 || action == 3) {
                            editorGesture = false;
                            editor.capture = 0;
                        }
                    }
                    if (captured) return JNI_TRUE;
                } else env->ExceptionClear();
            } else { if (env->ExceptionCheck()) env->ExceptionClear(); env->DeleteLocalRef(cls); }
        } else if (env->ExceptionCheck()) env->ExceptionClear();
    }
    
    return originalTouch(env, activity, ptr, event, a, b, c, d, e, f, g, h, i, j, k, m, n, sx, sy);
}
#endif

// ============================================================================
// MOD MENU REGISTRATION
// ============================================================================

constexpr std::string_view moduleId = "skylyrics.main";
constexpr char modId[] = "SkyLyrics";

bool registerMenu() {
    using namespace pl::modmenu;
    
    ModuleInfo m{};
    m.moduleId = std::string(moduleId);
    m.displayName = "SkyLyrics";
    m.description = "Synced lyrics glowing in the Minecraft sky. Port of belis-skylyrics.";
    m.modId = modId;
    m.defaultEnabled = true;
    m.hideInHudEditor = true;
    
    // Config entries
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
            editor.close();
            editorSession.opened = false;
            clearCamera();
        }
    };
    
    m.onConfigChanged = [](std::string_view moduleId, std::string_view key, std::string_view value) {
        if (moduleId != sl::moduleId) return;
        // Handle config changes - update config struct
        // Implementation in controller.hpp
    };
    
    if (!registerModule(m)) {
        error("Menu registration rejected");
        return false;
    }
    
    // Register HUD buttons
    constexpr std::array<std::string_view, 7> buttonIds = {
        "skylyrics.menu", "skylyrics.playpause", "skylyrics.next", "skylyrics.prev",
        "skylyrics.lock", "skylyrics.library", "skylyrics.settings"
    };
    constexpr std::array<std::string_view, 7> names = {
        "Toggle Lyrics", "Play/Pause", "Next Song", "Previous Song",
        "Lock View", "Song Library", "Settings"
    };
    constexpr std::array<int, 7> keyCodes = {0, 0, 0, 0, 0, 0, 0};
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
        
        b.onEvent = [i](std::string_view buttonId, ButtonEvent event, float value) {
            std::lock_guard l(frameMutex);
            // Handle button events
            if (i == 0 && event == ButtonEvent::Click) {  // Toggle
                config.enabled = !config.enabled;
            } else if (i == 1 && event == ButtonEvent::Click) {  // Play/Pause
                // Send media command via JNI
            } else if (i == 2 && event == ButtonEvent::Click) {  // Next
            } else if (i == 3 && event == ButtonEvent::Click) {  // Prev
            } else if (i == 4 && event == ButtonEvent::StateChanged) {  // Lock
                config.viewLock = value > 0.5f;
                if (config.viewLock && camera) config.lockedPosition = camera->eye;
            } else if (i == 5 && event == ButtonEvent::Click) {  // Library
                editor.open(controller, editorSession.target);
            } else if (i == 6 && event == ButtonEvent::Click) {  // Settings
                // Open settings panel
            }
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
    std::array<Hook, 7> hooks = {{
#else
    std::array<Hook, 6> hooks = {{
#endif
        {"storageDtor", reinterpret_cast<void*>(storageDtorHook), reinterpret_cast<void**>(&originalStorageDtor)},
        {"storageLoad", reinterpret_cast<void*>(storageLoadHook), reinterpret_cast<void**>(&originalStorageLoad)},
        {"storageSave", reinterpret_cast<void*>(storageSaveHook), reinterpret_cast<void**>(&originalStorageSave)},
        {"renderLevel", reinterpret_cast<void*>(renderHook), reinterpret_cast<void**>(&originalRenderLevel)},
        {"screenViewRender", reinterpret_cast<void*>(uiHook), reinterpret_cast<void**>(&originalUI)},
        {"touchNative", reinterpret_cast<void*>(touchHook), reinterpret_cast<void**>(&originalTouch)},
    }};
    
    RenderLevel originalRenderLevel = nullptr;
    StorageLoad originalStorageLoad = nullptr;
    StorageSave originalStorageSave = nullptr;
    StorageDtor originalStorageDtor = nullptr;
    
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
    
public:
    static Mod& instance() { static Mod m; return m; }
    
    bool load(pl::mod::ModContext& context) {
        try {
            binary = {};
            dl_iterate_phdr(locate, nullptr);
            if (!binary.matched) {
                error("Unsupported Minecraft ELF build ID; native calls disabled");
                return false;
            }
            
            // Verify all signatures
            for (auto const& s : engine::signatures) {
                if (s.rva != 0 && !verify(s)) {
                    error(std::string("Signature mismatch: ") + s.name);
                    return false;
                }
            }
            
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
                auto rc = pl_hook(reinterpret_cast<void*>(addr(h.name)), h.replacement, h.trampoline, 0);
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
            log("SkyLyrics v1.0.0 loaded for Minecraft 1.26.70");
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
        if (webVm) scheduleWeb(2);  // Close web view
#endif
        std::lock_guard l(frameMutex);
        invalidateWorld();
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