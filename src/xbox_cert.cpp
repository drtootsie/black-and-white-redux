#include "xbox_cert.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

namespace bw {

namespace {

constexpr const char* kSaveHeader = "BWRX_SAVE_V1";

bool parse_float_safe(const std::string& s, float& out) {
    try {
        size_t idx = 0;
        float v = std::stof(s, &idx);
        if (idx == 0 || idx != s.size() || !std::isfinite(v)) {
            return false;
        }
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_int_safe(const std::string& s, int& out) {
    try {
        size_t idx = 0;
        int v = std::stoi(s, &idx);
        if (idx == 0 || idx != s.size()) {
            return false;
        }
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

SafeRect SafeZone::compute_bounds(int width, int height, float margin_ratio) {
    int safe_w_total = std::max(1, width);
    int safe_h_total = std::max(1, height);
    float ratio = std::clamp(std::isfinite(margin_ratio) ? margin_ratio : kDefaultMarginRatio, 0.0f, 0.25f);
    int mx = static_cast<int>(std::round(static_cast<float>(safe_w_total) * ratio));
    int my = static_cast<int>(std::round(static_cast<float>(safe_h_total) * ratio));
    return {
        mx,
        my,
        std::max(1, safe_w_total - 2 * mx),
        std::max(1, safe_h_total - 2 * my),
    };
}

SafeRect SafeZone::clamp_rect(SafeRect rect, SafeRect bounds) {
    SafeRect out = rect;
    out.w = std::max(0, std::min(rect.w, bounds.w));
    out.h = std::max(0, std::min(rect.h, bounds.h));
    int max_x = bounds.x + bounds.w - out.w;
    int max_y = bounds.y + bounds.h - out.h;
    out.x = std::clamp(rect.x, bounds.x, std::max(bounds.x, max_x));
    out.y = std::clamp(rect.y, bounds.y, std::max(bounds.y, max_y));
    return out;
}

bool SafeZone::is_inside(SafeRect rect, SafeRect bounds) {
    if (rect.w <= 0 || rect.h <= 0 || bounds.w <= 0 || bounds.h <= 0) {
        return false;
    }
    return rect.x >= bounds.x &&
           rect.y >= bounds.y &&
           (rect.x + rect.w) <= (bounds.x + bounds.w) &&
           (rect.y + rect.h) <= (bounds.y + bounds.h);
}

void ControllerPromptState::init(bool has_initial_controller, bool require_pad) {
    require_controller = require_pad;
    controller_connected = has_initial_controller;
    ever_connected = has_initial_controller;
    prompt_active = (require_pad && !has_initial_controller);
    prompt_pulse_timer = 0.0f;
}

void ControllerPromptState::on_controller_connected() {
    controller_connected = true;
    ever_connected = true;
    prompt_active = false;
    prompt_pulse_timer = 0.0f;
}

void ControllerPromptState::on_controller_disconnected() {
    controller_connected = false;
    if (ever_connected || require_controller) {
        prompt_active = true;
    }
}

bool ControllerPromptState::dismiss_with_keyboard() {
    if (require_controller) {
        return false;
    }
    prompt_active = false;
    prompt_pulse_timer = 0.0f;
    return true;
}

void ControllerPromptState::step(float dt) {
    if (!prompt_active) {
        return;
    }
    prompt_pulse_timer += sanitize_dt(dt);
}

bool SuspendLifecycle::on_suspend(const World& world, const std::string& save_path) {
    suspended = true;
    if (save_path.empty()) {
        return false;
    }
    if (save_world_to_file(world, save_path)) {
        ++save_count;
        return true;
    }
    return false;
}

bool SuspendLifecycle::on_resume(World& world, const std::string& save_path) {
    suspended = false;
    ++resume_count;
    if (save_path.empty()) {
        return false;
    }
    return load_world_from_file(world, save_path);
}

std::string serialize_world_state(const World& world) {
    std::ostringstream out;
    out << kSaveHeader << '\n';
    out << "alignment=" << std::clamp(world.alignment, -1.0f, 1.0f) << '\n';
    Vec2 hpos = sanitize_vec2(world.hand.pos, {World::kWidth * 0.5f, World::kHeight * 0.5f});
    out << "hand_x=" << hpos.x << '\n';
    out << "hand_y=" << hpos.y << '\n';

    out << "village_food=" << world.village.food << '\n';
    out << "village_wood=" << world.village.wood << '\n';
    out << "village_housing=" << world.village.housing << '\n';
    out << "village_prayer=" << world.village.prayer << '\n';
    out << "village_mana=" << world.village.mana << '\n';
    out << "village_influence=" << world.village.influence_radius << '\n';
    out << "village_gate_guarded=" << (world.village.gate_guarded ? 1 : 0) << '\n';
    out << "village_gate_defense=" << world.village.gate_defense << '\n';

    out << "creature_species=" << static_cast<int>(world.creature.species) << '\n';
    Vec2 cpos = sanitize_vec2(world.creature.pos, world.village.totem_pos);
    out << "creature_x=" << cpos.x << '\n';
    out << "creature_y=" << cpos.y << '\n';
    out << "creature_hp=" << world.creature.hp << '\n';
    out << "creature_leash=" << static_cast<int>(world.creature.leash) << '\n';
    out << "creature_habit=" << static_cast<int>(world.creature.current_habit) << '\n';

    out << "rival_species=" << static_cast<int>(world.rival.species) << '\n';
    Vec2 rpos = sanitize_vec2(world.rival.pos, world.rival_shrine_pos);
    out << "rival_x=" << rpos.x << '\n';
    out << "rival_y=" << rpos.y << '\n';
    out << "rival_hp=" << world.rival.hp << '\n';
    out << "rival_defeated=" << (world.rival.defeated ? 1 : 0) << '\n';

    out << "duels_won=" << world.duel.duels_won << '\n';
    out << "duels_lost=" << world.duel.duels_lost << '\n';

    out << "town_count=" << world.neutral_towns.size() << '\n';
    for (size_t i = 0; i < world.neutral_towns.size(); ++i) {
        const auto& t = world.neutral_towns[i];
        out << "town_" << i << "_id=" << t.id << '\n';
        out << "town_" << i << "_belief=" << t.belief << '\n';
        out << "town_" << i << "_fear=" << t.fear << '\n';
        out << "town_" << i << "_converted=" << (t.converted ? 1 : 0) << '\n';
    }
    return out.str();
}

bool deserialize_world_state(const std::string& data, World& world) {
    if (data.empty()) {
        return false;
    }

    std::istringstream in(data);
    std::string line;
    if (!std::getline(in, line)) {
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    if (line != kSaveHeader) {
        return false;
    }

    World candidate = world;
    bool saw_alignment = false;
    bool saw_mana = false;
    bool saw_creature_hp = false;

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            return false;
        }
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        float fv = 0.0f;
        int iv = 0;

        if (key == "alignment") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.alignment = std::clamp(fv, -1.0f, 1.0f);
            saw_alignment = true;
        } else if (key == "hand_x") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.hand.pos.x = std::clamp(fv, World::kHandMargin, World::kWidth - World::kHandMargin);
        } else if (key == "hand_y") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.hand.pos.y = std::clamp(fv, World::kHandMargin, World::kHeight - World::kHandMargin);
        } else if (key == "village_food") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.food = std::clamp(fv, 0.0f, 100.0f);
        } else if (key == "village_wood") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.wood = std::clamp(fv, 0.0f, 100.0f);
        } else if (key == "village_housing") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.housing = std::clamp(fv, 0.0f, 100.0f);
        } else if (key == "village_prayer") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.prayer = std::clamp(fv, 0.0f, 100.0f);
        } else if (key == "village_mana") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.mana = std::clamp(fv, 0.0f, 100.0f);
            saw_mana = true;
        } else if (key == "village_influence") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.influence_radius = std::clamp(fv, World::kBaseInfluenceRadius, World::kMaxInfluenceRadius);
        } else if (key == "village_gate_guarded") {
            if (!parse_int_safe(val, iv)) return false;
            candidate.village.gate_guarded = (iv != 0);
        } else if (key == "village_gate_defense") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.village.gate_defense = std::clamp(fv, 0.0f, 100.0f);
        } else if (key == "creature_species") {
            if (!parse_int_safe(val, iv) || iv < 0 || iv > 2) return false;
            candidate.creature.select_species(static_cast<CreatureSpecies>(iv));
        } else if (key == "creature_x") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.creature.pos.x = std::clamp(fv, 0.0f, World::kWidth);
        } else if (key == "creature_y") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.creature.pos.y = std::clamp(fv, 0.0f, World::kHeight);
        } else if (key == "creature_hp") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.creature.hp = std::clamp(fv, 0.0f, candidate.creature.max_hp);
            saw_creature_hp = true;
        } else if (key == "creature_leash") {
            if (!parse_int_safe(val, iv) || iv < 0 || iv > 3) return false;
            candidate.creature.leash = static_cast<LeashKind>(iv);
        } else if (key == "creature_habit") {
            if (!parse_int_safe(val, iv) || iv < 0 || iv >= static_cast<int>(Creature::kHabitCount)) return false;
            candidate.creature.current_habit = static_cast<CreatureHabit>(iv);
        } else if (key == "rival_species") {
            if (!parse_int_safe(val, iv) || iv < 0 || iv > 2) return false;
            candidate.rival.select_species(static_cast<CreatureSpecies>(iv));
        } else if (key == "rival_x") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.rival.pos.x = std::clamp(fv, 0.0f, World::kWidth);
        } else if (key == "rival_y") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.rival.pos.y = std::clamp(fv, 0.0f, World::kHeight);
        } else if (key == "rival_hp") {
            if (!parse_float_safe(val, fv)) return false;
            candidate.rival.hp = std::clamp(fv, 0.0f, candidate.rival.max_hp);
        } else if (key == "rival_defeated") {
            if (!parse_int_safe(val, iv)) return false;
            candidate.rival.defeated = (iv != 0);
        } else if (key == "duels_won") {
            if (!parse_int_safe(val, iv)) return false;
            candidate.duel.duels_won = std::max(0, iv);
        } else if (key == "duels_lost") {
            if (!parse_int_safe(val, iv)) return false;
            candidate.duel.duels_lost = std::max(0, iv);
        } else if (key.rfind("town_", 0) == 0) {
            if (key == "town_count") {
                if (!parse_int_safe(val, iv) || iv < 0) return false;
                continue;
            }
            size_t sep = key.find('_', 5);
            if (sep == std::string::npos) return false;
            int tidx = 0;
            if (!parse_int_safe(key.substr(5, sep - 5), tidx) || tidx < 0) return false;
            if (static_cast<size_t>(tidx) >= candidate.neutral_towns.size()) {
                continue;
            }
            std::string field = key.substr(sep + 1);
            auto& town = candidate.neutral_towns[static_cast<size_t>(tidx)];
            if (field == "id") {
                if (!parse_int_safe(val, iv)) return false;
                town.id = iv;
            } else if (field == "belief") {
                if (!parse_float_safe(val, fv)) return false;
                town.belief = std::clamp(fv, 0.0f, 100.0f);
            } else if (field == "fear") {
                if (!parse_float_safe(val, fv)) return false;
                town.fear = std::clamp(fv, 0.0f, 100.0f);
            } else if (field == "converted") {
                if (!parse_int_safe(val, iv)) return false;
                town.converted = (iv != 0);
            }
        }
    }

    if (!saw_alignment || !saw_mana || !saw_creature_hp) {
        return false;
    }

    world = candidate;
    return true;
}

bool save_world_to_file(const World& world, const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    const std::string payload = serialize_world_state(world);
    ofs.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    return ofs.good();
}

bool load_world_from_file(World& world, const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return deserialize_world_state(ss.str(), world);
}

} // namespace bw
