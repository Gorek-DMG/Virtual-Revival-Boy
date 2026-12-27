cmake_minimum_required(VERSION 3.18)
project(virtualrevivalboy C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Nucleo Beetle VB (Mednafen), copiado de libretro/beetle-vb-libretro 3d8052c.
set(VB ${CMAKE_CURRENT_SOURCE_DIR}/beetle-vb)
set(M ${VB}/mednafen)
add_library(beetlevb STATIC
    ${VB}/libretro.cpp ${VB}/libretro_vr.cpp ${M}/mempatcher.cpp ${M}/hw_cpu/v810/v810_cpu.cpp
    ${M}/hw_cpu/v810/fpu-new/softfloat.c ${M}/sound/Blip_Buffer.c ${M}/state.c ${M}/settings.c
    ${M}/vb/vsu.c ${M}/vb/input.c ${M}/vb/timer.c ${M}/vb/vip.c
    ${VB}/libretro-common/compat/compat_strl.c ${VB}/libretro-common/compat/compat_snprintf.c)
target_include_directories(beetlevb PUBLIC ${VB}/libretro-common/include
    PRIVATE ${VB} ${M} ${M}/include ${M}/hw_cpu)
target_compile_definitions(beetlevb PRIVATE WANT_32BPP __LIBRETRO__ NDEBUG INLINE=inline
    MEDNAFEN_VERSION="0.9.31" MEDNAFEN_VERSION_NUMERIC=931)
target_compile_options(beetlevb PRIVATE -O3 -w -fno-strict-aliasing -funroll-loops)

set(ENGINE emulator.cpp audio.cpp osd.cpp ui.cpp renderer.cpp engine.cpp)

if(ANDROID)
    add_library(virtualrevivalboy SHARED ${ENGINE} tuning.cpp jni.cpp)
    target_link_libraries(virtualrevivalboy beetlevb android log EGL GLESv3 aaudio)
    target_link_options(virtualrevivalboy PRIVATE -Wl,-z,max-page-size=16384 -Wl,--gc-sections)
    target_compile_options(virtualrevivalboy PRIVATE -O2 -Wall -Wextra -fvisibility=hidden)
endif()
