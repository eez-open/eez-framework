/*
 * eez-framework
 *
 * MIT License
 * Copyright 2024 Envox d.o.o.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifdef __cplusplus
    #ifdef __has_include
        #if __has_include("eez-framework-conf.h")
            #include "eez-framework-conf.h"
        #endif
    #endif
#endif

#if ARDUINO
    #define EEZ_FOR_LVGL 1
    #ifndef LV_LVGL_H_INCLUDE_SIMPLE
        #define LV_LVGL_H_INCLUDE_SIMPLE
    #endif
    #include <Arduino.h>
#endif

#if EEZ_FOR_LVGL
    #define EEZ_OPTION_GUI 0
#endif

#ifndef EEZ_OPTION_THREADS
    #define EEZ_OPTION_THREADS 1
#endif

// Emscripten built without -pthread has no threads: a thread function is
// called once in every main loop iteration (eez_system_tick), so it does one
// iteration and returns, and nothing waits. With -pthread the threads are
// real threads, as on the other platforms.
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    #define EEZ_EMSCRIPTEN_NO_THREADS 1
#else
    #define EEZ_EMSCRIPTEN_NO_THREADS 0
#endif

#ifndef EEZ_OPTION_GUI
    #define EEZ_OPTION_GUI 1
#endif

#ifndef OPTION_KEYBOARD
    #define OPTION_KEYBOARD 0
#endif

#ifndef OPTION_MOUSE
    #define OPTION_MOUSE 0
#endif

#ifndef OPTION_KEYPAD
    #define OPTION_KEYPAD 0
#endif

#if EEZ_OPTION_GUI
    #ifdef __cplusplus
        #ifdef __has_include
            #if __has_include("eez-framework-gui-conf.h")
                #include <eez-framework-gui-conf.h>
            #endif
        #endif
    #endif
    
    #ifndef EEZ_OPTION_GUI_ANIMATIONS
        #define EEZ_OPTION_GUI_ANIMATIONS 1
    #endif

    // Vector fonts: fonts drawn from a TrueType or OpenType font file at
    // runtime with FreeType and HarfBuzz (third_party/CMakeLists.txt builds and
    // links them). Without it a vector font draws nothing.
    #ifndef EEZ_OPTION_GUI_VECTOR_FONTS
        #define EEZ_OPTION_GUI_VECTOR_FONTS 0
    #endif

    #ifndef EEZ_USE_SDL
        #define EEZ_USE_SDL 1
    #endif
#endif

#ifndef EEZ_FOR_LVGL_LZ4_OPTION
    #define EEZ_FOR_LVGL_LZ4_OPTION 1
#endif

#ifndef EEZ_FOR_LVGL_SHA256_OPTION
    #define EEZ_FOR_LVGL_SHA256_OPTION 1
#endif

#define EEZ_UNUSED(x) (void)(x)

/* ============================
   Portable diagnostic helpers
   ============================ */

/* Detect Clang */
#if defined(__clang__)
    #define DIAG_PRAGMA(x) _Pragma(#x)
    #define DIAG_PUSH      DIAG_PRAGMA(clang diagnostic push)
    #define DIAG_POP       DIAG_PRAGMA(clang diagnostic pop)
    #define DIAG_IGNORE(w) DIAG_PRAGMA(clang diagnostic ignored w)
    #define DIAG_IGNORE_GCC(w) /* GCC-only warning, unknown to Clang */

/* Detect GCC (but not Clang masquerading as GCC) */
#elif defined(__GNUC__)
    #define DIAG_PRAGMA(x) _Pragma(#x)
    #define DIAG_PUSH      DIAG_PRAGMA(GCC diagnostic push)
    #define DIAG_POP       DIAG_PRAGMA(GCC diagnostic pop)
    #define DIAG_IGNORE(w) DIAG_PRAGMA(GCC diagnostic ignored w)
    #define DIAG_IGNORE_GCC(w) DIAG_IGNORE(w)

/* Detect MSVC */
#elif defined(_MSC_VER)
    #define DIAG_PRAGMA(x) __pragma(x)
    #define DIAG_PUSH      DIAG_PRAGMA(warning(push))
    #define DIAG_POP       DIAG_PRAGMA(warning(pop))

    /* Convert GCC/Clang-style flags to MSVC warning numbers if needed */
    #define DIAG_IGNORE(w) /* no-op unless you map flags manually */
    #define DIAG_IGNORE_GCC(w)

/* Fallback: unknown compiler → no-op */
#else
    #define DIAG_PUSH
    #define DIAG_POP
    #define DIAG_IGNORE(w)
    #define DIAG_IGNORE_GCC(w)
#endif

#ifndef EXTRAM_DATA
#define EXTRAM_DATA
#endif