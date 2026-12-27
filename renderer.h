// Dibuja las dos imagenes con OpenGL ES 3, cada una centrada donde diga el ajuste.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cstdint>

#include "osd.h"
#include "ui.h"

class Renderer {
public:
    // window == 0 crea una superficie invisible de w x h (para las pruebas).
    bool open(EGLNativeWindowType window, int w = 0, int h = 0);
    void close();
    bool ready() const { return surface_ != EGL_NO_SURFACE; }

    void setDpi(float x, float y) { dpiX_ = x; dpiY_ = y; }
    void uploadGame(const uint32_t *pixels, int pitch);
    void uploadPattern();
    void draw(const View &view, const float color[3], Osd &osd, bool game);
    bool swap();

    int width() const { return w_; }
    int height() const { return h_; }

private:
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLContext context_ = EGL_NO_CONTEXT;
    EGLSurface surface_ = EGL_NO_SURFACE;
    int w_ = 0, h_ = 0;
    float dpiX_ = 400, dpiY_ = 400;
    GLuint program_ = 0, game_ = 0, osd_ = 0, vao_ = 0;
    GLint uCenter_ = -1, uMm_ = -1, uHalf_ = -1, uLens_ = -1, uEye_ = -1, uTint_ = -1, uOn_ = -1;
};
