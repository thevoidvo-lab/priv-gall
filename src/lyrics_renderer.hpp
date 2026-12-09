#pragma once
#include "notes.hpp"
#include <vector>
#include <string>

namespace sl {

struct Renderer;  // Forward
struct Capture;

class LyricsRenderer {
public:
    LyricsRenderer();
    
    void render(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config);
    
private:
    // Layout implementations
    void renderArc(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config);
    void renderLines(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config);
    void renderWorld(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config);
    
    // Helpers
    Basis orientation(double yaw, double pitch) const;
    Vec projectToScreen(Vec worldPos, Camera const& cam) const;
    double getLineAlpha(LyricLine const& line, double progress, SkyLyricsConfig const& config) const;
    Color getLineColor(LyricLine const& line, double progress, SkyLyricsConfig const& config, bool isCurrent) const;
    std::vector<std::string> splitWords(std::string const& text) const;
    
    // Animation state
    mutable std::unordered_map<uint64_t, double> lineAppearTime_;
    mutable std::unordered_map<uint64_t, double> wordAppearTime_;
    mutable std::unordered_map<uint64_t, Vec> wordPositions_;
    mutable std::unordered_map<uint64_t, float> wordScales_;
    mutable std::unordered_map<uint64_t, float> wordAlphas_;
};

} // namespace sl