// Texto dentro de las gafas: se dibuja en CPU en una textura comun a los dos ojos.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class Osd {
public:
    static constexpr int W = 768, H = 448, LINE = 26, COLS = 57;
    Osd() : px_(W * H * 2) {}
    void clear();
    // Oscurece el juego por debajo (0..1).
    void shade(int x, int y, int w, int h, float amount);
    // Cada letra ocupa 13x26. `level` es el brillo (0..1).
    void text(int x, int y, const std::string &utf8, float level = 1.f);
    void center(int y, const std::string &utf8, float level = 1.f);
    void line(int row, const std::string &utf8, float level = 1.f) { text(13, row * LINE + 3, utf8, level); }
    static int length(const std::string &utf8);

    bool visible() const { return visible_; }
    const uint8_t *data() const { return px_.data(); } // RG: brillo, opacidad
    bool takeDirty() { bool d = dirty_; dirty_ = false; return d; }

private:
    std::vector<uint8_t> px_;
    bool dirty_ = true, visible_ = false;
};
