#pragma once

#include "god_hand.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace bw {

struct RgbColor {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
};

enum class AlignmentTier {
    PureBenevolence,
    Benevolent,
    Neutral,
    Wrathful,
    LordOfWrath,
};

struct AlignmentMorph {
    AlignmentTier tier = AlignmentTier::Neutral;
    float good_factor = 0.0f;
    float evil_factor = 0.0f;
    RgbColor hand_primary{};
    RgbColor hand_accent{};
    RgbColor temple_primary{};
    RgbColor temple_accent{};
    RgbColor creature_body{};
    RgbColor creature_aura{};
    float halo_intensity = 0.0f;
    float horn_intensity = 0.0f;
    float temple_spire_scale = 1.0f;
};

enum class CreatureSpecies {
    Wolf,
    Lion,
    Ape,
};

inline RgbColor lerp_rgb(RgbColor a, RgbColor b, float t) {
    float clamped = std::clamp(t, 0.0f, 1.0f);
    auto lerp_chan = [clamped](uint8_t ca, uint8_t cb) -> uint8_t {
        float v = static_cast<float>(ca) + (static_cast<float>(cb) - static_cast<float>(ca)) * clamped;
        return static_cast<uint8_t>(std::clamp(std::round(v), 0.0f, 255.0f));
    };
    return {lerp_chan(a.r, b.r), lerp_chan(a.g, b.g), lerp_chan(a.b, b.b)};
}

inline AlignmentTier alignment_tier_for(float alignment) {
    if (alignment >= 0.70f) return AlignmentTier::PureBenevolence;
    if (alignment >= 0.20f) return AlignmentTier::Benevolent;
    if (alignment <= -0.70f) return AlignmentTier::LordOfWrath;
    if (alignment <= -0.20f) return AlignmentTier::Wrathful;
    return AlignmentTier::Neutral;
}

inline const char* alignment_tier_name(AlignmentTier tier) {
    switch (tier) {
    case AlignmentTier::PureBenevolence: return "Pure Benevolence";
    case AlignmentTier::Benevolent:      return "Benevolent";
    case AlignmentTier::Neutral:         return "Neutral";
    case AlignmentTier::Wrathful:        return "Wrathful";
    case AlignmentTier::LordOfWrath:     return "Lord of Wrath";
    }
    return "Neutral";
}

inline RgbColor species_base_color(CreatureSpecies species) {
    switch (species) {
    case CreatureSpecies::Wolf: return {148, 163, 184};
    case CreatureSpecies::Lion: return {234, 179, 8};
    case CreatureSpecies::Ape:  return {180, 120, 72};
    }
    return {148, 163, 184};
}

inline AlignmentMorph compute_alignment_morph(float alignment, CreatureSpecies species) {
    float a = std::clamp(alignment, -1.0f, 1.0f);
    float good_t = std::max(0.0f, a);
    float evil_t = std::max(0.0f, -a);

    constexpr RgbColor kNeutralHandPrimary{203, 213, 225};
    constexpr RgbColor kNeutralHandAccent{148, 163, 184};
    constexpr RgbColor kNeutralTemplePrimary{168, 162, 158};
    constexpr RgbColor kNeutralTempleAccent{120, 113, 108};
    constexpr RgbColor kNeutralAura{148, 163, 184};

    // Radiant Gold & Cyan palette for benevolent acts
    constexpr RgbColor kGoodGold{255, 215, 64};
    constexpr RgbColor kGoodCyan{56, 225, 255};
    constexpr RgbColor kGoodCreatureGold{255, 224, 102};

    // Crimson & Obsidian palette for wrathful acts
    constexpr RgbColor kEvilCrimson{225, 29, 46};
    constexpr RgbColor kEvilObsidian{28, 20, 32};
    constexpr RgbColor kEvilCreatureObsidian{38, 26, 38};

    AlignmentMorph morph{};
    morph.tier = alignment_tier_for(a);
    morph.good_factor = good_t;
    morph.evil_factor = evil_t;

    RgbColor base_coat = species_base_color(species);
    if (good_t >= evil_t) {
        morph.hand_primary = lerp_rgb(kNeutralHandPrimary, kGoodCyan, good_t);
        morph.hand_accent = lerp_rgb(kNeutralHandAccent, kGoodGold, good_t);
        morph.temple_primary = lerp_rgb(kNeutralTemplePrimary, kGoodGold, good_t);
        morph.temple_accent = lerp_rgb(kNeutralTempleAccent, kGoodCyan, good_t);
        morph.creature_body = lerp_rgb(base_coat, kGoodCreatureGold, good_t * 0.85f);
        morph.creature_aura = lerp_rgb(kNeutralAura, kGoodCyan, good_t);
    } else {
        morph.hand_primary = lerp_rgb(kNeutralHandPrimary, kEvilCrimson, evil_t);
        morph.hand_accent = lerp_rgb(kNeutralHandAccent, kEvilObsidian, evil_t);
        morph.temple_primary = lerp_rgb(kNeutralTemplePrimary, kEvilObsidian, evil_t);
        morph.temple_accent = lerp_rgb(kNeutralTempleAccent, kEvilCrimson, evil_t);
        morph.creature_body = lerp_rgb(base_coat, kEvilCreatureObsidian, evil_t * 0.90f);
        morph.creature_aura = lerp_rgb(kNeutralAura, kEvilCrimson, evil_t);
    }

    morph.halo_intensity = good_t;
    morph.horn_intensity = evil_t;
    morph.temple_spire_scale = 1.0f + 0.55f * std::max(good_t, evil_t);
    return morph;
}

struct CreatureStats {
    float speed = 1.0f;
    float strength = 1.0f;
    float curiosity = 1.0f;
};

enum class CreatureHabit {
    GatherFood = 0,
    GatherWood = 1,
    WorshipTotem = 2,
    ExploreWilds = 3,
    EatVillager = 4,
    WaterCrops = 5,
    ChopWood = 6,
    HealVillager = 7,
    GuardGate = 8,
};

enum class LeashKind {
    None = 0,
    Learning = 1,
    Compassion = 2,
    Aggression = 3,
};

enum class CreatureMiracle {
    Water = 0,
    Food = 1,
    Fireball = 2,
};

enum class CreatureBoon {
    SunlitFur = 0,
    StormClaws = 1,
    AegisHide = 2,
    SwiftPaws = 3,
};

enum class FeedbackKind {
    None,
    Pet,
    Slap,
};

struct HabitMemory {
    float weight = 0.0f; // [-1.0, +1.0]: >0 rewarded/repeated, <0 punished/avoided
    int reward_count = 0;
    int punish_count = 0;
};

struct MiracleMemory {
    float learning_progress = 0.0f; // [0.0, 1.0]
    bool learned = false;
    int cast_count = 0;
};

struct Creature {
    static constexpr size_t kHabitCount = 9;
    static constexpr size_t kMiracleCount = 3;
    static constexpr size_t kBoonCount = 4;
    static constexpr float kBaseMoveSpeed = 110.0f;
    static constexpr float kDefaultHabitDuration = 3.5f;
    static constexpr float kChoreCooldown = 2.5f;
    static constexpr float kMiracleCooldown = 6.0f;
    static constexpr float kBaseMaxHp = 100.0f;
    static constexpr float kBaseAttackCooldown = 0.95f;
    static constexpr float kSunlitFurRegenPerSec = 2.5f;
    static constexpr float kAegisHideBonusHp = 25.0f;

    CreatureSpecies species = CreatureSpecies::Wolf;
    CreatureStats stats{1.35f, 0.90f, 1.00f};
    Vec2 pos{520.0f, 420.0f};
    Vec2 vel{0.0f, 0.0f};
    float radius = 22.0f;
    float hp = kBaseMaxHp;
    float max_hp = kBaseMaxHp;
    float attack_cooldown = 0.0f;
    float hit_flash_timer = 0.0f;
    int duel_wins = 0;

    CreatureHabit current_habit = CreatureHabit::ExploreWilds;
    LeashKind leash = LeashKind::None;
    float habit_timer = kDefaultHabitDuration;
    float chore_cooldown = 0.0f;
    float miracle_cooldown = 0.0f;
    int habit_cycle_counter = 0;
    int chores_completed = 0;

    FeedbackKind last_feedback = FeedbackKind::None;
    float feedback_timer = 0.0f;

    std::array<HabitMemory, kHabitCount> memories{};
    std::array<MiracleMemory, kMiracleCount> miracle_memories{};
    std::array<bool, kBoonCount> unlocked_boons{};

    static CreatureStats base_stats_for(CreatureSpecies s) {
        switch (s) {
        case CreatureSpecies::Wolf: return {1.35f, 0.90f, 1.00f};
        case CreatureSpecies::Lion: return {1.00f, 1.40f, 0.75f};
        case CreatureSpecies::Ape:  return {1.05f, 1.00f, 1.45f};
        }
        return {1.0f, 1.0f, 1.0f};
    }

    static const char* species_name(CreatureSpecies s) {
        switch (s) {
        case CreatureSpecies::Wolf: return "Wolf";
        case CreatureSpecies::Lion: return "Lion";
        case CreatureSpecies::Ape:  return "Ape";
        }
        return "Unknown";
    }

    static const char* habit_name(CreatureHabit h) {
        switch (h) {
        case CreatureHabit::GatherFood:   return "Gather Food";
        case CreatureHabit::GatherWood:   return "Gather Wood";
        case CreatureHabit::WorshipTotem: return "Worship Totem";
        case CreatureHabit::ExploreWilds: return "Explore Wilds";
        case CreatureHabit::EatVillager:  return "Eat Villager";
        case CreatureHabit::WaterCrops:   return "Water Crops";
        case CreatureHabit::ChopWood:     return "Chop Wood";
        case CreatureHabit::HealVillager: return "Heal Villager";
        case CreatureHabit::GuardGate:    return "Guard Gate";
        }
        return "Unknown";
    }

    static const char* leash_name(LeashKind l) {
        switch (l) {
        case LeashKind::None:       return "None";
        case LeashKind::Learning:   return "Learning";
        case LeashKind::Compassion: return "Compassion";
        case LeashKind::Aggression: return "Aggression";
        }
        return "Unknown";
    }

    static const char* creature_miracle_name(CreatureMiracle m) {
        switch (m) {
        case CreatureMiracle::Water:    return "Water";
        case CreatureMiracle::Food:     return "Food";
        case CreatureMiracle::Fireball: return "Fireball";
        }
        return "Unknown";
    }

    static const char* boon_name(CreatureBoon b) {
        switch (b) {
        case CreatureBoon::SunlitFur:  return "Sunlit Fur";
        case CreatureBoon::StormClaws: return "Storm Claws";
        case CreatureBoon::AegisHide:  return "Aegis Hide";
        case CreatureBoon::SwiftPaws:  return "Swift Paws";
        }
        return "Unknown";
    }

    static const char* boon_description(CreatureBoon b) {
        switch (b) {
        case CreatureBoon::SunlitFur:  return "+2.5 HP/s regen & +20% healing";
        case CreatureBoon::StormClaws: return "+30% melee dmg & +15% attack speed";
        case CreatureBoon::AegisHide:  return "+25 Max HP & -20% damage taken";
        case CreatureBoon::SwiftPaws:  return "+20% move speed & +25% learning";
        }
        return "";
    }

    static constexpr bool is_chore(CreatureHabit h) {
        return h == CreatureHabit::WaterCrops ||
               h == CreatureHabit::ChopWood ||
               h == CreatureHabit::HealVillager ||
               h == CreatureHabit::GuardGate;
    }

    static constexpr size_t habit_index(CreatureHabit h) {
        return static_cast<size_t>(h);
    }

    static constexpr size_t miracle_index(CreatureMiracle m) {
        return static_cast<size_t>(m);
    }

    static constexpr size_t boon_index(CreatureBoon b) {
        return static_cast<size_t>(b);
    }

    bool has_boon(CreatureBoon b) const {
        return unlocked_boons[boon_index(b)];
    }

    bool unlock_boon(CreatureBoon b) {
        size_t idx = boon_index(b);
        if (unlocked_boons[idx]) return false;
        unlocked_boons[idx] = true;
        if (b == CreatureBoon::AegisHide) {
            max_hp += kAegisHideBonusHp;
            hp = std::min(max_hp, hp + kAegisHideBonusHp);
        }
        return true;
    }

    int unlocked_boon_count() const {
        int count = 0;
        for (bool unlocked : unlocked_boons) {
            if (unlocked) ++count;
        }
        return count;
    }

    void clear_boons() {
        unlocked_boons.fill(false);
        max_hp = kBaseMaxHp;
        hp = std::min(hp, max_hp);
    }

    void select_species(CreatureSpecies s) {
        species = s;
        stats = base_stats_for(s);
    }

    void cycle_species(int delta = 1) {
        int idx = static_cast<int>(species);
        int next = (idx + delta) % 3;
        if (next < 0) next += 3;
        select_species(static_cast<CreatureSpecies>(next));
    }

    void set_leash(LeashKind l) {
        leash = l;
    }

    void cycle_leash(int delta = 1) {
        int idx = static_cast<int>(leash);
        int next = (idx + delta) % 4;
        if (next < 0) next += 4;
        leash = static_cast<LeashKind>(next);
    }

    float learning_multiplier() const {
        float boon_mult = has_boon(CreatureBoon::SwiftPaws) ? 1.25f : 1.0f;
        return stats.curiosity * (leash == LeashKind::Learning ? 2.0f : 1.0f) * boon_mult;
    }

    float speed_multiplier() const {
        return has_boon(CreatureBoon::SwiftPaws) ? 1.20f : 1.0f;
    }

    float melee_damage() const {
        float leash_mult = (leash == LeashKind::Aggression) ? 1.25f : 1.0f;
        float boon_mult = has_boon(CreatureBoon::StormClaws) ? 1.30f : 1.0f;
        return 12.0f * stats.strength * leash_mult * boon_mult;
    }

    float attack_interval() const {
        float boon_speed = has_boon(CreatureBoon::StormClaws) ? 1.15f : 1.0f;
        return kBaseAttackCooldown / (std::max(0.6f, stats.speed) * boon_speed);
    }

    void heal(float amount) {
        float boon_mult = has_boon(CreatureBoon::SunlitFur) ? 1.20f : 1.0f;
        hp = std::min(max_hp, hp + std::max(0.0f, amount) * boon_mult);
    }

    bool take_damage(float amount) {
        float dmg_mult = has_boon(CreatureBoon::AegisHide) ? 0.80f : 1.0f;
        hp = std::max(0.0f, hp - std::max(0.0f, amount) * dmg_mult);
        hit_flash_timer = 0.35f;
        return hp <= 0.0f;
    }

    const HabitMemory& memory_for(CreatureHabit h) const {
        return memories[habit_index(h)];
    }

    const MiracleMemory& miracle_memory(CreatureMiracle m) const {
        return miracle_memories[miracle_index(m)];
    }

    bool knows_miracle(CreatureMiracle m) const {
        return miracle_memories[miracle_index(m)].learned;
    }

    void observe_miracle(CreatureMiracle m, float base_gain = 0.50f) {
        MiracleMemory& mem = miracle_memories[miracle_index(m)];
        if (mem.learned) return;
        float gain = std::max(0.0f, base_gain) * learning_multiplier();
        mem.learning_progress = std::clamp(mem.learning_progress + gain, 0.0f, 1.0f);
        if (mem.learning_progress >= 1.0f - 1e-4f) {
            mem.learning_progress = 1.0f;
            mem.learned = true;
        }
    }

    void teach_miracle(CreatureMiracle m) {
        MiracleMemory& mem = miracle_memories[miracle_index(m)];
        mem.learning_progress = 1.0f;
        mem.learned = true;
    }

    float habit_weight(CreatureHabit h) const {
        return memories[habit_index(h)].weight;
    }

    bool is_habit_favored(CreatureHabit h) const {
        return habit_weight(h) >= 0.30f;
    }

    bool is_habit_avoided(CreatureHabit h) const {
        return habit_weight(h) <= -0.30f;
    }

    void reinforce_habit(CreatureHabit h, float delta) {
        HabitMemory& mem = memories[habit_index(h)];
        mem.weight = std::clamp(mem.weight + delta, -1.0f, 1.0f);
        if (delta > 0.0f) {
            ++mem.reward_count;
        } else if (delta < 0.0f) {
            ++mem.punish_count;
        }
    }

    void apply_feedback(FeedbackKind feedback, CreatureHabit h) {
        if (feedback == FeedbackKind::None) return;

        float mult = learning_multiplier();
        if (feedback == FeedbackKind::Pet) {
            reinforce_habit(h, 0.30f * mult);
        } else if (feedback == FeedbackKind::Slap) {
            reinforce_habit(h, -0.35f * mult);
        }
        last_feedback = feedback;
        feedback_timer = 0.8f;
    }

    void apply_feedback(FeedbackKind feedback) {
        apply_feedback(feedback, current_habit);
    }

    float habit_score(CreatureHabit h) const {
        const HabitMemory& mem = memory_for(h);
        float base = 0.15f;
        if (h == CreatureHabit::ExploreWilds) {
            base = 0.15f + (stats.curiosity - 1.0f) * 0.25f;
        } else if (h == CreatureHabit::EatVillager) {
            base = 0.05f;
        }

        float leash_bias = 0.0f;
        if (leash == LeashKind::Compassion) {
            if (h == CreatureHabit::WaterCrops || h == CreatureHabit::ChopWood ||
                h == CreatureHabit::HealVillager || h == CreatureHabit::GatherFood ||
                h == CreatureHabit::WorshipTotem) {
                leash_bias = 0.45f;
            } else if (h == CreatureHabit::EatVillager) {
                leash_bias = -0.80f;
            }
        } else if (leash == LeashKind::Aggression) {
            if (h == CreatureHabit::GuardGate) {
                leash_bias = 0.55f;
            } else if (h == CreatureHabit::EatVillager && !is_habit_avoided(h)) {
                leash_bias = 0.35f;
            } else if (h == CreatureHabit::HealVillager || h == CreatureHabit::WorshipTotem) {
                leash_bias = -0.25f;
            }
        } else if (leash == LeashKind::Learning) {
            if (is_chore(h) && mem.reward_count == 0 && mem.punish_count == 0) {
                leash_bias = 0.22f;
            }
        }

        float reinforcement = mem.weight * 1.5f;
        float novelty = (mem.reward_count == 0 && mem.punish_count == 0)
            ? (0.18f * stats.curiosity)
            : 0.0f;

        // Small deterministic rotation tie-breaker so unreinforced habits cycle
        size_t idx = habit_index(h);
        size_t preferred_idx = static_cast<size_t>(habit_cycle_counter) % kHabitCount;
        float rotation_bonus = (idx == preferred_idx) ? 0.06f : 0.0f;

        return base + leash_bias + reinforcement + novelty + rotation_bonus;
    }

    CreatureHabit choose_next_habit() {
        ++habit_cycle_counter;
        CreatureHabit best = CreatureHabit::ExploreWilds;
        float best_score = -1e9f;

        for (size_t i = 0; i < kHabitCount; ++i) {
            auto candidate = static_cast<CreatureHabit>(i);
            float score = habit_score(candidate);
            if (score > best_score) {
                best_score = score;
                best = candidate;
            }
        }
        current_habit = best;
        habit_timer = kDefaultHabitDuration;
        return current_habit;
    }
};

} // namespace bw
