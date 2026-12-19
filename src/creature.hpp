#pragma once

#include "god_hand.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace bw {

enum class CreatureSpecies {
    Wolf,
    Lion,
    Ape,
};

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
    static constexpr float kBaseMoveSpeed = 110.0f;
    static constexpr float kDefaultHabitDuration = 3.5f;
    static constexpr float kChoreCooldown = 2.5f;
    static constexpr float kMiracleCooldown = 6.0f;

    CreatureSpecies species = CreatureSpecies::Wolf;
    CreatureStats stats{1.35f, 0.90f, 1.00f};
    Vec2 pos{520.0f, 420.0f};
    Vec2 vel{0.0f, 0.0f};
    float radius = 22.0f;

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
        return stats.curiosity * (leash == LeashKind::Learning ? 2.0f : 1.0f);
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
