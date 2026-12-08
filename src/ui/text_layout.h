#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ui {

// Word-wrap text to a pixel width. Words wider than a line are split.
std::vector<std::string> wrapText(const std::string& text, int maxWidth,
                                  const std::function<int(const std::string&)>& measure);

// DAPNET and German pagers send umlauts as the 7-bit stand-ins of DIN 66003:
// [ \ ] { | } ~ for Ä Ö Ü ä ö ü ß. The display fonts have no umlauts, so they
// are spelt out: Ae, Oe, Ue, ae, oe, ue, ss.
std::string germanText(const std::string& text);

}  // namespace ui
