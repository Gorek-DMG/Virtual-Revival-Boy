// Hilo principal del emulador: leer mando -> emular -> dibujar, con el menor retraso.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <EGL/egl.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "audio.h"
#include "emulator.h"
#include "renderer.h"
#include "ui.h"

enum class Request { LoadGame = 1, Exit = 2 };

class Engine {
public:
    using Clock = std::chrono::steady_clock; // CLOCK_MONOTONIC, igual que los eventos de Android

    std::function<void(Request, int)> onRequest;
    std::function<void()> onThreadStart, onThreadEnd;

    ~Engine() { stop(); }
    void start(const std::string &dir);
    void stop();

    // --- Desde el hilo de la interfaz ---
    // Con window == 0 suelta la ventana, y no vuelve hasta que ya no se usa.
    void setWindow(EGLNativeWindowType window, int w = 0, int h = 0);
    void setScreen(float dpiX, float dpiY, float hz);
    void setActive(bool active);
    void loadGame(std::vector<uint8_t> rom, std::string name);
    void setGames(std::vector<std::string> names);
    enum class Open { Menu, Games, Adjust };
    void open(Open what);
    void button(uint32_t bit, bool down, Clock::time_point when);
    void sticks(float lx, float ly, float rx, float ry, uint32_t extraButtons, Clock::time_point when);
    void setNintendo(bool n) { nintendo_ = n; }
    void releaseAll();

    // Para las pruebas
    std::function<void(Renderer &, bool amended)> onPresent;
    AudioOut &audioOut() { return audio_; }
    Settings &settings() { return settings_; }

private:
    struct Input { // protegido por inputLock_
        uint32_t keys = 0, axes = 0, fresh = 0;
        float lx = 0, ly = 0, rx = 0, ry = 0;
        unsigned serial = 0;
        Clock::time_point when{};
        bool timed = false;
    };
    void loop();
    void changed(uint32_t before, Clock::time_point when);
    Pad sample();
    uint16_t toVb(uint32_t down) const;
    void applyRequests();
    void run(Ui::Action a);
    void present(bool amended);
    void openRom();
    void flushSram(bool wait);
    std::string file(const char *folder, const char *extension) const;

    std::thread thread_;
    std::mutex lock_, inputLock_;
    std::condition_variable wake_, inputWake_, applied_;
    // protegido por lock_
    bool quit_ = false, active_ = false, windowChanged_ = false, gamesChanged_ = false, romReady_ = false;
    EGLNativeWindowType window_{};
    int windowW_ = 0, windowH_ = 0, openWhat_ = -1;
    float dpiX_ = 400, dpiY_ = 400, hz_ = 60;
    std::vector<std::string> games_;
    std::vector<uint8_t> rom_;
    std::string romName_;

    Input input_;
    std::atomic<bool> nintendo_{true};

    // Solo en el hilo del motor
    std::string dir_, name_;
    Settings settings_;
    Ui ui_{settings_};
    Osd osd_;
    Emulator emu_;
    AudioOut audio_;
    Renderer gl_;
    Stats stats_;
    uint32_t previous_ = 0, framePressed_ = 0;
    Clock::time_point pressTime_{};
    bool pressPending_ = false, imageReady_ = false;
    std::vector<uint8_t> savedSram_;
    std::thread saver_;
    std::atomic<bool> saving_{false};
};
