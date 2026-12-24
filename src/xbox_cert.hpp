#pragma once

#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace bw {

/// Integer rectangle used for 10-foot TV safe-zone HUD layout and verification.
struct SafeRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

/// 10-foot TV safe-zone helper (Xbox XR-009: 5% title-safe margin on all edges).
struct SafeZone {
    static constexpr float kDefaultMarginRatio = 0.05f;

    /// Compute the title-safe rectangle inside a viewport of (width x height).
    static SafeRect compute_bounds(int width, int height, float margin_ratio = kDefaultMarginRatio);

    /// Clamp a HUD rectangle so it remains completely inside the given safe-zone bounds.
    static SafeRect clamp_rect(SafeRect rect, SafeRect bounds);

    /// Returns true if rect is non-empty and lies completely within bounds.
    static bool is_inside(SafeRect rect, SafeRect bounds);
};

/// Controller disconnect prompt & pause state machine (Xbox XR-004).
struct ControllerPromptState {
    bool controller_connected = false;
    bool ever_connected = false;
    bool require_controller = false;
    bool prompt_active = false;
    float prompt_pulse_timer = 0.0f;

    /// Initialize state with whether a controller was found at startup and platform policy.
    void init(bool has_initial_controller, bool require_pad);

    /// Call when a gamepad connects. Clears any active disconnect prompt.
    void on_controller_connected();

    /// Call when the active gamepad disconnects and no fallback gamepad is available.
    void on_controller_disconnected();

    /// On desktop (!require_controller), allow intentional keyboard dismissal of the prompt.
    /// On Xbox/UWP (require_controller == true), returns false and keeps the prompt active.
    bool dismiss_with_keyboard();

    /// Advance prompt animation timer when active.
    void step(float dt);

    /// Returns true when gameplay simulation should pause for the disconnect prompt.
    bool should_pause_simulation() const { return prompt_active; }
};

/// Suspend/resume lifecycle tracker for UWP/Xbox PLM events.
struct SuspendLifecycle {
    bool suspended = false;
    int save_count = 0;
    int resume_count = 0;

    /// Persist world state on suspend (e.g. SDL_APP_WILLENTERBACKGROUND).
    bool on_suspend(const World& world, const std::string& save_path);

    /// Restore world state on resume if a valid save exists (e.g. SDL_APP_DIDENTERFOREGROUND).
    bool on_resume(World& world, const std::string& save_path);
};

/// Clamp and sanitize frame delta time so NaN/Inf/negative/spike values never destabilize physics.
inline float sanitize_dt(float raw_dt) {
    if (!std::isfinite(raw_dt) || raw_dt < 0.0f) {
        return 0.0f;
    }
    return std::min(raw_dt, 0.05f);
}

/// Replace non-finite Vec2 coordinates with a safe fallback.
inline Vec2 sanitize_vec2(Vec2 v, Vec2 fallback = {0.0f, 0.0f}) {
    if (!std::isfinite(v.x) || !std::isfinite(v.y)) {
        return fallback;
    }
    return v;
}

/// Serialize core World state into a deterministic, human-readable snapshot string.
std::string serialize_world_state(const World& world);

/// Deserialize a snapshot string into World, validating header and clamping all fields.
/// Returns false and leaves World unmodified if the payload is invalid or corrupt.
bool deserialize_world_state(const std::string& data, World& world);

/// Save serialized World state to disk safely. Returns false on I/O error.
bool save_world_to_file(const World& world, const std::string& path);

/// Load World state from disk if present and valid. Returns false on missing/corrupt file.
bool load_world_from_file(World& world, const std::string& path);

} // namespace bw
