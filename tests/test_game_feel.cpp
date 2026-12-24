#include "audio_synth.hpp"
#include "game_feel.hpp"

#include <cmath>
#include <iostream>
#include <vector>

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

void test_menu_state_and_settings() {
    bw::MenuState menu;
    bw::SettingsState settings;
    bw::CreatureSpecies species = bw::CreatureSpecies::Wolf;

    CHECK(menu.screen == bw::GameScreen::Title);
    CHECK(menu.title_index == 0);

    // Wrap up from 0 -> last item
    menu.move_selection(-1);
    CHECK(menu.title_index == bw::MenuState::kTitleItemCount - 1);
    menu.move_selection(1);
    CHECK(menu.title_index == 0);

    // Select creature on Title item 1
    menu.move_selection(1);
    CHECK(menu.adjust_current_setting(1, settings, species));
    CHECK(species == bw::CreatureSpecies::Lion);

    // Tune deadzone on Title item 2
    menu.move_selection(1);
    float initial_dz = settings.stick_deadzone;
    CHECK(menu.adjust_current_setting(1, settings, species));
    CHECK(settings.stick_deadzone > initial_dz);

    // Start game on item 0
    menu.title_index = 0;
    CHECK(menu.confirm_title(settings, species) == bw::TitleAction::StartGame);
    CHECK(menu.screen == bw::GameScreen::Playing);

    // Pause -> Resume -> ReturnToTitle
    menu.open_pause();
    CHECK(menu.screen == bw::GameScreen::Paused);
    CHECK(menu.confirm_pause(settings) == bw::PauseAction::Resume);
    CHECK(menu.screen == bw::GameScreen::Playing);

    menu.open_pause();
    menu.pause_index = 6; // Return to Title
    CHECK(menu.confirm_pause(settings) == bw::PauseAction::ReturnToTitle);
    CHECK(menu.screen == bw::GameScreen::Title);

    // Radial wheel animation smooth open/close
    for (int i = 0; i < 30; ++i) menu.step(0.016f, true);
    CHECK(menu.wheel_open_anim > 0.95f);
    for (int i = 0; i < 30; ++i) menu.step(0.016f, false);
    CHECK(menu.wheel_open_anim < 0.05f);
}

void test_safe_zone_and_rumble() {
    bw::SafeZoneRect sz90 = bw::compute_safe_zone(1280, 720, 0.90f);
    CHECK(sz90.w == 1152);
    CHECK(sz90.h == 648);
    CHECK(sz90.x == 64);
    CHECK(sz90.y == 36);

    bw::SafeZoneRect sz100 = bw::compute_safe_zone(1280, 720, 1.00f);
    CHECK(sz100.x == 0 && sz100.y == 0 && sz100.w == 1280 && sz100.h == 720);
    CHECK(near(bw::hud_scale_factor(0.90f), 0.90f));

    bw::RumbleManager rumble;
    bw::SettingsState settings;
    settings.rumble_enabled = true;
    settings.rumble_strength = 0.50f;

    bw::RumblePulse p = rumble.trigger(bw::RumbleEvent::MiracleWrathful, settings);
    CHECK(p.duration_ms > 0);
    CHECK(p.low_freq > 20000 && p.low_freq < 30000);

    settings.rumble_enabled = false;
    bw::RumblePulse muted_p = rumble.trigger(bw::RumbleEvent::DuelClash, settings);
    CHECK(muted_p.duration_ms == 0 && muted_p.low_freq == 0 && muted_p.high_freq == 0);
}

void test_audio_synth() {
    bw::AudioSynth synth;
    synth.in_gameplay = false;
    synth.master_volume = 0.8f;
    synth.muted = false;

    std::vector<float> buf(512, 0.0f);
    synth.generate_samples(buf.data(), static_cast<int>(buf.size()), 44100);
    float silent_energy = 0.0f;
    for (float s : buf) silent_energy += std::abs(s);
    CHECK(near(silent_energy, 0.0f));

    synth.trigger(bw::SfxKind::MiracleFireball);
    synth.trigger(bw::SfxKind::CreaturePet);
    CHECK(synth.active_voice_count() >= 2);

    synth.generate_samples(buf.data(), static_cast<int>(buf.size()), 44100);
    float sfx_energy = 0.0f;
    bool bounded = true;
    for (float s : buf) {
        sfx_energy += std::abs(s);
        if (s < -1.0f || s > 1.0f) bounded = false;
    }
    CHECK(sfx_energy > 1.0f);
    CHECK(bounded);

    // Muted produces zero output even during gameplay ambient
    synth.in_gameplay = true;
    synth.muted = true;
    synth.generate_samples(buf.data(), static_cast<int>(buf.size()), 44100);
    float muted_energy = 0.0f;
    for (float s : buf) muted_energy += std::abs(s);
    CHECK(near(muted_energy, 0.0f));
}

} // namespace

int main() {
    test_menu_state_and_settings();
    test_safe_zone_and_rumble();
    test_audio_synth();

    if (g_failures > 0) {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All game_feel tests passed.\n";
    return 0;
}
