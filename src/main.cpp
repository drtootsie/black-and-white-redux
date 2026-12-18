#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif
#if defined(WINAPI_FAMILY) && (WINAPI_FAMILY == WINAPI_FAMILY_APP)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
int SDL_main(int argc, char* argv[]);
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return SDL_WinRTRunApp(SDL_main, nullptr);
}
#endif
#include <cmath>
#include <cstdint>

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) return 1;

    SDL_Window* window = SDL_CreateWindow(
        "Black & White Redux - Creature God-Game",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window) { SDL_Quit(); return 1; }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) { SDL_DestroyWindow(window); SDL_Quit(); return 1; }
    SDL_RenderSetLogicalSize(renderer, 1280, 720);

    float hx = 640.0f, hy = 360.0f;
    float cx = 520.0f, cy = 420.0f;
    float alignment = 0.0f;
    bool running = true;
    uint64_t last = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (running) {
        uint64_t now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>((now - last) / freq);
        if (dt > 0.05f) dt = 0.05f;
        last = now;

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.sym == SDLK_ESCAPE) running = false;
                if (e.key.keysym.sym == SDLK_1) { alignment += 0.2f; if (alignment > 1.0f) alignment = 1.0f; }
                if (e.key.keysym.sym == SDLK_2) { alignment -= 0.2f; if (alignment < -1.0f) alignment = -1.0f; }
            }
        }

        const uint8_t* keys = SDL_GetKeyboardState(nullptr);
        float dx = 0.0f, dy = 0.0f;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) dx -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) dx += 1.0f;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) dy -= 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) dy += 1.0f;
        hx += dx * 340.0f * dt;
        hy += dy * 340.0f * dt;

        cx += (hx - 60.0f - cx) * 1.8f * dt;
        cy += (hy + 40.0f - cy) * 1.8f * dt;

        SDL_SetRenderDrawColor(renderer, 18, 21, 33, 255);
        SDL_RenderClear(renderer);

        SDL_Rect village{440, 220, 400, 280};
        SDL_SetRenderDrawColor(renderer, 30, 58, 48, 255);
        SDL_RenderFillRect(renderer, &village);
        SDL_SetRenderDrawColor(renderer, alignment >= 0.0f ? 56 : 239, alignment >= 0.0f ? 189 : 68, alignment >= 0.0f ? 248 : 68, 255);
        SDL_RenderDrawRect(renderer, &village);

        SDL_Rect creature{static_cast<int>(cx - 22), static_cast<int>(cy - 22), 44, 44};
        SDL_SetRenderDrawColor(renderer, alignment >= 0.0f ? 250 : 220, alignment >= 0.0f ? 204 : 38, alignment >= 0.0f ? 21 : 38, 255);
        SDL_RenderFillRect(renderer, &creature);

        SDL_Rect hand{static_cast<int>(hx - 12), static_cast<int>(hy - 12), 24, 24};
        SDL_SetRenderDrawColor(renderer, 248, 250, 252, 255);
        SDL_RenderFillRect(renderer, &hand);

        SDL_RenderPresent(renderer);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
