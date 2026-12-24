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

void test_chores_and_leash_biases() {
    CHECK(bw::Creature::is_chore(bw::CreatureHabit::WaterCrops));
    CHECK(bw::Creature::is_chore(bw::CreatureHabit::ChopWood));
    CHECK(bw::Creature::is_chore(bw::CreatureHabit::HealVillager));
    CHECK(bw::Creature::is_chore(bw::CreatureHabit::GuardGate));
    CHECK(!bw::Creature::is_chore(bw::CreatureHabit::ExploreWilds));
    CHECK(!bw::Creature::is_chore(bw::CreatureHabit::EatVillager));

    CHECK(std::strcmp(bw::Creature::habit_name(bw::CreatureHabit::WaterCrops), "Water Crops") == 0);
    CHECK(std::strcmp(bw::Creature::habit_name(bw::CreatureHabit::ChopWood), "Chop Wood") == 0);
    CHECK(std::strcmp(bw::Creature::habit_name(bw::CreatureHabit::HealVillager), "Heal Villager") == 0);
    CHECK(std::strcmp(bw::Creature::habit_name(bw::CreatureHabit::GuardGate), "Guard Gate") == 0);

    bw::Creature c;
    CHECK(c.leash == bw::LeashKind::None);
    CHECK(std::strcmp(bw::Creature::leash_name(bw::LeashKind::None), "None") == 0);
    c.cycle_leash(1);
    CHECK(c.leash == bw::LeashKind::Learning);
    CHECK(std::strcmp(bw::Creature::leash_name(bw::LeashKind::Learning), "Learning") == 0);
    c.cycle_leash(1);
    CHECK(c.leash == bw::LeashKind::Compassion);
    CHECK(std::strcmp(bw::Creature::leash_name(bw::LeashKind::Compassion), "Compassion") == 0);
    c.cycle_leash(1);
    CHECK(c.leash == bw::LeashKind::Aggression);
    CHECK(std::strcmp(bw::Creature::leash_name(bw::LeashKind::Aggression), "Aggression") == 0);
    c.cycle_leash(1);
    CHECK(c.leash == bw::LeashKind::None);

    // Leash of Learning doubles Pet/Slap learning delta
    bw::Creature normal_c;
    normal_c.select_species(bw::CreatureSpecies::Wolf);
    normal_c.apply_feedback(bw::FeedbackKind::Pet, bw::CreatureHabit::WaterCrops);

    bw::Creature learning_c;
    learning_c.select_species(bw::CreatureSpecies::Wolf);
    learning_c.set_leash(bw::LeashKind::Learning);
    learning_c.apply_feedback(bw::FeedbackKind::Pet, bw::CreatureHabit::WaterCrops);
    CHECK(near(learning_c.habit_weight(bw::CreatureHabit::WaterCrops),
               normal_c.habit_weight(bw::CreatureHabit::WaterCrops) * 2.0f));

    // Compassion leash favors benevolent chores over EatVillager; Aggression favors GuardGate
    c.set_leash(bw::LeashKind::Compassion);
    CHECK(c.habit_score(bw::CreatureHabit::HealVillager) > c.habit_score(bw::CreatureHabit::EatVillager));
    c.set_leash(bw::LeashKind::Aggression);
    CHECK(c.habit_score(bw::CreatureHabit::GuardGate) > c.habit_score(bw::CreatureHabit::HealVillager));
}

void test_creature_miracle_learning() {
    CHECK(std::strcmp(bw::Creature::creature_miracle_name(bw::CreatureMiracle::Water), "Water") == 0);
    CHECK(std::strcmp(bw::Creature::creature_miracle_name(bw::CreatureMiracle::Food), "Food") == 0);
    CHECK(std::strcmp(bw::Creature::creature_miracle_name(bw::CreatureMiracle::Fireball), "Fireball") == 0);

    bw::Creature c;
    c.select_species(bw::CreatureSpecies::Wolf); // curiosity = 1.0

    // Without Learning leash, Water takes 2 observations (0.5 + 0.5)
    CHECK(!c.knows_miracle(bw::CreatureMiracle::Water));
    c.observe_miracle(bw::CreatureMiracle::Water, 0.50f);
    CHECK(!c.knows_miracle(bw::CreatureMiracle::Water));
    CHECK(near(c.miracle_memory(bw::CreatureMiracle::Water).learning_progress, 0.50f));
    c.observe_miracle(bw::CreatureMiracle::Water, 0.50f);
    CHECK(c.knows_miracle(bw::CreatureMiracle::Water));

    // With Learning leash (2x multiplier), Fireball is learned in 1 observation
    c.set_leash(bw::LeashKind::Learning);
    c.observe_miracle(bw::CreatureMiracle::Fireball, 0.50f);
    CHECK(c.knows_miracle(bw::CreatureMiracle::Fireball));

    // Direct teaching immediately unlocks Food
    c.teach_miracle(bw::CreatureMiracle::Food);
    CHECK(c.knows_miracle(bw::CreatureMiracle::Food));
    CHECK(near(c.miracle_memory(bw::CreatureMiracle::Food).learning_progress, 1.0f));
}

void test_alignment_morphing_gold_cyan_vs_crimson_obsidian() {
    CHECK(std::strcmp(bw::alignment_tier_name(bw::AlignmentTier::PureBenevolence), "Pure Benevolence") == 0);
    CHECK(std::strcmp(bw::alignment_tier_name(bw::AlignmentTier::LordOfWrath), "Lord of Wrath") == 0);

    // Neutral alignment keeps neutral slate/limestone and species coat
    bw::AlignmentMorph neutral = bw::compute_alignment_morph(0.0f, bw::CreatureSpecies::Wolf);
    CHECK(neutral.tier == bw::AlignmentTier::Neutral);
    CHECK(near(neutral.halo_intensity, 0.0f));
    CHECK(near(neutral.horn_intensity, 0.0f));
    CHECK(neutral.creature_body.r == 148 && neutral.creature_body.g == 163 && neutral.creature_body.b == 184);

    // Benevolent alignment morphs Hand, Temple, and Creature toward radiant gold & cyan
    bw::AlignmentMorph good = bw::compute_alignment_morph(0.95f, bw::CreatureSpecies::Wolf);
    CHECK(good.tier == bw::AlignmentTier::PureBenevolence);
    CHECK(good.halo_intensity > 0.9f);
    CHECK(near(good.horn_intensity, 0.0f));
    CHECK(good.hand_primary.b >= 220 && good.hand_primary.g >= 200);   // Radiant cyan hand
    CHECK(good.temple_primary.r >= 230 && good.temple_primary.g >= 190); // Radiant gold temple
    CHECK(good.temple_accent.b >= 220 && good.temple_accent.g >= 200);   // Cyan temple spire
    CHECK(good.creature_body.r >= 220 && good.creature_body.g >= 190);   // Golden coat
    CHECK(good.creature_aura.b >= 220);
    CHECK(good.temple_spire_scale > 1.4f);

    // Wrathful alignment morphs Hand, Temple, and Creature toward crimson & obsidian
    bw::AlignmentMorph evil = bw::compute_alignment_morph(-0.95f, bw::CreatureSpecies::Lion);
    CHECK(evil.tier == bw::AlignmentTier::LordOfWrath);
    CHECK(evil.horn_intensity > 0.9f);
    CHECK(near(evil.halo_intensity, 0.0f));
    CHECK(evil.hand_primary.r >= 200 && evil.hand_primary.g <= 60);     // Crimson hand
    CHECK(evil.temple_primary.r <= 50 && evil.temple_primary.g <= 40);   // Obsidian temple
    CHECK(evil.temple_accent.r >= 200 && evil.temple_accent.g <= 60);    // Crimson spire
    CHECK(evil.creature_body.r <= 70 && evil.creature_body.g <= 55);     // Obsidian coat
    CHECK(evil.creature_aura.r >= 200 && evil.creature_aura.g <= 60);    // Crimson aura
    CHECK(evil.temple_spire_scale > 1.4f);
}

void test_creature_combat_stats_and_damage() {
    bw::Creature wolf;
    wolf.select_species(bw::CreatureSpecies::Wolf);
    bw::Creature lion;
    lion.select_species(bw::CreatureSpecies::Lion);

    CHECK(lion.melee_damage() > wolf.melee_damage());
    CHECK(wolf.attack_interval() < lion.attack_interval());

    float base_dmg = wolf.melee_damage();
    wolf.set_leash(bw::LeashKind::Aggression);
    CHECK(wolf.melee_damage() > base_dmg);

    CHECK(!wolf.take_damage(40.0f));
    CHECK(near(wolf.hp, 60.0f));
    CHECK(wolf.hit_flash_timer > 0.0f);
    wolf.heal(25.0f);
    CHECK(near(wolf.hp, 85.0f));
    CHECK(wolf.take_damage(200.0f));
    CHECK(near(wolf.hp, 0.0f));
}

void test_creature_boons_hades_passives() {
    CHECK(std::strcmp(bw::Creature::boon_name(bw::CreatureBoon::SunlitFur), "Sunlit Fur") == 0);
    CHECK(std::strcmp(bw::Creature::boon_name(bw::CreatureBoon::StormClaws), "Storm Claws") == 0);
    CHECK(std::strcmp(bw::Creature::boon_name(bw::CreatureBoon::AegisHide), "Aegis Hide") == 0);
    CHECK(std::strcmp(bw::Creature::boon_name(bw::CreatureBoon::SwiftPaws), "Swift Paws") == 0);

    bw::Creature c;
    c.select_species(bw::CreatureSpecies::Wolf);
    CHECK(c.unlocked_boon_count() == 0);
    CHECK(!c.has_boon(bw::CreatureBoon::SunlitFur));

    // Storm Claws: +30% melee damage and +15% attack speed (shorter interval)
    float base_dmg = c.melee_damage();
    float base_interval = c.attack_interval();
    CHECK(c.unlock_boon(bw::CreatureBoon::StormClaws));
    CHECK(!c.unlock_boon(bw::CreatureBoon::StormClaws)); // Idempotent
    CHECK(c.has_boon(bw::CreatureBoon::StormClaws));
    CHECK(near(c.melee_damage(), base_dmg * 1.30f));
    CHECK(near(c.attack_interval(), base_interval / 1.15f));

    // Sunlit Fur: +20% healing received
    c.hp = 50.0f;
    CHECK(c.unlock_boon(bw::CreatureBoon::SunlitFur));
    c.heal(10.0f);
    CHECK(near(c.hp, 62.0f));

    // Aegis Hide: +25 Max HP and -20% damage taken
    CHECK(c.unlock_boon(bw::CreatureBoon::AegisHide));
    CHECK(near(c.max_hp, bw::Creature::kBaseMaxHp + bw::Creature::kAegisHideBonusHp));
    float hp_before = c.hp;
    c.take_damage(20.0f);
    CHECK(near(c.hp, hp_before - 16.0f));

    // Swift Paws: +20% movement speed and +25% learning multiplier
    float base_learn = c.learning_multiplier();
    CHECK(c.unlock_boon(bw::CreatureBoon::SwiftPaws));
    CHECK(near(c.speed_multiplier(), 1.20f));
    CHECK(near(c.learning_multiplier(), base_learn * 1.25f));
    CHECK(c.unlocked_boon_count() == 4);

    c.clear_boons();
    CHECK(c.unlocked_boon_count() == 0);
    CHECK(near(c.max_hp, bw::Creature::kBaseMaxHp));
}

} // namespace

int main() {
    test_species_stat_profiles_and_selection();
    test_pet_vs_slap_reinforcement_memory();
    test_curiosity_scales_learning_rate();
    test_chores_and_leash_biases();
    test_creature_miracle_learning();
    test_alignment_morphing_gold_cyan_vs_crimson_obsidian();
    test_creature_combat_stats_and_damage();
    test_creature_boons_hades_passives();

    if (g_failures == 0) {
        std::cout << "All creature tests passed.\n";
        return 0;
    }
    std::cerr << g_failures << " creature test(s) failed.\n";
    return 1;
}
