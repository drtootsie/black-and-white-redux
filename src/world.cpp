#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace bw {

namespace {

float clamp_f(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
}

} // namespace

void World::init_default_objects() {
    objects.clear();
    int next_id = 1;
    auto add = [&](ObjectKind kind, float x, float y, float radius, float mass) {
        objects.push_back(WorldObject{next_id++, kind, {x, y}, {0.0f, 0.0f}, radius, mass, false});
    };

    // Villagers around the village square
    add(ObjectKind::Villager, 560.0f, 330.0f, 9.0f, 1.0f);
    add(ObjectKind::Villager, 680.0f, 350.0f, 9.0f, 1.0f);
    add(ObjectKind::Villager, 610.0f, 410.0f, 9.0f, 1.0f);

    // Trees on the outskirts
    add(ObjectKind::Tree, 360.0f, 240.0f, 16.0f, 2.2f);
    add(ObjectKind::Tree, 900.0f, 250.0f, 16.0f, 2.2f);
    add(ObjectKind::Tree, 390.0f, 490.0f, 16.0f, 2.2f);

    // Rocks
    add(ObjectKind::Rock, 470.0f, 460.0f, 12.0f, 2.6f);
    add(ObjectKind::Rock, 790.0f, 440.0f, 12.0f, 2.6f);

    // Fish in the eastern pond area
    add(ObjectKind::Fish, 980.0f, 450.0f, 8.0f, 0.7f);
    add(ObjectKind::Fish, 1030.0f, 480.0f, 8.0f, 0.7f);

    // Grain sheaves in the southern field
    add(ObjectKind::Grain, 590.0f, 540.0f, 10.0f, 0.6f);
    add(ObjectKind::Grain, 640.0f, 555.0f, 10.0f, 0.6f);
}

Vec2 World::normalize_stick(int16_t raw_x, int16_t raw_y, float deadzone) {
    constexpr float kMaxAxis = 32767.0f;
    float nx = clamp_f(static_cast<float>(raw_x) / kMaxAxis, -1.0f, 1.0f);
    float ny = clamp_f(static_cast<float>(raw_y) / kMaxAxis, -1.0f, 1.0f);
    float mag = std::sqrt(nx * nx + ny * ny);

    if (mag <= deadzone || mag < 1e-6f) {
        return {0.0f, 0.0f};
    }

    float clamped_mag = std::min(mag, 1.0f);
    float scaled_mag = (clamped_mag - deadzone) / (1.0f - deadzone);
    float factor = scaled_mag / mag;
    return {nx * factor, ny * factor};
}

void World::update_hand(Vec2 move_input, float dt) {
    if (dt <= 0.0f) return;

    float mag = std::sqrt(move_input.x * move_input.x + move_input.y * move_input.y);
    if (mag > 1.0f) {
        move_input.x /= mag;
        move_input.y /= mag;
    }

    Vec2 target_vel{move_input.x * kHandMaxSpeed, move_input.y * kHandMaxSpeed};
    // Smooth exponential approach for responsive yet silky cursor motion
    float blend = 1.0f - std::exp(-18.0f * dt);
    hand.vel.x += (target_vel.x - hand.vel.x) * blend;
    hand.vel.y += (target_vel.y - hand.vel.y) * blend;

    hand.pos.x = clamp_f(hand.pos.x + hand.vel.x * dt, kHandMargin, kWidth - kHandMargin);
    hand.pos.y = clamp_f(hand.pos.y + hand.vel.y * dt, kHandMargin, kHeight - kHandMargin);
}

bool World::try_grab_or_release() {
    if (hand.held_id != -1) {
        for (auto& obj : objects) {
            if (obj.id == hand.held_id) {
                obj.held = false;
                float throw_scale = 1.6f / std::max(0.5f, obj.mass);
                obj.vel.x = hand.vel.x * throw_scale;
                obj.vel.y = hand.vel.y * throw_scale;
                break;
            }
        }
        hand.held_id = -1;
        return true;
    }

    const WorldObject* target = find_nearest_grabbable();
    if (!target) return false;

    for (auto& obj : objects) {
        if (obj.id == target->id) {
            obj.held = true;
            obj.vel = {0.0f, 0.0f};
            hand.held_id = obj.id;
            return true;
        }
    }
    return false;
}

void World::step(float dt) {
    if (dt <= 0.0f) return;

    float friction = std::exp(-3.5f * dt);
    for (auto& obj : objects) {
        if (obj.held) {
            obj.pos = hand.pos;
            obj.vel = {0.0f, 0.0f};
            continue;
        }

        obj.pos.x += obj.vel.x * dt;
        obj.pos.y += obj.vel.y * dt;
        obj.vel.x *= friction;
        obj.vel.y *= friction;
        if (std::abs(obj.vel.x) < 1.0f) obj.vel.x = 0.0f;
        if (std::abs(obj.vel.y) < 1.0f) obj.vel.y = 0.0f;

        float min_x = obj.radius;
        float max_x = kWidth - obj.radius;
        float min_y = obj.radius;
        float max_y = kHeight - obj.radius;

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

    creature_pos.x += (hand.pos.x - 60.0f - creature_pos.x) * 1.8f * dt;
    creature_pos.y += (hand.pos.y + 40.0f - creature_pos.y) * 1.8f * dt;
}

const WorldObject* World::find_nearest_grabbable() const {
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

const WorldObject* World::find_held_object() const {
    if (hand.held_id == -1) return nullptr;
    for (const auto& obj : objects) {
        if (obj.id == hand.held_id) return &obj;
    }
    return nullptr;
}

} // namespace bw
