// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef __ANDROID__
#include <aaudio/AAudio.h>

static aaudio_data_callback_result_t onData(AAudioStream *, void *user, void *out, int32_t frames) {
    static_cast<AudioOut *>(user)->pull(static_cast<int16_t *>(out), frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void onError(AAudioStream *, void *user, aaudio_result_t) { static_cast<AudioOut *>(user)->failed(); }

void AudioOut::open() {
    close();
    AAudioStreamBuilder *b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK)
        return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_EXCLUSIVE); // si no puede, usa SHARED
    AAudioStreamBuilder_setDataCallback(b, onData, this);
    AAudioStreamBuilder_setErrorCallback(b, onError, this);
    AAudioStream *s = nullptr;
    lost_ = false;
    margin_ = 5;
    warm_ = 0;
    if (AAudioStreamBuilder_openStream(b, &s) == AAUDIO_OK) {
        stream_ = s;
        useRate(AAudioStream_getSampleRate(s), std::max(48, int(AAudioStream_getFramesPerBurst(s))));
        AAudioStream_setBufferSizeInFrames(s, burst_ * 2);
        AAudioStream_requestStart(s);
    } else {
        lost_ = true;
    }
    AAudioStreamBuilder_delete(b);
}
void AudioOut::close() {
    if (stream_) {
        AAudioStream_requestStop(stream_);
        AAudioStream_close(stream_);
    }
    stream_ = nullptr;
    rate_ = 0;
}
#else
void AudioOut::open() {}
void AudioOut::close() { stream_ = nullptr; }
#endif

void AudioOut::service() {
    // Al cambiar de auriculares, reabre a los 0,4 s; si falla, vuelve a probar cada 3 s.
    if (!lost_)
        retry_ = 130;
    else if (++retry_ >= 150) {
        retry_ = 0;
        open();
    }
}

void AudioOut::pull(int16_t *out, int frames) {
    const uint32_t r = read_.load(std::memory_order_relaxed);
    const int have = std::min(frames, int(write_.load(std::memory_order_acquire) - r));
    for (int i = 0; i < have; i++) {
        gain_ = std::min(1.f, gain_ + 1 / 128.f); // entrada suave tras un silencio
        for (int c = 0; c < 2; c++)
            out[i * 2 + c] = last_[c] = int16_t(ring_[((r + i) % N) * 2 + c] * gain_);
    }
    read_.store(r + have, std::memory_order_release);
    if (have < frames) { // salida suave: evita el chasquido
        if (flowing_)
            dry_++;
        for (int i = have; i < frames; i++)
            for (int c = 0; c < 2; c++)
                out[i * 2 + c] = last_[c] = int16_t(last_[c] * 0.97f);
        gain_ = 0;
    }
}

void AudioOut::push(const int16_t *in, size_t frames, float volume) {
    if (!rate_ || lost_)
        return;
    const float perMs = rate_ / 1000.f;
    if (warm_ < 100) { // los tirones del arranque no cuentan
        warm_++;
        dry_ = 0;
    } else if (flowing_ && dry_.exchange(0))
        margin_ = std::min(40.f, margin_ + 1.5f); // se ha quedado sin datos: algo mas de reserva
    const float target = std::max(margin_ * perMs, burst_ * 1.5f);
    uint32_t w = write_.load(std::memory_order_relaxed);
    if (!flowing_ || fill() == 0) { // arranque: se rellena la reserva con silencio
        for (int i = fill(); i < int(target); i++, w++)
            ring_[(w % N) * 2] = ring_[(w % N) * 2 + 1] = 0;
        smooth_ = target;
        dry_ = 0;
    }
    const float now = float(int(w - read_.load(std::memory_order_acquire)));
    smooth_ += (now - smooth_) * 0.05f;
    // Hasta un 0,5 % mas rapido o mas lento: inaudible, y compensa los relojes.
    const float error = std::clamp((smooth_ - target) / target, -1.f, 1.f);
    double step = double(44100) / rate_ * (1.0 + 0.005 * error);
    if (now > target + 45 * perMs)
        step *= 1.2; // reserva disparada tras un tiron: se recorta enseguida
    for (size_t i = 0; i < frames; i++) {
        memmove(hist_[0], hist_[1], sizeof(hist_[0]) * 3);
        hist_[3][0] = in[i * 2] * volume;
        hist_[3][1] = in[i * 2 + 1] * volume;
        for (; phase_ < 1; phase_ += step) {
            const float t = float(phase_);
            if (int(w - read_.load(std::memory_order_relaxed)) >= int(N) - 1)
                continue;
            for (int c = 0; c < 2; c++) { // interpolacion cubica (Hermite)
                const float a = hist_[0][c], b = hist_[1][c], d = hist_[2][c], e = hist_[3][c];
                const float c1 = .5f * (d - a), c2 = a - 2.5f * b + 2 * d - .5f * e, c3 = .5f * (e - a) + 1.5f * (b - d);
                ring_[(w % N) * 2 + c] = int16_t(std::clamp(((c3 * t + c2) * t + c1) * t + b, -32768.f, 32767.f));
            }
            w++;
        }
        phase_ -= 1;
    }
    write_.store(w, std::memory_order_release);
    flowing_ = true;
    latencyMs_ = (smooth_ + burst_ * 2) / perMs + 10; // media de lo que tarda en sonar
}
