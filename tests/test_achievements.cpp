#include "achievements.hpp"
#include "world.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "FAIL (line " << line << "): " << expr << '\n';
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

std::filesystem::path temp_json_path(const std::string& name) {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
           ("bw_redux_" + name + "_" + std::to_string(stamp)) /
           "achievements.json";
}

void test_json_roundtrip_and_missing_corrupt_handling() {
    std::filesystem::path path = temp_json_path("roundtrip");
    std::filesystem::remove_all(path.parent_path());

    bw::AchievementStore store;
    store.set_save_path(path.string());
    CHECK(!store.load());
    CHECK(store.unlocked_count() == 0);

    CHECK(store.unlock(bw::AchievementId::FirstPet));
    CHECK(store.unlock(bw::AchievementId::BenevolentAlignment));
    CHECK(!store.unlock(bw::AchievementId::FirstPet)); // idempotent, no duplicate
    CHECK(store.unlocked_count() == 2);
    CHECK(store.pending_toast_count() == 2);
    CHECK(std::filesystem::exists(path));

    bw::AchievementStore reloaded;
    reloaded.set_save_path(path.string());
    CHECK(reloaded.load());
    CHECK(reloaded.unlocked_count() == 2);
    CHECK(reloaded.is_unlocked(bw::AchievementId::FirstPet));
    CHECK(reloaded.is_unlocked(bw::AchievementId::BenevolentAlignment));
    CHECK(!reloaded.is_unlocked(bw::AchievementId::WrathfulAlignment));
    CHECK(reloaded.pending_toast_count() == 0); // loading saved state does not replay toasts

    // Corrupt JSON should fail gracefully without wiping or crashing
    {
        std::ofstream corrupt(path, std::ios::trunc);
        corrupt << "{ not valid json";
    }
    CHECK(!reloaded.load());
    CHECK(reloaded.unlocked_count() == 2);

    std::filesystem::remove_all(path.parent_path());
}

void test_five_creature_and_alignment_triggers() {
    bw::World world;
    world.init_default_objects();
    bw::AchievementStore store;

    CHECK(store.evaluate(world) == 0);
    CHECK(store.unlocked_count() == 0);

    // 1. FirstPet: pet creature with God Hand
    world.hand.pos = world.creature.pos;
    CHECK(world.pet_creature());
    CHECK(store.evaluate(world) == 1);
    CHECK(store.is_unlocked(bw::AchievementId::FirstPet));
    CHECK(store.active_toast() != nullptr);
    CHECK(store.active_toast()->id == bw::AchievementId::FirstPet);

    // 2. CreatureMiracle: creature casts a learned miracle
    world.alignment = 0.0f;
    world.creature.teach_miracle(bw::CreatureMiracle::Water);
    world.creature.miracle_cooldown = 0.0f;
    CHECK(world.cast_creature_miracle(bw::CreatureMiracle::Water, world.village.crop_field_pos));
    CHECK(store.evaluate(world) == 1);
    CHECK(store.is_unlocked(bw::AchievementId::CreatureMiracle));

    // 3. BenevolentAlignment: reach >= 0.20
    world.alignment = 0.25f;
    CHECK(store.evaluate(world) == 1);
    CHECK(store.is_unlocked(bw::AchievementId::BenevolentAlignment));

    // 4. WrathfulAlignment: reach <= -0.20
    world.alignment = -0.25f;
    CHECK(store.evaluate(world) == 1);
    CHECK(store.is_unlocked(bw::AchievementId::WrathfulAlignment));

    // 5. DuelVictory: win a Titan Duel
    world.duel.duels_won = 1;
    CHECK(store.evaluate(world) == 1);
    CHECK(store.is_unlocked(bw::AchievementId::DuelVictory));
    CHECK(store.unlocked_count() == 5);

    // Re-evaluating yields 0 new unlocks
    CHECK(store.evaluate(world) == 0);
}

void test_toast_queue_advances_and_expires() {
    bw::AchievementStore store;
    CHECK(store.unlock(bw::AchievementId::FirstPet));
    CHECK(store.unlock(bw::AchievementId::DuelVictory));
    CHECK(store.pending_toast_count() == 2);
    CHECK(store.active_toast()->id == bw::AchievementId::FirstPet);

    store.step_toasts(bw::AchievementStore::kDefaultToastDuration + 0.5f);
    CHECK(store.pending_toast_count() == 1);
    CHECK(store.active_toast() != nullptr);
    CHECK(store.active_toast()->id == bw::AchievementId::DuelVictory);

    store.step_toasts(bw::AchievementStore::kDefaultToastDuration);
    CHECK(store.pending_toast_count() == 0);
    CHECK(store.active_toast() == nullptr);
}

} // namespace

int main() {
    test_json_roundtrip_and_missing_corrupt_handling();
    test_five_creature_and_alignment_triggers();
    test_toast_queue_advances_and_expires();

    if (g_failures > 0) {
        std::cerr << g_failures << " achievement test(s) failed.\n";
        return 1;
    }
    std::cout << "All achievement tests passed!\n";
    return 0;
}
