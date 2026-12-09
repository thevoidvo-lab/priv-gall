#pragma once
#include "notes.hpp"
#include <chrono>

namespace sl {

struct Renderer;  // Forward

class SkyRenderer {
public:
    SkyRenderer();
    
    void render(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, std::chrono::steady_clock::time_point now);
    
private:
    // Sky type implementations
    void renderAurora(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderNebula(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderSynthwave(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderEclipse(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderMoonlight(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderGalaxy(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderComet(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    
    // Effects
    void renderStars(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderConstellations(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderShootingStars(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    void renderPulse(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time);
    
    // Noise functions
    float noise2D(float x, float y, int seed) const;
    float noise3D(float x, float y, float z, int seed) const;
    float fbm(float x, float y, int octaves, float persistence, int seed) const;
    
    // State for animated effects
    mutable std::vector<Vec> starPositions_;
    mutable std::vector<float> starBrightness_;
    mutable std::vector<Vec> shootingStars_;
    mutable double lastPulseTime_ = 0;
};

} // namespace sl