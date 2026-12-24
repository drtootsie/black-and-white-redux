#pragma once

#include "creature.hpp"
#include "god_hand.hpp"
#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bw {

enum class GameScreen {
    Title,
    Playing,
    Paused,
};

enum class TitleAction {
    None,
    StartGame,
    Quit,
};

enum class PauseAction {
    None,
    Resume,
    RestartIsland,
    ReturnToTitle,
    Quit,
};

struct SettingsState {
    float stick_deadzone = 0.18f;   // 0.08 .. 0.36
    bool rumble_enabled = true;
    float rumble_strength = 0.80f;  // 0.00 .. 1.00
    float hud_safe_zone = 0.95f;    // 0.85 .. 1.00 (TV/Xbox overscan safe area)
    bool audio_enabled = true;
    float master_volume = 0.70f;    // 0.00 .. 1.00

    void adjust_deadzone(int delta) {
        stick_deadzone = god_hand::clamp_float(stick_deadzone + static_cast<float>(delta) * 0.02f, 0.08f, 0.36f);
    }

    void toggle_rumble() {
        rumble_enabled = !rumble_enabled;
    }

    void adjust_rumble_strength(int delta) {
        rumble_strength = god_hand::clamp_float(rumble_strength + static_cast<float>(delta) * 0.10f, 0.0f, 1.0f);
        if (rumble_strength > 0.01f && !rumble_enabled) {
            rumble_enabled = true;
        }
    }

    void adjust_safe_zone(int delta) {
        hud_safe_zone = god_hand::clamp_float(hud_safe_zone + static_cast<float>(delta) * 0.025f, 0.85f, 1.00f);
    }

    void toggle_audio() {
        audio_enabled = !audio_enabled;
    }

    void adjust_volume(int delta) {
        master_volume = god_hand::clamp_float(master_volume + static_cast<float>(delta) * 0.10f, 0.0f, 1.0f);
        if (master_volume > 0.01f && !audio_enabled) {
            audio_enabled = true;
        }
    }
};

struct SafeZoneRect {
    int x = 0;
    int y = 0;
    int w = 1280;
    int h = 720;
};

/// Compute the symmetric TV/monitor overscan safe-zone rectangle for a logical viewport.
inline SafeZoneRect compute_safe_zone(int logical_w, int logical_h, float safe_scale) {
    float s = god_hand::clamp_float(safe_scale, 0.80f, 1.00f);
    int w = static_cast<int>(std::round(static_cast<float>(logical_w) * s));
    int h = static_cast<int>(std::round(static_cast<float>(logical_h) * s));
    int x = (logical_w - w) / 2;
    int y = (logical_h - h) / 2;
    return {x, y, w, h};
}

/// Compute a proportional HUD element scale factor from the safe-zone percentage.
inline float hud_scale_factor(float safe_scale) {
    return god_hand::clamp_float(safe_scale, 0.85f, 1.00f);
}

enum class RumbleEvent {
    MenuClick,
    Grab,
    Throw,
    CreaturePet,
    CreatureSlap,
    MiracleBenevolent,
    MiracleWrathful,
    DuelClash,
    TownConvert,
};

struct RumblePulse {
    uint16_t low_freq = 0;
    uint16_t high_freq = 0;
    uint32_t duration_ms = 0;
};

/// Manages controller haptic pulses with priority/decay and global strength scaling.
struct RumbleManager {
    float active_timer = 0.0f;
    float current_low = 0.0f;
    float current_high = 0.0f;
    bool dirty = false;

    static RumblePulse preset_for(RumbleEvent ev) {
        switch (ev) {
        case RumbleEvent::MenuClick:          return {6000, 14000, 45};
        case RumbleEvent::Grab:               return {12000, 22000, 65};
        case RumbleEvent::Throw:              return {26000, 18000, 110};
        case RumbleEvent::CreaturePet:        return {14000, 10000, 120};
        case RumbleEvent::CreatureSlap:       return {42000, 38000, 160};
        case RumbleEvent::MiracleBenevolent: return {18000, 32000, 180};
        case RumbleEvent::MiracleWrathful:   return {55000, 46000, 260};
        case RumbleEvent::DuelClash:          return {48000, 36000, 170};
        case RumbleEvent::TownConvert:        return {28000, 42000, 240};
        }
        return {0, 0, 0};
    }

    RumblePulse trigger(RumbleEvent ev, const SettingsState& settings) {
        if (!settings.rumble_enabled || settings.rumble_strength <= 0.01f) {
            return {0, 0, 0};
        }
        RumblePulse base = preset_for(ev);
        float scale = god_hand::clamp_float(settings.rumble_strength, 0.0f, 1.0f);
        uint16_t lo = static_cast<uint16_t>(std::min(65535.0f, static_cast<float>(base.low_freq) * scale));
        uint16_t hi = static_cast<uint16_t>(std::min(65535.0f, static_cast<float>(base.high_freq) * scale));

        float dur_s = static_cast<float>(base.duration_ms) / 1000.0f;
        if (dur_s >= active_timer || static_cast<float>(lo + hi) >= (current_low + current_high)) {
            active_timer = dur_s;
            current_low = static_cast<float>(lo);
            current_high = static_cast<float>(hi);
            dirty = true;
        }
        return {lo, hi, base.duration_ms};
    }

    void step(float dt) {
        if (dt <= 0.0f) return;
        if (active_timer > 0.0f) {
            active_timer = std::max(0.0f, active_timer - dt);
            if (active_timer <= 0.0f) {
                current_low = 0.0f;
                current_high = 0.0f;
            }
        }
    }
};

/// Controller-first menu state machine for Title, Pause, and Settings tuning.
struct MenuState {
    static constexpr int kTitleItemCount = 7;
    static constexpr int kPauseItemCount = 8;

    GameScreen screen = GameScreen::Title;
    int title_index = 0;
    int pause_index = 0;
    float wheel_open_anim = 0.0f; // 0.0 (closed) .. 1.0 (fully expanded)
    float menu_nav_cooldown = 0.0f;

    void step(float dt, bool wheel_open) {
        if (dt <= 0.0f) return;
        if (menu_nav_cooldown > 0.0f) {
            menu_nav_cooldown = std::max(0.0f, menu_nav_cooldown - dt);
        }
        float target = wheel_open ? 1.0f : 0.0f;
        float speed = wheel_open ? 14.0f : 12.0f;
        float blend = 1.0f - std::exp(-speed * dt);
        wheel_open_anim += (target - wheel_open_anim) * blend;
        if (std::abs(target - wheel_open_anim) < 0.01f) {
            wheel_open_anim = target;
        }
    }

    void move_selection(int delta) {
        if (screen == GameScreen::Title) {
            title_index = (title_index + delta + kTitleItemCount) % kTitleItemCount;
        } else if (screen == GameScreen::Paused) {
            pause_index = (pause_index + delta + kPauseItemCount) % kPauseItemCount;
        }
    }

    void open_pause() {
        if (screen == GameScreen::Playing) {
            screen = GameScreen::Paused;
            pause_index = 0;
        }
    }

    void resume_playing() {
        if (screen == GameScreen::Paused || screen == GameScreen::Title) {
            screen = GameScreen::Playing;
        }
    }

    /// Adjust the currently highlighted setting left/right (-1 or +1). Returns true if changed.
    bool adjust_current_setting(int delta, SettingsState& settings, CreatureSpecies& selected_species) {
        if (delta == 0) return false;
        if (screen == GameScreen::Title) {
            switch (title_index) {
            case 1: {
                int idx = (static_cast<int>(selected_species) + delta + 3) % 3;
                selected_species = static_cast<CreatureSpecies>(idx);
                return true;
            }
            case 2: settings.adjust_deadzone(delta); return true;
            case 3: settings.adjust_rumble_strength(delta); return true;
            case 4: settings.adjust_safe_zone(delta); return true;
            case 5: settings.adjust_volume(delta); return true;
            default: return false;
            }
        }
        if (screen == GameScreen::Paused) {
            switch (pause_index) {
            case 1: settings.adjust_deadzone(delta); return true;
            case 2: settings.adjust_rumble_strength(delta); return true;
            case 3: settings.adjust_safe_zone(delta); return true;
            case 4: settings.adjust_volume(delta); return true;
            default: return false;
            }
        }
        return false;
    }

    TitleAction confirm_title(SettingsState& settings, CreatureSpecies& selected_species) {
        switch (title_index) {
        case 0:
            screen = GameScreen::Playing;
            return TitleAction::StartGame;
        case 1:
            adjust_current_setting(1, settings, selected_species);
            return TitleAction::None;
        case 2:
            settings.adjust_deadzone(1);
            return TitleAction::None;
        case 3:
            settings.toggle_rumble();
            return TitleAction::None;
        case 4:
            settings.adjust_safe_zone(-1);
            return TitleAction::None;
        case 5:
            settings.toggle_audio();
            return TitleAction::None;
        case 6:
            return TitleAction::Quit;
        default:
            return TitleAction::None;
        }
    }

    PauseAction confirm_pause(SettingsState& settings) {
        switch (pause_index) {
        case 0:
            screen = GameScreen::Playing;
            return PauseAction::Resume;
        case 1:
            settings.adjust_deadzone(1);
            return PauseAction::None;
        case 2:
            settings.toggle_rumble();
            return PauseAction::None;
        case 3:
            settings.adjust_safe_zone(-1);
            return PauseAction::None;
        case 4:
            settings.toggle_audio();
            return PauseAction::None;
        case 5:
            screen = GameScreen::Playing;
            return PauseAction::RestartIsland;
        case 6:
            screen = GameScreen::Title;
            title_index = 0;
            return PauseAction::ReturnToTitle;
        case 7:
            return PauseAction::Quit;
        default:
            return PauseAction::None;
        }
    }
};

} // namespace bw
