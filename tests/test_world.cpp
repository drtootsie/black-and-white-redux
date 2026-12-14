#include "world.hpp"

#include <cmath>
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

} // namespace

int main() {
    test_stick_deadzone_and_scaling();
    test_hand_movement_and_clamping();
    test_grab_follow_and_throw();
    test_out_of_range_grab_fails_and_default_objects();
    test_thrown_object_bounces_off_bounds();

    if (g_failures == 0) {
        std::cout << "All world tests passed.\n";
        return 0;
    }
    return 1;
}
