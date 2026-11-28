#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ui {

// Word-wrap text to a pixel width. Words wider than a line are split.
std::vector<std::string> wrapText(const std::string& text, int maxWidth,
                                  const std::function<int(const std::string&)>& measure);

}  // namespace ui
