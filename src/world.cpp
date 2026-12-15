#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace bw {

namespace {

float clamp_f(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
}

bool try_convert_town(NeutralTown& town, VillageState& village) {
    if (town.converted || town.belief < 100.0f) {
        return false;
    }
    town.converted = true;
    village.influence_radius = clamp_f(
        village.influence_radius + 85.0f,
        World::kBaseInfluenceRadius,
        World::kMaxInfluenceRadius);
    village.mana = clamp_f(village.mana + 15.0f, 0.0f, 100.0f);
    return true;
}

} // namespace

void World::init_default_objects() {
    objects.clear();
    neutral_towns.clear();
    village.influence_radius = kBaseInfluenceRadius;
    next_object_id = 1;
    auto add = [&](ObjectKind kind, float x, float y, float radius, float mass) {
        objects.push_back(WorldObject{next_object_id++, kind, {x, y}, {0.0f, 0.0f}, radius, mass, false});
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

    // Neutral towns on the outskirts ready to be impressed or terrified
    neutral_towns.push_back(NeutralTown{1, {220.0f, 220.0f}, 56.0f, 0.0f, 0.0f, false});
    neutral_towns.push_back(NeutralTown{2, {1040.0f, 240.0f}, 56.0f, 0.0f, 0.0f, false});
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

    for (auto& m : active_miracles) {
        m.age += dt;
        float t = clamp_f(m.age / std::max(0.01f, m.duration), 0.0f, 1.0f);
        m.radius = 12.0f + (m.max_radius - 12.0f) * t;
    }
    active_miracles.erase(
        std::remove_if(active_miracles.begin(), active_miracles.end(),
            [](const ActiveMiracle& m) { return m.age >= m.duration; }),
        active_miracles.end());

    step_village(dt);
}

void World::step_village(float dt) {
    if (dt <= 0.0f) return;

    village.worship_pulse += dt * 3.0f;
    village.worshipping_count = 0;
    int villager_count = 0;

    std::vector<int> consumed_ids;
    for (auto& obj : objects) {
        if (obj.kind == ObjectKind::Villager) {
            ++villager_count;
            if (!obj.held) {
                float dx = obj.pos.x - village.totem_pos.x;
                float dy = obj.pos.y - village.totem_pos.y;
                float dist_sq = dx * dx + dy * dy;
                float speed_sq = obj.vel.x * obj.vel.x + obj.vel.y * obj.vel.y;
                if (dist_sq <= kTotemWorshipRadius * kTotemWorshipRadius && speed_sq <= 60.0f * 60.0f) {
                    ++village.worshipping_count;
                    float dist = std::sqrt(dist_sq);
                    float angle = (dist > 1e-3f) ? std::atan2(dy, dx) : static_cast<float>(obj.id);
                    angle += 1.4f * dt;
                    float target_r = clamp_f(dist, 28.0f, kTotemWorshipRadius - 6.0f);
                    obj.pos.x = village.totem_pos.x + std::cos(angle) * target_r;
                    obj.pos.y = village.totem_pos.y + std::sin(angle) * target_r;
                }
            }
            continue;
        }

        if (obj.held) continue;
        float dx = obj.pos.x - village.totem_pos.x;
        float dy = obj.pos.y - village.totem_pos.y;
        if (dx * dx + dy * dy <= kTotemDropRadius * kTotemDropRadius) {
            if (obj.kind == ObjectKind::Grain) {
                village.food = clamp_f(village.food + 20.0f, 0.0f, 100.0f);
                consumed_ids.push_back(obj.id);
            } else if (obj.kind == ObjectKind::Fish) {
                village.food = clamp_f(village.food + 25.0f, 0.0f, 100.0f);
                consumed_ids.push_back(obj.id);
            } else if (obj.kind == ObjectKind::Tree) {
                village.wood = clamp_f(village.wood + 25.0f, 0.0f, 100.0f);
                consumed_ids.push_back(obj.id);
            }
        }
    }

    if (!consumed_ids.empty()) {
        objects.erase(
            std::remove_if(objects.begin(), objects.end(),
                [&](const WorldObject& obj) {
                    return std::find(consumed_ids.begin(), consumed_ids.end(), obj.id) != consumed_ids.end();
                }),
            objects.end());
    }

    float v_scale = static_cast<float>(villager_count);
    village.food = clamp_f(village.food - 0.35f * v_scale * dt, 0.0f, 100.0f);
    village.wood = clamp_f(village.wood - 0.20f * v_scale * dt, 0.0f, 100.0f);

    if (village.wood >= 30.0f && village.housing < 100.0f) {
        village.housing = clamp_f(village.housing + 0.8f * dt, 0.0f, 100.0f);
        village.wood = clamp_f(village.wood - 0.25f * dt, 0.0f, 100.0f);
    } else if (village.wood < 10.0f) {
        village.housing = clamp_f(village.housing - 0.35f * dt, 0.0f, 100.0f);
    }

    village.prayer = clamp_f(
        village.prayer + (0.6f - 2.5f * static_cast<float>(village.worshipping_count)) * dt,
        0.0f, 100.0f);

    float efficiency = (village.food > 10.0f && village.housing > 10.0f) ? 1.0f : 0.5f;
    village.mana = clamp_f(
        village.mana + static_cast<float>(village.worshipping_count) * 5.0f * efficiency * dt,
        0.0f, 100.0f);

    if (village.worshipping_count > 0) {
        village.influence_radius = clamp_f(
            village.influence_radius + static_cast<float>(village.worshipping_count) * 4.0f * dt,
            kBaseInfluenceRadius,
            kMaxInfluenceRadius);
    }

    for (auto& town : neutral_towns) {
        if (town.converted) continue;
        if (is_within_influence(town.pos)) {
            town.belief = clamp_f(town.belief + 3.0f * dt, 0.0f, 100.0f);
            try_convert_town(town, village);
        }
    }
}

MiracleKind World::select_wheel_miracle(Vec2 stick_input, MiracleKind fallback) {
    float mag_sq = stick_input.x * stick_input.x + stick_input.y * stick_input.y;
    if (mag_sq < 0.35f * 0.35f) {
        return fallback;
    }
    if (std::abs(stick_input.y) >= std::abs(stick_input.x)) {
        return stick_input.y < 0.0f ? MiracleKind::FoodBounty : MiracleKind::Fireball;
    }
    return stick_input.x >= 0.0f ? MiracleKind::RainCloud : MiracleKind::HealWave;
}

GestureKind World::recognize_gesture(const std::vector<Vec2>& points) {
    if (points.size() < 8) {
        return GestureKind::None;
    }

    float min_x = points[0].x, max_x = points[0].x;
    float min_y = points[0].y, max_y = points[0].y;
    Vec2 centroid{0.0f, 0.0f};
    float path_len = 0.0f;

    for (size_t i = 0; i < points.size(); ++i) {
        min_x = std::min(min_x, points[i].x);
        max_x = std::max(max_x, points[i].x);
        min_y = std::min(min_y, points[i].y);
        max_y = std::max(max_y, points[i].y);
        centroid.x += points[i].x;
        centroid.y += points[i].y;
        if (i > 0) {
            float dx = points[i].x - points[i - 1].x;
            float dy = points[i].y - points[i - 1].y;
            path_len += std::sqrt(dx * dx + dy * dy);
        }
    }
    if (path_len < 80.0f) {
        return GestureKind::None;
    }

    centroid.x /= static_cast<float>(points.size());
    centroid.y /= static_cast<float>(points.size());

    float total_turn = 0.0f;
    int reversals = 0;

    Vec2 prev_dir{0.0f, 0.0f};
    bool has_prev = false;
    for (size_t i = 1; i < points.size(); ++i) {
        float dx = points[i].x - points[i - 1].x;
        float dy = points[i].y - points[i - 1].y;
        float seg_len = std::sqrt(dx * dx + dy * dy);
        if (seg_len < 1e-3f) continue;
        Vec2 dir{dx / seg_len, dy / seg_len};
        if (has_prev) {
            float dot = clamp_f(prev_dir.x * dir.x + prev_dir.y * dir.y, -1.0f, 1.0f);
            float cross = prev_dir.x * dir.y - prev_dir.y * dir.x;
            float angle = std::atan2(cross, dot);
            total_turn += angle;
            if (dot < 0.25f) {
                ++reversals;
            }
        }
        prev_dir = dir;
        has_prev = true;
    }

    auto dist = [](Vec2 a, Vec2 b) {
        float dx = a.x - b.x;
        float dy = a.y - b.y;
        return std::sqrt(dx * dx + dy * dy);
    };

    float r_start = dist(points.front(), centroid);
    float r_end = dist(points.back(), centroid);
    float max_r = 0.0f;
    for (const auto& p : points) {
        max_r = std::max(max_r, dist(p, centroid));
    }

    float abs_net_turn = std::abs(total_turn);

    // Spiral: >= ~1.35 turns in one winding direction with noticeable radius change
    if (abs_net_turn >= 8.2f && max_r > 1.0f && std::abs(r_end - r_start) > 0.25f * max_r) {
        return GestureKind::Spiral;
    }

    // Zigzag: multiple sharp direction reversals without completing a full loop
    if (reversals >= 2 && abs_net_turn < 4.0f) {
        return GestureKind::Zigzag;
    }

    // Circle: ~1 loop (4.5..8.5 rad) and endpoints close relative to bounding box
    float bbox_span = std::max(max_x - min_x, max_y - min_y);
    float end_gap = dist(points.front(), points.back());
    if (abs_net_turn >= 4.5f && abs_net_turn <= 8.5f && bbox_span > 20.0f && end_gap < 0.65f * bbox_span) {
        return GestureKind::Circle;
    }

    return GestureKind::None;
}

MiracleKind World::miracle_for_gesture(GestureKind gesture) {
    switch (gesture) {
    case GestureKind::Circle: return MiracleKind::RainCloud;
    case GestureKind::Zigzag: return MiracleKind::Fireball;
    case GestureKind::Spiral: return MiracleKind::FoodBounty;
    case GestureKind::None:   return MiracleKind::None;
    }
    return MiracleKind::None;
}

void World::cast_miracle(MiracleKind kind, Vec2 pos) {
    if (kind == MiracleKind::None) return;

    float px = clamp_f(pos.x, kHandMargin, kWidth - kHandMargin);
    float py = clamp_f(pos.y, kHandMargin, kHeight - kHandMargin);
    Vec2 origin{px, py};

    switch (kind) {
    case MiracleKind::FoodBounty:
        alignment = clamp_f(alignment + 0.15f, -1.0f, 1.0f);
        objects.push_back(WorldObject{next_object_id++, ObjectKind::Grain,
            {clamp_f(px - 14.0f, 12.0f, kWidth - 12.0f), py}, {0.0f, 0.0f}, 10.0f, 0.6f, false});
        objects.push_back(WorldObject{next_object_id++, ObjectKind::Grain,
            {clamp_f(px + 14.0f, 12.0f, kWidth - 12.0f), py}, {0.0f, 0.0f}, 10.0f, 0.6f, false});
        break;
    case MiracleKind::RainCloud:
        alignment = clamp_f(alignment + 0.15f, -1.0f, 1.0f);
        objects.push_back(WorldObject{next_object_id++, ObjectKind::Tree,
            origin, {0.0f, 0.0f}, 16.0f, 2.2f, false});
        break;
    case MiracleKind::Fireball: {
        alignment = clamp_f(alignment - 0.20f, -1.0f, 1.0f);
        constexpr float kBlastRadius = 180.0f;
        for (auto& obj : objects) {
            if (obj.held) continue;
            float dx = obj.pos.x - px;
            float dy = obj.pos.y - py;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < kBlastRadius) {
                float falloff = 1.0f - (d / kBlastRadius);
                float speed = (480.0f * falloff) / std::max(0.5f, obj.mass);
                float nx = d > 1e-3f ? dx / d : 1.0f;
                float ny = d > 1e-3f ? dy / d : 0.0f;
                obj.vel.x += nx * speed;
                obj.vel.y += ny * speed;
            }
        }
        break;
    }
    case MiracleKind::HealWave: {
        alignment = clamp_f(alignment + 0.15f, -1.0f, 1.0f);
        constexpr float kHealRadius = 180.0f;
        for (auto& obj : objects) {
            float dx = obj.pos.x - px;
            float dy = obj.pos.y - py;
            if (dx * dx + dy * dy <= kHealRadius * kHealRadius) {
                obj.vel = {0.0f, 0.0f};
            }
        }
        break;
    }
    case MiracleKind::None:
        return;
    }

    village.prayer = clamp_f(village.prayer - 12.0f, 0.0f, 100.0f);
    active_miracles.push_back(ActiveMiracle{kind, origin, 12.0f, 140.0f, 0.0f, 0.75f});

    for (auto& town : neutral_towns) {
        if (town.converted) continue;
        float dx = town.pos.x - origin.x;
        float dy = town.pos.y - origin.y;
        if (dx * dx + dy * dy <= kTownMiracleReach * kTownMiracleReach) {
            if (kind == MiracleKind::Fireball) {
                town.fear = clamp_f(town.fear + 45.0f, 0.0f, 100.0f);
                town.belief = clamp_f(town.belief + 45.0f, 0.0f, 100.0f);
            } else {
                town.belief = clamp_f(town.belief + 35.0f, 0.0f, 100.0f);
            }
            try_convert_town(town, village);
        }
    }
}

void World::record_gesture_point(Vec2 p) {
    if (gesture_points.empty()) {
        gesture_points.push_back(p);
        return;
    }
    float dx = p.x - gesture_points.back().x;
    float dy = p.y - gesture_points.back().y;
    if (dx * dx + dy * dy >= 8.0f * 8.0f) {
        gesture_points.push_back(p);
    }
}

MiracleKind World::finish_gesture() {
    recording_gesture = false;
    GestureKind g = recognize_gesture(gesture_points);
    gesture_points.clear();
    MiracleKind m = miracle_for_gesture(g);
    if (m != MiracleKind::None) {
        cast_miracle(m, hand.pos);
    }
    return m;
}

bool World::is_within_influence(Vec2 p) const {
    float dx = p.x - village.totem_pos.x;
    float dy = p.y - village.totem_pos.y;
    return dx * dx + dy * dy <= village.influence_radius * village.influence_radius;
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
