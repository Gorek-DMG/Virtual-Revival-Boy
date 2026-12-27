// SPDX-License-Identifier: GPL-2.0-or-later
#include "osd.h"

#include <algorithm>
#include <cstring>

#include "font_data.h"

static unsigned next(const std::string &s, size_t &i) {
    unsigned char c = s[i++];
    if (c < 0x80)
        return c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    unsigned code = extra == 3 ? c & 7 : extra == 2 ? c & 15 : c & 31;
    while (extra-- > 0 && i < s.size())
        code = code << 6 | (static_cast<unsigned char>(s[i++]) & 63);
    return code;
}

static int glyph(unsigned code) {
    if (code >= 32 && code < 127)
        return int(code) - 32;
    for (int i = 95; i < kGlyphs; i++)
        if (kGlyphCode[i] == code)
            return i;
    return '?' - 32;
}

void Osd::clear() {
    if (visible_) {
        std::fill(px_.begin(), px_.end(), 0);
        dirty_ = true;
    }
    visible_ = false;
}

void Osd::shade(int x, int y, int w, int h, float amount) {
    const uint8_t a = uint8_t(amount * 255);
    for (int j = std::max(0, y); j < std::min(H, y + h); j++)
        for (int i = std::max(0, x); i < std::min(W, x + w); i++) {
            uint8_t *p = &px_[(j * W + i) * 2];
            p[0] = 0;
            p[1] = a;
        }
    visible_ = dirty_ = true;
}

void Osd::text(int x, int y, const std::string &s, float level) {
    for (size_t i = 0; i < s.size(); x += kGlyphW) {
        const int g = glyph(next(s, i)) * kGlyphW * kGlyphH;
        for (int j = 0; j < kGlyphH; j++)
            for (int k = 0; k < kGlyphW; k++) {
                const int n = g + j * kGlyphW + k, px = x + k, py = y + j;
                const int v = (kGlyphBits[n >> 1] >> ((n & 1) * 4)) & 15;
                if (!v || px < 0 || py < 0 || px >= W || py >= H)
                    continue;
                uint8_t *p = &px_[(py * W + px) * 2];
                p[0] = std::max<int>(p[0], int(v * 17 * level));
                p[1] = std::max<int>(p[1], v * 17);
            }
    }
    visible_ = dirty_ = true;
}

int Osd::length(const std::string &s) {
    int n = 0;
    for (size_t i = 0; i < s.size(); n++)
        next(s, i);
    return n;
}
void Osd::center(int y, const std::string &s, float level) { text((W - length(s) * kGlyphW) / 2, y, s, level); }
