// Ajustes del sistema para que el hilo del emulador responda siempre rapido.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

class Tuning {
public:
    // Llamar desde el propio hilo: prioridad alta y nucleos rapidos.
    void begin();
    // Informa al sistema de lo que ha tardado el fotograma, para que no baje la frecuencia.
    void report(int64_t nanoseconds);
    void end();

private:
    void *session_ = nullptr;
};
