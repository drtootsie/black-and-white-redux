#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif
#if defined(WINAPI_FAMILY) && (WINAPI_FAMILY == WINAPI_FAMILY_APP)
#include <windows.h>
int SDL_main(int argc, char* argv[]);
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return SDL_WinRTRunApp(SDL_main, nullptr);
}
#endif

#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

SDL_Color color_for_object(bw::ObjectKind kind) {
    switch (kind) {
    case bw::ObjectKind::Villager: return {244, 213, 141, 255};
    case bw::ObjectKind::Tree:     return {34, 139, 78, 255};
    case bw::ObjectKind::Rock:     return {130, 140, 155, 255};
    case bw::ObjectKind::Fish:     return {56, 189, 248, 255};
    case bw::ObjectKind::Grain:    return {234, 179, 8, 255};
    }
    return {255, 255, 255, 255};
}

void draw_circle_outline(SDL_Renderer* renderer, int cx, int cy, int radius) {
    constexpr int kSegments = 24;
    for (int i = 0; i < kSegments; ++i) {
        float a0 = static_cast<float>(i) * 6.2831853f / kSegments;
        float a1 = static_cast<float>(i + 1) * 6.2831853f / kSegments;
        SDL_RenderDrawLine(
            renderer,
            cx + static_cast<int>(std::cos(a0) * radius),
            cy + static_cast<int>(std::sin(a0) * radius),
            cx + static_cast<int>(std::cos(a1) * radius),
            cy + static_cast<int>(std::sin(a1) * radius));
    }
}

SDL_GameController* open_first_controller() {
    int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        if (SDL_IsGameController(i)) {
            if (SDL_GameController* pad = SDL_GameControllerOpen(i)) {
                return pad;
            }
        }
    }
    return nullptr;
}

} // namespace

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

    SDL_GameController* controller = open_first_controller();

    bw::World world;
    world.init_default_objects();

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
            if (e.type == SDL_CONTROLLERDEVICEADDED && !controller) {
                if (SDL_IsGameController(e.cdevice.which)) {
                    controller = SDL_GameControllerOpen(e.cdevice.which);
                }
            }
            if (e.type == SDL_CONTROLLERDEVICEREMOVED && controller) {
                SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller));
                if (e.cdevice.which == id) {
                    SDL_GameControllerClose(controller);
                    controller = open_first_controller();
                }
            }
            if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                    world.try_grab_or_release();
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                    world.alignment = std::min(1.0f, world.alignment + 0.2f);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                    world.alignment = std::max(-1.0f, world.alignment - 0.2f);
                }
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (e.key.keysym.sym == SDLK_ESCAPE) running = false;
                if (e.key.keysym.sym == SDLK_SPACE) world.try_grab_or_release();
                if (e.key.keysym.sym == SDLK_1) world.alignment = std::min(1.0f, world.alignment + 0.2f);
                if (e.key.keysym.sym == SDLK_2) world.alignment = std::max(-1.0f, world.alignment - 0.2f);
            }
        }

        bw::Vec2 move{0.0f, 0.0f};
        if (controller) {
            int16_t lx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
            int16_t ly = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
            move = bw::World::normalize_stick(lx, ly);
        }

        const uint8_t* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) move.x -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) move.x += 1.0f;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) move.y -= 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) move.y += 1.0f;

        world.update_hand(move, dt);
        world.step(dt);

        SDL_SetRenderDrawColor(renderer, 18, 21, 33, 255);
        SDL_RenderClear(renderer);

        // Village square + alignment-colored influence border
        SDL_Rect village{440, 220, 400, 280};
        SDL_SetRenderDrawColor(renderer, 30, 58, 48, 255);
        SDL_RenderFillRect(renderer, &village);
        SDL_SetRenderDrawColor(
            renderer,
            world.alignment >= 0.0f ? 56 : 239,
            world.alignment >= 0.0f ? 189 : 68,
            world.alignment >= 0.0f ? 248 : 68,
            255);
        SDL_RenderDrawRect(renderer, &village);

        // Eastern pond & southern grain field
        SDL_Rect pond{930, 400, 160, 130};
        SDL_SetRenderDrawColor(renderer, 20, 62, 92, 255);
        SDL_RenderFillRect(renderer, &pond);
        SDL_Rect field{540, 510, 160, 80};
        SDL_SetRenderDrawColor(renderer, 74, 64, 28, 255);
        SDL_RenderFillRect(renderer, &field);

        const bw::WorldObject* hovered = world.find_nearest_grabbable();
        for (const auto& obj : world.objects) {
            int size = static_cast<int>(obj.radius * 2.0f);
            int lift = obj.held ? 8 : 0;
            if (obj.held) {
                SDL_Rect shadow{
                    static_cast<int>(obj.pos.x - obj.radius),
                    static_cast<int>(obj.pos.y - obj.radius + 6),
                    size, size};
                SDL_SetRenderDrawColor(renderer, 10, 12, 20, 255);
                SDL_RenderFillRect(renderer, &shadow);
            }
            SDL_Rect rect{
                static_cast<int>(obj.pos.x - obj.radius),
                static_cast<int>(obj.pos.y - obj.radius) - lift,
                size, size};
            SDL_Color c = color_for_object(obj.kind);
            SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
            SDL_RenderFillRect(renderer, &rect);

            if (hovered && hovered->id == obj.id) {
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                draw_circle_outline(
                    renderer,
                    static_cast<int>(obj.pos.x),
                    static_cast<int>(obj.pos.y),
                    static_cast<int>(obj.radius + 5));
            }
        }

        // Creature
        SDL_Rect creature{
            static_cast<int>(world.creature_pos.x - 22),
            static_cast<int>(world.creature_pos.y - 22),
            44, 44};
        SDL_SetRenderDrawColor(
            renderer,
            world.alignment >= 0.0f ? 250 : 220,
            world.alignment >= 0.0f ? 204 : 38,
            world.alignment >= 0.0f ? 21 : 38,
            255);
        SDL_RenderFillRect(renderer, &creature);

        // God Hand cursor (filled when holding, outlined ring when open)
        int hx = static_cast<int>(world.hand.pos.x);
        int hy = static_cast<int>(world.hand.pos.y);
        SDL_SetRenderDrawColor(
            renderer,
            world.alignment >= 0.0f ? 186 : 248,
            world.alignment >= 0.0f ? 230 : 113,
            world.alignment >= 0.0f ? 253 : 113,
            255);
        draw_circle_outline(renderer, hx, hy, static_cast<int>(world.hand.grab_radius));
        SDL_Rect hand_rect{hx - 10, hy - 10, 20, 20};
        if (world.hand.held_id != -1) {
            SDL_RenderFillRect(renderer, &hand_rect);
        } else {
            SDL_RenderDrawRect(renderer, &hand_rect);
        }

        SDL_RenderPresent(renderer);
    }

    if (controller) SDL_GameControllerClose(controller);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
