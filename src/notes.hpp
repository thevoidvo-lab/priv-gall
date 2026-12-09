#pragma once
#include <string>
#include <vector>
#include <optional>
#include <chrono>

namespace sl {

struct Color {
    float r, g, b, a;
    bool operator==(Color const&) const = default;
};

inline Color rgba(uint32_t c) {
    return {float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255, float(c >> 24) / 255};
}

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

inline double dot3(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec normalized(Vec a) {
    auto len = std::sqrt(dot3(a, a));
    if (!std::isfinite(len) || len < 1e-7) return {0, 1, 0};
    return a * (1 / len);
}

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
    std::vector<double> wordTimes;  // Per-word timing for word-by-word animation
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
    int letterStyle = 0;  // 0=Bold, 1=Smooth, 2=Round, 3=Handwritten, 4=Minecraft
    float opacity = 0.8f;
    float scale = 1.0f;
    float distance = 10.0f;
    float skySpeed = 1.0f;
    Color primaryColor = {0.7f, 0.5f, 1.0f, 1.0f};
    Color secondaryColor = {1.0f, 0.7f, 0.3f, 1.0f};
    Color glowColor = {1.0f, 1.0f, 1.0f, 1.0f};
    Color backgroundColor = {0.0f, 0.0f, 0.0f, 0.5f};
    Vec lockedPosition = {0, 0, 0};
    bool hasLockedPosition = false;
};

// World identity for per-world storage
struct WorldIdentity {
    std::string path;  // Level path
    std::string name;  // Level name
    uint64_t seed = 0;
    int dimension = 0;
    bool operator==(WorldIdentity const&) const = default;
};

struct WorldIdentityHash {
    size_t operator()(WorldIdentity const& w) const noexcept {
        return std::hash<std::string>()(w.path) ^ std::hash<uint64_t>()(w.seed);
    }
};

} // namespace sl