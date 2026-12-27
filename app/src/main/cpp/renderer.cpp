// SPDX-License-Identifier: GPL-2.0-or-later
#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "emulator.h"

static const char *kVertex = R"(#version 300 es
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(p, 0.0, 1.0);
})";

// Para cada pixel de la pantalla busca que punto de la imagen debe verse ahi.
static const char *kFragment = R"(#version 300 es
precision highp float;
uniform highp sampler2D uGame;
uniform highp sampler2D uOsd;
uniform vec2 uCenter;   // centro de la imagen, en pixeles de pantalla
uniform vec2 uMm;       // milimetros por pixel
uniform vec2 uHalf;     // medio ancho y medio alto de la imagen, en mm
uniform float uLens;
uniform float uEye;     // 0 izquierdo, 1 derecho
uniform vec3 uTint;
uniform vec2 uOn;       // hay juego, hay texto
out vec4 color;

float warp(float r2) { return 1.0 + uLens * r2 + 0.5 * uLens * r2 * r2; }

void main() {
    vec2 p = (gl_FragCoord.xy - uCenter) * uMm;
    const float F = 40.0; // distancia tipica de la lente a la pantalla, en mm
    float edge = uHalf.x / F;
    // Se divide por el valor del borde para que el tamano no cambie con la lente.
    vec2 q = p * warp(dot(p, p) / (F * F)) / warp(edge * edge);
    vec2 uv = q / (2.0 * uHalf) + 0.5;
    uv.y = 1.0 - uv.y;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) {
        color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    // Pixeles nitidos con el borde suavizado a cualquier tamano.
    vec2 t = uv * vec2(384.0, 224.0);
    vec2 w = max(fwidth(t), vec2(1e-4));
    vec2 f = fract(t);
    vec2 c = floor(t) + clamp(f / w, 0.0, 0.5) + clamp((f - 1.0) / w + 0.5, 0.0, 0.5);
    c.x = clamp(c.x, 0.5, 383.5) + 384.0 * uEye;
    float v = texture(uGame, c / vec2(768.0, 224.0)).g * uOn.x;
    vec2 o = texture(uOsd, uv).rg * uOn.y;
    color = vec4(uTint * mix(v, o.r, o.g), 1.0);
})";

static GLuint shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    return s;
}

static GLuint texture(GLenum internal, int w, int h, GLenum format) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(internal), w, h, 0, format, GL_UNSIGNED_BYTE, nullptr);
    return t;
}

bool Renderer::open(EGLNativeWindowType window, int w, int h) {
    close();
    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(display_, nullptr, nullptr))
        return false;
    const bool hidden = !window;
    const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, hidden ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT,
                           EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
    EGLConfig config;
    EGLint n = 0;
    if (!eglChooseConfig(display_, want, &config, 1, &n) || n < 1)
        return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, version);
    const EGLint size[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE};
    surface_ = hidden ? eglCreatePbufferSurface(display_, config, size) : eglCreateWindowSurface(display_, config, window, nullptr);
    if (context_ == EGL_NO_CONTEXT || surface_ == EGL_NO_SURFACE || !eglMakeCurrent(display_, surface_, surface_, context_)) {
        close();
        return false;
    }
    // El emulador produce menos imagenes que refrescos tiene la pantalla, asi que
    // la cola siempre esta vacia y cada imagen sale en el siguiente refresco.
    eglSwapInterval(display_, 1);

    program_ = glCreateProgram();
    const GLuint vs = shader(GL_VERTEX_SHADER, kVertex), fs = shader(GL_FRAGMENT_SHADER, kFragment);
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
        close();
        return false;
    }
    glUseProgram(program_);
    uCenter_ = glGetUniformLocation(program_, "uCenter");
    uMm_ = glGetUniformLocation(program_, "uMm");
    uHalf_ = glGetUniformLocation(program_, "uHalf");
    uLens_ = glGetUniformLocation(program_, "uLens");
    uEye_ = glGetUniformLocation(program_, "uEye");
    uTint_ = glGetUniformLocation(program_, "uTint");
    uOn_ = glGetUniformLocation(program_, "uOn");
    glUniform1i(glGetUniformLocation(program_, "uGame"), 0);
    glUniform1i(glGetUniformLocation(program_, "uOsd"), 1);
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE1);
    osd_ = texture(GL_RG8, Osd::W, Osd::H, GL_RG);
    glActiveTexture(GL_TEXTURE0);
    game_ = texture(GL_RGBA8, Emulator::kFrameW, Emulator::kEyeH, GL_RGBA);
    return true;
}

void Renderer::close() {
    if (display_ != EGL_NO_DISPLAY) { // con el contexto se van tambien texturas y programa
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (surface_ != EGL_NO_SURFACE)
            eglDestroySurface(display_, surface_);
        if (context_ != EGL_NO_CONTEXT)
            eglDestroyContext(display_, context_);
    }
    surface_ = EGL_NO_SURFACE;
    context_ = EGL_NO_CONTEXT;
}

void Renderer::uploadGame(const uint32_t *pixels, int pitch) {
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Emulator::kFrameW, Emulator::kEyeH, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

// Patron de ajuste: rejilla, circulo y tres cuadros a distinta profundidad.
void Renderer::uploadPattern() {
    constexpr int W = Emulator::kEyeW, H = Emulator::kEyeH;
    static std::vector<uint32_t> img;
    if (img.empty()) {
        img.assign(W * 2 * H, 0);
        for (int eye = 0; eye < 2; eye++) {
            auto put = [&](int x, int y, int level) {
                if (x >= 0 && y >= 0 && x < W && y < H)
                    img[y * W * 2 + eye * W + x] = 0xFF000000u | uint32_t(level) * 0x010101u;
            };
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    const int dx = std::abs(x * 2 - (W - 1)) / 2, dy = std::abs(y * 2 - (H - 1)) / 2;
                    const bool frame = x < 2 || y < 2 || x >= W - 2 || y >= H - 2;
                    const bool cross = (dx < 1 && dy < 24) || (dy < 1 && dx < 24);
                    const bool circle = std::fabs(std::sqrt(float(dx * dx + dy * dy)) - 84) < .8f;
                    put(x, y, frame || cross ? 255 : circle ? 170 : (dx % 24 == 0 || dy % 24 == 0) ? 60 : 0);
                }
            // Paralaje: cerca, en el plano de la pantalla y lejos.
            const int shift[3] = {4, 0, -4};
            for (int k = 0; k < 3; k++) {
                const int cx = W / 2 + (k - 1) * 72 + (eye ? -shift[k] : shift[k]);
                for (int y = -14; y < 14; y++)
                    for (int x = -14; x < 14; x++)
                        put(cx + x, H / 2 + 54 + y, std::max(std::abs(x), std::abs(y)) > 10 ? 255 : 110);
            }
        }
    }
    uploadGame(img.data(), W * 2);
}

void Renderer::draw(const View &v, const float tint[3], Osd &osd, bool game) {
    EGLint w = 0, h = 0;
    eglQuerySurface(display_, surface_, EGL_WIDTH, &w);
    eglQuerySurface(display_, surface_, EGL_HEIGHT, &h);
    w_ = w;
    h_ = h;
    if (osd.takeDirty()) {
        glActiveTexture(GL_TEXTURE1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Osd::W, Osd::H, GL_RG, GL_UNSIGNED_BYTE, osd.data());
    }
    const float mmX = 25.4f / dpiX_, mmY = 25.4f / dpiY_;
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glUniform2f(uMm_, mmX, mmY);
    glUniform2f(uHalf_, v.width / 2, v.width / 2 * Emulator::kEyeH / Emulator::kEyeW);
    glUniform1f(uLens_, v.lens);
    glUniform3fv(uTint_, 1, tint);
    glUniform2f(uOn_, game ? 1.f : 0.f, osd.visible() ? 1.f : 0.f);
    const float cx[2] = {w / 2.f + v.lx / mmX, w / 2.f + v.rx / mmX}, cy[2] = {h / 2.f + v.ly / mmY, h / 2.f + v.ry / mmY};
    // Cada ojo solo puede dibujar en su lado del punto medio entre las dos imagenes.
    const int split = std::clamp(int(std::lround((cx[0] + cx[1]) / 2)), 0, int(w));
    for (int eye = 0; eye < 2; eye++) {
        glScissor(eye ? split : 0, 0, eye ? w - split : split, h);
        glUniform2f(uCenter_, cx[eye], cy[eye]);
        glUniform1f(uEye_, float(eye));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
}

bool Renderer::swap() { return eglSwapBuffers(display_, surface_); }
