#include "world.hpp"

#include <cmath>
#include <cstring>
#include <iostream>
#include <set>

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

void test_stick_deadzone_and_scaling() {
    // Inside radial deadzone -> zero
    bw::Vec2 z1 = bw::World::normalize_stick(0, 0);
    CHECK(near(z1.x, 0.0f) && near(z1.y, 0.0f));

    bw::Vec2 z2 = bw::World::normalize_stick(3000, -3000);
    CHECK(near(z2.x, 0.0f) && near(z2.y, 0.0f));

    // Full right deflection -> (1, 0)
    bw::Vec2 full_x = bw::World::normalize_stick(32767, 0);
    CHECK(near(full_x.x, 1.0f) && near(full_x.y, 0.0f));

    // Diagonal clamped to unit circle
    bw::Vec2 diag = bw::World::normalize_stick(32767, 32767);
    float mag = std::sqrt(diag.x * diag.x + diag.y * diag.y);
    CHECK(near(mag, 1.0f));
    CHECK(near(diag.x, diag.y));

    // Mid-range deflection scales smoothly above deadzone
    bw::Vec2 mid = bw::World::normalize_stick(19000, 0, 0.18f);
    CHECK(mid.x > 0.3f && mid.x < 0.7f);
    CHECK(near(mid.y, 0.0f));
}

void test_hand_movement_and_clamping() {
    bw::World world;
    world.hand.pos = {640.0f, 360.0f};

    for (int i = 0; i < 10; ++i) {
        world.update_hand({1.0f, 0.0f}, 0.016f);
    }
    CHECK(world.hand.pos.x > 640.0f);
    CHECK(near(world.hand.pos.y, 360.0f));
    CHECK(world.hand.vel.x > 0.0f);

    // Push past right/bottom edges and verify clamping
    for (int i = 0; i < 300; ++i) {
        world.update_hand({1.0f, 1.0f}, 0.016f);
    }
    CHECK(near(world.hand.pos.x, bw::World::kWidth - bw::World::kHandMargin));
    CHECK(near(world.hand.pos.y, bw::World::kHeight - bw::World::kHandMargin));
}

void test_grab_follow_and_throw() {
    bw::World world;
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Villager, {650.0f, 360.0f}, {}, 9.0f, 1.0f, false});
    world.objects.push_back(bw::WorldObject{2, bw::ObjectKind::Rock, {900.0f, 360.0f}, {}, 12.0f, 2.6f, false});

    world.hand.pos = {640.0f, 360.0f};
    const bw::WorldObject* hovered = world.find_nearest_grabbable();
    CHECK(hovered != nullptr && hovered->id == 1);

    // Grab villager
    CHECK(world.try_grab_or_release());
    CHECK(world.hand.held_id == 1);
    CHECK(world.find_held_object() != nullptr);

    // Move hand right and step: held object must follow hand
    for (int i = 0; i < 15; ++i) {
        world.update_hand({1.0f, 0.0f}, 0.016f);
        world.step(0.016f);
    }
    CHECK(near(world.objects[0].pos.x, world.hand.pos.x));
    CHECK(near(world.objects[0].pos.y, world.hand.pos.y));

    // Release -> villager gets positive X throw velocity and coasts with friction
    float pos_at_release = world.objects[0].pos.x;
    CHECK(world.try_grab_or_release());
    CHECK(world.hand.held_id == -1);
    CHECK(!world.objects[0].held);
    CHECK(world.objects[0].vel.x > 100.0f);

    float initial_vel = world.objects[0].vel.x;
    for (int i = 0; i < 30; ++i) {
        world.step(0.016f);
    }
    CHECK(world.objects[0].pos.x > pos_at_release);
    CHECK(world.objects[0].vel.x < initial_vel);
}

void test_out_of_range_grab_fails_and_default_objects() {
    bw::World world;
    world.init_default_objects();
    CHECK(world.objects.size() >= 5);

    std::set<bw::ObjectKind> kinds;
    for (const auto& obj : world.objects) {
        kinds.insert(obj.kind);
    }
    CHECK(kinds.count(bw::ObjectKind::Villager) == 1);
    CHECK(kinds.count(bw::ObjectKind::Tree) == 1);
    CHECK(kinds.count(bw::ObjectKind::Rock) == 1);
    CHECK(kinds.count(bw::ObjectKind::Fish) == 1);
    CHECK(kinds.count(bw::ObjectKind::Grain) == 1);

    // Move hand to corner away from all default objects
    world.hand.pos = {20.0f, 20.0f};
    CHECK(world.find_nearest_grabbable() == nullptr);
    CHECK(!world.try_grab_or_release());
}

void test_thrown_object_bounces_off_bounds() {
    bw::World world;
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Grain, {1265.0f, 360.0f}, {500.0f, 0.0f}, 10.0f, 0.6f, false});

    world.step(0.05f);
    CHECK(world.objects[0].pos.x <= bw::World::kWidth - world.objects[0].radius);
    CHECK(world.objects[0].vel.x < 0.0f);
}

void test_wheel_selection() {
    CHECK(bw::World::select_wheel_miracle({0.0f, 0.0f}, bw::MiracleKind::HealWave) == bw::MiracleKind::HealWave);
    CHECK(bw::World::select_wheel_miracle({0.0f, -1.0f}) == bw::MiracleKind::FoodBounty);
    CHECK(bw::World::select_wheel_miracle({1.0f, 0.0f}) == bw::MiracleKind::RainCloud);
    CHECK(bw::World::select_wheel_miracle({0.0f, 1.0f}) == bw::MiracleKind::Fireball);
    CHECK(bw::World::select_wheel_miracle({-1.0f, 0.0f}) == bw::MiracleKind::HealWave);
}

void test_gesture_recognition() {
    // Circle stroke
    std::vector<bw::Vec2> circle;
    for (int i = 0; i <= 24; ++i) {
        float a = static_cast<float>(i) * 6.2831853f / 24.0f;
        circle.push_back({500.0f + std::cos(a) * 60.0f, 300.0f + std::sin(a) * 60.0f});
    }
    CHECK(bw::World::recognize_gesture(circle) == bw::GestureKind::Circle);
    CHECK(bw::World::miracle_for_gesture(bw::GestureKind::Circle) == bw::MiracleKind::RainCloud);

    // Zigzag stroke
    std::vector<bw::Vec2> zigzag{
        {300.0f, 300.0f}, {330.0f, 270.0f}, {360.0f, 240.0f},
        {390.0f, 280.0f}, {420.0f, 320.0f},
        {450.0f, 280.0f}, {480.0f, 240.0f},
        {510.0f, 280.0f}, {540.0f, 320.0f}
    };
    CHECK(bw::World::recognize_gesture(zigzag) == bw::GestureKind::Zigzag);
    CHECK(bw::World::miracle_for_gesture(bw::GestureKind::Zigzag) == bw::MiracleKind::Fireball);

    // Spiral stroke (2 turns expanding outward)
    std::vector<bw::Vec2> spiral;
    for (int i = 0; i <= 40; ++i) {
        float t = static_cast<float>(i) / 40.0f;
        float a = t * 2.0f * 6.2831853f;
        float r = 10.0f + 70.0f * t;
        spiral.push_back({640.0f + std::cos(a) * r, 360.0f + std::sin(a) * r});
    }
    CHECK(bw::World::recognize_gesture(spiral) == bw::GestureKind::Spiral);
    CHECK(bw::World::miracle_for_gesture(bw::GestureKind::Spiral) == bw::MiracleKind::FoodBounty);

    // Short / straight stroke -> None
    std::vector<bw::Vec2> line{{100.0f, 100.0f}, {120.0f, 100.0f}, {140.0f, 100.0f}};
    CHECK(bw::World::recognize_gesture(line) == bw::GestureKind::None);
}

void test_miracle_casting_and_lifecycle() {
    bw::World world;
    world.init_default_objects();
    size_t initial_count = world.objects.size();

    // FoodBounty spawns 2 Grain objects and shifts alignment positive
    world.cast_miracle(bw::MiracleKind::FoodBounty, {640.0f, 360.0f});
    CHECK(world.objects.size() == initial_count + 2);
    CHECK(world.alignment > 0.0f);
    CHECK(world.active_miracles.size() == 1);

    // RainCloud spawns 1 Tree object
    world.cast_miracle(bw::MiracleKind::RainCloud, {500.0f, 300.0f});
    CHECK(world.objects.size() == initial_count + 3);
    CHECK(world.objects.back().kind == bw::ObjectKind::Tree);

    // Fireball blasts nearby object outward and shifts alignment negative
    bw::World blast_world;
    blast_world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Villager, {680.0f, 360.0f}, {}, 9.0f, 1.0f, false});
    blast_world.cast_miracle(bw::MiracleKind::Fireball, {640.0f, 360.0f});
    CHECK(blast_world.objects[0].vel.x > 100.0f);
    CHECK(blast_world.alignment < 0.0f);

    // HealWave calms moving object
    blast_world.cast_miracle(bw::MiracleKind::HealWave, {680.0f, 360.0f});
    CHECK(near(blast_world.objects[0].vel.x, 0.0f));
    CHECK(near(blast_world.objects[0].vel.y, 0.0f));

    // Active miracles expand and expire after duration
    float r0 = blast_world.active_miracles[0].radius;
    blast_world.step(0.2f);
    CHECK(blast_world.active_miracles[0].radius > r0);
    blast_world.step(1.0f);
    CHECK(blast_world.active_miracles.empty());

    // End-to-end gesture recording + finish_gesture
    bw::World gesture_world;
    gesture_world.hand.pos = {640.0f, 360.0f};
    gesture_world.recording_gesture = true;
    for (int i = 0; i <= 24; ++i) {
        float a = static_cast<float>(i) * 6.2831853f / 24.0f;
        gesture_world.record_gesture_point({640.0f + std::cos(a) * 60.0f, 360.0f + std::sin(a) * 60.0f});
    }
    CHECK(gesture_world.finish_gesture() == bw::MiracleKind::RainCloud);
    CHECK(!gesture_world.recording_gesture);
    CHECK(gesture_world.gesture_points.empty());
    CHECK(gesture_world.objects.size() == 1);
    CHECK(gesture_world.objects[0].kind == bw::ObjectKind::Tree);
}

void test_village_totem_worship_and_resource_dropoff() {
    bw::World world;
    world.village.food = 40.0f;
    world.village.wood = 35.0f;
    world.village.housing = 50.0f;
    world.village.prayer = 40.0f;
    world.village.mana = 10.0f;

    // Place a villager near the Totem and a held Grain (held must NOT be consumed)
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Villager, {680.0f, 360.0f}, {}, 9.0f, 1.0f, false});
    world.objects.push_back(bw::WorldObject{2, bw::ObjectKind::Grain, {645.0f, 360.0f}, {}, 10.0f, 0.6f, true});
    // Non-held Fish and Tree within drop radius
    world.objects.push_back(bw::WorldObject{3, bw::ObjectKind::Fish, {650.0f, 365.0f}, {}, 8.0f, 0.7f, false});
    world.objects.push_back(bw::WorldObject{4, bw::ObjectKind::Tree, {635.0f, 355.0f}, {}, 16.0f, 2.2f, false});

    float start_x = world.objects[0].pos.x;
    float start_y = world.objects[0].pos.y;
    world.step(0.5f);

    // Fish (+25 food) and Tree (+25 wood) consumed; held Grain remains
    CHECK(world.objects.size() == 2);
    CHECK(world.village.food > 60.0f);
    CHECK(world.village.wood > 55.0f);
    // Housing repairs when wood >= 30
    CHECK(world.village.housing > 50.0f);
    // Villager dances at Totem, generating Mana and satisfying Prayer
    CHECK(world.village.worshipping_count == 1);
    CHECK(world.village.mana > 10.0f);
    CHECK(world.village.prayer < 40.0f);
    CHECK(!near(world.objects[0].pos.x, start_x) || !near(world.objects[0].pos.y, start_y));
}

void test_village_needs_degradation_and_worship_efficiency() {
    bw::World healthy;
    healthy.village.food = 60.0f;
    healthy.village.housing = 60.0f;
    healthy.village.mana = 0.0f;
    healthy.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Villager, {675.0f, 360.0f}, {}, 9.0f, 1.0f, false});
    healthy.step(1.0f);

    bw::World starving;
    starving.village.food = 5.0f;
    starving.village.wood = 2.0f;
    starving.village.housing = 5.0f;
    starving.village.mana = 0.0f;
    starving.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Villager, {675.0f, 360.0f}, {}, 9.0f, 1.0f, false});
    starving.step(1.0f);

    // Starving/unhoused village generates half as much Mana and loses housing when wood < 10
    CHECK(healthy.village.mana > starving.village.mana * 1.8f);
    CHECK(starving.village.housing < 5.0f);
}

void test_neutral_town_conversion_by_miracles_and_influence_expansion() {
    bw::World world;
    world.init_default_objects();
    CHECK(world.neutral_towns.size() == 2);
    CHECK(near(world.village.influence_radius, bw::World::kBaseInfluenceRadius));
    CHECK(!world.is_within_influence(world.neutral_towns[0].pos));
    CHECK(!world.is_within_influence(world.neutral_towns[1].pos));

    // Out-of-range miracle does not impress or terrify distant towns
    world.cast_miracle(bw::MiracleKind::FoodBounty, {640.0f, 360.0f});
    CHECK(near(world.neutral_towns[0].belief, 0.0f));
    CHECK(near(world.neutral_towns[1].belief, 0.0f));

    // Impress town 0 with benevolent miracles
    bw::Vec2 t0 = world.neutral_towns[0].pos;
    float base_mana = world.village.mana;
    world.cast_miracle(bw::MiracleKind::FoodBounty, t0);
    CHECK(world.neutral_towns[0].belief > 30.0f);
    CHECK(!world.neutral_towns[0].converted);

    world.cast_miracle(bw::MiracleKind::RainCloud, t0);
    world.cast_miracle(bw::MiracleKind::HealWave, t0);
    CHECK(world.neutral_towns[0].converted);
    CHECK(near(world.neutral_towns[0].fear, 0.0f));
    CHECK(world.village.influence_radius > bw::World::kBaseInfluenceRadius + 50.0f);
    CHECK(world.village.mana > base_mana);

    // Terrify town 1 with wrathful Fireball miracles
    bw::Vec2 t1 = world.neutral_towns[1].pos;
    float radius_after_t0 = world.village.influence_radius;
    world.cast_miracle(bw::MiracleKind::Fireball, t1);
    world.cast_miracle(bw::MiracleKind::Fireball, t1);
    world.cast_miracle(bw::MiracleKind::Fireball, t1);
    CHECK(world.neutral_towns[1].converted);
    CHECK(world.neutral_towns[1].fear > 50.0f);
    CHECK(world.village.influence_radius > radius_after_t0 + 50.0f);
}

void test_passive_influence_growth_and_conversion() {
    bw::World world;
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Villager, {675.0f, 360.0f}, {}, 9.0f, 1.0f, false});
    world.neutral_towns.push_back(bw::NeutralTown{1, {760.0f, 360.0f}, 56.0f, 95.0f, 0.0f, false});

    float r0 = world.village.influence_radius;
    CHECK(world.is_within_influence(world.neutral_towns[0].pos));

    // Worship expands influence radius and passively converts town inside the ring
    world.step(2.0f);
    CHECK(world.village.influence_radius > r0);
    CHECK(world.neutral_towns[0].converted);
}

void test_miracle_mana_cost_and_gating() {
    CHECK(std::strcmp(bw::World::miracle_name(bw::MiracleKind::FoodBounty), "Food Bounty") == 0);
    CHECK(std::strcmp(bw::World::miracle_name(bw::MiracleKind::RainCloud), "Rain Cloud") == 0);
    CHECK(std::strcmp(bw::World::miracle_name(bw::MiracleKind::Fireball), "Fireball") == 0);
    CHECK(std::strcmp(bw::World::miracle_name(bw::MiracleKind::HealWave), "Heal Wave") == 0);
    CHECK(std::strcmp(bw::World::gesture_name(bw::GestureKind::Circle), "Circle") == 0);
    CHECK(std::strcmp(bw::World::gesture_name(bw::GestureKind::Zigzag), "Zigzag") == 0);
    CHECK(std::strcmp(bw::World::gesture_name(bw::GestureKind::Spiral), "Spiral") == 0);

    bw::World world;
    world.village.mana = 7.0f;
    world.village.prayer = 30.0f;

    CHECK(world.can_cast_miracle(bw::MiracleKind::Fireball));
    CHECK(!world.can_cast_miracle(bw::MiracleKind::None));
    CHECK(!world.cast_miracle(bw::MiracleKind::None, {640.0f, 360.0f}));

    // Fireball costs 6.0 mana -> leaves 1.0 mana, 18.0 prayer
    CHECK(world.cast_miracle(bw::MiracleKind::Fireball, {640.0f, 360.0f}));
    CHECK(near(world.village.mana, 7.0f - bw::World::miracle_mana_cost(bw::MiracleKind::Fireball)));
    CHECK(near(world.village.prayer, 18.0f));

    // Remaining 1.0 mana is insufficient for FoodBounty (4.0 mana)
    CHECK(!world.can_cast_miracle(bw::MiracleKind::FoodBounty));
    CHECK(!world.cast_miracle(bw::MiracleKind::FoodBounty, {640.0f, 360.0f}));
    CHECK(world.objects.empty());

    // Quick-draw gesture also respects mana gating
    world.recording_gesture = true;
    for (int i = 0; i <= 24; ++i) {
        float a = static_cast<float>(i) * 6.2831853f / 24.0f;
        world.record_gesture_point({640.0f + std::cos(a) * 60.0f, 360.0f + std::sin(a) * 60.0f});
    }
    CHECK(world.finish_gesture() == bw::MiracleKind::None);
    CHECK(world.objects.empty());
}

void test_miracle_world_and_villager_effects() {
    bw::World world;
    world.village.food = 40.0f;
    world.village.mana = 50.0f;

    // RainCloud within influence ring irrigates crops (+5 food) and spawns a Tree
    CHECK(world.cast_miracle(bw::MiracleKind::RainCloud, {640.0f, 360.0f}));
    CHECK(near(world.village.food, 45.0f));
    CHECK(world.objects.size() == 1 && world.objects[0].kind == bw::ObjectKind::Tree);

    // Fireball blasts villager outward AND upward in pseudo-3D (vz > 0)
    world.objects.push_back(bw::WorldObject{99, bw::ObjectKind::Villager, {250.0f, 220.0f}, {}, 9.0f, 1.0f, false});
    world.neutral_towns.push_back(bw::NeutralTown{1, {220.0f, 220.0f}, 56.0f, 0.0f, 0.0f, false});
    CHECK(world.cast_miracle(bw::MiracleKind::Fireball, {220.0f, 220.0f}));
    CHECK(world.objects.back().vel.x > 100.0f);
    CHECK(world.objects.back().vz > 50.0f);
    CHECK(world.neutral_towns[0].fear > 40.0f);

    // HealWave calms villager velocity & vz and reduces town fear
    float fear_before = world.neutral_towns[0].fear;
    CHECK(world.cast_miracle(bw::MiracleKind::HealWave, {220.0f, 220.0f}));
    CHECK(near(world.objects.back().vel.x, 0.0f));
    CHECK(near(world.objects.back().vz, 0.0f));
    CHECK(world.neutral_towns[0].fear < fear_before);
}

void test_grain_dropoff_converted_town_influence_and_radius_cap() {
    bw::World world;
    world.village.food = 30.0f;
    world.village.mana = 50.0f;

    // Grain within totem drop radius (+20 food) vs out-of-range Grain (not consumed)
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Grain, {650.0f, 360.0f}, {}, 10.0f, 0.6f, false});
    world.objects.push_back(bw::WorldObject{2, bw::ObjectKind::Grain, {800.0f, 360.0f}, {}, 10.0f, 0.6f, false});
    world.step(0.1f);
    CHECK(world.objects.size() == 1);
    CHECK(world.objects[0].id == 2);
    CHECK(world.village.food > 48.0f);

    // Converted distant town projects its own local influence ring and caps main radius
    world.village.influence_radius = bw::World::kMaxInfluenceRadius - 20.0f;
    world.neutral_towns.push_back(bw::NeutralTown{1, {1180.0f, 120.0f}, 56.0f, 70.0f, 0.0f, false});
    CHECK(!world.is_within_influence({1180.0f, 120.0f}));
    CHECK(world.cast_miracle(bw::MiracleKind::FoodBounty, {1180.0f, 120.0f}));
    CHECK(world.neutral_towns[0].converted);
    CHECK(world.is_within_influence({1180.0f, 120.0f}));
    CHECK(world.is_within_influence({1240.0f, 120.0f}));
    CHECK(near(world.village.influence_radius, bw::World::kMaxInfluenceRadius));
}

void test_creature_selection_and_pet_vs_slap_loop() {
    bw::World world;
    world.init_default_objects();
    world.select_creature(bw::CreatureSpecies::Wolf);
    CHECK(world.creature.species == bw::CreatureSpecies::Wolf);

    // Hand too far away -> Pet/Slap fail
    world.hand.pos = {40.0f, 40.0f};
    CHECK(!world.is_hand_over_creature());
    CHECK(!world.pet_creature());
    CHECK(!world.slap_creature());

    // Move hand over creature and Pet while GatherFood is active
    world.creature.current_habit = bw::CreatureHabit::GatherFood;
    world.hand.pos = world.creature.pos;
    CHECK(world.is_hand_over_creature());
    CHECK(world.pet_creature());
    CHECK(world.pet_creature());
    CHECK(world.creature.is_habit_favored(bw::CreatureHabit::GatherFood));
    CHECK(world.alignment > 0.0f);

    // Slap while EatVillager is active -> negative weight, knockback, and immediate habit switch
    world.creature.current_habit = bw::CreatureHabit::EatVillager;
    world.hand.pos = {world.creature.pos.x - 10.0f, world.creature.pos.y};
    float align_before = world.alignment;
    CHECK(world.slap_creature());
    CHECK(world.creature.habit_weight(bw::CreatureHabit::EatVillager) < 0.0f);
    CHECK(world.creature.vel.x > 50.0f);
    CHECK(world.alignment < align_before);
    CHECK(world.creature.current_habit != bw::CreatureHabit::EatVillager);

    // Wolf moves faster than Lion toward the same target
    bw::World wolf_world;
    wolf_world.select_creature(bw::CreatureSpecies::Wolf);
    wolf_world.creature.pos = {100.0f, 360.0f};
    wolf_world.creature.current_habit = bw::CreatureHabit::WorshipTotem;
    wolf_world.step(1.0f);

    bw::World lion_world;
    lion_world.select_creature(bw::CreatureSpecies::Lion);
    lion_world.creature.pos = {100.0f, 360.0f};
    lion_world.creature.current_habit = bw::CreatureHabit::WorshipTotem;
    lion_world.step(1.0f);

    CHECK(wolf_world.creature.pos.x > lion_world.creature.pos.x);
}

void test_creature_chores_water_chop_heal_guard() {
    bw::World world;
    world.village.food = 30.0f;
    world.village.wood = 25.0f;
    world.village.prayer = 20.0f;

    // Add a tree, a sick villager, and a dry grain crop
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Tree, {360.0f, 240.0f}, {}, 16.0f, 2.2f, false});
    world.objects.push_back(bw::WorldObject{2, bw::ObjectKind::Villager, {500.0f, 380.0f}, {}, 9.0f, 1.0f, false});
    world.objects.back().sick = true;
    world.objects.push_back(bw::WorldObject{3, bw::ObjectKind::Grain, {620.0f, 545.0f}, {}, 10.0f, 0.6f, false});
    world.objects.back().crop_hydration = 20.0f;
    world.next_object_id = 4;

    // 1. Water Crops chore: context command near crop_field_pos -> hydrates grain & boosts food
    CHECK(world.command_creature_chore_at(world.village.crop_field_pos) == bw::CreatureHabit::WaterCrops);
    world.creature.pos = {world.village.crop_field_pos.x, world.village.crop_field_pos.y - 30.0f};
    float food_before = world.village.food;
    world.step(0.5f);
    CHECK(world.village.food > food_before);
    CHECK(near(world.objects[2].crop_hydration, 100.0f));
    CHECK(world.creature.chores_completed >= 1);

    // 2. Chop Wood chore: context command near Tree -> increases village wood
    CHECK(world.command_creature_chore_at({360.0f, 240.0f}) == bw::CreatureHabit::ChopWood);
    world.creature.chore_cooldown = 0.0f;
    world.creature.pos = {370.0f, 240.0f};
    float wood_before = world.village.wood;
    world.step(0.5f);
    CHECK(world.village.wood > wood_before);

    // 3. Heal Villager chore: context command near sick villager -> cures sickness & raises alignment
    CHECK(world.command_creature_chore_at({500.0f, 380.0f}) == bw::CreatureHabit::HealVillager);
    world.creature.chore_cooldown = 0.0f;
    world.creature.pos = {505.0f, 380.0f};
    float align_before = world.alignment;
    world.step(0.5f);
    CHECK(!world.objects[1].sick);
    CHECK(world.alignment > align_before);

    // 4. Guard Gate chore: context command near gate -> sets gate_guarded, raises gate_defense, deflects incoming rock
    CHECK(world.command_creature_chore_at(world.village.gate_pos) == bw::CreatureHabit::GuardGate);
    world.objects.push_back(bw::WorldObject{10, bw::ObjectKind::Rock, {640.0f, 200.0f}, {0.0f, 200.0f}, 12.0f, 2.6f, false});
    world.creature.chore_cooldown = 0.0f;
    world.creature.pos = {world.village.gate_pos.x, world.village.gate_pos.y + 10.0f};
    world.step(0.05f);
    CHECK(world.village.gate_guarded);
    CHECK(world.village.gate_defense > 0.0f);
    CHECK(world.objects.back().vel.y < 0.0f);
}

void test_creature_leashes_and_miracles() {
    bw::World world;
    world.village.mana = 50.0f;
    world.village.food = 40.0f;
    world.select_creature(bw::CreatureSpecies::Wolf);

    // Attach Leash of Learning -> player miracle casts teach Water, Food, Fireball in 1 cast each
    world.set_creature_leash(bw::LeashKind::Learning);
    CHECK(world.creature.leash == bw::LeashKind::Learning);
    CHECK(world.cast_miracle(bw::MiracleKind::RainCloud, {640.0f, 360.0f}));
    CHECK(world.cast_miracle(bw::MiracleKind::FoodBounty, {640.0f, 360.0f}));
    CHECK(world.cast_miracle(bw::MiracleKind::Fireball, {220.0f, 220.0f}));
    CHECK(world.creature.knows_miracle(bw::CreatureMiracle::Water));
    CHECK(world.creature.knows_miracle(bw::CreatureMiracle::Food));
    CHECK(world.creature.knows_miracle(bw::CreatureMiracle::Fireball));

    // Leading with Learning leash near crop field teaches WaterCrops
    world.hand.pos = world.village.crop_field_pos;
    world.step(0.1f);
    CHECK(world.creature.current_habit == bw::CreatureHabit::WaterCrops);

    // Creature casts Water miracle directly without draining player mana
    float mana_before = world.village.mana;
    size_t objs_before = world.objects.size();
    CHECK(world.cast_creature_miracle(bw::CreatureMiracle::Water, {500.0f, 300.0f}));
    CHECK(near(world.village.mana, mana_before));
    CHECK(world.objects.size() == objs_before + 1);
    CHECK(world.objects.back().kind == bw::ObjectKind::Tree);
    CHECK(world.creature.miracle_memory(bw::CreatureMiracle::Water).cast_count == 1);
    // Cooldown prevents immediate second cast
    CHECK(!world.cast_creature_miracle(bw::CreatureMiracle::Food, {640.0f, 360.0f}));

    // After cooldown, Creature casts Food miracle -> spawns 2 Grain
    world.creature.miracle_cooldown = 0.0f;
    objs_before = world.objects.size();
    CHECK(world.cast_creature_miracle(bw::CreatureMiracle::Food, {640.0f, 360.0f}));
    CHECK(world.objects.size() == objs_before + 2);

    // Leash of Aggression autonomously casts Fireball at nearby unconverted neutral town
    world.neutral_towns.push_back(bw::NeutralTown{1, {220.0f, 220.0f}, 56.0f, 0.0f, 0.0f, false});
    world.set_creature_leash(bw::LeashKind::Aggression);
    world.creature.pos = {240.0f, 240.0f};
    world.creature.miracle_cooldown = 0.0f;
    world.step(0.1f);
    CHECK(world.neutral_towns[0].fear > 40.0f);
    CHECK(world.creature.miracle_memory(bw::CreatureMiracle::Fireball).cast_count >= 1);
}

void test_alignment_morphing_from_world_actions() {
    bw::World world;
    world.village.mana = 100.0f;
    world.select_creature(bw::CreatureSpecies::Wolf);

    CHECK(world.current_alignment_morph().tier == bw::AlignmentTier::Neutral);

    // Benevolent miracles + petting shift alignment positive into gold/cyan morph
    for (int i = 0; i < 5; ++i) {
        CHECK(world.cast_miracle(bw::MiracleKind::HealWave, {640.0f, 360.0f}));
    }
    world.hand.pos = world.creature.pos;
    CHECK(world.pet_creature());
    CHECK(world.alignment >= 0.70f);
    bw::AlignmentMorph good = world.current_alignment_morph();
    CHECK(good.tier == bw::AlignmentTier::PureBenevolence);
    CHECK(good.halo_intensity >= 0.70f);
    CHECK(good.temple_primary.r >= 220 && good.temple_primary.g >= 190);
    CHECK(good.hand_primary.b >= 220);

    // Wrathful Fireballs + slapping shift alignment negative into crimson/obsidian morph
    world.village.mana = 100.0f;
    for (int i = 0; i < 9; ++i) {
        CHECK(world.cast_miracle(bw::MiracleKind::Fireball, {220.0f, 220.0f}));
    }
    world.hand.pos = world.creature.pos;
    CHECK(world.slap_creature());
    CHECK(world.alignment <= -0.70f);
    bw::AlignmentMorph evil = world.current_alignment_morph();
    CHECK(evil.tier == bw::AlignmentTier::LordOfWrath);
    CHECK(evil.horn_intensity >= 0.70f);
    CHECK(evil.temple_primary.r <= 60 && evil.temple_primary.g <= 50);
    CHECK(evil.hand_primary.r >= 200);
}

void test_rival_creature_duel_hand_to_hand_and_miracles() {
    bw::World world;
    world.init_default_objects();
    world.village.mana = 80.0f;
    world.select_creature(bw::CreatureSpecies::Lion);
    world.creature.teach_miracle(bw::CreatureMiracle::Fireball);
    world.creature.pos = {960.0f, 600.0f};

    // Commanding near rival Titan engages a direct duel
    CHECK(!world.duel.active);
    world.command_creature_chore_at(world.rival.pos);
    CHECK(world.duel.active);

    // Step combat: Titans close in and trade hand-to-hand blows & miracles
    float rival_hp_start = world.rival.hp;
    float player_hp_start = world.creature.hp;
    for (int i = 0; i < 20; ++i) {
        world.step(0.1f);
    }
    CHECK(world.rival.hp < rival_hp_start);
    CHECK(world.creature.hp < player_hp_start);
    CHECK(world.creature.miracle_memory(bw::CreatureMiracle::Fireball).cast_count >= 1);

    // Direct player assistance: HealWave heals player Titan; Fireball & Slap damage rival
    float hp_before_heal = world.creature.hp;
    CHECK(world.cast_miracle(bw::MiracleKind::HealWave, world.creature.pos));
    CHECK(world.creature.hp > hp_before_heal);

    world.hand.pos = world.rival.pos;
    CHECK(world.is_hand_over_rival());
    float r_hp_before_slap = world.rival.hp;
    CHECK(world.slap_rival());
    CHECK(world.rival.hp < r_hp_before_slap);

    // Thrown fast rock hits rival Titan
    world.objects.push_back(bw::WorldObject{
        999, bw::ObjectKind::Rock,
        {world.rival.pos.x - 10.0f, world.rival.pos.y},
        {300.0f, 0.0f}, 12.0f, 2.6f, false});
    float r_hp_before_rock = world.rival.hp;
    world.step(0.05f);
    CHECK(world.rival.hp < r_hp_before_rock);

    // Finish rival with Fireballs -> PlayerVictory rewards mana, influence, & heals Titan
    float inf_before = world.village.influence_radius;
    while (!world.rival.defeated) {
        world.village.mana = 50.0f;
        world.cast_miracle(bw::MiracleKind::Fireball, world.rival.pos);
    }
    CHECK(world.rival.defeated);
    CHECK(!world.duel.active);
    CHECK(world.duel.duels_won == 1);
    CHECK(world.duel.last_outcome == bw::DuelOutcome::PlayerVictory);
    CHECK(near(world.creature.hp, world.creature.max_hp));
    CHECK(world.village.influence_radius > inf_before);

    // Stepping past respawn delay spawns the next rival Titan
    for (int i = 0; i < 110; ++i) {
        world.step(0.1f);
    }
    CHECK(!world.rival.defeated);
    CHECK(near(world.rival.hp, world.rival.max_hp));

    // Rival victory recovery path: player Titan recovers 50% HP at Totem without softlock
    world.engage_duel();
    world.creature.hp = 5.0f;
    world.rival.pos = {world.creature.pos.x + 15.0f, world.creature.pos.y};
    world.rival.attack_cooldown = 0.0f;
    world.step(0.05f);
    CHECK(!world.duel.active);
    CHECK(world.duel.duels_lost == 1);
    CHECK(world.duel.last_outcome == bw::DuelOutcome::RivalVictory);
    CHECK(near(world.creature.hp, world.creature.max_hp * 0.5f));
}

void test_lightning_bolt_and_rain_chain_combo() {
    bw::World world;
    world.village.mana = 50.0f;
    world.village.prayer = 80.0f;
    world.alignment = 0.0f;

    CHECK(std::strcmp(bw::World::miracle_name(bw::MiracleKind::LightningBolt), "Lightning Bolt") == 0);
    CHECK(near(bw::World::miracle_mana_cost(bw::MiracleKind::LightningBolt), 7.0f));

    // Two overlapping/nearby rain-soaked zones bridge from {300, 300} to {540, 300}
    CHECK(world.cast_miracle(bw::MiracleKind::RainCloud, {300.0f, 300.0f}));
    CHECK(world.cast_miracle(bw::MiracleKind::RainCloud, {540.0f, 300.0f}));
    CHECK(world.rain_zones.size() == 2);
    CHECK(world.is_rain_soaked({300.0f, 300.0f}));
    CHECK(world.is_rain_soaked({540.0f, 300.0f}));

    // Place rival Titan inside the second rain zone, far from the direct strike at {280, 300}
    world.rival.pos = {560.0f, 300.0f};
    float rival_hp_before = world.rival.hp;
    float align_before = world.alignment;

    CHECK(world.cast_miracle(bw::MiracleKind::LightningBolt, {280.0f, 300.0f}));
    CHECK(world.alignment < align_before);
    CHECK(world.lightning_arcs.size() >= 2);
    CHECK(world.rival.hp < rival_hp_before);
    CHECK(world.duel.active);

    // Rain zones and lightning arcs decay over time
    world.creature.miracle_cooldown = 100.0f;
    for (int i = 0; i < 10; ++i) {
        world.step(0.1f);
    }
    CHECK(world.lightning_arcs.empty());

    for (int i = 0; i < 130; ++i) {
        world.step(0.1f);
    }
    CHECK(world.rain_zones.empty());
    CHECK(!world.is_rain_soaked({300.0f, 300.0f}));
}

void test_fireball_forest_ignition_wind_spread_and_rain_extinguish() {
    bw::World world;
    world.village.mana = 50.0f;
    world.village.prayer = 80.0f;
    world.wind = {25.0f, 0.0f}; // Blowing strictly +X

    // Source tree, downwind tree (120px +X, within 85+55=140px), upwind tree (60px -X, outside 85-55=30px)
    world.objects.push_back(bw::WorldObject{1, bw::ObjectKind::Tree, {400.0f, 300.0f}, {}, 16.0f, 2.2f, false});
    world.objects.push_back(bw::WorldObject{2, bw::ObjectKind::Tree, {520.0f, 300.0f}, {}, 16.0f, 2.2f, false});
    world.objects.push_back(bw::WorldObject{3, bw::ObjectKind::Tree, {340.0f, 300.0f}, {}, 16.0f, 2.2f, false});

    // Strike just right of source tree so source ignites; downwind & upwind start unlit
    // Put fireball at {400, 440} -> distance 140 to source {400,300} (<180), distance ~184 to {520,300} (>180), distance ~152 to {340,300}
    // Better: strike at {400, 460} -> dist to source(400,300) = 160 (<180);
    // dist to downwind(520,300) = sqrt(120^2+160^2)=200 (>180);
    // dist to upwind(340,300) = sqrt(60^2+160^2)=170.8 -> move upwind to {325, 300} (75px upwind, dist=sqrt(75^2+160^2)=176.7)
    // Even cleaner: strike at {410, 470} -> dist to source(400,300) = 170.3 (<180);
    // dist to downwind(520,300) = sqrt(110^2+170^2) = 202.5 (>180);
    // dist to upwind(340,300) = sqrt(70^2+170^2) = 183.8 (>180).
    CHECK(world.cast_miracle(bw::MiracleKind::Fireball, {410.0f, 470.0f}));
    CHECK(world.objects[0].burn_timer > 0.0f);
    CHECK(world.objects[1].burn_timer == 0.0f);
    CHECK(world.objects[2].burn_timer == 0.0f);

    // Step past fire_spread_cooldown (0.75s) -> downwind tree ignites, upwind tree stays unlit
    for (int i = 0; i < 9; ++i) {
        world.step(0.1f);
    }
    CHECK(world.objects[1].burn_timer > 0.0f);
    CHECK(world.objects[2].burn_timer == 0.0f);

    // RainCloud over the burning downwind tree extinguishes it immediately
    CHECK(world.cast_miracle(bw::MiracleKind::RainCloud, world.objects[1].pos));
    CHECK(world.objects[1].burn_timer == 0.0f);
}

} // namespace

int main() {
    test_stick_deadzone_and_scaling();
    test_hand_movement_and_clamping();
    test_grab_follow_and_throw();
    test_out_of_range_grab_fails_and_default_objects();
    test_thrown_object_bounces_off_bounds();
    test_wheel_selection();
    test_gesture_recognition();
    test_miracle_casting_and_lifecycle();
    test_village_totem_worship_and_resource_dropoff();
    test_village_needs_degradation_and_worship_efficiency();
    test_neutral_town_conversion_by_miracles_and_influence_expansion();
    test_passive_influence_growth_and_conversion();
    test_miracle_mana_cost_and_gating();
    test_miracle_world_and_villager_effects();
    test_grain_dropoff_converted_town_influence_and_radius_cap();
    test_creature_selection_and_pet_vs_slap_loop();
    test_creature_chores_water_chop_heal_guard();
    test_creature_leashes_and_miracles();
    test_alignment_morphing_from_world_actions();
    test_rival_creature_duel_hand_to_hand_and_miracles();
    test_lightning_bolt_and_rain_chain_combo();
    test_fireball_forest_ignition_wind_spread_and_rain_extinguish();

    if (g_failures == 0) {
        std::cout << "All world tests passed.\n";
        return 0;
    }
    return 1;
}
