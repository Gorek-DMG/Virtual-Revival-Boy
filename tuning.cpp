// SPDX-License-Identifier: GPL-2.0-or-later
#include "tuning.h"

#include <dlfcn.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <vector>

// API de rendimiento de Android 13+; se busca en marcha para seguir valiendo en versiones anteriores.
namespace {
using GetManager = void *(*)();
using CreateSession = void *(*)(void *manager, const int32_t *threads, size_t count, int64_t targetNanos);
using Report = int (*)(void *session, int64_t nanos);
using CloseSession = void (*)(void *session);

void *symbol(const char *name) {
    static void *lib = dlopen("libandroid.so", RTLD_NOW);
    return lib ? dlsym(lib, name) : nullptr;
}

// Deja el hilo fuera de los nucleos lentos: con tan poca carga el sistema tiende a
// mandarlo a uno de ellos, y cada fotograma tardaria varias veces mas.
void useFastCores() {
    std::vector<long> freq;
    for (int i = 0; i < 32; i++) {
        char path[96];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", i);
        FILE *f = fopen(path, "r");
        if (!f)
            break;
        long hz = 0;
        if (fscanf(f, "%ld", &hz) != 1)
            hz = 0;
        fclose(f);
        freq.push_back(hz);
    }
    if (freq.empty())
        return;
    const long slowest = *std::min_element(freq.begin(), freq.end()), fastest = *std::max_element(freq.begin(), freq.end());
    if (slowest <= 0 || slowest == fastest)
        return;
    cpu_set_t set;
    CPU_ZERO(&set);
    for (size_t i = 0; i < freq.size(); i++)
        if (freq[i] > slowest)
            CPU_SET(i, &set);
    sched_setaffinity(0, sizeof set, &set);
}
} // namespace

void Tuning::begin() {
    prctl(PR_SET_TIMERSLACK, 1UL);
    setpriority(PRIO_PROCESS, 0, -10); // en Linux/Android afecta solo a este hilo
    useFastCores();
    auto manager = reinterpret_cast<GetManager>(symbol("APerformanceHint_getManager"));
    auto create = reinterpret_cast<CreateSession>(symbol("APerformanceHint_createSession"));
    if (manager && create)
        if (void *m = manager()) {
            const int32_t me = gettid();
            session_ = create(m, &me, 1, 3000000); // objetivo: 3 ms por fotograma
        }
}
void Tuning::report(int64_t nanos) {
    static auto send = reinterpret_cast<Report>(symbol("APerformanceHint_reportActualWorkDuration"));
    if (session_ && send && nanos > 0)
        send(session_, nanos);
}
void Tuning::end() {
    auto close = reinterpret_cast<CloseSession>(symbol("APerformanceHint_closeSession"));
    if (session_ && close)
        close(session_);
    session_ = nullptr;
}
