#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace bw {

namespace {

float clamp_f(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
}

float dist_between(Vec2 a, Vec2 b) {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

bool to_creature_miracle(MiracleKind kind, CreatureMiracle& out) {
    switch (kind) {
    case MiracleKind::RainCloud:  out = CreatureMiracle::Water; return true;
    case MiracleKind::FoodBounty: out = CreatureMiracle::Food; return true;
    case MiracleKind::Fireball:   out = CreatureMiracle::Fireball; return true;
    default: return false;
    }
}

bool try_convert_town(NeutralTown& town, VillageState& village) {
    if (town.converted || (town.belief < 100.0f && town.fear < 100.0f)) {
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
    creature.hp = creature.max_hp;
    creature.attack_cooldown = 0.0f;
    creature.hit_flash_timer = 0.0f;
    rival = RivalCreature{};
    rival.pos = rival_shrine_pos;
    duel = DuelState{};
    auto add = [&](ObjectKind kind, float x, float y, float radius, float mass) {
        objects.push_back(WorldObject{next_object_id++, kind, {x, y}, {0.0f, 0.0f}, radius, mass, false});
    };

    // Villagers around the village square
    add(ObjectKind::Villager, 560.0f, 330.0f, 9.0f, 1.0f);
    add(ObjectKind::Villager, 680.0f, 350.0f, 9.0f, 1.0f);
    add(ObjectKind::Villager, 610.0f, 410.0f, 9.0f, 1.0f);
    add(ObjectKind::Villager, 500.0f, 395.0f, 9.0f, 1.0f);
    objects.back().sick = true;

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
    return god_hand::normalize_stick_input(raw_x, raw_y, deadzone);
}

void World::update_hand(Vec2 move_input, float dt) {
    god_hand::update_hand_cursor(hand, move_input, dt, kWidth, kHeight, kHandMargin, kHandMaxSpeed);
}

bool World::try_grab_or_release() {
    return god_hand::try_grab_or_throw(hand, objects);
}

void World::step(float dt) {
    if (dt <= 0.0f) return;

    for (auto& obj : objects) {
        god_hand::step_object_physics(obj, hand, dt, kWidth, kHeight);
        if (!obj.held && !rival.defeated) {
            float speed_sq = obj.vel.x * obj.vel.x + obj.vel.y * obj.vel.y;
            float hit_r = obj.radius + rival.radius;
            if (speed_sq > 120.0f * 120.0f &&
                dist_between(obj.pos, rival.pos) <= hit_r) {
                float dmg = clamp_f(10.0f * obj.mass, 6.0f, 22.0f);
                rival.take_damage(dmg);
                rival.vel.x += obj.vel.x * 0.45f;
                rival.vel.y += obj.vel.y * 0.45f;
                obj.vel.x = -obj.vel.x * 0.4f;
                obj.vel.y = -obj.vel.y * 0.4f;
                duel.clash_timer = 0.30f;
                duel.clash_pos = rival.pos;
                engage_duel();
            }
        }
    }

    step_creature(dt);
    step_duel(dt);
    step_elemental_physics(dt);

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

bool World::is_rain_soaked(Vec2 pos) const {
    for (const auto& zone : rain_zones) {
        if (zone.remaining > 0.0f && dist_between(pos, zone.pos) <= zone.radius) {
            return true;
        }
    }
    return false;
}

void World::step_elemental_physics(float dt) {
    if (dt <= 0.0f) return;

    for (auto& zone : rain_zones) {
        zone.remaining -= dt;
    }
    rain_zones.erase(
        std::remove_if(rain_zones.begin(), rain_zones.end(),
            [](const RainZone& z) { return z.remaining <= 0.0f; }),
        rain_zones.end());

    for (auto& arc : lightning_arcs) {
        arc.remaining -= dt;
    }
    lightning_arcs.erase(
        std::remove_if(lightning_arcs.begin(), lightning_arcs.end(),
            [](const LightningArc& a) { return a.remaining <= 0.0f; }),
        lightning_arcs.end());

    float wind_len = std::sqrt(wind.x * wind.x + wind.y * wind.y);
    Vec2 wind_dir = wind_len > 1e-3f ? Vec2{wind.x / wind_len, wind.y / wind_len} : Vec2{0.0f, 0.0f};

    std::vector<size_t> to_ignite;
    for (size_t i = 0; i < objects.size(); ++i) {
        auto& obj = objects[i];
        if (obj.kind != ObjectKind::Tree || obj.burn_timer <= 0.0f) continue;

        if (is_rain_soaked(obj.pos)) {
            obj.burn_timer = 0.0f;
            obj.fire_spread_cooldown = 0.0f;
            continue;
        }

        obj.burn_timer = std::max(0.0f, obj.burn_timer - dt);
        obj.fire_spread_cooldown -= dt;

        if (obj.burn_timer > 0.0f && obj.fire_spread_cooldown <= 0.0f) {
            obj.fire_spread_cooldown = kFireSpreadInterval;
            for (size_t j = 0; j < objects.size(); ++j) {
                if (i == j) continue;
                const auto& other = objects[j];
                if (other.kind != ObjectKind::Tree || other.burn_timer > 0.0f || is_rain_soaked(other.pos)) {
                    continue;
                }
                Vec2 delta{other.pos.x - obj.pos.x, other.pos.y - obj.pos.y};
                float d = std::sqrt(delta.x * delta.x + delta.y * delta.y);
                float wind_align = (wind_len > 1e-3f && d > 1e-3f)
                    ? ((delta.x / d) * wind_dir.x + (delta.y / d) * wind_dir.y)
                    : 0.0f;
                float effective_radius = kFireSpreadBaseRadius + wind_align * kFireSpreadWindBonus;
                if (d <= effective_radius) {
                    to_ignite.push_back(j);
                }
            }
        }
    }

    for (size_t idx : to_ignite) {
        if (objects[idx].burn_timer <= 0.0f) {
            objects[idx].burn_timer = kTreeBurnDuration;
            objects[idx].fire_spread_cooldown = kFireSpreadInterval;
        }
    }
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
            if (!obj.held && !obj.sick) {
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

float World::miracle_mana_cost(MiracleKind kind) {
    switch (kind) {
    case MiracleKind::FoodBounty:    return 4.0f;
    case MiracleKind::RainCloud:     return 4.0f;
    case MiracleKind::Fireball:      return 6.0f;
    case MiracleKind::HealWave:      return 4.0f;
    case MiracleKind::LightningBolt: return 7.0f;
    case MiracleKind::None:          return 0.0f;
    }
    return 0.0f;
}

const char* World::miracle_name(MiracleKind kind) {
    switch (kind) {
    case MiracleKind::FoodBounty:    return "Food Bounty";
    case MiracleKind::RainCloud:     return "Rain Cloud";
    case MiracleKind::Fireball:      return "Fireball";
    case MiracleKind::HealWave:      return "Heal Wave";
    case MiracleKind::LightningBolt: return "Lightning Bolt";
    case MiracleKind::None:          return "None";
    }
    return "None";
}

const char* World::gesture_name(GestureKind gesture) {
    switch (gesture) {
    case GestureKind::Circle: return "Circle";
    case GestureKind::Zigzag: return "Zigzag";
    case GestureKind::Spiral: return "Spiral";
    case GestureKind::None:   return "None";
    }
    return "None";
}

bool World::can_cast_miracle(MiracleKind kind) const {
    return kind != MiracleKind::None && village.mana >= miracle_mana_cost(kind);
}

bool World::apply_miracle_effects(MiracleKind kind, Vec2 origin) {
    float px = origin.x;
    float py = origin.y;

    switch (kind) {
    case MiracleKind::FoodBounty:
        alignment = clamp_f(alignment + 0.15f, -1.0f, 1.0f);
        objects.push_back(WorldObject{next_object_id++, ObjectKind::Grain,
            {clamp_f(px - 14.0f, 12.0f, kWidth - 12.0f), py}, {0.0f, 0.0f}, 10.0f, 0.6f, false});
        objects.push_back(WorldObject{next_object_id++, ObjectKind::Grain,
            {clamp_f(px + 14.0f, 12.0f, kWidth - 12.0f), py}, {0.0f, 0.0f}, 10.0f, 0.6f, false});
        if (dist_between(origin, creature.pos) <= 130.0f) {
            creature.heal(14.0f);
        }
        break;
    case MiracleKind::RainCloud:
        alignment = clamp_f(alignment + 0.15f, -1.0f, 1.0f);
        rain_zones.push_back(RainZone{origin, kRainZoneRadius, kRainZoneDuration});
        objects.push_back(WorldObject{next_object_id++, ObjectKind::Tree,
            origin, {0.0f, 0.0f}, 16.0f, 2.2f, false});
        if (is_within_influence(origin)) {
            village.food = clamp_f(village.food + 5.0f, 0.0f, 100.0f);
        }
        for (auto& obj : objects) {
            if (obj.kind == ObjectKind::Grain && dist_between(obj.pos, origin) <= 160.0f) {
                obj.crop_hydration = 100.0f;
            }
            if (obj.kind == ObjectKind::Tree && obj.burn_timer > 0.0f &&
                dist_between(obj.pos, origin) <= kRainZoneRadius) {
                obj.burn_timer = 0.0f;
                obj.fire_spread_cooldown = 0.0f;
            }
        }
        if (dist_between(origin, village.crop_field_pos) <= 140.0f) {
            village.food = clamp_f(village.food + 5.0f, 0.0f, 100.0f);
        }
        if (dist_between(origin, creature.pos) <= 130.0f) {
            creature.heal(8.0f);
        }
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
                obj.vz += (140.0f * falloff) / std::max(0.6f, obj.mass);
                if (obj.kind == ObjectKind::Tree && !is_rain_soaked(obj.pos)) {
                    obj.burn_timer = kTreeBurnDuration;
                    obj.fire_spread_cooldown = kFireSpreadInterval;
                }
            }
        }
        if (!rival.defeated) {
            float dx = rival.pos.x - px;
            float dy = rival.pos.y - py;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < kBlastRadius) {
                float falloff = 1.0f - (d / kBlastRadius);
                float nx = d > 1e-3f ? dx / d : 1.0f;
                float ny = d > 1e-3f ? dy / d : 0.0f;
                rival.take_damage(26.0f * std::max(0.25f, falloff));
                rival.vel.x += nx * 240.0f * falloff;
                rival.vel.y += ny * 240.0f * falloff;
                duel.clash_timer = 0.35f;
                duel.clash_pos = rival.pos;
                engage_duel();
                resolve_duel_outcome();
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
                obj.vz = 0.0f;
                if (obj.kind == ObjectKind::Villager) {
                    obj.sick = false;
                }
            }
        }
        if (dist_between(origin, creature.pos) <= kHealRadius) {
            creature.heal(28.0f);
        }
        break;
    }
    case MiracleKind::LightningBolt: {
        alignment = clamp_f(alignment - 0.22f, -1.0f, 1.0f);
        for (auto& obj : objects) {
            if (obj.held) continue;
            float d = dist_between(obj.pos, origin);
            if (d < kLightningRadius) {
                float falloff = 1.0f - (d / kLightningRadius);
                float speed = (320.0f * falloff) / std::max(0.5f, obj.mass);
                Vec2 delta{obj.pos.x - px, obj.pos.y - py};
                float nx = d > 1e-3f ? delta.x / d : 1.0f;
                float ny = d > 1e-3f ? delta.y / d : 0.0f;
                obj.vel.x += nx * speed;
                obj.vel.y += ny * speed;
                obj.vz += (110.0f * falloff) / std::max(0.6f, obj.mass);
                if (obj.kind == ObjectKind::Tree && !is_rain_soaked(obj.pos)) {
                    obj.burn_timer = kTreeBurnDuration;
                    obj.fire_spread_cooldown = kFireSpreadInterval;
                }
            }
        }
        if (!rival.defeated) {
            float d = dist_between(rival.pos, origin);
            if (d < kLightningRadius) {
                float falloff = 1.0f - (d / kLightningRadius);
                Vec2 delta{rival.pos.x - px, rival.pos.y - py};
                float nx = d > 1e-3f ? delta.x / d : 1.0f;
                float ny = d > 1e-3f ? delta.y / d : 0.0f;
                rival.take_damage(32.0f * std::max(0.30f, falloff));
                rival.vel.x += nx * 210.0f * falloff;
                rival.vel.y += ny * 210.0f * falloff;
                duel.clash_timer = 0.35f;
                duel.clash_pos = rival.pos;
                engage_duel();
                resolve_duel_outcome();
            }
        }

        // Elemental combo: Lightning chains across rain-soaked ground zones
        std::vector<bool> visited(rain_zones.size(), false);
        std::vector<std::pair<size_t, Vec2>> queue;
        for (size_t i = 0; i < rain_zones.size(); ++i) {
            if (dist_between(origin, rain_zones[i].pos) <= rain_zones[i].radius + kLightningChainGap) {
                visited[i] = true;
                queue.push_back({i, origin});
            }
        }
        for (size_t head = 0; head < queue.size(); ++head) {
            auto [idx, from_pos] = queue[head];
            const RainZone zone = rain_zones[idx];
            lightning_arcs.push_back(LightningArc{from_pos, zone.pos, 0.45f});
            active_miracles.push_back(ActiveMiracle{
                MiracleKind::LightningBolt, zone.pos, 12.0f, zone.radius, 0.0f, 0.55f});

            for (auto& obj : objects) {
                if (!obj.held && dist_between(obj.pos, zone.pos) <= zone.radius) {
                    obj.vz += 70.0f / std::max(0.6f, obj.mass);
                }
            }
            if (!rival.defeated && dist_between(rival.pos, zone.pos) <= zone.radius + rival.radius) {
                rival.take_damage(18.0f);
                duel.clash_timer = 0.35f;
                duel.clash_pos = rival.pos;
                engage_duel();
                resolve_duel_outcome();
            }
            for (size_t j = 0; j < rain_zones.size(); ++j) {
                if (visited[j]) continue;
                float chain_reach = zone.radius + rain_zones[j].radius + kLightningChainGap;
                if (dist_between(zone.pos, rain_zones[j].pos) <= chain_reach) {
                    visited[j] = true;
                    queue.push_back({j, zone.pos});
                }
            }
        }
        break;
    }
    case MiracleKind::None:
        return false;
    }

    active_miracles.push_back(ActiveMiracle{kind, origin, 12.0f, 140.0f, 0.0f, 0.75f});

    for (auto& town : neutral_towns) {
        if (town.converted) continue;
        float dx = town.pos.x - origin.x;
        float dy = town.pos.y - origin.y;
        if (dx * dx + dy * dy <= kTownMiracleReach * kTownMiracleReach) {
            if (kind == MiracleKind::Fireball || kind == MiracleKind::LightningBolt) {
                float delta = (kind == MiracleKind::LightningBolt) ? 50.0f : 45.0f;
                town.fear = clamp_f(town.fear + delta, 0.0f, 100.0f);
                town.belief = clamp_f(town.belief + delta, 0.0f, 100.0f);
            } else {
                if (kind == MiracleKind::HealWave) {
                    town.fear = clamp_f(town.fear - 20.0f, 0.0f, 100.0f);
                }
                town.belief = clamp_f(town.belief + 35.0f, 0.0f, 100.0f);
            }
            try_convert_town(town, village);
        }
    }
    return true;
}

bool World::cast_miracle(MiracleKind kind, Vec2 pos) {
    if (!can_cast_miracle(kind)) return false;

    float px = clamp_f(pos.x, kHandMargin, kWidth - kHandMargin);
    float py = clamp_f(pos.y, kHandMargin, kHeight - kHandMargin);
    Vec2 origin{px, py};

    if (!apply_miracle_effects(kind, origin)) {
        return false;
    }

    village.mana = clamp_f(village.mana - miracle_mana_cost(kind), 0.0f, 100.0f);
    village.prayer = clamp_f(village.prayer - 12.0f, 0.0f, 100.0f);

    CreatureMiracle cm{};
    if (to_creature_miracle(kind, cm)) {
        if (creature.leash == LeashKind::Learning ||
            dist_between(creature.pos, origin) <= kCreatureObserveRadius) {
            creature.observe_miracle(cm, 0.50f);
        }
    }
    if (kind == MiracleKind::RainCloud &&
        creature.leash == LeashKind::Learning &&
        dist_between(origin, village.crop_field_pos) <= 110.0f) {
        command_creature_chore(CreatureHabit::WaterCrops);
    }
    return true;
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
    if (m != MiracleKind::None && cast_miracle(m, hand.pos)) {
        return m;
    }
    return MiracleKind::None;
}

bool World::is_within_influence(Vec2 p) const {
    float dx = p.x - village.totem_pos.x;
    float dy = p.y - village.totem_pos.y;
    if (dx * dx + dy * dy <= village.influence_radius * village.influence_radius) {
        return true;
    }
    for (const auto& town : neutral_towns) {
        if (!town.converted) continue;
        float tdx = p.x - town.pos.x;
        float tdy = p.y - town.pos.y;
        float local_r = town.radius * 2.0f;
        if (tdx * tdx + tdy * tdy <= local_r * local_r) {
            return true;
        }
    }
    return false;
}

MiracleKind World::miracle_for_creature(CreatureMiracle miracle) {
    switch (miracle) {
    case CreatureMiracle::Water:    return MiracleKind::RainCloud;
    case CreatureMiracle::Food:     return MiracleKind::FoodBounty;
    case CreatureMiracle::Fireball: return MiracleKind::Fireball;
    }
    return MiracleKind::None;
}

void World::select_creature(CreatureSpecies species) {
    creature.select_species(species);
}

void World::cycle_creature(int delta) {
    creature.cycle_species(delta);
}

void World::set_creature_leash(LeashKind leash) {
    creature.set_leash(leash);
}

void World::cycle_creature_leash(int delta) {
    creature.cycle_leash(delta);
}

void World::command_creature_chore(CreatureHabit chore) {
    creature.current_habit = chore;
    creature.habit_timer = Creature::kDefaultHabitDuration * 1.5f;
    creature.reinforce_habit(chore, 0.25f);
}

CreatureHabit World::command_creature_chore_at(Vec2 pos) {
    // Prefer context-sensitive chore matching whatever is under the God Hand
    if (!rival.defeated && dist_between(pos, rival.pos) <= 95.0f) {
        engage_duel();
        command_creature_chore(CreatureHabit::GuardGate);
        return CreatureHabit::GuardGate;
    }
    for (const auto& obj : objects) {
        if (obj.kind == ObjectKind::Villager && obj.sick && dist_between(pos, obj.pos) <= 90.0f) {
            command_creature_chore(CreatureHabit::HealVillager);
            return CreatureHabit::HealVillager;
        }
    }
    if (dist_between(pos, village.crop_field_pos) <= 95.0f) {
        command_creature_chore(CreatureHabit::WaterCrops);
        return CreatureHabit::WaterCrops;
    }
    if (dist_between(pos, village.gate_pos) <= 90.0f) {
        command_creature_chore(CreatureHabit::GuardGate);
        return CreatureHabit::GuardGate;
    }
    for (const auto& obj : objects) {
        if (obj.kind == ObjectKind::Tree && dist_between(pos, obj.pos) <= 85.0f) {
            command_creature_chore(CreatureHabit::ChopWood);
            return CreatureHabit::ChopWood;
        }
        if (obj.kind == ObjectKind::Villager && dist_between(pos, obj.pos) <= 85.0f) {
            command_creature_chore(CreatureHabit::HealVillager);
            return CreatureHabit::HealVillager;
        }
    }

    static constexpr CreatureHabit kChores[] = {
        CreatureHabit::WaterCrops,
        CreatureHabit::ChopWood,
        CreatureHabit::HealVillager,
        CreatureHabit::GuardGate,
    };
    int next_idx = 0;
    for (int i = 0; i < 4; ++i) {
        if (creature.current_habit == kChores[i]) {
            next_idx = (i + 1) % 4;
            break;
        }
    }
    command_creature_chore(kChores[next_idx]);
    return kChores[next_idx];
}

bool World::cast_creature_miracle(CreatureMiracle miracle, Vec2 pos) {
    if (!creature.knows_miracle(miracle) || creature.miracle_cooldown > 0.0f) {
        return false;
    }
    MiracleKind kind = miracle_for_creature(miracle);
    if (kind == MiracleKind::None) return false;

    Vec2 origin{
        clamp_f(pos.x, kHandMargin, kWidth - kHandMargin),
        clamp_f(pos.y, kHandMargin, kHeight - kHandMargin),
    };
    if (!apply_miracle_effects(kind, origin)) {
        return false;
    }

    creature.miracle_cooldown = Creature::kMiracleCooldown;
    ++creature.miracle_memories[Creature::miracle_index(miracle)].cast_count;
    return true;
}

bool World::trigger_creature_best_miracle(Vec2 pos) {
    if (duel.active && !rival.defeated) {
        if (creature.knows_miracle(CreatureMiracle::Fireball) &&
            cast_creature_miracle(CreatureMiracle::Fireball, rival.pos)) {
            return true;
        }
        if (creature.hp < 70.0f) {
            if (cast_creature_miracle(CreatureMiracle::Food, creature.pos)) return true;
            if (cast_creature_miracle(CreatureMiracle::Water, creature.pos)) return true;
        }
    }
    if (creature.leash == LeashKind::Aggression) {
        if (cast_creature_miracle(CreatureMiracle::Fireball, pos)) return true;
    } else if (creature.current_habit == CreatureHabit::WaterCrops) {
        if (cast_creature_miracle(CreatureMiracle::Water, pos)) return true;
    }
    const CreatureMiracle order[] = {
        CreatureMiracle::Water,
        CreatureMiracle::Food,
        CreatureMiracle::Fireball,
    };
    for (CreatureMiracle m : order) {
        if (cast_creature_miracle(m, pos)) return true;
    }
    return false;
}

bool World::is_hand_over_creature() const {
    float dx = hand.pos.x - creature.pos.x;
    float dy = hand.pos.y - creature.pos.y;
    float reach = hand.grab_radius + creature.radius;
    return dx * dx + dy * dy <= reach * reach;
}

bool World::pet_creature() {
    if (!is_hand_over_creature()) return false;
    creature.apply_feedback(FeedbackKind::Pet, creature.current_habit);
    if (duel.active || creature.hp < creature.max_hp) {
        creature.heal(8.0f);
    }
    alignment = clamp_f(alignment + 0.05f, -1.0f, 1.0f);
    return true;
}

bool World::slap_creature() {
    if (!is_hand_over_creature()) return false;
    creature.apply_feedback(FeedbackKind::Slap, creature.current_habit);
    float dx = creature.pos.x - hand.pos.x;
    float dy = creature.pos.y - hand.pos.y;
    float dist = std::sqrt(dx * dx + dy * dy);
    float nx = dist > 1e-3f ? dx / dist : 1.0f;
    float ny = dist > 1e-3f ? dy / dist : 0.0f;
    float knockback = 180.0f / std::max(0.5f, creature.stats.strength);
    creature.vel.x += nx * knockback;
    creature.vel.y += ny * knockback;
    alignment = clamp_f(alignment - 0.05f, -1.0f, 1.0f);
    creature.choose_next_habit();
    return true;
}

AlignmentMorph World::current_alignment_morph() const {
    return compute_alignment_morph(alignment, creature.species);
}

AlignmentMorph World::rival_alignment_morph() const {
    return compute_alignment_morph(rival.alignment, rival.species);
}

bool World::is_hand_over_rival() const {
    if (rival.defeated) return false;
    float dx = hand.pos.x - rival.pos.x;
    float dy = hand.pos.y - rival.pos.y;
    float reach = hand.grab_radius + rival.radius;
    return dx * dx + dy * dy <= reach * reach;
}

bool World::engage_duel() {
    if (rival.defeated) return false;
    duel.active = true;
    return true;
}

bool World::slap_rival() {
    if (!is_hand_over_rival()) return false;
    rival.take_damage(10.0f);
    float dx = rival.pos.x - hand.pos.x;
    float dy = rival.pos.y - hand.pos.y;
    float dist = std::sqrt(dx * dx + dy * dy);
    float nx = dist > 1e-3f ? dx / dist : 1.0f;
    float ny = dist > 1e-3f ? dy / dist : 0.0f;
    float knockback = 210.0f / std::max(0.5f, rival.stats.strength);
    rival.vel.x += nx * knockback;
    rival.vel.y += ny * knockback;
    alignment = clamp_f(alignment - 0.04f, -1.0f, 1.0f);
    duel.clash_timer = 0.30f;
    duel.clash_pos = rival.pos;
    engage_duel();
    resolve_duel_outcome();
    return true;
}

void World::step_creature(float dt) {
    if (dt <= 0.0f) return;

    if (creature.feedback_timer > 0.0f) {
        creature.feedback_timer = std::max(0.0f, creature.feedback_timer - dt);
        if (creature.feedback_timer == 0.0f) {
            creature.last_feedback = FeedbackKind::None;
        }
    }

    creature.chore_cooldown = std::max(0.0f, creature.chore_cooldown - dt);
    creature.miracle_cooldown = std::max(0.0f, creature.miracle_cooldown - dt);
    creature.attack_cooldown = std::max(0.0f, creature.attack_cooldown - dt);
    creature.hit_flash_timer = std::max(0.0f, creature.hit_flash_timer - dt);

    auto find_nearest = [&](ObjectKind k1, ObjectKind k2) -> const WorldObject* {
        const WorldObject* best = nullptr;
        float best_d2 = 1e12f;
        for (const auto& obj : objects) {
            if (obj.held) continue;
            if (obj.kind != k1 && obj.kind != k2) continue;
            float dx = obj.pos.x - creature.pos.x;
            float dy = obj.pos.y - creature.pos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) {
                best_d2 = d2;
                best = &obj;
            }
        }
        return best;
    };

    auto find_nearest_sick_villager = [&]() -> WorldObject* {
        WorldObject* best = nullptr;
        float best_d2 = 1e12f;
        for (auto& obj : objects) {
            if (obj.held || obj.kind != ObjectKind::Villager || !obj.sick) continue;
            float dx = obj.pos.x - creature.pos.x;
            float dy = obj.pos.y - creature.pos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) {
                best_d2 = d2;
                best = &obj;
            }
        }
        return best;
    };

    // Leash of Learning: hovering the hand near a chore station guides & teaches that chore
    bool hand_guiding_station = false;
    if (creature.leash == LeashKind::Learning) {
        CreatureHabit guided = creature.current_habit;
        if (dist_between(hand.pos, village.crop_field_pos) <= 90.0f) {
            guided = CreatureHabit::WaterCrops;
            hand_guiding_station = true;
        } else if (dist_between(hand.pos, village.gate_pos) <= 85.0f) {
            guided = CreatureHabit::GuardGate;
            hand_guiding_station = true;
        } else {
            for (const auto& obj : objects) {
                if (obj.kind == ObjectKind::Villager && obj.sick && dist_between(hand.pos, obj.pos) <= 85.0f) {
                    guided = CreatureHabit::HealVillager;
                    hand_guiding_station = true;
                    break;
                }
                if (obj.kind == ObjectKind::Tree && dist_between(hand.pos, obj.pos) <= 85.0f) {
                    guided = CreatureHabit::ChopWood;
                    hand_guiding_station = true;
                    break;
                }
            }
        }
        if (hand_guiding_station && guided != creature.current_habit) {
            creature.current_habit = guided;
            creature.habit_timer = Creature::kDefaultHabitDuration * 1.5f;
            creature.reinforce_habit(guided, 0.15f);
        }
    }

    creature.habit_timer -= dt;
    if (creature.habit_timer <= 0.0f) {
        if (creature.leash == LeashKind::Compassion && find_nearest_sick_villager() != nullptr &&
            !creature.is_habit_avoided(CreatureHabit::HealVillager)) {
            creature.current_habit = CreatureHabit::HealVillager;
            creature.habit_timer = Creature::kDefaultHabitDuration;
        } else {
            creature.choose_next_habit();
        }
    }

    Vec2 target = village.totem_pos;
    switch (creature.current_habit) {
    case CreatureHabit::GatherFood:
        if (const WorldObject* food = find_nearest(ObjectKind::Grain, ObjectKind::Fish)) {
            target = food->pos;
        }
        break;
    case CreatureHabit::GatherWood:
    case CreatureHabit::ChopWood:
        if (const WorldObject* tree = find_nearest(ObjectKind::Tree, ObjectKind::Tree)) {
            target = tree->pos;
        } else {
            target = {360.0f, 240.0f};
        }
        break;
    case CreatureHabit::WorshipTotem:
        target = {village.totem_pos.x - 56.0f, village.totem_pos.y + 42.0f};
        break;
    case CreatureHabit::ExploreWilds:
        if (!neutral_towns.empty()) {
            size_t idx = static_cast<size_t>(creature.habit_cycle_counter) % neutral_towns.size();
            target = neutral_towns[idx].pos;
        } else {
            target = {hand.pos.x - 60.0f, hand.pos.y + 40.0f};
        }
        break;
    case CreatureHabit::EatVillager:
        if (const WorldObject* villager = find_nearest(ObjectKind::Villager, ObjectKind::Villager)) {
            target = villager->pos;
        }
        break;
    case CreatureHabit::WaterCrops:
        target = village.crop_field_pos;
        break;
    case CreatureHabit::HealVillager:
        if (WorldObject* sick_v = find_nearest_sick_villager()) {
            target = sick_v->pos;
        } else if (const WorldObject* villager = find_nearest(ObjectKind::Villager, ObjectKind::Villager)) {
            target = villager->pos;
        }
        break;
    case CreatureHabit::GuardGate:
        target = village.gate_pos;
        break;
    }

    // Leash tether pulling when hand leads the creature away
    if (duel.active && !rival.defeated) {
        target = rival.pos;
        if (creature.leash == LeashKind::Learning &&
            dist_between(creature.pos, hand.pos) > kLeashTetherDistance * 1.5f) {
            target = hand.pos;
        }
    } else if (creature.leash == LeashKind::Learning && !hand_guiding_station &&
        dist_between(creature.pos, hand.pos) > kLeashTetherDistance) {
        target = hand.pos;
    } else if (creature.leash == LeashKind::Aggression && !is_within_influence(hand.pos) &&
               dist_between(creature.pos, hand.pos) > kLeashTetherDistance) {
        target = hand.pos;
    } else if (creature.leash == LeashKind::Compassion && !Creature::is_chore(creature.current_habit) &&
               dist_between(creature.pos, hand.pos) > kLeashTetherDistance * 1.8f) {
        target = hand.pos;
    }

    float dx = target.x - creature.pos.x;
    float dy = target.y - creature.pos.y;
    float dist = std::sqrt(dx * dx + dy * dy);
    if (dist > 6.0f) {
        float speed = Creature::kBaseMoveSpeed * creature.stats.speed;
        float step_dist = std::min(dist, speed * dt);
        creature.pos.x += (dx / dist) * step_dist;
        creature.pos.y += (dy / dist) * step_dist;
    }

    // Execute chore effects on arrival at the chore target
    bool guarding_at_gate = false;
    switch (creature.current_habit) {
    case CreatureHabit::WaterCrops:
        if (dist_between(creature.pos, village.crop_field_pos) <= kChoreInteractRadius &&
            creature.chore_cooldown <= 0.0f) {
            village.food = clamp_f(village.food + 10.0f, 0.0f, 100.0f);
            int nearby_grains = 0;
            for (auto& obj : objects) {
                if (obj.kind == ObjectKind::Grain &&
                    dist_between(obj.pos, village.crop_field_pos) <= 140.0f) {
                    obj.crop_hydration = 100.0f;
                    ++nearby_grains;
                }
            }
            if (nearby_grains < 4) {
                float offset_x = static_cast<float>((creature.chores_completed % 3) - 1) * 24.0f;
                objects.push_back(WorldObject{
                    next_object_id++,
                    ObjectKind::Grain,
                    {clamp_f(village.crop_field_pos.x + offset_x, 20.0f, kWidth - 20.0f),
                     clamp_f(village.crop_field_pos.y + 8.0f, 20.0f, kHeight - 20.0f)},
                    {0.0f, 0.0f}, 10.0f, 0.6f, false});
            }
            creature.chore_cooldown = Creature::kChoreCooldown;
            ++creature.chores_completed;
        }
        break;
    case CreatureHabit::ChopWood:
        if (dist_between(creature.pos, target) <= kChoreInteractRadius &&
            creature.chore_cooldown <= 0.0f) {
            village.wood = clamp_f(village.wood + 12.0f, 0.0f, 100.0f);
            creature.chore_cooldown = Creature::kChoreCooldown;
            ++creature.chores_completed;
        }
        break;
    case CreatureHabit::HealVillager:
        if (creature.chore_cooldown <= 0.0f) {
            WorldObject* sick_v = find_nearest_sick_villager();
            if (sick_v && dist_between(creature.pos, sick_v->pos) <= kChoreInteractRadius + 14.0f) {
                sick_v->sick = false;
                alignment = clamp_f(alignment + 0.05f, -1.0f, 1.0f);
                village.prayer = clamp_f(village.prayer + 4.0f, 0.0f, 100.0f);
                creature.chore_cooldown = Creature::kChoreCooldown;
                ++creature.chores_completed;
            } else if (dist_between(creature.pos, target) <= kChoreInteractRadius) {
                village.prayer = clamp_f(village.prayer + 1.5f, 0.0f, 100.0f);
                creature.chore_cooldown = Creature::kChoreCooldown;
                ++creature.chores_completed;
            }
        }
        break;
    case CreatureHabit::GuardGate:
        if (dist_between(creature.pos, village.gate_pos) <= kChoreInteractRadius + 24.0f) {
            guarding_at_gate = true;
            village.gate_guarded = true;
            village.gate_defense = clamp_f(village.gate_defense + 18.0f * dt, 0.0f, 100.0f);
            // Deflect fast-moving incoming projectiles/rocks near the gate outward
            for (auto& obj : objects) {
                if (obj.held || obj.kind == ObjectKind::Villager) continue;
                float speed_sq = obj.vel.x * obj.vel.x + obj.vel.y * obj.vel.y;
                if (speed_sq > 70.0f * 70.0f &&
                    dist_between(obj.pos, village.gate_pos) <= 110.0f) {
                    float odx = obj.pos.x - village.totem_pos.x;
                    float ody = obj.pos.y - village.totem_pos.y;
                    float od = std::sqrt(odx * odx + ody * ody);
                    float nx = od > 1e-3f ? odx / od : 0.0f;
                    float ny = od > 1e-3f ? ody / od : -1.0f;
                    obj.vel.x = nx * 240.0f;
                    obj.vel.y = ny * 240.0f;
                }
            }
            if (creature.chore_cooldown <= 0.0f) {
                village.gate_defense = clamp_f(village.gate_defense + 10.0f, 0.0f, 100.0f);
                creature.chore_cooldown = Creature::kChoreCooldown;
                ++creature.chores_completed;
            }
        }
        break;
    case CreatureHabit::EatVillager:
        if (creature.chore_cooldown <= 0.0f) {
            if (const WorldObject* v = find_nearest(ObjectKind::Villager, ObjectKind::Villager)) {
                if (dist_between(creature.pos, v->pos) <= kChoreInteractRadius) {
                    alignment = clamp_f(alignment - 0.06f, -1.0f, 1.0f);
                    creature.chore_cooldown = Creature::kChoreCooldown;
                }
            }
        }
        break;
    default:
        break;
    }

    if (!guarding_at_gate) {
        village.gate_guarded = false;
        village.gate_defense = clamp_f(village.gate_defense - 3.0f * dt, 0.0f, 100.0f);
    }

    // Autonomous creature miracle casting based on leash & learned miracles
    if (creature.miracle_cooldown <= 0.0f) {
        if (creature.leash == LeashKind::Aggression &&
            creature.knows_miracle(CreatureMiracle::Fireball)) {
            for (const auto& town : neutral_towns) {
                if (!town.converted && dist_between(creature.pos, town.pos) <= 260.0f) {
                    cast_creature_miracle(CreatureMiracle::Fireball, town.pos);
                    break;
                }
            }
            if (creature.miracle_cooldown <= 0.0f &&
                !is_within_influence(hand.pos) &&
                dist_between(creature.pos, hand.pos) <= 220.0f) {
                cast_creature_miracle(CreatureMiracle::Fireball, hand.pos);
            }
        } else if (creature.current_habit == CreatureHabit::WaterCrops &&
                   creature.knows_miracle(CreatureMiracle::Water) &&
                   dist_between(creature.pos, village.crop_field_pos) <= 90.0f) {
            cast_creature_miracle(CreatureMiracle::Water, village.crop_field_pos);
        } else if ((creature.leash == LeashKind::Compassion || creature.current_habit == CreatureHabit::GatherFood) &&
                   village.food < 35.0f &&
                   creature.knows_miracle(CreatureMiracle::Food)) {
            cast_creature_miracle(CreatureMiracle::Food, village.totem_pos);
        } else if (creature.leash == LeashKind::Compassion &&
                   village.wood < 30.0f &&
                   creature.knows_miracle(CreatureMiracle::Water)) {
            cast_creature_miracle(CreatureMiracle::Water, creature.pos);
        }
    }

    creature.pos.x += creature.vel.x * dt;
    creature.pos.y += creature.vel.y * dt;
    float damp = std::exp(-6.0f * dt);
    creature.vel.x *= damp;
    creature.vel.y *= damp;
    if (std::abs(creature.vel.x) < 1.0f) creature.vel.x = 0.0f;
    if (std::abs(creature.vel.y) < 1.0f) creature.vel.y = 0.0f;

    creature.pos.x = clamp_f(creature.pos.x, creature.radius, kWidth - creature.radius);
    creature.pos.y = clamp_f(creature.pos.y, creature.radius, kHeight - creature.radius);
}

void World::resolve_duel_outcome() {
    if (!rival.defeated && rival.hp <= 0.0f) {
        rival.defeated = true;
        duel.active = false;
        ++duel.duels_won;
        ++creature.duel_wins;
        duel.last_outcome = DuelOutcome::PlayerVictory;
        duel.outcome_banner_timer = 4.0f;
        duel.rival_respawn_timer = kRivalRespawnDelay;
        creature.heal(creature.max_hp);
        village.mana = clamp_f(village.mana + 20.0f, 0.0f, 100.0f);
        village.influence_radius = clamp_f(
            village.influence_radius + 40.0f,
            kBaseInfluenceRadius,
            kMaxInfluenceRadius);
        for (auto& town : neutral_towns) {
            if (town.converted) continue;
            town.belief = clamp_f(town.belief + 20.0f, 0.0f, 100.0f);
            try_convert_town(town, village);
        }
    } else if (duel.active && creature.hp <= 0.0f) {
        duel.active = false;
        ++duel.duels_lost;
        duel.last_outcome = DuelOutcome::RivalVictory;
        duel.outcome_banner_timer = 4.0f;
        duel.rival_respawn_timer = 5.0f;
        creature.hp = creature.max_hp * 0.5f;
        creature.pos = {
            clamp_f(village.totem_pos.x - 40.0f, creature.radius, kWidth - creature.radius),
            clamp_f(village.totem_pos.y + 40.0f, creature.radius, kHeight - creature.radius),
        };
        creature.vel = {0.0f, 0.0f};
        rival.pos = rival_shrine_pos;
        rival.vel = {0.0f, 0.0f};
        rival.heal(rival.max_hp * 0.35f);
        village.influence_radius = clamp_f(
            village.influence_radius - 15.0f,
            kBaseInfluenceRadius,
            kMaxInfluenceRadius);
    }
}

void World::step_duel(float dt) {
    if (dt <= 0.0f) return;

    duel.clash_timer = std::max(0.0f, duel.clash_timer - dt);
    duel.outcome_banner_timer = std::max(0.0f, duel.outcome_banner_timer - dt);
    rival.hit_flash_timer = std::max(0.0f, rival.hit_flash_timer - dt);
    rival.attack_cooldown = std::max(0.0f, rival.attack_cooldown - dt);
    rival.miracle_cooldown = std::max(0.0f, rival.miracle_cooldown - dt);

    if (rival.defeated) {
        duel.rival_respawn_timer = std::max(0.0f, duel.rival_respawn_timer - dt);
        if (duel.rival_respawn_timer <= 0.0f) {
            int next_idx = (static_cast<int>(rival.species) + 1) % 3;
            rival.select_species(static_cast<CreatureSpecies>(next_idx));
            rival.pos = rival_shrine_pos;
            rival.vel = {0.0f, 0.0f};
            rival.hp = rival.max_hp;
            rival.defeated = false;
            rival.attack_cooldown = 0.0f;
            rival.miracle_cooldown = 2.5f;
            rival.alignment = (alignment >= 0.0f) ? -0.75f : 0.75f;
        }
        return;
    }

    float dist = dist_between(creature.pos, rival.pos);
    if (!duel.active) {
        float engage_dist = (creature.leash == LeashKind::Aggression) ? 260.0f : kDuelEngageRadius;
        if (dist <= engage_dist) {
            engage_duel();
        }
    }

    if (duel.active) {
        float melee_reach = creature.radius + rival.radius + kDuelMeleePadding;
        if (dist > melee_reach) {
            float dx = creature.pos.x - rival.pos.x;
            float dy = creature.pos.y - rival.pos.y;
            float r_speed = Creature::kBaseMoveSpeed * rival.stats.speed * 0.92f;
            float step_dist = std::min(dist - melee_reach * 0.85f, r_speed * dt);
            if (dist > 1e-3f && step_dist > 0.0f) {
                rival.pos.x += (dx / dist) * step_dist;
                rival.pos.y += (dy / dist) * step_dist;
            }
        } else {
            float dx = rival.pos.x - creature.pos.x;
            float dy = rival.pos.y - creature.pos.y;
            float nx = dist > 1e-3f ? dx / dist : 1.0f;
            float ny = dist > 1e-3f ? dy / dist : 0.0f;
            Vec2 midpoint{
                (creature.pos.x + rival.pos.x) * 0.5f,
                (creature.pos.y + rival.pos.y) * 0.5f,
            };

            if (creature.attack_cooldown <= 0.0f) {
                rival.take_damage(creature.melee_damage());
                rival.vel.x += nx * 130.0f;
                rival.vel.y += ny * 130.0f;
                creature.attack_cooldown = creature.attack_interval();
                duel.clash_timer = 0.35f;
                duel.clash_pos = midpoint;
            }

            if (!rival.defeated && rival.hp > 0.0f && rival.attack_cooldown <= 0.0f) {
                float dmg = rival.melee_damage();
                if (village.gate_guarded && village.gate_defense > 10.0f) {
                    dmg *= 0.75f;
                }
                creature.take_damage(dmg);
                creature.vel.x -= nx * 130.0f;
                creature.vel.y -= ny * 130.0f;
                rival.attack_cooldown = rival.attack_interval();
                duel.clash_timer = 0.35f;
                duel.clash_pos = midpoint;
            }
        }

        // Autonomous miracle exchange during duels
        if (creature.miracle_cooldown <= 0.0f && rival.hp > 0.0f) {
            if (creature.knows_miracle(CreatureMiracle::Fireball)) {
                cast_creature_miracle(CreatureMiracle::Fireball, rival.pos);
            } else if (creature.hp < 65.0f && creature.knows_miracle(CreatureMiracle::Food)) {
                cast_creature_miracle(CreatureMiracle::Food, creature.pos);
            } else if (creature.hp < 65.0f && creature.knows_miracle(CreatureMiracle::Water)) {
                cast_creature_miracle(CreatureMiracle::Water, creature.pos);
            }
        }

        if (rival.hp > 0.0f && rival.miracle_cooldown <= 0.0f) {
            if (rival.hp < 40.0f) {
                rival.heal(16.0f);
                active_miracles.push_back(ActiveMiracle{
                    MiracleKind::HealWave, rival.pos, 12.0f, 110.0f, 0.0f, 0.65f});
                rival.miracle_cooldown = 7.5f;
            } else if (dist <= 260.0f) {
                creature.take_damage(14.0f);
                float dx = creature.pos.x - rival.pos.x;
                float dy = creature.pos.y - rival.pos.y;
                float d = std::sqrt(dx * dx + dy * dy);
                float nx = d > 1e-3f ? dx / d : -1.0f;
                float ny = d > 1e-3f ? dy / d : 0.0f;
                creature.vel.x += nx * 160.0f;
                creature.vel.y += ny * 160.0f;
                active_miracles.push_back(ActiveMiracle{
                    MiracleKind::Fireball, creature.pos, 12.0f, 120.0f, 0.0f, 0.65f});
                rival.miracle_cooldown = 6.5f;
            }
        }
    }

    rival.pos.x += rival.vel.x * dt;
    rival.pos.y += rival.vel.y * dt;
    float r_damp = std::exp(-6.0f * dt);
    rival.vel.x *= r_damp;
    rival.vel.y *= r_damp;
    if (std::abs(rival.vel.x) < 1.0f) rival.vel.x = 0.0f;
    if (std::abs(rival.vel.y) < 1.0f) rival.vel.y = 0.0f;
    rival.pos.x = clamp_f(rival.pos.x, rival.radius, kWidth - rival.radius);
    rival.pos.y = clamp_f(rival.pos.y, rival.radius, kHeight - rival.radius);

    resolve_duel_outcome();
}

const WorldObject* World::find_nearest_grabbable() const {
    return god_hand::find_nearest_grabbable(hand, objects);
}

const WorldObject* World::find_held_object() const {
    return god_hand::find_held_object(hand, objects);
}

} // namespace bw
