// SPDX-License-Identifier: GPL-2.0-or-later
#include "emulator.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "libretro.h"

size_t vrb_audio_state(void *data, bool load); // libretro.cpp

static Emulator *self = nullptr; // el nucleo es global: solo puede haber uno

static void logMessage(enum retro_log_level, const char *, ...) {}

bool Emulator::env(unsigned cmd, void *data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        static_cast<retro_log_callback *>(data)->log = logMessage;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *static_cast<bool *>(data) = false;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        static const char *const options[][2] = {
            {"vb_3dmode", "side-by-side"},         {"vb_sidebyside_separation", "0"},
            {"vb_color_mode", "black & white"},    {"vb_cpu_emulation", "accurate"},
            {"vb_right_analog_to_digital", "disabled"}, {"vb_opposite_directions", "disabled"},
            {"vb_vr", "disabled"}};
        auto *v = static_cast<retro_variable *>(data);
        v->value = nullptr;
        for (auto &o : options)
            if (!strcmp(v->key, o[0]))
                v->value = o[1];
        return v->value != nullptr;
    }
    default:
        return false;
    }
}

void Emulator::video(const void *data, unsigned w, unsigned h, size_t pitch) {
    if (data && w == unsigned(kFrameW) && h == unsigned(kEyeH)) {
        self->pixels_ = static_cast<const uint32_t *>(data);
        self->pitch_ = int(pitch / 4);
    }
}
void Emulator::audioOne(int16_t, int16_t) {}
size_t Emulator::audioBatch(const int16_t *data, size_t frames) {
    if (self->keepAudio_)
        self->audio_.insert(self->audio_.end(), data, data + frames * 2);
    return frames;
}
void Emulator::poll() {}
int16_t Emulator::input(unsigned port, unsigned device, unsigned, unsigned id) {
    if (port || device != RETRO_DEVICE_JOYPAD)
        return 0;
    return id == RETRO_DEVICE_ID_JOYPAD_MASK ? int16_t(self->pad_) : int16_t((self->pad_ >> id) & 1);
}

bool Emulator::load(const uint8_t *rom, size_t size) {
    unload();
    self = this;
    if (!inited_) {
        retro_set_environment(env);
        retro_set_video_refresh(video);
        retro_set_audio_sample(audioOne);
        retro_set_audio_sample_batch(audioBatch);
        retro_set_input_poll(poll);
        retro_set_input_state(input);
        retro_init();
        inited_ = true;
    }
    // El nucleo exige una potencia de dos de entre 256 bytes y 16 MB.
    if (size < 256 || size > (16u << 20) || (size & (size - 1)))
        return false;
    rom_.assign(rom, rom + size);
    retro_game_info info{"juego.vb", rom_.data(), rom_.size(), nullptr};
    if (!retro_load_game(&info))
        return false;
    retro_system_av_info av;
    retro_get_system_av_info(&av);
    fps_ = av.timing.fps;
    begin_.state.assign(retro_serialize_size(), 0);
    begin_.audio.assign(vrb_audio_state(nullptr, false), 0);
    end_ = begin_;
    dirty_ = false;
    pixels_ = nullptr;
    return loaded_ = true;
}

void Emulator::unload() {
    if (loaded_)
        retro_unload_game();
    loaded_ = dirty_ = false;
    pixels_ = nullptr;
}

void Emulator::reset() {
    settle();
    retro_reset();
}

void Emulator::take(Snapshot &s) {
    retro_serialize(s.state.data(), s.state.size());
    vrb_audio_state(s.audio.data(), false);
}
void Emulator::put(const Snapshot &s) {
    retro_unserialize(s.state.data(), s.state.size());
    vrb_audio_state(const_cast<uint8_t *>(s.audio.data()), true);
}
void Emulator::settle() { // deshace los fotogramas adelantados
    if (dirty_)
        put(end_);
    dirty_ = false;
}
void Emulator::runCore(uint16_t pad, bool keepAudio) {
    pad_ = pad;
    keepAudio_ = keepAudio;
    retro_run();
    keepAudio_ = false;
}
void Emulator::ahead(uint16_t pad, int n) {
    if (n <= 0)
        return;
    take(end_);
    for (int i = 0; i < n; i++)
        runCore(pad, false);
    dirty_ = true;
}

void Emulator::frame(uint16_t pad, int runAhead) {
    settle();
    take(begin_);
    audio_.clear();
    runCore(pad, true);
    ahead(pad, runAhead);
}
void Emulator::amend(uint16_t pad, int runAhead) {
    put(begin_);
    dirty_ = false;
    runCore(pad, false);
    ahead(pad, runAhead);
}

std::vector<uint8_t> Emulator::saveState() {
    settle();
    std::vector<uint8_t> s(retro_serialize_size());
    retro_serialize(s.data(), s.size());
    return s;
}
bool Emulator::loadState(const std::vector<uint8_t> &s) {
    settle();
    return s.size() == retro_serialize_size() && retro_unserialize(s.data(), s.size());
}
uint8_t *Emulator::sram(size_t &size) {
    size = loaded_ ? retro_get_memory_size(RETRO_MEMORY_SAVE_RAM) : 0;
    return size ? static_cast<uint8_t *>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM)) : nullptr;
}
