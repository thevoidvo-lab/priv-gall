#pragma once
#include "notes.hpp"
#include <vector>
#include <string>
#include <unordered_map>

namespace sl {

struct Glyph {
    float u0, v0, u1, v1;  // UV coordinates in atlas
    float width, height;    // Glyph size in pixels
    float advance;          // Advance width
    float bearingX, bearingY;  // Bearing
};

class FontAtlas {
public:
    FontAtlas();
    
    // Load font from TTF data
    bool loadFromMemory(void const* data, size_t size, float pixelSize);
    
    // Get glyph info
    std::optional<Glyph> getGlyph(char32_t codepoint) const;
    
    // Get atlas texture dimensions
    int getWidth() const { return atlasWidth_; }
    int getHeight() const { return atlasHeight_; }
    
    // Get raw pixel data for upload to GPU
    std::vector<unsigned char> const& getPixels() const { return pixels_; }
    
    // Font metrics
    float getLineHeight() const { return lineHeight_; }
    float getAscender() const { return ascender_; }
    float getDescender() const { return descender_; }
    
    // Measure text
    float measureText(std::u32string const& text, float scale) const;
    float measureText(std::string const& text, float scale) const;
    
    // Generate UV rectangles for text rendering
    struct TextVertex {
        float x, y, z;   // Position
        float u, v;      // UV
        float r, g, b, a; // Color
    };
    
    std::vector<TextVertex> generateVertices(std::string const& text, float x, float y, float scale, Color color, bool shadow) const;
    
private:
    int atlasWidth_ = 0;
    int atlasHeight_ = 0;
    std::vector<unsigned char> pixels_;
    std::unordered_map<char32_t, Glyph> glyphs_;
    float lineHeight_ = 0;
    float ascender_ = 0;
    float descender_ = 0;
    float pixelSize_ = 0;
};

} // namespace sl