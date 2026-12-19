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

struct Creature {
    static constexpr size_t kHabitCount = 5;
    static constexpr float kBaseMoveSpeed = 110.0f;
    static constexpr float kDefaultHabitDuration = 3.5f;

    CreatureSpecies species = CreatureSpecies::Wolf;
    CreatureStats stats{1.35f, 0.90f, 1.00f};
    Vec2 pos{520.0f, 420.0f};
    Vec2 vel{0.0f, 0.0f};
    float radius = 22.0f;

    CreatureHabit current_habit = CreatureHabit::ExploreWilds;
    float habit_timer = kDefaultHabitDuration;
    int habit_cycle_counter = 0;

    FeedbackKind last_feedback = FeedbackKind::None;
    float feedback_timer = 0.0f;

    std::array<HabitMemory, kHabitCount> memories{};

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
        }
        return "Unknown";
    }

    static constexpr size_t habit_index(CreatureHabit h) {
        return static_cast<size_t>(h);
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

    const HabitMemory& memory_for(CreatureHabit h) const {
        return memories[habit_index(h)];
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

    void apply_feedback(FeedbackKind feedback, CreatureHabit h) {
        if (feedback == FeedbackKind::None) return;

        HabitMemory& mem = memories[habit_index(h)];
        if (feedback == FeedbackKind::Pet) {
            float delta = 0.30f * stats.curiosity;
            mem.weight = std::clamp(mem.weight + delta, -1.0f, 1.0f);
            ++mem.reward_count;
        } else if (feedback == FeedbackKind::Slap) {
            float delta = 0.35f * stats.curiosity;
            mem.weight = std::clamp(mem.weight - delta, -1.0f, 1.0f);
            ++mem.punish_count;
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

        float reinforcement = mem.weight * 1.5f;
        float novelty = (mem.reward_count == 0 && mem.punish_count == 0)
            ? (0.18f * stats.curiosity)
            : 0.0f;

        // Small deterministic rotation tie-breaker so unreinforced habits cycle
        size_t idx = habit_index(h);
        size_t preferred_idx = static_cast<size_t>(habit_cycle_counter) % kHabitCount;
        float rotation_bonus = (idx == preferred_idx) ? 0.06f : 0.0f;

        return base + reinforcement + novelty + rotation_bonus;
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
