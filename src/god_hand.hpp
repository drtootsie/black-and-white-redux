#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bw {

enum class ObjectKind {
    Villager,
    Tree,
    Rock,
    Fish,
    Grain,
};

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct WorldObject {
    int id = 0;
    ObjectKind kind = ObjectKind::Rock;
    Vec2 pos{};
    Vec2 vel{};
    float radius = 10.0f;
    float mass = 1.0f;
    bool held = false;
    float z = 0.0f;  // Pseudo-3D height above ground
    float vz = 0.0f; // Pseudo-3D vertical velocity
    bool sick = false; // Villager illness state (cured by HealVillager / HealWave)
    float crop_hydration = 100.0f; // Crop/grain hydration level (0..100)
    float burn_timer = 0.0f; // Remaining burn duration for ignited trees (>0 = burning)
    float fire_spread_cooldown = 0.0f; // Delay between fire spread ticks
};

struct GodHand {
    Vec2 pos{640.0f, 360.0f};
    Vec2 vel{0.0f, 0.0f};
    int held_id = -1;
    float grab_radius = 34.0f;
};

namespace god_hand {

inline constexpr float kCarryHeight = 14.0f;
inline constexpr float kGravity = 540.0f;
inline constexpr float kBounceRestitution = 0.45f;
inline constexpr float kGroundFrictionRate = 3.5f;
inline constexpr float kAirDragRate = 0.65f;

inline float clamp_float(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
}

inline const char* object_kind_name(ObjectKind kind) {
    switch (kind) {
    case ObjectKind::Villager: return "Villager";
    case ObjectKind::Tree:     return "Tree";
    case ObjectKind::Rock:     return "Rock";
    case ObjectKind::Fish:     return "Fish";
    case ObjectKind::Grain:    return "Grain";
    }
    return "Unknown";
}

/// Apply a radial deadzone and smooth rescaling to raw SDL_GameController axis values.
inline Vec2 normalize_stick_input(int16_t raw_x, int16_t raw_y, float deadzone = 0.18f) {
    constexpr float kMaxAxis = 32767.0f;
    float nx = clamp_float(static_cast<float>(raw_x) / kMaxAxis, -1.0f, 1.0f);
    float ny = clamp_float(static_cast<float>(raw_y) / kMaxAxis, -1.0f, 1.0f);
    float mag = std::sqrt(nx * nx + ny * ny);

    if (mag <= deadzone || mag < 1e-6f) {
        return {0.0f, 0.0f};
    }

    float clamped_mag = std::min(mag, 1.0f);
    float scaled_mag = (clamped_mag - deadzone) / (1.0f - deadzone);
    float factor = scaled_mag / mag;
    return {nx * factor, ny * factor};
}

/// Advance God Hand cursor using normalized movement input (-1..1 per axis).
inline void update_hand_cursor(
    GodHand& hand,
    Vec2 move_input,
    float dt,
    float width,
    float height,
    float margin,
    float max_speed) {
    if (dt <= 0.0f) return;

    float mag = std::sqrt(move_input.x * move_input.x + move_input.y * move_input.y);
    if (mag > 1.0f) {
        move_input.x /= mag;
        move_input.y /= mag;
    }

    Vec2 target_vel{move_input.x * max_speed, move_input.y * max_speed};
    // Smooth exponential approach for responsive yet silky cursor motion
    float blend = 1.0f - std::exp(-18.0f * dt);
    hand.vel.x += (target_vel.x - hand.vel.x) * blend;
    hand.vel.y += (target_vel.y - hand.vel.y) * blend;

    hand.pos.x = clamp_float(hand.pos.x + hand.vel.x * dt, margin, width - margin);
    hand.pos.y = clamp_float(hand.pos.y + hand.vel.y * dt, margin, height - margin);
}

/// Returns the nearest grabbable object under the hand, or nullptr if none in range.
inline const WorldObject* find_nearest_grabbable(
    const GodHand& hand,
    const std::vector<WorldObject>& objects) {
    const WorldObject* best = nullptr;
    float best_dist_sq = 1e9f;

    for (const auto& obj : objects) {
        if (obj.held) continue;
        float dx = obj.pos.x - hand.pos.x;
        float dy = obj.pos.y - hand.pos.y;
        float reach = hand.grab_radius + obj.radius;
        float dist_sq = dx * dx + dy * dy;
        if (dist_sq <= reach * reach && dist_sq < best_dist_sq) {
            best_dist_sq = dist_sq;
            best = &obj;
        }
    }
    return best;
}

/// Returns the currently held object, or nullptr.
inline const WorldObject* find_held_object(
    const GodHand& hand,
    const std::vector<WorldObject>& objects) {
    if (hand.held_id == -1) return nullptr;
    for (const auto& obj : objects) {
        if (obj.id == hand.held_id) return &obj;
    }
    return nullptr;
}

/// Grab the nearest object within reach, or throw the currently held object.
inline bool try_grab_or_throw(GodHand& hand, std::vector<WorldObject>& objects) {
    if (hand.held_id != -1) {
        for (auto& obj : objects) {
            if (obj.id == hand.held_id) {
                obj.held = false;
                float throw_scale = 1.6f / std::max(0.5f, obj.mass);
                obj.vel.x = hand.vel.x * throw_scale;
                obj.vel.y = hand.vel.y * throw_scale;
                float throw_speed = std::sqrt(obj.vel.x * obj.vel.x + obj.vel.y * obj.vel.y);
                obj.vz = std::min(220.0f, 70.0f + throw_speed * 0.25f) / std::max(0.6f, obj.mass);
                break;
            }
        }
        hand.held_id = -1;
        return true;
    }

    const WorldObject* target = find_nearest_grabbable(hand, objects);
    if (!target) return false;

    for (auto& obj : objects) {
        if (obj.id == target->id) {
            obj.held = true;
            obj.vel = {0.0f, 0.0f};
            obj.vz = 0.0f;
            obj.z = kCarryHeight;
            hand.held_id = obj.id;
            return true;
        }
    }
    return false;
}

/// Step 2D/pseudo-3D object carry, arc, bounce, friction, and bounds physics.
inline void step_object_physics(
    WorldObject& obj,
    const GodHand& hand,
    float dt,
    float width,
    float height) {
    if (dt <= 0.0f) return;

    if (obj.held) {
        obj.pos = hand.pos;
        obj.vel = {0.0f, 0.0f};
        obj.vz = 0.0f;
        obj.z = kCarryHeight;
        return;
    }

    obj.pos.x += obj.vel.x * dt;
    obj.pos.y += obj.vel.y * dt;

    if (obj.z > 0.0f || obj.vz > 0.0f) {
        obj.vz -= kGravity * dt;
        obj.z += obj.vz * dt;
        if (obj.z <= 0.0f) {
            obj.z = 0.0f;
            if (obj.vz < -45.0f) {
                obj.vz = -obj.vz * kBounceRestitution;
                obj.vel.x *= 0.8f;
                obj.vel.y *= 0.8f;
            } else {
                obj.vz = 0.0f;
            }
        }
    }

    float drag_rate = (obj.z > 0.0f) ? kAirDragRate : kGroundFrictionRate;
    float damping = std::exp(-drag_rate * dt);
    obj.vel.x *= damping;
    obj.vel.y *= damping;
    if (std::abs(obj.vel.x) < 1.0f) obj.vel.x = 0.0f;
    if (std::abs(obj.vel.y) < 1.0f) obj.vel.y = 0.0f;

    float min_x = obj.radius;
    float max_x = width - obj.radius;
    float min_y = obj.radius;
    float max_y = height - obj.radius;

    if (obj.pos.x < min_x) {
        obj.pos.x = min_x;
        obj.vel.x = std::abs(obj.vel.x) * 0.6f;
    } else if (obj.pos.x > max_x) {
        obj.pos.x = max_x;
        obj.vel.x = -std::abs(obj.vel.x) * 0.6f;
    }

    if (obj.pos.y < min_y) {
        obj.pos.y = min_y;
        obj.vel.y = std::abs(obj.vel.y) * 0.6f;
    } else if (obj.pos.y > max_y) {
        obj.pos.y = max_y;
        obj.vel.y = -std::abs(obj.vel.y) * 0.6f;
    }
}

} // namespace god_hand

} // namespace bw
