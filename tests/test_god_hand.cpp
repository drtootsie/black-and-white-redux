#include "god_hand.hpp"

#include <cmath>
#include <cstring>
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

void test_stick_and_cursor_motion() {
    bw::Vec2 dead = bw::god_hand::normalize_stick_input(2500, -2500);
    CHECK(near(dead.x, 0.0f) && near(dead.y, 0.0f));

    bw::GodHand hand;
    for (int i = 0; i < 15; ++i) {
        bw::god_hand::update_hand_cursor(hand, {1.0f, 0.0f}, 0.016f, 1280.0f, 720.0f, 16.0f, 420.0f);
    }
    CHECK(hand.pos.x > 640.0f);
    CHECK(hand.vel.x > 200.0f);
}

void test_grab_carry_and_pseudo3d_throw_arc() {
    bw::GodHand hand;
    hand.pos = {400.0f, 360.0f};
    std::vector<bw::WorldObject> objects{
        {1, bw::ObjectKind::Villager, {410.0f, 360.0f}, {}, 9.0f, 1.0f, false},
        {2, bw::ObjectKind::Rock, {800.0f, 360.0f}, {}, 12.0f, 2.6f, false},
    };

    // Out-of-reach object is not grabbed; nearest in-reach villager is grabbed
    CHECK(bw::god_hand::try_grab_or_throw(hand, objects));
    CHECK(hand.held_id == 1);
    CHECK(objects[0].held);
    CHECK(near(objects[0].z, bw::god_hand::kCarryHeight));

    // Carry right
    for (int i = 0; i < 20; ++i) {
        bw::god_hand::update_hand_cursor(hand, {1.0f, 0.0f}, 0.016f, 1280.0f, 720.0f, 16.0f, 420.0f);
        bw::god_hand::step_object_physics(objects[0], hand, 0.016f, 1280.0f, 720.0f);
    }
    CHECK(near(objects[0].pos.x, hand.pos.x));
    CHECK(near(objects[0].pos.y, hand.pos.y));
    CHECK(near(objects[0].z, bw::god_hand::kCarryHeight));

    // Throw -> gains horizontal momentum and upward pseudo-3D velocity
    CHECK(bw::god_hand::try_grab_or_throw(hand, objects));
    CHECK(hand.held_id == -1);
    CHECK(!objects[0].held);
    CHECK(objects[0].vel.x > 300.0f);
    CHECK(objects[0].vz > 50.0f);

    // Step through arc and verify it rises above carry height, then falls and settles
    float max_z = objects[0].z;
    for (int i = 0; i < 180; ++i) {
        bw::god_hand::step_object_physics(objects[0], hand, 0.016f, 1280.0f, 720.0f);
        if (objects[0].z > max_z) max_z = objects[0].z;
    }
    CHECK(max_z > bw::god_hand::kCarryHeight);
    CHECK(near(objects[0].z, 0.0f));
}

void test_all_item_types_and_mass_momentum() {
    struct ItemSpec {
        bw::ObjectKind kind;
        const char* name;
        float mass;
    };
    const ItemSpec specs[] = {
        {bw::ObjectKind::Villager, "Villager", 1.0f},
        {bw::ObjectKind::Tree,     "Tree",     2.2f},
        {bw::ObjectKind::Rock,     "Rock",     2.6f},
        {bw::ObjectKind::Fish,     "Fish",     0.7f},
        {bw::ObjectKind::Grain,    "Grain",    0.6f},
    };

    float grain_throw_vx = 0.0f;
    float rock_throw_vx = 0.0f;

    for (const auto& spec : specs) {
        CHECK(std::strcmp(bw::god_hand::object_kind_name(spec.kind), spec.name) == 0);

        bw::GodHand hand;
        hand.pos = {300.0f, 300.0f};
        hand.vel = {300.0f, 0.0f};
        std::vector<bw::WorldObject> objs{
            {1, spec.kind, {305.0f, 300.0f}, {}, 10.0f, spec.mass, false}
        };

        CHECK(bw::god_hand::try_grab_or_throw(hand, objs));
        CHECK(bw::god_hand::find_held_object(hand, objs) != nullptr);
        CHECK(bw::god_hand::try_grab_or_throw(hand, objs));
        CHECK(objs[0].vel.x > 0.0f);
        CHECK(objs[0].vz > 0.0f);

        if (spec.kind == bw::ObjectKind::Grain) grain_throw_vx = objs[0].vel.x;
        if (spec.kind == bw::ObjectKind::Rock) rock_throw_vx = objs[0].vel.x;
    }

    // Lighter Grain must be thrown faster than heavier Rock
    CHECK(grain_throw_vx > rock_throw_vx);
}

} // namespace

int main() {
    test_stick_and_cursor_motion();
    test_grab_carry_and_pseudo3d_throw_arc();
    test_all_item_types_and_mass_momentum();

    if (g_failures == 0) {
        std::cout << "All god_hand tests passed!\n";
        return 0;
    }
    std::cerr << g_failures << " god_hand test(s) failed.\n";
    return 1;
}
