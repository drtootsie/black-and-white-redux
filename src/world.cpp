#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace bw {

namespace {

float clamp_f(float v, float lo, float hi) {
    return std::max(lo, std::min(v, hi));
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
    }

    step_creature(dt);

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

float World::miracle_mana_cost(MiracleKind kind) {
    switch (kind) {
    case MiracleKind::FoodBounty: return 4.0f;
    case MiracleKind::RainCloud:  return 4.0f;
    case MiracleKind::Fireball:   return 6.0f;
    case MiracleKind::HealWave:   return 4.0f;
    case MiracleKind::None:       return 0.0f;
    }
    return 0.0f;
}

const char* World::miracle_name(MiracleKind kind) {
    switch (kind) {
    case MiracleKind::FoodBounty: return "Food Bounty";
    case MiracleKind::RainCloud:  return "Rain Cloud";
    case MiracleKind::Fireball:   return "Fireball";
    case MiracleKind::HealWave:   return "Heal Wave";
    case MiracleKind::None:       return "None";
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

bool World::cast_miracle(MiracleKind kind, Vec2 pos) {
    if (!can_cast_miracle(kind)) return false;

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
        if (is_within_influence(origin)) {
            village.food = clamp_f(village.food + 5.0f, 0.0f, 100.0f);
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
            }
        }
        break;
    }
    case MiracleKind::None:
        return false;
    }

    village.mana = clamp_f(village.mana - miracle_mana_cost(kind), 0.0f, 100.0f);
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

void World::select_creature(CreatureSpecies species) {
    creature.select_species(species);
}

void World::cycle_creature(int delta) {
    creature.cycle_species(delta);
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

void World::step_creature(float dt) {
    if (dt <= 0.0f) return;

    if (creature.feedback_timer > 0.0f) {
        creature.feedback_timer = std::max(0.0f, creature.feedback_timer - dt);
        if (creature.feedback_timer == 0.0f) {
            creature.last_feedback = FeedbackKind::None;
        }
    }

    creature.habit_timer -= dt;
    if (creature.habit_timer <= 0.0f) {
        creature.choose_next_habit();
    }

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

    Vec2 target = village.totem_pos;
    switch (creature.current_habit) {
    case CreatureHabit::GatherFood:
        if (const WorldObject* food = find_nearest(ObjectKind::Grain, ObjectKind::Fish)) {
            target = food->pos;
        }
        break;
    case CreatureHabit::GatherWood:
        if (const WorldObject* tree = find_nearest(ObjectKind::Tree, ObjectKind::Tree)) {
            target = tree->pos;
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
    }

    float dx = target.x - creature.pos.x;
    float dy = target.y - creature.pos.y;
    float dist = std::sqrt(dx * dx + dy * dy);
    if (dist > 6.0f) {
        float speed = Creature::kBaseMoveSpeed * creature.stats.speed;
        creature.pos.x += (dx / dist) * speed * dt;
        creature.pos.y += (dy / dist) * speed * dt;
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

const WorldObject* World::find_nearest_grabbable() const {
    return god_hand::find_nearest_grabbable(hand, objects);
}

const WorldObject* World::find_held_object() const {
    return god_hand::find_held_object(hand, objects);
}

} // namespace bw
