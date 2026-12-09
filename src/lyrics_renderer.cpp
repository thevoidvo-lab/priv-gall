#include "lyrics_renderer.hpp"
#include "notes.hpp"
#include "controller.hpp"
#include <algorithm>
#include <cmath>
#include <random>

namespace sl {

LyricsRenderer::LyricsRenderer() {}

Basis LyricsRenderer::orientation(double yaw, double pitch) const {
    constexpr double rad = 3.14159265358979323846 / 180;
    yaw *= rad;
    pitch *= rad;
    Vec forward = {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    Vec up = {0, 1, 0};
    if (std::abs(dot3(forward, up)) > 0.999) up = {0, 0, 1};
    Vec right = normalized(cross(forward, up));
    up = normalized(cross(right, forward));
    return {right, up, forward};
}

void LyricsRenderer::render(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config) {
    if (song.lines.empty()) return;
    
    switch (config.layout) {
        case LayoutType::Arc:
            renderArc(song, progress, cam, renderer, config);
            break;
        case LayoutType::Lines:
            renderLines(song, progress, cam, renderer, config);
            break;
        case LayoutType::World:
            renderWorld(song, progress, cam, renderer, config);
            break;
    }
}

void LyricsRenderer::renderArc(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config) {
    // Arc layout: current line on a gentle curve, words tilted
    // Find current line
    size_t currentLine = 0;
    for (size_t i = 0; i < song.lines.size(); i++) {
        if (progress >= song.lines[i].startTime && progress <= song.lines[i].endTime) {
            currentLine = i;
            break;
        } else if (progress < song.lines[i].startTime) {
            currentLine = i > 0 ? i - 1 : 0;
            break;
        }
    }
    
    // Position in front of player
    Vec center = cam.eye + cam.forward * config.distance;
    center.y += 2.0;  // Slightly above eye level
    
    // Render current line with arc
    auto const& line = song.lines[currentLine];
    double lineProgress = (progress - line.startTime) / (line.endTime - line.startTime);
    lineProgress = std::clamp(lineProgress, 0.0, 1.0);
    
    // Split into words
    auto words = splitWords(line.text);
    
    // Arc parameters
    double radius = 3.0 * config.scale;
    double arcAngle = 0.6;  // ~34 degrees
    
    for (size_t i = 0; i < words.size(); i++) {
        double t = double(i) / std::max<size_t>(1, words.size() - 1);
        double angle = (t - 0.5) * arcAngle;
        
        Vec wordPos = center;
        wordPos += cam.right * (std::sin(angle) * radius);
        wordPos += cam.up * (std::cos(angle) * radius - radius * 0.5);
        wordPos += cam.forward * (std::sin(angle) * radius * 0.3);
        
        // Calculate word color based on progress
        bool isCurrentWord = lineProgress > t;
        Color color = getLineColor(line, progress, config, isCurrentWord);
        color.a *= config.opacity;
        
        // Render word using renderer's drawCached
        // This is a placeholder - actual implementation uses Font::drawCached
        // renderer.drawText(words[i], wordPos, color, config.scale);
    }
    
    // Render previous/next lines faded
    if (currentLine > 0) {
        auto const& prev = song.lines[currentLine - 1];
        // Render above current line
    }
    if (currentLine + 1 < song.lines.size()) {
        auto const& next = song.lines[currentLine + 1];
        // Render below current line
    }
}

void LyricsRenderer::renderLines(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config) {
    // Lines layout: previous, current, next lines straight and centered
    size_t currentLine = 0;
    for (size_t i = 0; i < song.lines.size(); i++) {
        if (progress >= song.lines[i].startTime && progress <= song.lines[i].endTime) {
            currentLine = i;
            break;
        }
    }
    
    Vec center = cam.eye + cam.forward * config.distance;
    center.y += 1.5;
    
    // Render 3 lines: previous, current, next
    for (int offset = -1; offset <= 1; offset++) {
        size_t idx = currentLine + offset;
        if (idx >= song.lines.size()) continue;
        
        auto const& line = song.lines[idx];
        bool isCurrent = (offset == 0);
        
        Vec linePos = center;
        linePos += cam.up * (offset * -1.2 * config.scale);  // Vertical spacing
        
        Color color = getLineColor(line, progress, config, isCurrent);
        color.a *= config.opacity * (isCurrent ? 1.0f : 0.6f);
        
        // renderer.drawText(line.text, linePos, color, config.scale);
    }
}

void LyricsRenderer::renderWorld(SongInfo const& song, double progress, Camera const& cam, Renderer& renderer, SkyLyricsConfig const& config) {
    // World layout: words placed in 3D world around player
    // Each word flows in, lands, and stays for its duration
    
    for (size_t i = 0; i < song.lines.size(); i++) {
        auto const& line = song.lines[i];
        if (progress < line.startTime - 5.0 || progress > line.endTime + 5.0) continue;
        
        auto words = splitWords(line.text);
        
        for (size_t w = 0; w < words.size(); w++) {
            double wordStart = line.startTime + (line.endTime - line.startTime) * double(w) / words.size();
            double wordEnd = wordStart + (line.endTime - line.startTime) / words.size();
            
            if (progress < wordStart - 2.0 || progress > wordEnd + 2.0) continue;
            
            // Calculate position in world
            double t = (progress - wordStart) / (wordEnd - wordStart);
            t = std::clamp(t, 0.0, 1.0);
            
            // Spawn position (above and behind player)
            Vec spawnPos = cam.eye + cam.forward * 5.0 + cam.up * 3.0 - cam.right * 2.0;
            // Target position (in front of player)
            Vec targetPos = cam.eye + cam.forward * config.distance + cam.up * 1.0;
            
            // Interpolate with easing
            double easedT = t * t * (3.0 - 2.0 * t);  // Smoothstep
            Vec wordPos = spawnPos + (targetPos - spawnPos) * easedT;
            
            // Add some vertical wave
            wordPos.y += std::sin(progress * 2.0 + i * 0.5 + w * 0.3) * 0.2 * config.scale;
            
            Color color = getLineColor(line, progress, config, true);
            color.a *= config.opacity;
            
            // renderer.drawText(words[w], wordPos, color, config.scale);
        }
    }
}

Color LyricsRenderer::getLineColor(LyricLine const& line, double progress, SkyLyricsConfig const& config, bool isCurrent) const {
    if (config.rainbow) {
        double hue = fmod(progress * 60.0, 360.0) / 360.0;
        // HSV to RGB
        double c = 1.0, x = c * (1 - std::abs(fmod(hue * 6, 2) - 1));
        double r, g, b;
        if (hue < 1.0/6) { r = c; g = x; b = 0; }
        else if (hue < 2.0/6) { r = x; g = c; b = 0; }
        else if (hue < 3.0/6) { r = 0; g = c; b = x; }
        else if (hue < 4.0/6) { r = 0; g = x; b = c; }
        else if (hue < 5.0/6) { r = x; g = 0; b = c; }
        else { r = c; g = 0; b = x; }
        return {float(r), float(g), float(b), 1.0f};
    }
    
    if (config.followTimeOfDay) {
        // Would use Minecraft time of day - placeholder
        return config.primaryColor;
    }
    
    if (config.twoTone && isCurrent) {
        // Gradient from primary to secondary
        return config.primaryColor;  // Simplified
    }
    
    return isCurrent ? config.primaryColor : config.secondaryColor;
}

std::vector<std::string> LyricsRenderer::splitWords(std::string const& text) const {
    std::vector<std::string> words;
    std::string current;
    for (char c : text) {
        if (c == ' ') {
            if (!current.empty()) {
                words.push_back(current);
                current.clear();
            }
        } else {
            current += c;
        }
    }
    if (!current.empty()) words.push_back(current);
    return words;
}

} // namespace sl