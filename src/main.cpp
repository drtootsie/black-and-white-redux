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

#include "god_hand.hpp"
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

SDL_Color color_for_miracle(bw::MiracleKind kind) {
    switch (kind) {
    case bw::MiracleKind::FoodBounty: return {250, 204, 21, 255};
    case bw::MiracleKind::RainCloud:  return {56, 189, 248, 255};
    case bw::MiracleKind::Fireball:   return {239, 68, 68, 255};
    case bw::MiracleKind::HealWave:   return {52, 211, 153, 255};
    case bw::MiracleKind::None:       return {255, 255, 255, 255};
    }
    return {255, 255, 255, 255};
}

SDL_Color color_for_leash(bw::LeashKind leash) {
    switch (leash) {
    case bw::LeashKind::Learning:   return {56, 189, 248, 255};
    case bw::LeashKind::Compassion: return {52, 211, 153, 255};
    case bw::LeashKind::Aggression: return {239, 68, 68, 255};
    case bw::LeashKind::None:       return {148, 163, 184, 255};
    }
    return {148, 163, 184, 255};
}

SDL_Color color_for_creature_miracle(bw::CreatureMiracle m) {
    switch (m) {
    case bw::CreatureMiracle::Water:    return {56, 189, 248, 255};
    case bw::CreatureMiracle::Food:     return {250, 204, 21, 255};
    case bw::CreatureMiracle::Fireball: return {239, 68, 68, 255};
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
    bool lt_down = false;
    bool rt_down = false;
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
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) {
                    world.wheel_open = true;
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) {
                    world.recording_gesture = true;
                    world.gesture_points.clear();
                    world.record_gesture_point(world.hand.pos);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
                    world.wheel_open = false;
                    world.recording_gesture = false;
                    world.gesture_points.clear();
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_X) {
                    world.pet_creature();
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_Y) {
                    world.slap_creature();
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                    world.cycle_creature(-1);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                    world.cycle_creature(1);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                    world.alignment = std::min(1.0f, world.alignment + 0.2f);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                    world.alignment = std::max(-1.0f, world.alignment - 0.2f);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) {
                    world.cycle_creature_leash(1);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                    world.command_creature_chore_at(world.hand.pos);
                }
            }
            if (e.type == SDL_CONTROLLERBUTTONUP) {
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER && world.wheel_open) {
                    world.wheel_open = false;
                    world.cast_miracle(world.wheel_selection, world.hand.pos);
                } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER && world.recording_gesture) {
                    world.finish_gesture();
                }
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (e.key.keysym.sym == SDLK_ESCAPE) running = false;
                if (e.key.keysym.sym == SDLK_SPACE) world.try_grab_or_release();
                if (e.key.keysym.sym == SDLK_e) world.wheel_open = true;
                if (e.key.keysym.sym == SDLK_q) {
                    world.recording_gesture = true;
                    world.gesture_points.clear();
                    world.record_gesture_point(world.hand.pos);
                }
                if (e.key.keysym.sym == SDLK_b) {
                    world.wheel_open = false;
                    world.recording_gesture = false;
                    world.gesture_points.clear();
                }
                if (e.key.keysym.sym == SDLK_f) world.pet_creature();
                if (e.key.keysym.sym == SDLK_g) world.slap_creature();
                if (e.key.keysym.sym == SDLK_l) world.cycle_creature_leash(1);
                if (e.key.keysym.sym == SDLK_c) world.command_creature_chore_at(world.hand.pos);
                if (e.key.keysym.sym == SDLK_m) world.trigger_creature_best_miracle(world.hand.pos);
                if (e.key.keysym.sym == SDLK_LEFTBRACKET) world.cycle_creature(-1);
                if (e.key.keysym.sym == SDLK_RIGHTBRACKET) world.cycle_creature(1);
                if (e.key.keysym.sym == SDLK_1) world.alignment = std::min(1.0f, world.alignment + 0.2f);
                if (e.key.keysym.sym == SDLK_2) world.alignment = std::max(-1.0f, world.alignment - 0.2f);
            }
            if (e.type == SDL_KEYUP) {
                if (e.key.keysym.sym == SDLK_e && world.wheel_open) {
                    world.wheel_open = false;
                    world.cast_miracle(world.wheel_selection, world.hand.pos);
                } else if (e.key.keysym.sym == SDLK_q && world.recording_gesture) {
                    world.finish_gesture();
                }
            }
        }

        bw::Vec2 move{0.0f, 0.0f};
        bw::Vec2 right_stick{0.0f, 0.0f};
        if (controller) {
            int16_t lx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
            int16_t ly = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
            move = bw::World::normalize_stick(lx, ly);

            int16_t rx = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTX);
            int16_t ry = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTY);
            right_stick = bw::World::normalize_stick(rx, ry);

            int16_t lt = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
            int16_t rt = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            bool lt_now = lt > 16000;
            bool rt_now = rt > 16000;
            if (lt_now && !lt_down) {
                world.cycle_creature_leash(1);
            }
            if (rt_now && !rt_down) {
                world.trigger_creature_best_miracle(world.hand.pos);
            }
            lt_down = lt_now;
            rt_down = rt_now;
        }

        const uint8_t* keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) move.x -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) move.x += 1.0f;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) move.y -= 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) move.y += 1.0f;

        if (world.wheel_open) {
            float r_mag_sq = right_stick.x * right_stick.x + right_stick.y * right_stick.y;
            bw::Vec2 wheel_input = (r_mag_sq >= 0.35f * 0.35f) ? right_stick : move;
            world.wheel_selection = bw::World::select_wheel_miracle(wheel_input, world.wheel_selection);
            world.update_hand({0.0f, 0.0f}, dt);
        } else {
            world.update_hand(move, dt);
            if (world.recording_gesture) {
                world.record_gesture_point(world.hand.pos);
            }
        }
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

        // Village Gate & Guard defense indicator
        int gx = static_cast<int>(world.village.gate_pos.x);
        int gy = static_cast<int>(world.village.gate_pos.y);
        SDL_Color gate_col = world.village.gate_guarded
            ? SDL_Color{56, 189, 248, 255}
            : SDL_Color{148, 163, 184, 255};
        SDL_SetRenderDrawColor(renderer, gate_col.r, gate_col.g, gate_col.b, 255);
        SDL_Rect gate_left{gx - 24, gy - 10, 8, 20};
        SDL_Rect gate_right{gx + 16, gy - 10, 8, 20};
        SDL_RenderFillRect(renderer, &gate_left);
        SDL_RenderFillRect(renderer, &gate_right);
        SDL_Rect gate_bar_bg{gx - 20, gy - 18, 40, 4};
        SDL_SetRenderDrawColor(renderer, 30, 41, 59, 255);
        SDL_RenderFillRect(renderer, &gate_bar_bg);
        SDL_Rect gate_bar_fill{gx - 20, gy - 18,
            static_cast<int>(std::max(0.0f, std::min(100.0f, world.village.gate_defense)) * 0.4f), 4};
        SDL_SetRenderDrawColor(renderer, gate_col.r, gate_col.g, gate_col.b, 255);
        SDL_RenderFillRect(renderer, &gate_bar_fill);

        // Glowing Influence Ring around player's Totem
        int tx = static_cast<int>(world.village.totem_pos.x);
        int ty = static_cast<int>(world.village.totem_pos.y);
        int inf_r = static_cast<int>(world.village.influence_radius);
        SDL_SetRenderDrawColor(
            renderer,
            world.alignment >= 0.0f ? 56 : 239,
            world.alignment >= 0.0f ? 189 : 68,
            world.alignment >= 0.0f ? 248 : 68,
            255);
        draw_circle_outline(renderer, tx, ty, inf_r);
        draw_circle_outline(renderer, tx, ty, inf_r + 2);

        // Neutral / Converted Towns
        for (const auto& town : world.neutral_towns) {
            int ntx = static_cast<int>(town.pos.x);
            int nty = static_cast<int>(town.pos.y);
            SDL_Color tc{148, 163, 184, 255};
            if (town.converted) {
                tc = (town.fear > 50.0f) ? SDL_Color{239, 68, 68, 255} : SDL_Color{56, 189, 248, 255};
            }
            SDL_SetRenderDrawColor(renderer, tc.r, tc.g, tc.b, 255);
            draw_circle_outline(renderer, ntx, nty, static_cast<int>(town.radius));
            if (town.converted) {
                draw_circle_outline(renderer, ntx, nty, static_cast<int>(town.radius * 2.0f));
            }
            SDL_Rect hall{ntx - 12, nty - 12, 24, 24};
            SDL_RenderFillRect(renderer, &hall);

            // Belief progress bar above town
            SDL_Rect bar_bg{ntx - 25, nty - static_cast<int>(town.radius) - 12, 50, 6};
            SDL_SetRenderDrawColor(renderer, 30, 41, 59, 255);
            SDL_RenderFillRect(renderer, &bar_bg);
            int fill_w = static_cast<int>(std::max(0.0f, std::min(100.0f, town.belief)) * 0.5f);
            SDL_Rect bar_fill{ntx - 25, nty - static_cast<int>(town.radius) - 12, fill_w, 6};
            SDL_SetRenderDrawColor(renderer, tc.r, tc.g, tc.b, 255);
            SDL_RenderFillRect(renderer, &bar_fill);
        }

        // Village Totem & Worship Ring
        int pulse_r = static_cast<int>(bw::World::kTotemWorshipRadius +
            (world.village.worshipping_count > 0 ? std::sin(world.village.worship_pulse) * 4.0f : 0.0f));
        SDL_SetRenderDrawColor(
            renderer,
            world.village.worshipping_count > 0 ? 56 : 94,
            world.village.worshipping_count > 0 ? 189 : 114,
            world.village.worshipping_count > 0 ? 248 : 132,
            255);
        draw_circle_outline(renderer, tx, ty, pulse_r);
        SDL_SetRenderDrawColor(renderer, 120, 113, 108, 255);
        draw_circle_outline(renderer, tx, ty, static_cast<int>(bw::World::kTotemDropRadius));
        SDL_Rect totem_base{tx - 10, ty - 16, 20, 32};
        SDL_SetRenderDrawColor(renderer, 168, 162, 158, 255);
        SDL_RenderFillRect(renderer, &totem_base);
        SDL_Rect totem_cap{tx - 6, ty - 22, 12, 8};
        SDL_SetRenderDrawColor(
            renderer,
            world.alignment >= 0.0f ? 56 : 239,
            world.alignment >= 0.0f ? 189 : 68,
            world.alignment >= 0.0f ? 248 : 68,
            255);
        SDL_RenderFillRect(renderer, &totem_cap);

        const bw::WorldObject* hovered = world.find_nearest_grabbable();
        for (const auto& obj : world.objects) {
            int size = static_cast<int>(obj.radius * 2.0f);
            int lift = static_cast<int>(std::round(obj.z));
            if (obj.held || obj.z > 0.5f) {
                int shadow_shrink = std::min(static_cast<int>(obj.radius) - 2, lift / 5);
                int shadow_size = std::max(4, size - shadow_shrink * 2);
                SDL_Rect shadow{
                    static_cast<int>(obj.pos.x - shadow_size * 0.5f),
                    static_cast<int>(obj.pos.y - shadow_size * 0.5f + 6),
                    shadow_size, shadow_size};
                SDL_SetRenderDrawColor(renderer, 10, 12, 20, 255);
                SDL_RenderFillRect(renderer, &shadow);
            }
            SDL_Rect rect{
                static_cast<int>(obj.pos.x - obj.radius),
                static_cast<int>(obj.pos.y - obj.radius) - lift,
                size, size};
            SDL_Color c = color_for_object(obj.kind);
            if (obj.kind == bw::ObjectKind::Villager && obj.sick) {
                c = {132, 204, 22, 255};
                SDL_SetRenderDrawColor(renderer, 163, 230, 53, 255);
                draw_circle_outline(
                    renderer,
                    static_cast<int>(obj.pos.x),
                    static_cast<int>(obj.pos.y) - lift,
                    static_cast<int>(obj.radius + 4));
            }
            SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
            SDL_RenderFillRect(renderer, &rect);

            if (hovered && hovered->id == obj.id) {
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                draw_circle_outline(
                    renderer,
                    static_cast<int>(obj.pos.x),
                    static_cast<int>(obj.pos.y) - lift,
                    static_cast<int>(obj.radius + 5));
            }
        }

        // Creature (Wolf / Lion / Ape) with alignment, Leash tether, learned miracles, & Pet/Slap feedback ring
        int cx = static_cast<int>(world.creature.pos.x);
        int cy = static_cast<int>(world.creature.pos.y);
        int cr = static_cast<int>(world.creature.radius);
        int hx = static_cast<int>(world.hand.pos.x);
        int hy = static_cast<int>(world.hand.pos.y);

        if (world.creature.leash != bw::LeashKind::None) {
            SDL_Color lc = color_for_leash(world.creature.leash);
            SDL_SetRenderDrawColor(renderer, lc.r, lc.g, lc.b, 255);
            SDL_RenderDrawLine(renderer, hx, hy, cx, cy);
            draw_circle_outline(renderer, cx, cy, cr + 5);
        }

        SDL_Rect creature{cx - cr, cy - cr, cr * 2, cr * 2};
        SDL_Color cc{250, 204, 21, 255};
        if (world.alignment < 0.0f) {
            cc = {220, 38, 38, 255};
        } else if (world.creature.species == bw::CreatureSpecies::Wolf) {
            cc = {148, 163, 184, 255};
        } else if (world.creature.species == bw::CreatureSpecies::Lion) {
            cc = {250, 204, 21, 255};
        } else {
            cc = {180, 120, 72, 255};
        }
        SDL_SetRenderDrawColor(renderer, cc.r, cc.g, cc.b, 255);
        SDL_RenderFillRect(renderer, &creature);

        // Habit reinforcement bar + learned creature miracle pips (Water, Food, Fireball)
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 255);
        SDL_Rect stat_bg{cx - 16, cy - cr - 10, 32, 6};
        SDL_RenderFillRect(renderer, &stat_bg);
        int habit_w = static_cast<int>(std::max(0.0f, world.creature.habit_weight(world.creature.current_habit) + 1.0f) * 16.0f);
        SDL_SetRenderDrawColor(renderer, 56, 189, 248, 255);
        SDL_Rect habit_bar{cx - 16, cy - cr - 10, habit_w, 6};
        SDL_RenderFillRect(renderer, &habit_bar);

        const bw::CreatureMiracle c_miracles[] = {
            bw::CreatureMiracle::Water,
            bw::CreatureMiracle::Food,
            bw::CreatureMiracle::Fireball,
        };
        for (int mi = 0; mi < 3; ++mi) {
            SDL_Color mc = color_for_creature_miracle(c_miracles[mi]);
            SDL_SetRenderDrawColor(renderer, mc.r, mc.g, mc.b, 255);
            SDL_Rect pip{cx - 14 + mi * 11, cy - cr - 20, 7, 7};
            if (world.creature.knows_miracle(c_miracles[mi])) {
                SDL_RenderFillRect(renderer, &pip);
            } else {
                SDL_RenderDrawRect(renderer, &pip);
            }
        }

        if (world.creature.feedback_timer > 0.0f) {
            if (world.creature.last_feedback == bw::FeedbackKind::Pet) {
                SDL_SetRenderDrawColor(renderer, 52, 211, 153, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 239, 68, 68, 255);
            }
            draw_circle_outline(renderer, cx, cy, cr + 10);
            draw_circle_outline(renderer, cx, cy, cr + 13);
        }

        // Active miracle shockwaves
        for (const auto& m : world.active_miracles) {
            SDL_Color mc = color_for_miracle(m.kind);
            SDL_SetRenderDrawColor(renderer, mc.r, mc.g, mc.b, 255);
            draw_circle_outline(renderer, static_cast<int>(m.pos.x), static_cast<int>(m.pos.y), static_cast<int>(m.radius));
        }

        // Quick-draw gesture trail
        if (world.gesture_points.size() >= 2) {
            SDL_SetRenderDrawColor(renderer, 224, 242, 254, 255);
            for (size_t i = 1; i < world.gesture_points.size(); ++i) {
                SDL_RenderDrawLine(
                    renderer,
                    static_cast<int>(world.gesture_points[i - 1].x),
                    static_cast<int>(world.gesture_points[i - 1].y),
                    static_cast<int>(world.gesture_points[i].x),
                    static_cast<int>(world.gesture_points[i].y));
            }
        }

        // God Hand cursor (filled when holding, outlined ring when open)
        // Radial miracle wheel (RB / E)
        if (world.wheel_open) {
            constexpr int kWheelRadius = 64;
            SDL_SetRenderDrawColor(renderer, 148, 163, 184, 255);
            draw_circle_outline(renderer, hx, hy, kWheelRadius);

            struct WheelSlot { bw::MiracleKind kind; int dx; int dy; };
            const WheelSlot slots[] = {
                {bw::MiracleKind::FoodBounty, 0, -kWheelRadius},
                {bw::MiracleKind::RainCloud, kWheelRadius, 0},
                {bw::MiracleKind::Fireball, 0, kWheelRadius},
                {bw::MiracleKind::HealWave, -kWheelRadius, 0},
            };
            for (const auto& slot : slots) {
                bool affordable = world.can_cast_miracle(slot.kind);
                SDL_Color sc = affordable ? color_for_miracle(slot.kind) : SDL_Color{100, 116, 139, 255};
                SDL_SetRenderDrawColor(renderer, sc.r, sc.g, sc.b, 255);
                bool selected = (slot.kind == world.wheel_selection);
                int sx = hx + slot.dx;
                int sy = hy + slot.dy;
                SDL_Rect node{sx - (selected ? 12 : 8), sy - (selected ? 12 : 8), selected ? 24 : 16, selected ? 24 : 16};
                if (selected) {
                    if (affordable) {
                        SDL_RenderFillRect(renderer, &node);
                    } else {
                        SDL_RenderDrawRect(renderer, &node);
                    }
                    SDL_SetRenderDrawColor(renderer, affordable ? 255 : 239, affordable ? 255 : 68, affordable ? 255 : 68, 255);
                    draw_circle_outline(renderer, sx, sy, 17);
                } else {
                    SDL_RenderDrawRect(renderer, &node);
                }
            }
        }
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

        // Village Needs & Belief/Mana HUD (Food, Wood, Housing, Prayer, Mana)
        struct NeedBar { float value; SDL_Color color; };
        const NeedBar bars[] = {
            {world.village.food,    {234, 179, 8, 255}},
            {world.village.wood,    {34, 139, 78, 255}},
            {world.village.housing, {217, 119, 6, 255}},
            {world.village.prayer,  {192, 132, 252, 255}},
            {world.village.mana,    {56, 189, 248, 255}},
        };
        SDL_Rect hud_bg{16, 16, 156, 94};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 220);
        SDL_RenderFillRect(renderer, &hud_bg);
        SDL_SetRenderDrawColor(renderer, 71, 85, 105, 255);
        SDL_RenderDrawRect(renderer, &hud_bg);
        for (int i = 0; i < 5; ++i) {
            int y = 24 + i * 16;
            SDL_Rect icon{24, y + 1, 10, 10};
            SDL_SetRenderDrawColor(renderer, bars[i].color.r, bars[i].color.g, bars[i].color.b, 255);
            SDL_RenderFillRect(renderer, &icon);
            SDL_Rect track{40, y + 2, 120, 8};
            SDL_SetRenderDrawColor(renderer, 30, 41, 59, 255);
            SDL_RenderFillRect(renderer, &track);
            int fill_w = static_cast<int>(std::max(0.0f, std::min(100.0f, bars[i].value)) * 1.2f);
            SDL_Rect fill{40, y + 2, fill_w, 8};
            SDL_SetRenderDrawColor(renderer, bars[i].color.r, bars[i].color.g, bars[i].color.b, 255);
            SDL_RenderFillRect(renderer, &fill);
        }

        SDL_RenderPresent(renderer);
    }

    if (controller) SDL_GameControllerClose(controller);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
