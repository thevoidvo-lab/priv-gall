#pragma once
#include "notes.hpp"
#include <vector>
#include <string>

namespace sl {

struct FormattedLine {
    std::string text;
    double width;
    std::vector<double> wordWidths;
    std::vector<std::string> words;
};

struct TextLayout {
    std::vector<FormattedLine> lines;
    double totalWidth = 0;
    double totalHeight = 0;
    double lineHeight = 0;
};

class TextLayoutEngine {
public:
    TextLayoutEngine() = default;
    
    // Format text with word wrapping
    TextLayout format(std::string const& text, float maxWidth, float scale, bool shadow) const;
    
    // Get word-by-word timing for animation
    std::vector<double> calculateWordTimes(std::string const& text, double lineStart, double lineEnd) const;
    
    // Split into lines for Arc layout
    std::vector<std::string> splitForArc(std::string const& text, int maxWordsPerLine) const;
    
    // Split for Lines layout (prev, current, next)
    std::vector<std::string> splitForLines(std::string const& text) const;
    
    // Split for World layout (individual words)
    std::vector<std::string> splitWords(std::string const& text) const;
    
private:
    std::vector<std::string> splitByWidth(std::string const& text, float maxWidth, float scale) const;
    double measureText(std::string const& text, float scale) const;
};

} // namespace sl