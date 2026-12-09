#include "font_atlas.hpp"
#include <stdexcept>

namespace sl {

FontAtlas::FontAtlas() {}

bool FontAtlas::loadFromMemory(void const* data, size_t size, float pixelSize) {
    // This is a placeholder - actual implementation would use stb_truetype or freetype
    // For now, we use the game's built-in font via Font::drawCached
    pixelSize_ = pixelSize;
    lineHeight_ = pixelSize * 1.2f;
    ascender_ = pixelSize;
    descender_ = pixelSize * 0.2f;
    
    // Create a minimal 1x1 white texture as placeholder
    atlasWidth_ = 1;
    atlasHeight_ = 1;
    pixels_ = {255, 255, 255, 255};
    
    return true;
}

std::optional<Glyph> FontAtlas::getGlyph(char32_t codepoint) const {
    auto it = glyphs_.find(codepoint);
    if (it != glyphs_.end()) return it->second;
    return {};
}

float FontAtlas::measureText(std::u32string const& text, float scale) const {
    float width = 0;
    for (char32_t cp : text) {
        if (auto g = getGlyph(cp)) width += g->advance;
    }
    return width * scale;
}

float FontAtlas::measureText(std::string const& text, float scale) const {
    // Convert UTF-8 to UTF-32
    std::u32string u32;
    for (size_t i = 0; i < text.size(); ) {
        unsigned char c = text[i];
        char32_t cp = 0;
        if (c < 0x80) { cp = c; i += 1; }
        else if ((c & 0xE0) == 0xC0) { cp = ((c & 0x1F) << 6) | (text[i+1] & 0x3F); i += 2; }
        else if ((c & 0xF0) == 0xE0) { cp = ((c & 0x0F) << 12) | ((text[i+1] & 0x3F) << 6) | (text[i+2] & 0x3F); i += 3; }
        else if ((c & 0xF8) == 0xF0) { cp = ((c & 0x07) << 18) | ((text[i+1] & 0x3F) << 12) | ((text[i+2] & 0x3F) << 6) | (text[i+3] & 0x3F); i += 4; }
        else { cp = 0xFFFD; i += 1; }
        u32 += cp;
    }
    return measureText(u32, scale);
}

std::vector<FontAtlas::TextVertex> FontAtlas::generateVertices(std::string const& text, float x, float y, float scale, Color color, bool shadow) const {
    std::vector<TextVertex> vertices;
    // Placeholder - actual implementation would generate proper quad vertices with UVs
    return vertices;
}

} // namespace sl