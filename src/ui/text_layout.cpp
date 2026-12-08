#include "text_layout.h"

namespace ui {

std::vector<std::string> wrapText(const std::string& text, int maxWidth,
                                  const std::function<int(const std::string&)>& measure) {
    std::vector<std::string> lines;
    std::string line;
    size_t lastSpace = std::string::npos;

    for (const char character : text) {
        if (character == '\n') {
            lines.push_back(line);
            line.clear();
            lastSpace = std::string::npos;
            continue;
        }
        line += character;
        if (character == ' ') lastSpace = line.size() - 1U;
        if (line.size() == 1U || measure(line) <= maxWidth) continue;

        if (lastSpace != std::string::npos) {
            lines.push_back(line.substr(0, lastSpace));
            line.erase(0, lastSpace + 1U);
        } else {
            lines.push_back(line.substr(0, line.size() - 1U));
            line.erase(0, line.size() - 1U);
        }
        lastSpace = std::string::npos;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

std::string germanText(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        switch (c) {
            case '[': out += "Ae"; break;
            case '\\': out += "Oe"; break;
            case ']': out += "Ue"; break;
            case '{': out += "ae"; break;
            case '|': out += "oe"; break;
            case '}': out += "ue"; break;
            case '~': out += "ss"; break;
            default: out += c;
        }
    }
    return out;
}

}  // namespace ui
