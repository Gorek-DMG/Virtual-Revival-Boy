// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

std::atomic<bool> gSpanish{false};

static const char *colorName(int i) {
    static const char *const es[] = {"Rojo", "Blanco", "Ámbar", "Verde", "Azul"};
    static const char *const en[] = {"Red", "White", "Amber", "Green", "Blue"};
    return TR(es[i], en[i]);
}
const float kColors[][3] = {{1, 0, 0}, {1, 1, 1}, {1, .6f, .1f}, {.3f, 1, .3f}, {.35f, .6f, 1}};

static std::string fmt(const char *f, ...) __attribute__((format(printf, 1, 2)));
static std::string fmt(const char *f, ...) {
    char b[256];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
static const char *yes(bool b) { return b ? TR("sí", "on") : TR("no", "off"); }

// ---------------------------------------------------------------- ajustes

View Settings::factory(int p) {
    View v;
    const float separation[kProfiles] = {63, 60, 66, 63};
    v.lx = -separation[p] / 2;
    v.rx = separation[p] / 2;
    if (p == 3)
        v.lens = 0;
    return v;
}
Settings::Settings() {
    for (int i = 0; i < kProfiles; i++)
        view[i] = factory(i);
}

static void clampView(View &v) {
    v.lx = std::clamp(v.lx, -80.f, -10.f);
    v.rx = std::clamp(v.rx, 10.f, 80.f);
    v.ly = std::clamp(v.ly, -20.f, 20.f);
    v.ry = std::clamp(v.ry, -20.f, 20.f);
    v.width = std::clamp(v.width, 30.f, 90.f);
    v.lens = std::clamp(v.lens, 0.f, .8f);
}

void Settings::load(const std::string &path) {
    std::ifstream in(path);
    std::string key;
    while (in >> key) {
        if (key.compare(0, 7, "profile") == 0 && key.size() == 8) {
            const int i = key[7] - '1';
            View v;
            if (!(in >> v.lx >> v.ly >> v.rx >> v.ry >> v.width >> v.lens))
                return;
            clampView(v);
            if (i >= 0 && i < kProfiles)
                view[i] = v;
            continue;
        }
        int n;
        if (!(in >> n))
            return;
        if (key == "active") profile = std::clamp(n, 0, kProfiles - 1);
        else if (key == "runahead") runAhead = std::clamp(n, 0, 4);
        else if (key == "color") color = std::clamp(n, 0, kColorCount - 1);
        else if (key == "volume") volume = std::clamp(n, 0, 10);
        else if (key == "instant") instant = n != 0;
        else if (key == "swapAB") swapAB = n != 0;
    }
}
void Settings::save(const std::string &path) const {
    {
        std::ofstream out(path + ".tmp");
        for (int i = 0; i < kProfiles; i++) {
            const View &v = view[i];
            out << "profile" << i + 1 << ' ' << v.lx << ' ' << v.ly << ' ' << v.rx << ' ' << v.ry << ' ' << v.width << ' '
                << v.lens << '\n';
        }
        out << "active " << profile << "\nrunahead " << runAhead << "\ncolor " << color << "\nvolume " << volume
            << "\ninstant " << instant << "\nswapAB " << swapAB << '\n';
        if (!out.flush())
            return;
    }
    rename((path + ".tmp").c_str(), path.c_str());
}

// ---------------------------------------------------------------- navegacion

void Ui::openMenu() { screen_ = Screen::Menu; item_ = loaded_ ? Resume : Games; dirty_ = true; }
void Ui::openGames() { screen_ = Screen::Games; dirty_ = true; }
void Ui::openAdjust() {
    before_ = s_;
    screen_ = Screen::Adjust;
    paused_ = false;
    pattern_ = !loaded_;
    mirror_ = false;
    dirty_ = true;
}

Ui::Action Ui::update(const Pad &p, float dt, bool gameLoaded) {
    using namespace btn;
    loaded_ = gameLoaded;
    if (nintendo_ != p.nintendo || spanish_ != gSpanish) {
        nintendo_ = p.nintendo;
        spanish_ = gSpanish;
        dirty_ = true;
    }
    if (toastTime_ > 0 && (toastTime_ -= dt) <= 0)
        dirty_ = true;
    statTime_ += dt;

    // Los dos sticks a la vez: ajuste. - y + a la vez: menu.
    const bool sticks = (p.down & (L3 | R3)) == (L3 | R3), menuKeys = (p.down & (MINUS | PLUS)) == (MINUS | PLUS);
    const bool fresh = (sticks || menuKeys) && !combo_;
    combo_ = sticks || menuKeys;
    if (fresh) {
        if (screen_ == Screen::Adjust && sticks) { // salir con el mismo gesto guarda
            closeAll();
            return Action::SaveSettings;
        }
        if (screen_ == Screen::Menu && menuKeys) {
            if (loaded_)
                closeAll();
            return Action::None;
        }
        if (sticks)
            openAdjust();
        else if (screen_ == Screen::None)
            openMenu();
        return Action::None;
    }
    if (screen_ == Screen::None || combo_)
        return Action::None;

    const bool ok = p.pressed & (nintendo_ ? EAST : SOUTH), back = p.pressed & (nintendo_ ? SOUTH : EAST);
    if (screen_ == Screen::Adjust)
        return adjust(p, dt, ok, back);

    // Cruceta o stick, con repeticion al mantener.
    const uint32_t mask = UP | DOWN | LEFT | RIGHT;
    const uint32_t held = (p.down & mask) | ((p.down >> 20) & mask);
    uint32_t nav = (p.pressed & mask) | ((p.pressed >> 20) & mask);
    if (nav)
        repeat_ = .35f;
    else if (held && (repeat_ -= dt) <= 0) {
        nav = held;
        repeat_ = .07f;
    }
    return menu(p, nav, ok, back, gameLoaded);
}

Ui::Action Ui::menu(const Pad &p, uint32_t nav, bool ok, bool back, bool gameLoaded) {
    using namespace btn;
    if (!nav && !ok && !back && !(p.pressed & (L | R)))
        return Action::None;
    dirty_ = true;

    if (screen_ == Screen::Games) {
        const int n = int(games_.size());
        if (n) {
            const int page = ((p.pressed & R) || (nav & RIGHT)) ? 10 : ((p.pressed & L) || (nav & LEFT)) ? -10 : 0;
            if (page)
                game_ = std::clamp(game_ + page, 0, n - 1);
            else
                game_ = (game_ + ((nav & DOWN) ? 1 : 0) - ((nav & UP) ? 1 : 0) + n) % n;
        }
        if (ok && n)
            return Action::LoadGame;
        if (back)
            openMenu();
        return Action::None;
    }

    item_ = (item_ + ((nav & DOWN) ? 1 : 0) - ((nav & UP) ? 1 : 0) + kItems) % kItems;
    const int side = ((nav & RIGHT) ? 1 : 0) - ((nav & LEFT) ? 1 : 0), change = side ? side : ok ? 1 : 0;
    if (back) {
        if (gameLoaded)
            closeAll();
        return Action::None;
    }
    if (change)
        switch (item_) {
        case RunAhead: s_.runAhead = (s_.runAhead + change + 5) % 5; return Action::SaveSettings;
        case Instant: s_.instant = !s_.instant; return Action::SaveSettings;
        case Color: s_.color = (s_.color + change + kColorCount) % kColorCount; return Action::SaveSettings;
        case Volume: s_.volume = std::clamp(s_.volume + (side ? side : 1), 0, 10); return Action::SaveSettings;
        case SwapAB: s_.swapAB = !s_.swapAB; return Action::SaveSettings;
        default: break;
        }
    if (!ok)
        return Action::None;
    switch (item_) {
    case Adjust: openAdjust(); break;
    case Games: openGames(); break;
    case Exit: return Action::Exit;
    case Resume:
    case Save:
    case Load:
    case Restart:
        if (!gameLoaded) {
            toast(TR("Primero abre un juego", "Open a game first"));
            break;
        }
        closeAll();
        return item_ == Save ? Action::SaveState : item_ == Load ? Action::LoadState : item_ == Restart ? Action::Reset : Action::None;
    default: break;
    }
    return Action::None;
}

// Curva suave: precision de decimas con el stick a medias, rapidez a fondo.
static float speed(float v) {
    const float a = std::max(0.f, std::fabs(v) - .15f) / .85f;
    return std::copysign(a * a, v);
}

Ui::Action Ui::adjust(const Pad &p, float dt, bool ok, bool back) {
    using namespace btn;
    View &v = s_.view[s_.profile];
    const float mm = 14 * dt;
    const float lx = speed(p.lx) * mm, ly = -speed(p.ly) * mm, rx = speed(p.rx) * mm, ry = -speed(p.ry) * mm;
    if (mirror_) { // hacia fuera se separan, hacia dentro se juntan, y suben a la vez
        const float apart = rx - lx, up = ly + ry;
        v.lx -= apart;
        v.rx += apart;
        v.ly += up;
        v.ry += up;
    } else {
        v.lx += lx;
        v.ly += ly;
        v.rx += rx;
        v.ry += ry;
    }
    v.width += (((p.down & ZR) ? 1 : 0) - ((p.down & ZL) ? 1 : 0)) * 12 * dt;
    v.lens += (((p.down & UP) ? 1 : 0) - ((p.down & DOWN) ? 1 : 0)) * .2f * dt;
    clampView(v);
    if (lx || ly || rx || ry || (p.down & (ZL | ZR | UP | DOWN)))
        dirty_ = true;

    if (!p.pressed)
        return Action::None;
    dirty_ = true;
    if (p.pressed & RIGHT) s_.runAhead = std::min(4, s_.runAhead + 1);
    if (p.pressed & LEFT) s_.runAhead = std::max(0, s_.runAhead - 1);
    if (p.pressed & (L | R))
        s_.profile = (s_.profile + ((p.pressed & R) ? 1 : -1) + Settings::kProfiles) % Settings::kProfiles;
    if (p.pressed & (nintendo_ ? NORTH : WEST)) mirror_ = !mirror_;
    if (p.pressed & (nintendo_ ? WEST : NORTH)) v = Settings::factory(s_.profile);
    if (p.pressed & PLUS) pattern_ = loaded_ ? !pattern_ : true;
    if (p.pressed & MINUS) paused_ = !paused_;
    if (ok || back) {
        if (back)
            s_ = before_;
        toast(ok ? TR("Ajuste guardado", "Settings saved") : TR("Ajuste cancelado", "Changes discarded"));
        if (loaded_)
            closeAll();
        else
            openMenu();
        return ok ? Action::SaveSettings : Action::None;
    }
    return Action::None;
}

// ---------------------------------------------------------------- dibujo

static std::string cut(const std::string &s, int n) {
    if (Osd::length(s) <= n)
        return s;
    std::string r;
    int k = 0;
    for (size_t i = 0; i < s.size(); i++) {
        if ((s[i] & 0xC0) != 0x80 && k++ == n - 1)
            break;
        r += s[i];
    }
    return r + "…";
}

void Ui::draw(Osd &o, const Stats &st) {
    if (screen_ == Screen::Adjust && statTime_ > .25f)
        dirty_ = true;
    if (!dirty_)
        return;
    dirty_ = false;
    statTime_ = 0;
    o.clear();
    const char *ok = "A", *back = "B", *mirror = "X", *reset = "Y";
    const float dim = .65f;
    const bool notice = toastTime_ > 0;

    if (screen_ == Screen::Menu) {
        const std::string label[kItems] = {
            TR("Continuar", "Resume"), TR("Ajustar imagen 3D", "Adjust 3D image"), TR("Cambiar de juego", "Change game"),
            TR("Guardar partida", "Save state"), TR("Cargar partida", "Load state"),
            fmt("Run-ahead          ← %d →", s_.runAhead),
            fmt(TR("Resp. inmediata    ← %s →", "Instant response   ← %s →"), yes(s_.instant)),
            fmt("Color              ← %s →", colorName(s_.color)),
            fmt(TR("Volumen            ← %d →", "Volume             ← %d →"), s_.volume),
            fmt(TR("Cambiar A y B      ← %s →", "Swap A and B       ← %s →"), yes(s_.swapAB)),
            TR("Reiniciar juego", "Restart game"), TR("Salir", "Exit")};
        o.shade(0, 0, Osd::W, Osd::H, .94f);
        o.center(16, notice ? toast_ : "VIRTUAL REVIVAL BOY", notice ? 1 : dim);
        for (int i = 0; i < kItems; i++) {
            if (i == item_)
                o.text(170, 58 + i * 27, "▸");
            o.text(196, 58 + i * 27, label[i], i == item_ ? 1 : dim);
        }
        o.center(Osd::H - 52, fmt(TR("Cruceta: elegir   %s: aceptar   %s: volver", "D-pad: choose   %s: select   %s: back"), ok, back), dim);
    } else if (screen_ == Screen::Games) {
        o.shade(0, 0, Osd::W, Osd::H, .94f);
        const int n = int(games_.size()), rows = 12;
        o.center(16, notice ? toast_ : n ? fmt(TR("JUEGOS  %d/%d", "GAMES  %d/%d"), game_ + 1, n) : TR("JUEGOS", "GAMES"), notice ? 1 : dim);
        if (!n)
            o.center(190, TR("No hay juegos en la carpeta elegida", "No games in the chosen folder"));
        const int first = std::clamp(game_ - rows / 2, 0, std::max(0, n - rows));
        for (int i = first; i < std::min(n, first + rows); i++) {
            if (i == game_)
                o.text(60, 58 + (i - first) * 27, "▸");
            o.text(86, 58 + (i - first) * 27, cut(games_[i], 47), i == game_ ? 1 : dim);
        }
        o.center(Osd::H - 52, fmt(TR("%s: jugar   %s: volver   L/R: saltar 10", "%s: play   %s: back   L/R: skip 10"), ok, back), dim);
    } else if (screen_ == Screen::Adjust) {
        const View &v = s_.view[s_.profile];
        o.shade(0, 0, Osd::W, Osd::LINE * 4 + 8, .93f);
        o.shade(0, Osd::H - Osd::LINE * 3 - 8, Osd::W, Osd::LINE * 3 + 8, .93f);
        o.line(0, fmt(TR("AJUSTE   perfil %d de %d%s%s", "ADJUST   profile %d of %d%s%s"), s_.profile + 1, Settings::kProfiles, mirror_ ? TR("   ESPEJO", "   MIRROR") : "",
                      paused_ ? TR("   EN PAUSA", "   PAUSED") : ""));
        o.line(1, fmt(TR("Izq %+.1f mm (alt. %+.1f)   Der %+.1f mm (alt. %+.1f)", "Left %+.1f mm (y %+.1f)   Right %+.1f mm (y %+.1f)"), v.lx, v.ly, v.rx, v.ry));
        o.line(2, fmt(TR("Separación %.1f mm   Tamaño %.1f mm   Lente %.2f", "Separation %.1f mm   Size %.1f mm   Lens %.2f"), v.rx - v.lx, v.width, v.lens));
        o.line(3, fmt(TR("Run-ahead %d  Cálculo %.1f ms  Mando→imagen %.0f ms", "Run-ahead %d  Compute %.1f ms  Pad→image %.0f ms"), s_.runAhead, st.workMs, st.inputMs), .75f);
        const int y = Osd::H - Osd::LINE * 3 - 4;
        o.text(13, y, fmt(TR("Sticks: mover   %s: espejo   ZL/ZR: tamaño   L/R: perfil", "Sticks: move   %s: mirror   ZL/ZR: size   L/R: profile"), mirror), dim);
        o.text(13, y + 26, TR("Cruceta ↑↓: lente  ←→: run-ahead   +: patrón  -: pausa", "D-pad ↑↓: lens  ←→: run-ahead   +: pattern  -: pause"), dim);
        o.text(13, y + 52, fmt(TR("%s: guardar   %s: cancelar   %s: valores iniciales", "%s: save   %s: cancel   %s: factory values"), ok, back, reset), dim);
    }
    if (notice && screen_ == Screen::None) {
        const int w = Osd::length(toast_) * 13 + 40, x = (Osd::W - w) / 2;
        o.shade(x, Osd::H - 70, w, 44, .9f);
        o.text(x + 20, Osd::H - 61, toast_);
    }
}
