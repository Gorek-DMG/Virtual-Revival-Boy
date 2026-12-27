// Menu y modo de ajuste que se ven dentro de las gafas y se manejan con el mando.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "osd.h"

// Idioma de los textos de las gafas: español si el móvil está en español, inglés si no.
extern std::atomic<bool> gSpanish;
#define TR(es, en) (gSpanish ? es : en)

// Botones por posicion fisica, para que valga igual un mando de Nintendo que uno de Xbox.
namespace btn {
enum : uint32_t {
    UP = 1 << 0, DOWN = 1 << 1, LEFT = 1 << 2, RIGHT = 1 << 3,
    EAST = 1 << 4, SOUTH = 1 << 5, NORTH = 1 << 6, WEST = 1 << 7,
    L = 1 << 8, R = 1 << 9, ZL = 1 << 10, ZR = 1 << 11,
    L3 = 1 << 12, R3 = 1 << 13, MINUS = 1 << 14, PLUS = 1 << 15,
    // stick derecho como cruceta
    RUP = 1 << 16, RDOWN = 1 << 17, RLEFT = 1 << 18, RRIGHT = 1 << 19,
    // stick izquierdo como cruceta
    SUP = 1 << 20, SDOWN = 1 << 21, SLEFT = 1 << 22, SRIGHT = 1 << 23,
};
}

struct Pad {
    uint32_t down = 0, pressed = 0;
    float lx = 0, ly = 0, rx = 0, ry = 0; // -1..1, y hacia abajo
    bool nintendo = true;
};

// Colocacion de las imagenes, en milimetros desde el centro de la pantalla.
struct View {
    float lx = -31.5f, ly = 0, rx = 31.5f, ry = 0;
    float width = 56;   // ancho de cada imagen
    float lens = 0.15f; // correccion de la distorsion de la lente
};

struct Settings {
    static constexpr int kProfiles = 4;
    View view[kProfiles];
    int profile = 0, runAhead = 1, color = 0, volume = 10;
    bool instant = true, swapAB = false;

    Settings();
    static View factory(int profile);
    void load(const std::string &path);
    void save(const std::string &path) const;
};

struct Stats {
    float workMs = 0, inputMs = 0, audioMs = 0, hz = 60;
};

class Ui {
public:
    enum class Action { None, LoadGame, SaveState, LoadState, Reset, Exit, SaveSettings };

    explicit Ui(Settings &s) : s_(s) {}
    // Procesa el mando. Devuelve lo que el motor tenga que hacer.
    Action update(const Pad &pad, float dt, bool gameLoaded);
    void draw(Osd &osd, const Stats &st);

    bool visible() const { return screen_ != Screen::None; }
    bool pausesGame() const { return screen_ == Screen::Menu || screen_ == Screen::Games || (screen_ == Screen::Adjust && paused_); }
    bool pattern() const { return screen_ == Screen::Adjust && pattern_; }
    int chosenGame() const { return game_; }
    void setGames(std::vector<std::string> names) { games_ = std::move(names); dirty_ = true; }
    void openMenu();
    void openGames();
    void openAdjust();
    void closeAll() { screen_ = Screen::None; dirty_ = true; }
    void toast(const std::string &text) { toast_ = text; toastTime_ = 2.5f; dirty_ = true; }

private:
    enum class Screen { None, Menu, Games, Adjust };
    enum Item { Resume, Adjust, Games, Save, Load, RunAhead, Instant, Color, Volume, SwapAB, Restart, Exit, kItems };

    Action menu(const Pad &p, uint32_t nav, bool ok, bool back, bool gameLoaded);
    Action adjust(const Pad &p, float dt, bool ok, bool back);

    Settings &s_;
    Screen screen_ = Screen::None;
    int item_ = 0, game_ = 0;
    std::vector<std::string> games_;
    Settings before_;
    bool mirror_ = false, paused_ = false, pattern_ = false, loaded_ = false, nintendo_ = true, spanish_ = false, dirty_ = true, combo_ = false;
    float repeat_ = 0, toastTime_ = 0, statTime_ = 0;
    std::string toast_;
};

extern const float kColors[][3];
constexpr int kColorCount = 5;
