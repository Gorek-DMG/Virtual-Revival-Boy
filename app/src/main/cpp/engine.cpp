// SPDX-License-Identifier: GPL-2.0-or-later
#include "engine.h"

#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>

#include "tuning.h"

using std::chrono::duration;
using std::chrono::duration_cast;
using Ms = duration<double, std::milli>;

static std::vector<uint8_t> readFile(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
static bool writeFile(const std::string &path, const std::vector<uint8_t> &data) {
    const std::string tmp = path + ".tmp"; // nunca deja a medias una partida buena
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size()));
        if (!out.flush())
            return false;
    }
    return rename(tmp.c_str(), path.c_str()) == 0;
}

// ------------------------------------------------ llamadas desde la interfaz

void Engine::start(const std::string &dir) {
    if (thread_.joinable())
        return;
    dir_ = dir;
    mkdir((dir + "/saves").c_str(), 0770);
    mkdir((dir + "/states").c_str(), 0770);
    quit_ = false;
    thread_ = std::thread([this] { loop(); });
}
void Engine::stop() {
    if (!thread_.joinable())
        return;
    {
        std::lock_guard<std::mutex> g(lock_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}
void Engine::setWindow(EGLNativeWindowType window, int w, int h) {
    std::unique_lock<std::mutex> g(lock_);
    window_ = window;
    windowW_ = w;
    windowH_ = h;
    windowChanged_ = true;
    wake_.notify_all();
    if (thread_.joinable())
        applied_.wait(g, [this] { return !windowChanged_ || quit_; });
}
void Engine::setScreen(float x, float y, float hz) {
    std::lock_guard<std::mutex> g(lock_);
    dpiX_ = x;
    dpiY_ = y;
    hz_ = hz;
}
void Engine::setActive(bool active) {
    releaseAll();
    std::lock_guard<std::mutex> g(lock_);
    active_ = active;
    wake_.notify_all();
}
void Engine::loadGame(std::vector<uint8_t> rom, std::string name) {
    std::lock_guard<std::mutex> g(lock_);
    rom_ = std::move(rom);
    romName_ = std::move(name);
    romReady_ = true;
    wake_.notify_all();
}
void Engine::setGames(std::vector<std::string> names) {
    std::lock_guard<std::mutex> g(lock_);
    games_ = std::move(names);
    gamesChanged_ = true;
}
void Engine::open(Open what) {
    std::lock_guard<std::mutex> g(lock_);
    openWhat_ = int(what);
}

// ------------------------------------------------ mando

// Con inputLock_ tomado.
void Engine::changed(uint32_t before, Clock::time_point when) {
    const uint32_t now = input_.keys | input_.axes, pressed = now & ~before;
    if (now == before)
        return;
    input_.fresh |= pressed; // una pulsacion brevisima tampoco se pierde
    if (pressed && !input_.timed) {
        input_.when = when;
        input_.timed = true;
    }
    input_.serial++;
    inputWake_.notify_one();
}
void Engine::button(uint32_t bit, bool down, Clock::time_point when) {
    std::lock_guard<std::mutex> g(inputLock_);
    const uint32_t before = input_.keys | input_.axes;
    input_.keys = down ? input_.keys | bit : input_.keys & ~bit;
    changed(before, when);
}

// Stick -> cruceta de 8 direcciones. Con el stick ya fuera del centro se suelta un poco
// mas tarde de lo que se activa, para que no parpadee en el limite.
static uint32_t octant(float x, float y, uint32_t was, uint32_t up, uint32_t down, uint32_t left, uint32_t right) {
    const float r = std::hypot(x, y);
    if (r < (was & (up | down | left | right) ? .30f : .40f))
        return 0;
    const float k = .38f * r; // sectores de 45 grados
    return (y < -k ? up : 0) | (y > k ? down : 0) | (x < -k ? left : 0) | (x > k ? right : 0);
}
void Engine::sticks(float lx, float ly, float rx, float ry, uint32_t extra, Clock::time_point when) {
    using namespace btn;
    std::lock_guard<std::mutex> g(inputLock_);
    const uint32_t before = input_.keys | input_.axes;
    input_.lx = lx;
    input_.ly = ly;
    input_.rx = rx;
    input_.ry = ry;
    input_.axes = extra | octant(lx, ly, input_.axes, SUP, SDOWN, SLEFT, SRIGHT) | octant(rx, ry, input_.axes, RUP, RDOWN, RLEFT, RRIGHT);
    changed(before, when);
}
void Engine::releaseAll() {
    std::lock_guard<std::mutex> g(inputLock_);
    const unsigned serial = input_.serial;
    input_ = Input{};
    input_.serial = serial + 1;
}

// Foto del mando justo antes de emular.
Pad Engine::sample() {
    std::lock_guard<std::mutex> g(inputLock_);
    Pad p;
    p.down = input_.keys | input_.axes | input_.fresh;
    p.pressed = (p.down & ~previous_) | input_.fresh;
    p.lx = input_.lx;
    p.ly = input_.ly;
    p.rx = input_.rx;
    p.ry = input_.ry;
    p.nintendo = nintendo_;
    if (input_.timed) {
        pressTime_ = input_.when;
        pressPending_ = true;
    }
    framePressed_ = input_.fresh;
    previous_ = input_.keys | input_.axes;
    input_.fresh = 0;
    input_.timed = false;
    return p;
}

uint16_t Engine::toVb(uint32_t d) const {
    using namespace btn;
    const uint32_t a = settings_.swapAB ? SOUTH : EAST, b = settings_.swapAB ? EAST : SOUTH;
    const struct { uint32_t from; uint16_t to; } map[] = {
        {UP | SUP, vb::UP}, {DOWN | SDOWN, vb::DOWN}, {LEFT | SLEFT, vb::LEFT}, {RIGHT | SRIGHT, vb::RIGHT},
        {RUP, vb::RUP}, {RDOWN, vb::RDOWN}, {RLEFT, vb::RLEFT}, {RRIGHT, vb::RRIGHT},
        {a, vb::A}, {b, vb::B}, {L | ZL, vb::L}, {R | ZR, vb::R}, {PLUS, vb::START}, {MINUS, vb::SELECT}};
    uint16_t out = 0;
    for (auto &m : map)
        if (d & m.from)
            out |= m.to;
    return out;
}

// ------------------------------------------------ partidas

std::string Engine::file(const char *folder, const char *ext) const { return dir_ + "/" + folder + "/" + name_ + ext; }

void Engine::flushSram(bool wait) {
    if (wait && saver_.joinable())
        saver_.join();
    size_t n = 0;
    const uint8_t *p = emu_.loaded() ? emu_.sram(n) : nullptr;
    if (!p || saving_ || (savedSram_.size() == n && std::equal(p, p + n, savedSram_.begin())))
        return;
    savedSram_.assign(p, p + n);
    if (saver_.joinable())
        saver_.join();
    saving_ = true; // en otro hilo: escribir en disco no puede frenar el juego
    saver_ = std::thread([this, path = file("saves", ".srm"), data = savedSram_] {
        writeFile(path, data);
        saving_ = false;
    });
    if (wait)
        saver_.join();
}

void Engine::openRom() {
    flushSram(true);
    std::vector<uint8_t> rom;
    std::string name;
    {
        std::lock_guard<std::mutex> g(lock_);
        rom.swap(rom_);
        name = romName_;
        romReady_ = false;
    }
    imageReady_ = false;
    if (rom.empty() || !emu_.load(rom.data(), rom.size())) {
        ui_.toast(TR("No se ha podido abrir el juego", "Could not open the game"));
        if (!ui_.visible())
            ui_.openGames();
        return;
    }
    std::replace(name.begin(), name.end(), '/', '_');
    name_ = name;
    size_t n = 0;
    uint8_t *p = emu_.sram(n);
    const auto saved = readFile(file("saves", ".srm"));
    if (p && saved.size() == n)
        std::copy(saved.begin(), saved.end(), p);
    savedSram_.assign(p, p + n);
    ui_.closeAll();
}

void Engine::run(Ui::Action a) {
    switch (a) {
    case Ui::Action::None: break;
    case Ui::Action::SaveSettings: settings_.save(dir_ + "/settings.txt"); break;
    case Ui::Action::LoadGame:
        if (onRequest)
            onRequest(Request::LoadGame, ui_.chosenGame());
        break;
    case Ui::Action::Exit:
        if (onRequest)
            onRequest(Request::Exit, 0);
        break;
    case Ui::Action::Reset: emu_.reset(); break;
    case Ui::Action::SaveState:
        ui_.toast(writeFile(file("states", ".state"), emu_.saveState()) ? TR("Partida guardada", "State saved") : TR("No se ha podido guardar", "Could not save"));
        break;
    case Ui::Action::LoadState:
        ui_.toast(emu_.loadState(readFile(file("states", ".state"))) ? TR("Partida cargada", "State loaded") : TR("No hay partida guardada", "No saved state"));
        break;
    }
}

// ------------------------------------------------ hilo del motor

void Engine::applyRequests() { // con lock_ tomado
    if (windowChanged_) {
        gl_.close();
        if (window_ || windowW_)
            gl_.open(window_, windowW_, windowH_);
        osd_.shade(0, 0, 0, 0, 0); // vuelve a subir la textura del texto
        if (!ui_.visible())
            osd_.clear();
        imageReady_ = false;
        windowChanged_ = false;
        applied_.notify_all();
    }
    if (gamesChanged_) {
        ui_.setGames(games_);
        gamesChanged_ = false;
    }
    if (openWhat_ >= 0 && !romReady_) {
        openWhat_ == int(Open::Adjust) ? ui_.openAdjust() : openWhat_ == int(Open::Games) ? ui_.openGames() : ui_.openMenu();
        openWhat_ = -1;
    }
    gl_.setDpi(dpiX_, dpiY_);
    stats_.hz = hz_;
}

void Engine::present(bool amended) {
    if (ui_.pattern())
        gl_.uploadPattern();
    else if (emu_.pixels())
        gl_.uploadGame(emu_.pixels(), emu_.pitch());
    gl_.draw(settings_.view[settings_.profile], kColors[settings_.color], osd_, ui_.pattern() || (emu_.loaded() && emu_.pixels()));
    if (onPresent)
        onPresent(gl_, amended);
}

void Engine::loop() {
    if (onThreadStart)
        onThreadStart();
    Tuning tuning;
    tuning.begin();
    settings_.load(dir_ + "/settings.txt");
    auto next = Clock::now(), last = next;
    int sinceSave = 0;
    bool audioOpen = false;

    for (;;) {
        bool newRom = false;
        {
            std::unique_lock<std::mutex> g(lock_);
            if (!quit_ && !windowChanged_ && (!active_ || !gl_.ready())) {
                g.unlock();
                flushSram(true);
                if (audioOpen)
                    audio_.close();
                audioOpen = false;
                g.lock();
                wake_.wait(g, [this] { return quit_ || windowChanged_ || (active_ && gl_.ready()); });
                next = last = Clock::now();
            }
            if (quit_)
                break;
            applyRequests();
            if (!active_ || !gl_.ready())
                continue;
            newRom = romReady_;
        }
        if (newRom)
            openRom();
        if (!audioOpen) {
            audio_.open();
            audioOpen = true;
        }
        audio_.service();

        const auto period = duration_cast<Clock::duration>(duration<double>(1 / emu_.fps()));
        const auto t0 = Clock::now();
        if (t0 - next > period * 3) // tras un tiron, no intenta recuperar el tiempo perdido
            next = t0;
        const float dt = std::min(.05f, duration<float>(t0 - last).count());
        last = t0;

        // 1. Leer el mando lo mas tarde posible.
        const Pad pad = sample();
        run(ui_.update(pad, dt, emu_.loaded()));
        const bool running = emu_.loaded() && !ui_.pausesGame();
        uint16_t vbPad = ui_.visible() ? 0 : toVb(pad.down);

        // 2. Emular.
        if (running) {
            emu_.frame(vbPad, settings_.runAhead);
            audio_.push(emu_.audio().data(), emu_.audio().size() / 2, settings_.volume / 10.f);
            stats_.audioMs = audio_.latencyMs();
        } else {
            audio_.idle();
        }

        // 3. Mostrar.
        ui_.draw(osd_, stats_);
        present(false);
        const auto worked = Clock::now() - t0;
        gl_.swap();
        auto measure = [&] {
            if (pressPending_ && running) {
                const float ms = float(Ms(Clock::now() - pressTime_).count());
                if (ms >= 0 && ms < 200)
                    stats_.inputMs = stats_.inputMs ? stats_.inputMs * .8f + ms * .2f : ms;
            }
            pressPending_ = false;
        };
        measure();
        stats_.workMs += (float(Ms(worked).count()) - stats_.workMs) * .1f;
        tuning.report(duration_cast<std::chrono::nanoseconds>(worked).count());
        if (++sinceSave >= 150) {
            sinceSave = 0;
            flushSram(false);
        }

        // 4. Esperar al siguiente fotograma. Si mientras tanto se pulsa algo, se rehace
        //    este mismo con la pulsacion puesta en vez de dejarla para el siguiente.
        //    Hace falta una pantalla de mas de ~100 Hz para que quepa esa imagen extra.
        next += period;
        bool canAmend = running && settings_.instant && !ui_.visible() && stats_.hz >= emu_.fps() * 1.9;
        std::unique_lock<std::mutex> g(inputLock_);
        unsigned seen = input_.serial;
        // lo que haya entrado mientras se emulaba tambien cuenta
        bool pending = (input_.keys | input_.axes) != previous_ || input_.fresh;
        while (Clock::now() < next) {
            if (!canAmend) {
                g.unlock();
                std::this_thread::sleep_until(next);
                g.lock();
                break;
            }
            if (!pending && !inputWake_.wait_until(g, next, [&] { return input_.serial != seen; }))
                break;
            pending = false;
            seen = input_.serial;
            const uint32_t down = input_.keys | input_.axes | input_.fresh | framePressed_;
            const uint16_t better = toVb(down);
            if (better == vbPad)
                continue;
            if (Ms(next - Clock::now()).count() < stats_.workMs * 1.5 + 1.5)
                break; // ya no da tiempo: entra en el siguiente
            framePressed_ |= input_.fresh;
            previous_ = input_.keys | input_.axes;
            input_.fresh = 0;
            if (input_.timed) {
                pressTime_ = input_.when;
                pressPending_ = true;
                input_.timed = false;
            }
            g.unlock();
            vbPad = better;
            emu_.amend(vbPad, settings_.runAhead);
            present(true);
            gl_.swap();
            measure();
            canAmend = false;
            g.lock();
        }
    }

    flushSram(true);
    if (saver_.joinable())
        saver_.join();
    audio_.close();
    gl_.close();
    emu_.unload();
    tuning.end();
    {
        std::lock_guard<std::mutex> g(lock_);
        windowChanged_ = false;
    }
    applied_.notify_all();
    if (onThreadEnd)
        onThreadEnd();
}
