#pragma once
#include <SDL3/SDL.h>

// Seconds since the app started (shared by the UI, input and MIDI threads).
inline double AppNow() {
    static const Uint64 t0 = SDL_GetPerformanceCounter();
    return double(SDL_GetPerformanceCounter() - t0) / double(SDL_GetPerformanceFrequency());
}
