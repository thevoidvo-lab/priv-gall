#include "sky_renderer.hpp"
#include "notes.hpp"
#include <cmath>
#include <random>
#include <chrono>

namespace sl {

SkyRenderer::SkyRenderer() {
    // Initialize star positions
    std::mt19937 rng(0x12345678);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    std::uniform_real_distribution<float> brightDist(0.3f, 1.0f);
    
    starPositions_.reserve(2000);
    starBrightness_.reserve(2000);
    
    for (int i = 0; i < 2000; i++) {
        Vec p;
        do {
            p = {dist(rng), dist(rng), dist(rng)};
        } while (dot3(p, p) > 1.0 || p.y < -0.2);  // Only upper hemisphere
        p = normalized(p);
        starPositions_.push_back(p);
        starBrightness_.push_back(brightDist(rng));
    }
}

void SkyRenderer::render(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, std::chrono::steady_clock::time_point now) {
    auto epoch = now.time_since_epoch();
    double time = std::chrono::duration<double>(epoch).count() * config.skySpeed;
    
    // Render sky background based on type
    switch (config.sky) {
        case SkyType::Aurora:
            renderAurora(cam, renderer, config, time);
            break;
        case SkyType::Nebula:
            renderNebula(cam, renderer, config, time);
            break;
        case SkyType::AuroraNebula:
            renderAurora(cam, renderer, config, time);
            renderNebula(cam, renderer, config, time);
            break;
        case SkyType::Synthwave:
            renderSynthwave(cam, renderer, config, time);
            break;
        case SkyType::Eclipse:
            renderEclipse(cam, renderer, config, time);
            break;
        case SkyType::Moonlight:
            renderMoonlight(cam, renderer, config, time);
            break;
        case SkyType::Galaxy:
            renderGalaxy(cam, renderer, config, time);
            break;
        case SkyType::Comet:
            renderComet(cam, renderer, config, time);
            break;
        case SkyType::Random:
            // Would pick random each song - placeholder
            renderAurora(cam, renderer, config, time);
            break;
        default:
            break;
    }
    
    // Common effects
    if (config.constellationStars) renderConstellations(cam, renderer, config, time);
    if (config.shootingStars) renderShootingStars(cam, renderer, config, time);
    if (config.twinklingStars) renderStars(cam, renderer, config, time);
    
    // Pulse with lyrics
    if (config.glowPulse) {
        // Would sync with lyric lines - placeholder
        if (time - lastPulseTime_ > 2.0) {
            lastPulseTime_ = time;
            renderPulse(cam, renderer, config, time);
        }
    }
}

void SkyRenderer::renderAurora(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Aurora: waving curtains of color in the sky
    // This would use the renderer's tessellator to draw quads with gradient colors
    // Placeholder - actual implementation uses GPU shaders or vertex colors
    
    for (int layer = 0; layer < 3; layer++) {
        float hue = 0.55f + layer * 0.1f + std::sin(time * 0.5f + layer) * 0.05f;  // Green-cyan range
        float saturation = 0.8f;
        float value = 0.6f + std::sin(time * 0.3f + layer) * 0.2f;
        
        // HSV to RGB
        float c = value * saturation;
        float x = c * (1 - std::abs(fmod(hue * 6, 2) - 1));
        float m = value - c;
        float r, g, b;
        if (hue < 1.0f/6) { r = c; g = x; b = 0; }
        else if (hue < 2.0f/6) { r = x; g = c; b = 0; }
        else if (hue < 3.0f/6) { r = 0; g = c; b = x; }
        else if (hue < 4.0f/6) { r = 0; g = x; b = c; }
        else if (hue < 5.0f/6) { r = x; g = 0; b = c; }
        else { r = c; g = 0; b = x; }
        r += m; g += m; b += m;
        
        // Draw curved strips in sky dome
        // renderer.drawAuroraStrip(cam, layer, {r, g, b, 0.3f}, time);
    }
}

void SkyRenderer::renderNebula(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Nebula: colorful gas clouds using noise
    // Multiple layers of noise with different colors
    // renderer.drawNebulaClouds(cam, config.primaryColor, config.secondaryColor, time);
}

void SkyRenderer::renderSynthwave(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Synthwave: purple grid with retro sun
    // Grid lines converging to horizon
    // renderer.drawSynthwaveGrid(cam, config.primaryColor, time);
}

void SkyRenderer::renderEclipse(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Eclipse: dark sun with glowing corona
    // renderer.drawEclipse(cam, time);
}

void SkyRenderer::renderMoonlight(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Moonlight: large moon with clouds
    // renderer.drawMoon(cam, time);
    // renderer.drawClouds(cam, time);
}

void SkyRenderer::renderGalaxy(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Galaxy: spiral arms rotating
    // renderer.drawGalaxy(cam, time);
}

void SkyRenderer::renderComet(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Comet: bright head with twin tails
    // renderer.drawComet(cam, time);
}

void SkyRenderer::renderStars(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Twinkling stars
    for (size_t i = 0; i < starPositions_.size(); i++) {
        float twinkle = 0.5f + 0.5f * std::sin(time * 3.0f + i * 0.1f);
        float brightness = starBrightness_[i] * twinkle;
        // renderer.drawStar(cam, starPositions_[i], brightness);
    }
}

void SkyRenderer::renderConstellations(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Draw lines between specific stars to form constellations
    // Pre-defined constellation patterns
}

void SkyRenderer::renderShootingStars(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Spawn and update shooting stars
    static std::mt19937 rng(0x87654321);
    static std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    
    // Spawn new shooting star occasionally
    if (dist(rng) < 0.001f) {
        Vec start = normalized(Vec{dist(rng)*2-1, 0.5f + dist(rng)*0.5f, dist(rng)*2-1});
        Vec dir = normalized(Vec{dist(rng)*0.5f, -0.5f - dist(rng)*0.3f, dist(rng)*0.5f});
        shootingStars_.push_back(start);
        shootingStars_.push_back(dir);
    }
    
    // Update and render
    for (size_t i = 0; i + 1 < shootingStars_.size(); i += 2) {
        shootingStars_[i] = shootingStars_[i] + shootingStars_[i+1] * 0.1;
        if (shootingStars_[i].y < -1.0) {
            shootingStars_.erase(shootingStars_.begin() + i, shootingStars_.begin() + i + 2);
            i -= 2;
        } else {
            // renderer.drawShootingStar(cam, shootingStars_[i], shootingStars_[i+1]);
        }
    }
}

void SkyRenderer::renderPulse(Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config, double time) {
    // Full-screen pulse effect synced to lyrics
    // renderer.drawPulse(cam, config.glowColor, time);
}

// Simple noise functions
float SkyRenderer::noise2D(float x, float y, int seed) const {
    // Simplified hash-based noise
    uint32_t n = uint32_t(x * 12345.6789f) ^ uint32_t(y * 98765.4321f) ^ uint32_t(seed);
    n = (n ^ (n >> 13)) * 0x5bd1e995;
    n = (n ^ (n >> 15)) * 0x5bd1e995;
    n = n ^ (n >> 15);
    return float(n) / float(0xFFFFFFFF) * 2.0f - 1.0f;
}

float SkyRenderer::noise3D(float x, float y, float z, int seed) const {
    uint32_t n = uint32_t(x * 12345.6789f) ^ uint32_t(y * 98765.4321f) ^ uint32_t(z * 54321.9876f) ^ uint32_t(seed);
    n = (n ^ (n >> 13)) * 0x5bd1e995;
    n = (n ^ (n >> 15)) * 0x5bd1e995;
    n = n ^ (n >> 15);
    return float(n) / float(0xFFFFFFFF) * 2.0f - 1.0f;
}

float SkyRenderer::fbm(float x, float y, int octaves, float persistence, int seed) const {
    float value = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float maxValue = 0.0f;
    
    for (int i = 0; i < octaves; i++) {
        value += noise2D(x * frequency, y * frequency, seed + i) * amplitude;
        maxValue += amplitude;
        amplitude *= persistence;
        frequency *= 2.0f;
    }
    
    return value / maxValue;
}

} // namespace sl