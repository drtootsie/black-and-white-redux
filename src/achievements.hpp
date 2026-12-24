#pragma once

#include "creature.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace bw {

class World;

enum class AchievementId {
    FirstPet = 0,
    CreatureMiracle = 1,
    BenevolentAlignment = 2,
    WrathfulAlignment = 3,
    DuelVictory = 4,
};

struct AchievementDef {
    AchievementId id;
    const char* key;
    const char* title;
    const char* description;
    RgbColor accent;
};

struct AchievementToast {
    AchievementId id = AchievementId::FirstPet;
    std::string title;
    std::string description;
    RgbColor accent{};
    float timer = 0.0f;
    float duration = 4.0f;
};

class AchievementStore {
public:
    static constexpr size_t kCount = 5;
    static constexpr float kDefaultToastDuration = 4.0f;

    static const std::array<AchievementDef, kCount>& definitions();
    static const AchievementDef& definition(AchievementId id);
    static bool find_by_key(const std::string& key, AchievementId& out_id);

    void set_save_path(std::string path);
    const std::string& save_path() const { return save_path_; }

    /// Load unlocked achievements from save_path_ (returns false if missing/invalid).
    bool load();

    /// Persist unlocked achievements as JSON to save_path_.
    bool save() const;

    /// Unlock an achievement; queues a toast and persists if newly unlocked.
    bool unlock(AchievementId id);

    /// Evaluate the 5 creature & alignment triggers against current world state.
    int evaluate(const World& world);

    /// Advance active toast countdown and pop expired toasts.
    void step_toasts(float dt);

    bool is_unlocked(AchievementId id) const;
    size_t unlocked_count() const;
    size_t pending_toast_count() const { return toast_queue_.size(); }
    const AchievementToast* active_toast() const;

    std::string to_json() const;
    bool from_json(const std::string& json);

private:
    std::array<bool, kCount> unlocked_{};
    std::vector<AchievementToast> toast_queue_;
    std::string save_path_;
};

} // namespace bw
