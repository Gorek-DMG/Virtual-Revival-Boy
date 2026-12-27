// Salida de audio con el menor retraso posible. El emulador entrega ~877 muestras de
// golpe cada fotograma; aqui se adaptan al ritmo exacto del altavoz.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

struct AAudioStreamStruct;

class AudioOut {
public:
    ~AudioOut() { close(); }
    void open();
    void close();
    // Reabre la salida si se ha desconectado (auriculares, Bluetooth...).
    void service();
    void push(const int16_t *stereo44100, size_t frames, float volume);
    void idle() { flowing_ = false; }
    float latencyMs() const { return latencyMs_; }

    // Lo llama el sistema de audio; `out` es estereo.
    void pull(int16_t *out, int frames);
    void failed() { lost_ = true; }
    void useRate(int rate, int burst) { rate_ = rate; burst_ = burst; } // tambien para pruebas

private:
    static constexpr uint32_t N = 1 << 14; // muestras estereo
    int fill() const { return int(write_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire)); }

    AAudioStreamStruct *stream_ = nullptr;
    int rate_ = 0, burst_ = 192;
    std::vector<int16_t> ring_ = std::vector<int16_t>(N * 2);
    std::atomic<uint32_t> write_{0}, read_{0};
    std::atomic<int> dry_{0};
    std::atomic<bool> lost_{false}, flowing_{false};
    int16_t last_[2] = {0, 0}; // solo en pull()
    float gain_ = 0;           // solo en pull()
    // Conversion de frecuencia (solo en push())
    float hist_[4][2] = {};
    double phase_ = 0;
    float smooth_ = -1, margin_ = 5; // ms de reserva
    std::atomic<float> latencyMs_{0};
    int retry_ = 0, warm_ = 0;
};
