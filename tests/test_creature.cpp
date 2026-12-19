#include "creature.hpp"

#include <cmath>
#include <cstring>
#include <iostream>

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

void test_species_stat_profiles_and_selection() {
    bw::CreatureStats wolf = bw::Creature::base_stats_for(bw::CreatureSpecies::Wolf);
    bw::CreatureStats lion = bw::Creature::base_stats_for(bw::CreatureSpecies::Lion);
    bw::CreatureStats ape  = bw::Creature::base_stats_for(bw::CreatureSpecies::Ape);

    // Distinct profiles: Wolf = fastest, Lion = strongest, Ape = most curious
    CHECK(wolf.speed > ape.speed && ape.speed > lion.speed);
    CHECK(lion.strength > ape.strength && ape.strength > wolf.strength);
    CHECK(ape.curiosity > wolf.curiosity && wolf.curiosity > lion.curiosity);

    CHECK(std::strcmp(bw::Creature::species_name(bw::CreatureSpecies::Wolf), "Wolf") == 0);
    CHECK(std::strcmp(bw::Creature::species_name(bw::CreatureSpecies::Lion), "Lion") == 0);
    CHECK(std::strcmp(bw::Creature::species_name(bw::CreatureSpecies::Ape), "Ape") == 0);

    bw::Creature c;
    CHECK(c.species == bw::CreatureSpecies::Wolf);
    CHECK(near(c.stats.speed, wolf.speed));

    c.cycle_species(1);
    CHECK(c.species == bw::CreatureSpecies::Lion);
    CHECK(near(c.stats.strength, lion.strength));

    c.cycle_species(1);
    CHECK(c.species == bw::CreatureSpecies::Ape);
    CHECK(near(c.stats.curiosity, ape.curiosity));

    c.cycle_species(1);
    CHECK(c.species == bw::CreatureSpecies::Wolf);

    c.cycle_species(-1);
    CHECK(c.species == bw::CreatureSpecies::Ape);
}

void test_pet_vs_slap_reinforcement_memory() {
    bw::Creature c;
    c.select_species(bw::CreatureSpecies::Wolf);

    // Reward GatherFood twice -> becomes favored and repeated
    c.apply_feedback(bw::FeedbackKind::Pet, bw::CreatureHabit::GatherFood);
    c.apply_feedback(bw::FeedbackKind::Pet, bw::CreatureHabit::GatherFood);
    CHECK(c.memory_for(bw::CreatureHabit::GatherFood).reward_count == 2);
    CHECK(c.habit_weight(bw::CreatureHabit::GatherFood) > 0.5f);
    CHECK(c.is_habit_favored(bw::CreatureHabit::GatherFood));
    CHECK(c.last_feedback == bw::FeedbackKind::Pet);
    CHECK(c.feedback_timer > 0.0f);

    // Punish EatVillager twice -> becomes avoided
    c.apply_feedback(bw::FeedbackKind::Slap, bw::CreatureHabit::EatVillager);
    c.apply_feedback(bw::FeedbackKind::Slap, bw::CreatureHabit::EatVillager);
    CHECK(c.memory_for(bw::CreatureHabit::EatVillager).punish_count == 2);
    CHECK(c.habit_weight(bw::CreatureHabit::EatVillager) < -0.5f);
    CHECK(c.is_habit_avoided(bw::CreatureHabit::EatVillager));
    CHECK(c.last_feedback == bw::FeedbackKind::Slap);

    // Across multiple habit cycles, creature repeats rewarded GatherFood and never picks EatVillager
    int gather_food_picks = 0;
    int eat_villager_picks = 0;
    for (int i = 0; i < 8; ++i) {
        bw::CreatureHabit chosen = c.choose_next_habit();
        if (chosen == bw::CreatureHabit::GatherFood) ++gather_food_picks;
        if (chosen == bw::CreatureHabit::EatVillager) ++eat_villager_picks;
    }
    CHECK(gather_food_picks == 8);
    CHECK(eat_villager_picks == 0);
}

void test_curiosity_scales_learning_rate() {
    bw::Creature ape;
    ape.select_species(bw::CreatureSpecies::Ape);

    bw::Creature lion;
    lion.select_species(bw::CreatureSpecies::Lion);

    ape.apply_feedback(bw::FeedbackKind::Pet, bw::CreatureHabit::WorshipTotem);
    lion.apply_feedback(bw::FeedbackKind::Pet, bw::CreatureHabit::WorshipTotem);
    CHECK(ape.habit_weight(bw::CreatureHabit::WorshipTotem) >
          lion.habit_weight(bw::CreatureHabit::WorshipTotem));

    ape.apply_feedback(bw::FeedbackKind::Slap, bw::CreatureHabit::EatVillager);
    lion.apply_feedback(bw::FeedbackKind::Slap, bw::CreatureHabit::EatVillager);
    CHECK(ape.habit_weight(bw::CreatureHabit::EatVillager) <
          lion.habit_weight(bw::CreatureHabit::EatVillager));
}

} // namespace

int main() {
    test_species_stat_profiles_and_selection();
    test_pet_vs_slap_reinforcement_memory();
    test_curiosity_scales_learning_rate();

    if (g_failures == 0) {
        std::cout << "All creature tests passed.\n";
        return 0;
    }
    std::cerr << g_failures << " creature test(s) failed.\n";
    return 1;
}
