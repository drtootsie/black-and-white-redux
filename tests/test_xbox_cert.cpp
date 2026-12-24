#include "xbox_cert.hpp"

#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <string>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "FAIL (line " << line << "): " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

bool near(float a, float b, float eps = 1e-3f) {
    return std::abs(a - b) <= eps;
}

void test_safe_zone_hud_margins() {
    bw::SafeRect safe = bw::SafeZone::compute_bounds(1280, 720);
    CHECK(safe.x == 64);
    CHECK(safe.y == 36);
    CHECK(safe.w == 1152);
    CHECK(safe.h == 648);

    // Off-screen / overscan HUD rect gets clamped inside 10-foot TV safe zone
    bw::SafeRect clamped_tl = bw::SafeZone::clamp_rect({16, 16, 156, 112}, safe);
    CHECK(clamped_tl.x == 64);
    CHECK(clamped_tl.y == 36);
    CHECK(bw::SafeZone::is_inside(clamped_tl, safe));

    bw::SafeRect clamped_br = bw::SafeZone::clamp_rect({1200, 680, 200, 100}, safe);
    CHECK(clamped_br.x + clamped_br.w == safe.x + safe.w);
    CHECK(clamped_br.y + clamped_br.h == safe.y + safe.h);
    CHECK(bw::SafeZone::is_inside(clamped_br, safe));

    // Original overscan rect fails safe-zone check
    CHECK(!bw::SafeZone::is_inside({16, 16, 156, 112}, safe));
}

void test_controller_disconnect_prompt() {
    // Desktop: no controller at startup does not pause
    bw::ControllerPromptState desktop{};
    desktop.init(false, false);
    CHECK(!desktop.should_pause_simulation());

    // Once a controller connects and then disconnects, prompt activates & pauses simulation
    desktop.on_controller_connected();
    CHECK(!desktop.should_pause_simulation());
    desktop.on_controller_disconnected();
    CHECK(desktop.should_pause_simulation());
    desktop.step(0.25f);
    CHECK(near(desktop.prompt_pulse_timer, 0.05f));

    // Desktop allows intentional keyboard dismissal
    CHECK(desktop.dismiss_with_keyboard());
    CHECK(!desktop.should_pause_simulation());

    // Xbox/UWP (require_controller = true): pauses if no controller and refuses keyboard dismissal
    bw::ControllerPromptState xbox{};
    xbox.init(false, true);
    CHECK(xbox.should_pause_simulation());
    CHECK(!xbox.dismiss_with_keyboard());
    CHECK(xbox.should_pause_simulation());

    // Reconnecting a controller clears prompt and resumes
    xbox.on_controller_connected();
    CHECK(!xbox.should_pause_simulation());
    xbox.on_controller_disconnected();
    CHECK(xbox.should_pause_simulation());
}

void test_suspend_resume_state_saving() {
    bw::World w1;
    w1.init_default_objects();
    w1.alignment = 0.65f;
    w1.hand.pos = {412.5f, 310.25f};
    w1.village.food = 82.0f;
    w1.village.mana = 64.5f;
    w1.village.gate_guarded = true;
    w1.village.gate_defense = 77.0f;
    w1.creature.select_species(bw::CreatureSpecies::Lion);
    w1.creature.hp = 71.0f;
    w1.creature.set_leash(bw::LeashKind::Compassion);
    w1.creature.current_habit = bw::CreatureHabit::WaterCrops;
    w1.duel.duels_won = 3;
    w1.duel.duels_lost = 1;
    if (!w1.neutral_towns.empty()) {
        w1.neutral_towns[0].belief = 88.0f;
        w1.neutral_towns[0].converted = true;
    }

    const std::string path = "test_xbox_cert_suspend.sav";
    std::remove(path.c_str());

    bw::SuspendLifecycle lifecycle{};
    CHECK(lifecycle.on_suspend(w1, path));
    CHECK(lifecycle.suspended);
    CHECK(lifecycle.save_count == 1);

    bw::World w2;
    w2.init_default_objects();
    CHECK(lifecycle.on_resume(w2, path));
    CHECK(!lifecycle.suspended);
    CHECK(lifecycle.resume_count == 1);

    CHECK(near(w2.alignment, 0.65f));
    CHECK(near(w2.hand.pos.x, 412.5f) && near(w2.hand.pos.y, 310.25f));
    CHECK(near(w2.village.food, 82.0f));
    CHECK(near(w2.village.mana, 64.5f));
    CHECK(w2.village.gate_guarded);
    CHECK(near(w2.village.gate_defense, 77.0f));
    CHECK(w2.creature.species == bw::CreatureSpecies::Lion);
    CHECK(near(w2.creature.hp, 71.0f));
    CHECK(w2.creature.leash == bw::LeashKind::Compassion);
    CHECK(w2.creature.current_habit == bw::CreatureHabit::WaterCrops);
    CHECK(w2.duel.duels_won == 3);
    CHECK(w2.duel.duels_lost == 1);
    if (!w2.neutral_towns.empty()) {
        CHECK(near(w2.neutral_towns[0].belief, 88.0f));
        CHECK(w2.neutral_towns[0].converted);
    }

    std::remove(path.c_str());
}

void test_zero_crash_stability_and_corrupt_saves() {
    float nan = std::numeric_limits<float>::quiet_NaN();
    float inf = std::numeric_limits<float>::infinity();

    CHECK(near(bw::sanitize_dt(nan), 0.0f));
    CHECK(near(bw::sanitize_dt(inf), 0.0f));
    CHECK(near(bw::sanitize_dt(-1.0f), 0.0f));
    CHECK(near(bw::sanitize_dt(2.5f), 0.05f));
    CHECK(near(bw::sanitize_dt(0.016f), 0.016f));

    bw::Vec2 clean = bw::sanitize_vec2({nan, 10.0f}, {100.0f, 200.0f});
    CHECK(near(clean.x, 100.0f) && near(clean.y, 200.0f));

    // Corrupt / missing save data must return false without modifying World
    bw::World w;
    w.init_default_objects();
    w.alignment = 0.25f;
    CHECK(!bw::deserialize_world_state("", w));
    CHECK(!bw::deserialize_world_state("BAD_HEADER\nalignment=0.9\n", w));
    CHECK(!bw::deserialize_world_state("BWRX_SAVE_V1\nalignment=not_a_float\n", w));
    CHECK(!bw::load_world_from_file(w, "nonexistent_xbox_cert_file_12345.sav"));
    CHECK(near(w.alignment, 0.25f));
}

} // namespace

int main() {
    test_safe_zone_hud_margins();
    test_controller_disconnect_prompt();
    test_suspend_resume_state_saving();
    test_zero_crash_stability_and_corrupt_saves();

    if (g_failures > 0) {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All xbox_cert_tests passed.\n";
    return 0;
}
