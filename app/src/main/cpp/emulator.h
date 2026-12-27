// Virtual Revival Boy - capa fina sobre el nucleo Beetle VB, con run-ahead y respuesta inmediata.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// Bits de entrada del Virtual Boy (en la numeracion RetroPad que espera el nucleo).
namespace vb {
constexpr uint16_t B = 1 << 0, SELECT = 1 << 2, START = 1 << 3, UP = 1 << 4, DOWN = 1 << 5, LEFT = 1 << 6,
                   RIGHT = 1 << 7, A = 1 << 8, L = 1 << 10, R = 1 << 11,
                   // cruceta derecha
                   RUP = 1 << 12, RLEFT = 1 << 13, RDOWN = 1 << 14, RRIGHT = 1 << 15;
}

struct Snapshot {
    std::vector<uint8_t> state, audio;
};

class Emulator {
public:
    static constexpr int kEyeW = 384, kEyeH = 224, kFrameW = kEyeW * 2, kSampleRate = 44100;

    bool load(const uint8_t *rom, size_t size);
    void unload();
    bool loaded() const { return loaded_; }
    void reset();
    double fps() const { return fps_; }

    // Emula un fotograma real. Deja en audio() su sonido y en pixels() la imagen,
    // adelantada `runAhead` fotogramas.
    void frame(uint16_t pad, int runAhead);
    // Rehace el ultimo fotograma como si `pad` hubiera estado pulsado desde el
    // principio. El sonido ya entregado no cambia.
    void amend(uint16_t pad, int runAhead);

    const uint32_t *pixels() const { return pixels_; }
    int pitch() const { return pitch_; } // en pixeles
    const std::vector<int16_t> &audio() const { return audio_; }

    std::vector<uint8_t> saveState();
    bool loadState(const std::vector<uint8_t> &s);
    uint8_t *sram(size_t &size);

private:
    void runCore(uint16_t pad, bool keepAudio);
    void ahead(uint16_t pad, int n);
    void settle();
    void take(Snapshot &s);
    void put(const Snapshot &s);

    static bool env(unsigned cmd, void *data);
    static void video(const void *data, unsigned w, unsigned h, size_t pitch);
    static void audioOne(int16_t l, int16_t r);
    static size_t audioBatch(const int16_t *data, size_t frames);
    static void poll();
    static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id);

    bool inited_ = false, loaded_ = false, dirty_ = false, keepAudio_ = false;
    double fps_ = 50.27;
    uint16_t pad_ = 0;
    const uint32_t *pixels_ = nullptr;
    int pitch_ = 0;
    std::vector<int16_t> audio_;
    std::vector<uint8_t> rom_;
    Snapshot begin_, end_; // principio y final del ultimo fotograma real
};
