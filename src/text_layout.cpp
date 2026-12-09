#include "text_layout.hpp"
#include <sstream>
#include <algorithm>

namespace sl {

TextLayout TextLayoutEngine::format(std::string const& text, float maxWidth, float scale, bool shadow) const {
    TextLayout layout;
    layout.lineHeight = 9.0 * scale;  // Approximate font height
    
    if (text.empty()) return layout;
    
    auto words = splitWords(text);
    if (words.empty()) return layout;
    
    std::string currentLine;
    for (size_t i = 0; i < words.size(); i++) {
        std::string testLine = currentLine.empty() ? words[i] : currentLine + " " + words[i];
        // In real implementation, use FontWidth to measure
        // For now, approximate: ~6 pixels per character
        float approxWidth = testLine.length() * 6.0f * scale;
        
        if (approxWidth > maxWidth && !currentLine.empty()) {
            FormattedLine line;
            line.text = currentLine;
            line.width = currentLine.length() * 6.0f * scale;
            line.words = splitWords(currentLine);
            layout.lines.push_back(line);
            layout.totalWidth = std::max(layout.totalWidth, line.width);
            layout.totalHeight += layout.lineHeight;
            currentLine = words[i];
        } else {
            currentLine = testLine;
        }
    }
    
    if (!currentLine.empty()) {
        FormattedLine line;
        line.text = currentLine;
        line.width = currentLine.length() * 6.0f * scale;
        line.words = splitWords(currentLine);
        layout.lines.push_back(line);
        layout.totalWidth = std::max(layout.totalWidth, line.width);
        layout.totalHeight += layout.lineHeight;
    }
    
    return layout;
}

std::vector<double> TextLayoutEngine::calculateWordTimes(std::string const& text, double lineStart, double lineEnd) const {
    auto words = splitWords(text);
    std::vector<double> times;
    if (words.empty()) return times;
    
    double duration = lineEnd - lineStart;
    double perWord = duration / words.size();
    
    for (size_t i = 0; i < words.size(); i++) {
        times.push_back(lineStart + i * perWord);
    }
    return times;
}

std::vector<std::string> TextLayoutEngine::splitForArc(std::string const& text, int maxWordsPerLine) const {
    auto words = splitWords(text);
    std::vector<std::string> lines;
    
    for (size_t i = 0; i < words.size(); i += maxWordsPerLine) {
        std::string line;
        for (int j = 0; j < maxWordsPerLine && i + j < words.size(); j++) {
            if (j > 0) line += " ";
            line += words[i + j];
        }
        lines.push_back(line);
    }
    return lines;
}

std::vector<std::string> TextLayoutEngine::splitForLines(std::string const& text) const {
    // For Lines layout, we want to show previous, current, next lines
    // This is handled at the renderer level
    return {text};
}

std::vector<std::string> TextLayoutEngine::splitWords(std::string const& text) const {
    std::vector<std::string> words;
    std::string current;
    
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\n') {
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

std::vector<std::string> TextLayoutEngine::splitByWidth(std::string const& text, float maxWidth, float scale) const {
    // Simplified - would use actual font measurement
    return splitWords(text);
}

double TextLayoutEngine::measureText(std::string const& text, float scale) const {
    return text.length() * 6.0f * scale;
}

} // namespace sl