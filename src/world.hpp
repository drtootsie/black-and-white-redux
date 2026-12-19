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
    float food = 50.0f;
    float wood = 40.0f;
    float housing = 60.0f;
    float prayer = 30.0f;
    float mana = 25.0f;
    float worship_pulse = 0.0f;
    int worshipping_count = 0;
    float influence_radius = 220.0f;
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

    GodHand hand{};
    VillageState village{};
    Creature creature{};
    float alignment = 0.0f; // -1.0 (wrathful) to +1.0 (benevolent)
    std::vector<WorldObject> objects;
    std::vector<NeutralTown> neutral_towns;
    std::vector<ActiveMiracle> active_miracles;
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

    /// Select the Titan creature species (Wolf, Lion, Ape) and apply its base stats.
    void select_creature(CreatureSpecies species);

    /// Cycle through creature species (Wolf -> Lion -> Ape).
    void cycle_creature(int delta = 1);

    /// Returns true if the God Hand cursor is within reach of the creature.
    bool is_hand_over_creature() const;

    /// Pet (reward) the creature for its current habit if the God Hand is over it.
    bool pet_creature();

    /// Slap (punish) the creature for its current habit if the God Hand is over it.
    bool slap_creature();

    /// Step creature reinforcement timers, habit selection, and autonomous movement.
    void step_creature(float dt);

    /// Step village needs (Food, Wood, Housing, Prayer) and Totem worship/Belief generation.
    void step_village(float dt);

    /// Step object physics, held-object tracking, village needs, and creature following.
    void step(float dt);

    /// Returns true if the given world position lies inside the village's glowing influence ring.
    bool is_within_influence(Vec2 p) const;

    /// Returns the nearest grabbable object under the hand, or nullptr if none in range.
    const WorldObject* find_nearest_grabbable() const;

    /// Returns the currently held object, or nullptr.
    const WorldObject* find_held_object() const;
};

} // namespace bw
