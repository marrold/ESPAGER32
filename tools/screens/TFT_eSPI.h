// Host stand-in for the parts of TFT_eSPI that ui/renderer.cpp uses. It draws
// into memory with the library's own fonts. The shape and text placement
// routines follow TFT_eSPI (see firmware/lib/TFT_eSPI/license.txt).
#pragma once

#include <algorithm>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#include "pgmspace.h"

#define LOAD_GFXFF
#include <Fonts/GFXFF/gfxfont.h>

#include <Fonts/Font16.h>
#include <Fonts/Font32rle.h>

#define TFT_BLACK 0x0000
#define TFT_WHITE 0xFFFF
#define TFT_RED 0xF800
#define TFT_GREEN 0x07E0
#define TFT_YELLOW 0xFFE0

enum { TL_DATUM, TC_DATUM, TR_DATUM, ML_DATUM, MC_DATUM, MR_DATUM, BL_DATUM, BC_DATUM, BR_DATUM };

struct HostSerial {
    void println(const char* line) { fprintf(stderr, "%s\n", line); }
};
static HostSerial Serial __attribute__((unused));

class TFT_eSPI {
public:
    TFT_eSPI(int width = 320, int height = 170) : width_(width), height_(height) {
        pixels_.assign(static_cast<size_t>(width) * height, TFT_BLACK);
    }
    virtual ~TFT_eSPI() {}

    int width() const { return width_; }
    int height() const { return height_; }
    const std::vector<uint16_t>& pixels() const { return pixels_; }
    void startWrite() {}
    void endWrite() {}

    void drawPixel(int x, int y, uint16_t color) {
        if (x >= 0 && y >= 0 && x < width_ && y < height_) pixels_[y * width_ + x] = color;
    }
    void drawFastHLine(int x, int y, int w, uint16_t color) { fillRect(x, y, w, 1, color); }
    void drawLine(int x0, int y0, int x1, int y1, uint16_t color) {
        // Bresenham, as in TFT_eSPI.
        const int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
        const int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            drawPixel(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            const int twice = 2 * error;
            if (twice >= dy) { error += dy; x0 += sx; }
            if (twice <= dx) { error += dx; y0 += sy; }
        }
    }
    void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
        // Fill each row between the triangle's edges.
        const int top = std::min(y0, std::min(y1, y2)), bottom = std::max(y0, std::max(y1, y2));
        for (int y = top; y <= bottom; ++y) {
            int left = 1 << 30, right = -(1 << 30);
            const int xs[3][2] = {{x0, y0}, {x1, y1}, {x2, y2}};
            for (int i = 0; i < 3; ++i) {
                const int ax = xs[i][0], ay = xs[i][1], bx = xs[(i + 1) % 3][0], by = xs[(i + 1) % 3][1];
                if ((y < ay && y < by) || (y > ay && y > by)) continue;
                const int x = ay == by ? ax : ax + (bx - ax) * (y - ay) / (by - ay);
                left = std::min(left, ay == by ? std::min(ax, bx) : x);
                right = std::max(right, ay == by ? std::max(ax, bx) : x);
            }
            if (left <= right) drawFastHLine(left, y, right - left + 1, color);
        }
    }
    void drawFastVLine(int x, int y, int h, uint16_t color) { fillRect(x, y, 1, h, color); }
    void fillRect(int x, int y, int w, int h, uint16_t color) {
        for (int row = y; row < y + h; ++row) {
            for (int column = x; column < x + w; ++column) drawPixel(column, row, color);
        }
    }
    void drawRect(int x, int y, int w, int h, uint16_t color) {
        drawFastHLine(x, y, w, color);
        drawFastHLine(x, y + h - 1, w, color);
        drawFastVLine(x, y + 1, h - 2, color);
        drawFastVLine(x + w - 1, y + 1, h - 2, color);
    }

    void drawCircle(int x0, int y0, int r, uint16_t color) {
        if (r <= 0) return;
        int f = 1 - r, ddF_y = -2 * r, ddF_x = 1, xs = -1, xe = 0;
        bool first = true;
        do {
            while (f < 0) {
                ++xe;
                f += (ddF_x += 2);
            }
            f += (ddF_y += 2);
            if (xe - xs > 1) {
                if (first) {
                    const int length = 2 * (xe - xs) - 1;
                    drawFastHLine(x0 - xe, y0 + r, length, color);
                    drawFastHLine(x0 - xe, y0 - r, length, color);
                    drawFastVLine(x0 + r, y0 - xe, length, color);
                    drawFastVLine(x0 - r, y0 - xe, length, color);
                    first = false;
                } else {
                    const int length = xe - xs++;
                    drawFastHLine(x0 - xe, y0 + r, length, color);
                    drawFastHLine(x0 - xe, y0 - r, length, color);
                    drawFastHLine(x0 + xs, y0 - r, length, color);
                    drawFastHLine(x0 + xs, y0 + r, length, color);
                    drawFastVLine(x0 + r, y0 + xs, length, color);
                    drawFastVLine(x0 + r, y0 - xe, length, color);
                    drawFastVLine(x0 - r, y0 - xe, length, color);
                    drawFastVLine(x0 - r, y0 + xs, length, color);
                }
            } else {
                ++xs;
                drawPixel(x0 - xe, y0 + r, color);
                drawPixel(x0 - xe, y0 - r, color);
                drawPixel(x0 + xs, y0 - r, color);
                drawPixel(x0 + xs, y0 + r, color);
                drawPixel(x0 + r, y0 + xs, color);
                drawPixel(x0 + r, y0 - xe, color);
                drawPixel(x0 - r, y0 - xe, color);
                drawPixel(x0 - r, y0 + xs, color);
            }
            xs = xe;
        } while (xe < --r);
    }

    void fillCircle(int x0, int y0, int r, uint16_t color) {
        int x = 0, dx = 1, dy = r + r, p = -(r >> 1);
        drawFastHLine(x0 - r, y0, dy + 1, color);
        while (x < r) {
            if (p >= 0) {
                drawFastHLine(x0 - x, y0 + r, dx, color);
                drawFastHLine(x0 - x, y0 - r, dx, color);
                dy -= 2;
                p -= dy;
                --r;
            }
            dx += 2;
            p += dx;
            ++x;
            drawFastHLine(x0 - r, y0 + x, dy + 1, color);
            drawFastHLine(x0 - r, y0 - x, dy + 1, color);
        }
    }

    void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color) {
        drawFastHLine(x + r, y, w - r - r, color);
        drawFastHLine(x + r, y + h - 1, w - r - r, color);
        drawFastVLine(x, y + r, h - r - r, color);
        drawFastVLine(x + w - 1, y + r, h - r - r, color);
        corner(x + r, y + r, r, 1, color);
        corner(x + w - r - 1, y + r, r, 2, color);
        corner(x + w - r - 1, y + h - r - 1, r, 4, color);
        corner(x + r, y + h - r - 1, r, 8, color);
    }

    void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) {
        fillRect(x, y + r, w, h - r - r, color);
        fillCorners(x + r, y + h - r - 1, r, 1, w - r - r - 1, color);
        fillCorners(x + r, y + r, r, 2, w - r - r - 1, color);
    }

    uint16_t alphaBlend(uint8_t alpha, uint16_t fgc, uint16_t bgc) {
        uint32_t rxb = bgc & 0xF81F;
        rxb += ((fgc & 0xF81F) - rxb) * (alpha >> 2) >> 6;
        uint32_t xgx = bgc & 0x07E0;
        xgx += ((fgc & 0x07E0) - xgx) * alpha >> 8;
        return (rxb & 0xF81F) | (xgx & 0x07E0);
    }

    void setTextWrap(bool) {}
    void setTextDatum(uint8_t datum) { datum_ = datum; }
    void setTextColor(uint16_t color) { color_ = background_ = color; }
    void setTextColor(uint16_t color, uint16_t background) {
        color_ = color;
        background_ = background;
    }
    void setTextFont(uint8_t) { freeFont_ = nullptr; }
    void setFreeFont(const GFXfont* font) {
        freeFont_ = font;
        above_ = below_ = 0;
        for (int c = 0; c < font->last - font->first; ++c) {
            const GFXglyph& glyph = font->glyph[c];
            const int above = -glyph.yOffset;
            if (above > above_) above_ = above;
            if (glyph.height - above > below_) below_ = glyph.height - above;
        }
    }

    // Only fonts 2 and 4, and a free font as font 1, are supported.
    int textWidth(const char* string, uint8_t font) {
        int total = 0;
        for (; *string != '\0'; ++string) {
            const uint8_t c = static_cast<uint8_t>(*string);
            if (font == 2 || font == 4) {
                const unsigned char* widths = font == 2 ? widtbl_f16 : widtbl_f32;
                total += widths[c > 31 && c < 128 ? c - 32 : 0];
            } else if (freeFont_ != nullptr && c >= freeFont_->first && c <= freeFont_->last) {
                const GFXglyph& glyph = freeFont_->glyph[c - freeFont_->first];
                total += string[1] != '\0' ? glyph.xAdvance : glyph.xOffset + glyph.width;
            }
        }
        return total;
    }

    void drawString(const char* string, int x, int y, uint8_t font) {
        int width = textWidth(string, font);
        const bool free = font == 1 && freeFont_ != nullptr;
        const int height = free ? above_ : font == 2 ? chr_hgt_f16 : chr_hgt_f32;
        if (free) y += above_;
        if (datum_ == TC_DATUM || datum_ == MC_DATUM) x -= width / 2;
        if (datum_ == TR_DATUM || datum_ == MR_DATUM || datum_ == BR_DATUM) x -= width;
        if (datum_ == ML_DATUM || datum_ == MC_DATUM || datum_ == MR_DATUM) y -= height / 2;
        if (datum_ == BL_DATUM || datum_ == BC_DATUM || datum_ == BR_DATUM) y -= height;
        if (free && color_ != background_ && *string != '\0') {
            const uint8_t c = static_cast<uint8_t>(*string);
            if (c >= freeFont_->first && c <= freeFont_->last) {
                int offset = freeFont_->glyph[c - freeFont_->first].xOffset;
                if (offset > 0) offset = 0;
                width -= offset;
                fillRect(x + offset, y - above_, width, above_ + below_, background_);
            }
        }
        for (; *string != '\0'; ++string) {
            const uint8_t c = static_cast<uint8_t>(*string);
            if (free) {
                x += drawFree(c, x, y);
            } else if (c >= 32 && c < 128) {
                x += font == 2 ? drawFont2(c, x, y) : drawFont4(c, x, y);
            }
        }
    }

protected:
    void resize(int width, int height) {
        width_ = width;
        height_ = height;
        pixels_.assign(static_cast<size_t>(width) * height, TFT_BLACK);
    }
    std::vector<uint16_t> pixels_;

private:
    void corner(int x0, int y0, int r, uint8_t which, uint16_t color) {
        if (r <= 0) return;
        int f = 1 - r, ddF_x = 1, ddF_y = -2 * r, xe = 0, xs = 0;
        do {
            while (f < 0) {
                ++xe;
                f += (ddF_x += 2);
            }
            f += (ddF_y += 2);
            if (xe - xs == 1) {
                if (which & 1) {
                    drawPixel(x0 - xe, y0 - r, color);
                    drawPixel(x0 - r, y0 - xe, color);
                }
                if (which & 2) {
                    drawPixel(x0 + r, y0 - xe, color);
                    drawPixel(x0 + xs + 1, y0 - r, color);
                }
                if (which & 4) {
                    drawPixel(x0 + xs + 1, y0 + r, color);
                    drawPixel(x0 + r, y0 + xs + 1, color);
                }
                if (which & 8) {
                    drawPixel(x0 - r, y0 + xs + 1, color);
                    drawPixel(x0 - xe, y0 + r, color);
                }
            } else {
                const int length = xe - xs++;
                if (which & 1) {
                    drawFastHLine(x0 - xe, y0 - r, length, color);
                    drawFastVLine(x0 - r, y0 - xe, length, color);
                }
                if (which & 2) {
                    drawFastVLine(x0 + r, y0 - xe, length, color);
                    drawFastHLine(x0 + xs, y0 - r, length, color);
                }
                if (which & 4) {
                    drawFastHLine(x0 + xs, y0 + r, length, color);
                    drawFastVLine(x0 + r, y0 + xs, length, color);
                }
                if (which & 8) {
                    drawFastVLine(x0 - r, y0 + xs, length, color);
                    drawFastHLine(x0 - xe, y0 + r, length, color);
                }
            }
            xs = xe;
        } while (xe < r--);
    }

    void fillCorners(int x0, int y0, int r, uint8_t which, int delta, uint16_t color) {
        int f = 1 - r, ddF_x = 1, ddF_y = -r - r, y = 0;
        ++delta;
        while (y < r) {
            if (f >= 0) {
                if (which & 1) drawFastHLine(x0 - y, y0 + r, y + y + delta, color);
                if (which & 2) drawFastHLine(x0 - y, y0 - r, y + y + delta, color);
                --r;
                ddF_y += 2;
                f += ddF_y;
            }
            ++y;
            ddF_x += 2;
            f += ddF_x;
            if (which & 1) drawFastHLine(x0 - r, y0 + y, r + r + delta, color);
            if (which & 2) drawFastHLine(x0 - r, y0 - y, r + r + delta, color);
        }
    }

    // Font 2 is a bitmap, one bit per pixel.
    int drawFont2(uint8_t c, int x, int y) {
        const unsigned char* data = chrtbl_f16[c - 32];
        const int width = widtbl_f16[c - 32];
        const int bytes = (width + 6) / 8;
        for (int row = 0; row < chr_hgt_f16; ++row) {
            for (int k = 0; k < bytes; ++k) {
                const uint8_t line = data[bytes * row + k];
                for (int bit = 0; bit < 8; ++bit) {
                    if (line & (0x80 >> bit)) drawPixel(x + k * 8 + bit, y + row, color_);
                }
            }
        }
        return width;
    }

    // Font 4 is run-length encoded.
    int drawFont4(uint8_t c, int x, int y) {
        const unsigned char* data = chrtbl_f32[c - 32];
        const int width = widtbl_f32[c - 32];
        const int total = width * chr_hgt_f32;
        for (int at = 0; at < total;) {
            const uint8_t run = *data++;
            for (int i = 0; i <= (run & 0x7F); ++i, ++at) {
                if (run & 0x80) drawPixel(x + at % width, y + at / width, color_);
            }
        }
        return width;
    }

    int drawFree(uint8_t c, int x, int y) {
        if (c < freeFont_->first || c > freeFont_->last) return 0;
        const GFXglyph& glyph = freeFont_->glyph[c - freeFont_->first];
        const uint8_t* bitmap = freeFont_->bitmap + glyph.bitmapOffset;
        uint8_t bits = 0, mask = 0;
        for (int row = 0; row < glyph.height; ++row) {
            for (int column = 0; column < glyph.width; ++column) {
                if (mask == 0) {
                    bits = *bitmap++;
                    mask = 0x80;
                }
                if (bits & mask) {
                    drawPixel(x + glyph.xOffset + column, y + glyph.yOffset + row, color_);
                }
                mask >>= 1;
            }
        }
        return glyph.xAdvance;
    }

    int width_;
    int height_;
    uint8_t datum_ = TL_DATUM;
    uint16_t color_ = TFT_WHITE;
    uint16_t background_ = TFT_WHITE;
    const GFXfont* freeFont_ = nullptr;
    int above_ = 0;
    int below_ = 0;
};

class TFT_eSprite : public TFT_eSPI {
public:
    explicit TFT_eSprite(TFT_eSPI* display) : TFT_eSPI(0, 0), display_(display) {}
    void setColorDepth(int) {}
    void* createSprite(int width, int height) {
        resize(width, height);
        return pixels_.data();
    }
    void fillSprite(uint16_t color) { fillRect(0, 0, width(), height(), color); }
    void pushSprite(int x, int y) { copyTo(*display_, x, y); }
    void pushToSprite(TFT_eSprite* target, int x, int y) { copyTo(*target, x, y); }

private:
    void copyTo(TFT_eSPI& target, int x, int y) {
        for (int row = 0; row < height(); ++row) {
            for (int column = 0; column < width(); ++column) {
                target.drawPixel(x + column, y + row, pixels_[row * width() + column]);
            }
        }
    }
    TFT_eSPI* display_;
};
