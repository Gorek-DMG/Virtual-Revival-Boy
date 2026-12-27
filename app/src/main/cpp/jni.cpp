// Puente entre la app (Java) y el motor.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <android/native_window_jni.h>
#include <jni.h>

#include <string>
#include <vector>

#include "engine.h"

static JavaVM *vm;
static jclass bridge;
static jmethodID onRequest;
static Engine *engine;
static ANativeWindow *window;

static std::string text(JNIEnv *env, jstring s) {
    if (!s)
        return "";
    const char *c = env->GetStringUTFChars(s, nullptr);
    std::string r = c ? c : "";
    if (c)
        env->ReleaseStringUTFChars(s, c);
    return r;
}
// KeyEvent/MotionEvent.getEventTime() y steady_clock comparten el reloj CLOCK_MONOTONIC.
static Engine::Clock::time_point when(jlong uptimeMs) { return Engine::Clock::time_point(std::chrono::milliseconds(uptimeMs)); }

// El motor vive lo que viva la app; con la pantalla cerrada solo duerme.
static void start(JNIEnv *env, jclass, jstring dir) {
    if (engine)
        return;
    engine = new Engine;
    engine->onThreadStart = [] {
        JNIEnv *e;
        vm->AttachCurrentThread(&e, nullptr);
    };
    engine->onThreadEnd = [] { vm->DetachCurrentThread(); };
    engine->onRequest = [](Request r, int arg) {
        JNIEnv *e;
        if (vm->GetEnv(reinterpret_cast<void **>(&e), JNI_VERSION_1_6) != JNI_OK)
            return;
        e->CallStaticVoidMethod(bridge, onRequest, jint(r), jint(arg));
        if (e->ExceptionCheck())
            e->ExceptionClear();
    };
    engine->start(text(env, dir));
}
static void setSurface(JNIEnv *env, jclass, jobject surface) {
    ANativeWindow *fresh = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    if (engine)
        engine->setWindow(fresh);
    if (window)
        ANativeWindow_release(window);
    window = fresh;
}
static void setScreen(JNIEnv *, jclass, jfloat x, jfloat y, jfloat hz) {
    if (engine)
        engine->setScreen(x, y, hz);
}
static void setActive(JNIEnv *, jclass, jboolean active) {
    if (engine)
        engine->setActive(active);
}
static void loadGame(JNIEnv *env, jclass, jbyteArray rom, jstring name) {
    std::vector<uint8_t> data(rom ? size_t(env->GetArrayLength(rom)) : 0);
    if (!data.empty())
        env->GetByteArrayRegion(rom, 0, jsize(data.size()), reinterpret_cast<jbyte *>(data.data()));
    if (engine)
        engine->loadGame(std::move(data), text(env, name));
}
static void setGames(JNIEnv *env, jclass, jobjectArray names) {
    std::vector<std::string> list;
    for (jsize i = 0; i < env->GetArrayLength(names); i++) {
        auto s = static_cast<jstring>(env->GetObjectArrayElement(names, i));
        list.push_back(text(env, s));
        env->DeleteLocalRef(s);
    }
    if (engine)
        engine->setGames(std::move(list));
}
static void open(JNIEnv *, jclass, jint what) {
    if (engine)
        engine->open(Engine::Open(what));
}
static void button(JNIEnv *, jclass, jint bit, jboolean down, jlong time) {
    if (engine)
        engine->button(uint32_t(bit), down, when(time));
}
static void sticks(JNIEnv *, jclass, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jint extra, jlong time) {
    if (engine)
        engine->sticks(lx, ly, rx, ry, uint32_t(extra), when(time));
}
static void releaseAll(JNIEnv *, jclass) {
    if (engine)
        engine->releaseAll();
}
static void setNintendo(JNIEnv *, jclass, jboolean nintendo) {
    if (engine)
        engine->setNintendo(nintendo);
}

static void setSpanish(JNIEnv *, jclass, jboolean spanish) { gSpanish = spanish; }

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM *v, void *) {
    vm = v;
    JNIEnv *env;
    if (vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK)
        return JNI_ERR;
    jclass c = env->FindClass("io/github/virtualrevivalboy/Native");
    if (!c)
        return JNI_ERR;
    bridge = static_cast<jclass>(env->NewGlobalRef(c));
    onRequest = env->GetStaticMethodID(c, "onRequest", "(II)V");
#define M(name, sig) {const_cast<char *>(#name), const_cast<char *>(sig), reinterpret_cast<void *>(name)}
    const JNINativeMethod methods[] = {
        M(start, "(Ljava/lang/String;)V"), M(setSurface, "(Landroid/view/Surface;)V"),
        M(setScreen, "(FFF)V"), M(setActive, "(Z)V"), M(loadGame, "([BLjava/lang/String;)V"),
        M(setGames, "([Ljava/lang/String;)V"), M(open, "(I)V"), M(button, "(IZJ)V"),
        M(sticks, "(FFFFIJ)V"), M(releaseAll, "()V"), M(setNintendo, "(Z)V"),
        M(setSpanish, "(Z)V")};
#undef M
    if (!onRequest || env->RegisterNatives(c, methods, sizeof(methods) / sizeof(methods[0])) != JNI_OK)
        return JNI_ERR;
    return JNI_VERSION_1_6;
}
