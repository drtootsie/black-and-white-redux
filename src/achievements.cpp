#include "achievements.hpp"

#include "world.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bw {

namespace {

const std::array<AchievementDef, AchievementStore::kCount> kDefinitions{{
    {
        AchievementId::FirstPet,
        "first_pet",
        "Gentle Touch",
        "Pet your Creature for the first time",
        {52, 211, 153},
    },
    {
        AchievementId::CreatureMiracle,
        "creature_miracle",
        "Acolyte's Spark",
        "Witness your Creature cast a miracle",
        {56, 189, 248},
    },
    {
        AchievementId::BenevolentAlignment,
        "alignment_benevolent",
        "Radiant Shepherd",
        "Reach Benevolent alignment",
        {255, 215, 64},
    },
    {
        AchievementId::WrathfulAlignment,
        "alignment_wrathful",
        "Iron Fist",
        "Reach Wrathful alignment",
        {225, 29, 46},
    },
    {
        AchievementId::DuelVictory,
        "duel_victory",
        "Apex Titan",
        "Win a Titan Duel against the rival",
        {192, 132, 252},
    },
}};

size_t to_index(AchievementId id) {
    return static_cast<size_t>(id);
}

std::string escape_json(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

bool extract_unlocked_array(const std::string& json, std::vector<std::string>& out_keys) {
    size_t key_pos = json.find("\"unlocked\"");
    if (key_pos == std::string::npos) return false;
    size_t colon = json.find(':', key_pos + 10);
    if (colon == std::string::npos) return false;
    size_t arr_start = json.find('[', colon + 1);
    if (arr_start == std::string::npos) return false;
    size_t arr_end = json.find(']', arr_start + 1);
    if (arr_end == std::string::npos) return false;

    out_keys.clear();
    size_t i = arr_start + 1;
    while (i < arr_end) {
        while (i < arr_end && std::isspace(static_cast<unsigned char>(json[i]))) {
            ++i;
        }
        if (i >= arr_end) break;
        if (json[i] == ',') {
            ++i;
            continue;
        }
        if (json[i] != '"') {
            return false;
        }
        ++i;
        std::string token;
        bool closed = false;
        while (i < arr_end) {
            char c = json[i++];
            if (c == '\\' && i < arr_end) {
                token.push_back(json[i++]);
            } else if (c == '"') {
                closed = true;
                break;
            } else {
                token.push_back(c);
            }
        }
        if (!closed) return false;
        out_keys.push_back(std::move(token));
    }
    return true;
}

} // namespace

const std::array<AchievementDef, AchievementStore::kCount>& AchievementStore::definitions() {
    return kDefinitions;
}

const AchievementDef& AchievementStore::definition(AchievementId id) {
    return kDefinitions[to_index(id)];
}

bool AchievementStore::find_by_key(const std::string& key, AchievementId& out_id) {
    for (const auto& def : kDefinitions) {
        if (key == def.key) {
            out_id = def.id;
            return true;
        }
    }
    return false;
}

void AchievementStore::set_save_path(std::string path) {
    save_path_ = std::move(path);
}

bool AchievementStore::load() {
    if (save_path_.empty()) return false;
    std::ifstream in(save_path_);
    if (!in.is_open()) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    return from_json(ss.str());
}

bool AchievementStore::save() const {
    if (save_path_.empty()) return false;
    std::error_code ec;
    std::filesystem::path p(save_path_);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
        if (ec) return false;
    }
    std::ofstream out(save_path_, std::ios::trunc);
    if (!out.is_open()) return false;
    out << to_json();
    return out.good();
}

bool AchievementStore::unlock(AchievementId id) {
    size_t idx = to_index(id);
    if (idx >= kCount || unlocked_[idx]) {
        return false;
    }
    unlocked_[idx] = true;
    const auto& def = definition(id);
    toast_queue_.push_back(AchievementToast{
        id,
        def.title,
        def.description,
        def.accent,
        kDefaultToastDuration,
        kDefaultToastDuration,
    });
    if (!save_path_.empty()) {
        save();
    }
    return true;
}

int AchievementStore::evaluate(const World& world) {
    int newly_unlocked = 0;

    int total_pets = 0;
    for (const auto& mem : world.creature.memories) {
        total_pets += mem.reward_count;
    }
    if (total_pets >= 1 || world.creature.last_feedback == FeedbackKind::Pet) {
        if (unlock(AchievementId::FirstPet)) ++newly_unlocked;
    }

    int total_creature_miracles = 0;
    for (const auto& mem : world.creature.miracle_memories) {
        total_creature_miracles += mem.cast_count;
    }
    if (total_creature_miracles >= 1) {
        if (unlock(AchievementId::CreatureMiracle)) ++newly_unlocked;
    }

    AlignmentTier tier = alignment_tier_for(world.alignment);
    if (tier == AlignmentTier::Benevolent || tier == AlignmentTier::PureBenevolence) {
        if (unlock(AchievementId::BenevolentAlignment)) ++newly_unlocked;
    }
    if (tier == AlignmentTier::Wrathful || tier == AlignmentTier::LordOfWrath) {
        if (unlock(AchievementId::WrathfulAlignment)) ++newly_unlocked;
    }

    if (world.duel.duels_won >= 1) {
        if (unlock(AchievementId::DuelVictory)) ++newly_unlocked;
    }

    return newly_unlocked;
}

void AchievementStore::step_toasts(float dt) {
    if (dt <= 0.0f || toast_queue_.empty()) return;
    toast_queue_.front().timer -= dt;
    while (!toast_queue_.empty() && toast_queue_.front().timer <= 0.0f) {
        float overflow = -toast_queue_.front().timer;
        toast_queue_.erase(toast_queue_.begin());
        if (!toast_queue_.empty() && overflow > 0.0f) {
            toast_queue_.front().timer -= overflow;
        }
    }
}

bool AchievementStore::is_unlocked(AchievementId id) const {
    size_t idx = to_index(id);
    return idx < kCount ? unlocked_[idx] : false;
}

size_t AchievementStore::unlocked_count() const {
    return static_cast<size_t>(std::count(unlocked_.begin(), unlocked_.end(), true));
}

const AchievementToast* AchievementStore::active_toast() const {
    return toast_queue_.empty() ? nullptr : &toast_queue_.front();
}

std::string AchievementStore::to_json() const {
    std::ostringstream out;
    out << "{\n  \"version\": 1,\n  \"unlocked\": [";
    bool first = true;
    for (size_t i = 0; i < kCount; ++i) {
        if (!unlocked_[i]) continue;
        if (!first) out << ',';
        out << "\n    \"" << escape_json(kDefinitions[i].key) << '"';
        first = false;
    }
    if (!first) out << '\n';
    out << (first ? "]\n}\n" : "  ]\n}\n");
    return out.str();
}

bool AchievementStore::from_json(const std::string& json) {
    std::vector<std::string> keys;
    if (!extract_unlocked_array(json, keys)) {
        return false;
    }
    unlocked_.fill(false);
    for (const auto& key : keys) {
        AchievementId id{};
        if (find_by_key(key, id)) {
            unlocked_[to_index(id)] = true;
        }
    }
    return true;
}

} // namespace bw
