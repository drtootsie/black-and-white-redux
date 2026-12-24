#pragma once

#include "creature.hpp"
#include "god_hand.hpp"

#include <cstdint>
#include <vector>

namespace bw {

enum class MiracleKind {
    None,
    FoodBounty,
    RainCloud,
    Fireball,
    HealWave,
};

enum class GestureKind {
    None,
    Circle,
    Zigzag,
    Spiral,
};

struct ActiveMiracle {
    MiracleKind kind = MiracleKind::None;
    Vec2 pos{};
    float radius = 10.0f;
    float max_radius = 140.0f;
    float age = 0.0f;
    float duration = 0.75f;
};

struct VillageState {
    Vec2 totem_pos{640.0f, 360.0f};
    Vec2 temple_pos{755.0f, 295.0f};
    Vec2 gate_pos{640.0f, 220.0f};
    Vec2 crop_field_pos{620.0f, 545.0f};
    float food = 50.0f;
    float wood = 40.0f;
    float housing = 60.0f;
    float prayer = 30.0f;
    float mana = 25.0f;
    float worship_pulse = 0.0f;
    int worshipping_count = 0;
    float influence_radius = 220.0f;
    bool gate_guarded = false;
    float gate_defense = 0.0f; // 0..100; rises while creature guards the village gate
};

enum class DuelOutcome {
    None,
    PlayerVictory,
    RivalVictory,
};

struct RivalCreature {
    CreatureSpecies species = CreatureSpecies::Lion;
    CreatureStats stats = Creature::base_stats_for(CreatureSpecies::Lion);
    Vec2 pos{1060.0f, 600.0f};
    Vec2 vel{0.0f, 0.0f};
    float radius = 23.0f;
    float hp = 100.0f;
    float max_hp = 100.0f;
    float alignment = -0.75f;
    float attack_cooldown = 0.0f;
    float miracle_cooldown = 2.5f;
    float hit_flash_timer = 0.0f;
    bool defeated = false;

    float melee_damage() const {
        return 11.0f * stats.strength;
    }

    float attack_interval() const {
        return 1.05f / std::max(0.6f, stats.speed);
    }

    void select_species(CreatureSpecies s) {
        species = s;
        stats = Creature::base_stats_for(s);
    }

    void heal(float amount) {
        hp = std::min(max_hp, hp + std::max(0.0f, amount));
    }

    bool take_damage(float amount) {
        hp = std::max(0.0f, hp - std::max(0.0f, amount));
        hit_flash_timer = 0.35f;
        return hp <= 0.0f;
    }
};

struct DuelState {
    bool active = false;
    int duels_won = 0;
    int duels_lost = 0;
    float clash_timer = 0.0f;
    Vec2 clash_pos{};
    float rival_respawn_timer = 0.0f;
    DuelOutcome last_outcome = DuelOutcome::None;
    float outcome_banner_timer = 0.0f;
};

struct NeutralTown {
    int id = 0;
    Vec2 pos{};
    float radius = 56.0f;
    float belief = 0.0f; // 0..100; >= 100 converts town
    float fear = 0.0f;   // 0..100; tracks terror from wrathful miracles
    bool converted = false;
};

class World {
public:
    static constexpr float kWidth = 1280.0f;
    static constexpr float kHeight = 720.0f;
    static constexpr float kHandMargin = 16.0f;
    static constexpr float kHandMaxSpeed = 420.0f;
    static constexpr float kTotemDropRadius = 40.0f;
    static constexpr float kTotemWorshipRadius = 72.0f;
    static constexpr float kBaseInfluenceRadius = 220.0f;
    static constexpr float kMaxInfluenceRadius = 540.0f;
    static constexpr float kTownMiracleReach = 180.0f;
    static constexpr float kCreatureObserveRadius = 320.0f;
    static constexpr float kChoreInteractRadius = 46.0f;
    static constexpr float kLeashTetherDistance = 120.0f;
    static constexpr float kDuelEngageRadius = 150.0f;
    static constexpr float kDuelMeleePadding = 18.0f;
    static constexpr float kRivalRespawnDelay = 10.0f;

    GodHand hand{};
    VillageState village{};
    Creature creature{};
    RivalCreature rival{};
    DuelState duel{};
    Vec2 rival_shrine_pos{1060.0f, 600.0f};
    float alignment = 0.0f; // -1.0 (wrathful) to +1.0 (benevolent)
    std::vector<WorldObject> objects;
    std::vector<NeutralTown> neutral_towns;
    std::vector<ActiveMiracle> active_miracles;
    int current_island = 1;
    bool island_cleared = false;
    bool boon_choice_pending = false;
    std::vector<CreatureBoon> offered_boons;
    size_t boon_selection_index = 0;
    bool wheel_open = false;
    MiracleKind wheel_selection = MiracleKind::FoodBounty;
    bool recording_gesture = false;
    std::vector<Vec2> gesture_points;
    int next_object_id = 1;

    void init_default_objects();

    /// Apply a radial deadzone and smooth rescaling to raw SDL_GameController axis values.
    static Vec2 normalize_stick(int16_t raw_x, int16_t raw_y, float deadzone = 0.18f);

    /// Map stick direction to one of 4 radial wheel miracle slots.
    static MiracleKind select_wheel_miracle(Vec2 stick_input, MiracleKind fallback = MiracleKind::FoodBounty);

    /// Classify a 2D point stroke into Circle, Zigzag, Spiral, or None.
    static GestureKind recognize_gesture(const std::vector<Vec2>& points);

    /// Map a recognized gesture to its corresponding miracle.
    static MiracleKind miracle_for_gesture(GestureKind gesture);

    /// Mana cost required to cast the given miracle.
    static float miracle_mana_cost(MiracleKind kind);

    /// Human-readable miracle name.
    static const char* miracle_name(MiracleKind kind);

    /// Human-readable gesture name.
    static const char* gesture_name(GestureKind gesture);

    /// Returns true if the village has enough Mana to cast the miracle.
    bool can_cast_miracle(MiracleKind kind) const;

    /// Cast a miracle at the given world position, applying alignment, mana cost, and world effects.
    /// Returns false if the miracle is None or the village lacks sufficient Mana.
    bool cast_miracle(MiracleKind kind, Vec2 pos);

    /// Append a sampled point to the active gesture stroke if moved far enough.
    void record_gesture_point(Vec2 p);

    /// Finish recording the gesture, recognize it, and cast if valid.
    MiracleKind finish_gesture();

    /// Advance God Hand cursor using normalized movement input (-1..1 per axis).
    void update_hand(Vec2 move_input, float dt);

    /// Grab the nearest object within reach, or throw the currently held object.
    /// Returns true if an object was grabbed or thrown.
    bool try_grab_or_release();

    /// Map a CreatureMiracle (Water, Food, Fireball) to its world MiracleKind.
    static MiracleKind miracle_for_creature(CreatureMiracle miracle);

    /// Select the Titan creature species (Wolf, Lion, Ape) and apply its base stats.
    void select_creature(CreatureSpecies species);

    /// Cycle through creature species (Wolf -> Lion -> Ape).
    void cycle_creature(int delta = 1);

    /// Attach or detach the creature leash (None, Learning, Compassion, Aggression).
    void set_creature_leash(LeashKind leash);

    /// Cycle through creature leashes (None -> Learning -> Compassion -> Aggression -> None).
    void cycle_creature_leash(int delta = 1);

    /// Teach and command the creature to perform a specific chore.
    void command_creature_chore(CreatureHabit chore);

    /// Infer a chore from world position (crops, tree, sick villager, or gate) and command it.
    CreatureHabit command_creature_chore_at(Vec2 pos);

    /// Cast a learned creature miracle (Water, Food, or Fireball) at the target position.
    bool cast_creature_miracle(CreatureMiracle miracle, Vec2 pos);

    /// Cast the creature's most appropriate learned miracle for its active leash/context.
    bool trigger_creature_best_miracle(Vec2 pos);

    /// Returns true if the God Hand cursor is within reach of the creature.
    bool is_hand_over_creature() const;

    /// Pet (reward) the creature for its current habit if the God Hand is over it.
    bool pet_creature();

    /// Slap (punish) the creature for its current habit if the God Hand is over it.
    bool slap_creature();

    /// Compute alignment-morphed colors & visual cues for the player's Hand, Temple, and Creature.
    AlignmentMorph current_alignment_morph() const;

    /// Compute alignment-morphed colors & visual cues for the rival Titan.
    AlignmentMorph rival_alignment_morph() const;

    /// Returns true if the God Hand cursor is within reach of the rival Titan.
    bool is_hand_over_rival() const;

    /// Engage a direct hand-to-hand & miracle duel against the rival Titan.
    bool engage_duel();

    /// Slap (stagger/damage) the rival Titan if the God Hand is over it.
    bool slap_rival();

    /// Step creature reinforcement timers, habit selection, chores, leashes, and autonomous miracles.
    void step_creature(float dt);

    /// Step rival Titan AI, hand-to-hand clashes, duel miracle exchanges, and victory/defeat resolution.
    void step_duel(float dt);

    /// Step village needs (Food, Wood, Housing, Prayer) and Totem worship/Belief generation.
    void step_village(float dt);

    /// Step object physics, held-object tracking, village needs, and creature following.
    void step(float dt);

    /// Returns true if the given world position lies inside the village's glowing influence ring.
    bool is_within_influence(Vec2 p) const;

    /// Returns true if every neutral town on the current island has been converted.
    bool all_neutral_towns_converted() const;

    /// Returns all CreatureBoons not yet unlocked by the Titan.
    std::vector<CreatureBoon> available_boon_pool() const;

    /// Open a Hades-style between-island Boon draft (up to max_choices locked boons).
    bool offer_island_boons(size_t max_choices = 3);

    /// Cycle the highlighted Boon card in the active between-island draft.
    void cycle_boon_choice(int delta = 1);

    /// Unlock the Boon at the given offered_boons index and advance to the next island.
    bool claim_boon_choice(size_t index);

    /// Unlock the currently highlighted Boon choice and advance to the next island.
    bool claim_selected_boon();

    /// Advance to the next island, resetting neutral towns while preserving the Titan's unlocked Boons.
    void advance_island();

    /// Returns the nearest grabbable object under the hand, or nullptr if none in range.
    const WorldObject* find_nearest_grabbable() const;

    /// Returns the currently held object, or nullptr.
    const WorldObject* find_held_object() const;

private:
    bool apply_miracle_effects(MiracleKind kind, Vec2 origin);
    void resolve_duel_outcome();
};

} // namespace bw
