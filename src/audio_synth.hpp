#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bw {

enum class SfxKind {
    MenuMove,
    MenuConfirm,
    MenuBack,
    Grab,
    Throw,
    CreaturePet,
    CreatureSlap,
    MiracleFood,
    MiracleRain,
    MiracleFireball,
    MiracleHeal,
    DuelClash,
    TownConvert,
};

/// Pure C++20 procedural audio synthesizer for ambient soundscape + SFX voices.
/// Zero external assets or dependencies; safe to call from SDL audio callback or unit tests.
class AudioSynth {
public:
    static constexpr int kMaxVoices = 16;
    static constexpr float kTwoPi = 6.28318530717958647692f;

    struct Voice {
        bool active = false;
        float freq = 440.0f;
        float freq_end = 440.0f;
        float phase = 0.0f;
        float age = 0.0f;
        float duration = 0.25f;
        float gain = 0.25f;
        float noise_mix = 0.0f; // 0 = pure tone, 1 = noise burst
    };

    bool muted = false;
    float master_volume = 0.70f;
    float ambient_alignment = 0.0f; // -1.0 (wrathful) .. +1.0 (benevolent)
    float worship_intensity = 0.0f; // 0.0 .. 1.0
    bool in_gameplay = false;

    void trigger(SfxKind kind) {
        switch (kind) {
        case SfxKind::MenuMove:
            spawn_voice(520.0f, 640.0f, 0.06f, 0.16f, 0.0f);
            break;
        case SfxKind::MenuConfirm:
            spawn_voice(440.0f, 660.0f, 0.12f, 0.22f, 0.0f);
            spawn_voice(660.0f, 880.0f, 0.14f, 0.16f, 0.0f);
            break;
        case SfxKind::MenuBack:
            spawn_voice(420.0f, 260.0f, 0.10f, 0.18f, 0.0f);
            break;
        case SfxKind::Grab:
            spawn_voice(220.0f, 360.0f, 0.08f, 0.20f, 0.0f);
            break;
        case SfxKind::Throw:
            spawn_voice(340.0f, 160.0f, 0.16f, 0.22f, 0.35f);
            break;
        case SfxKind::CreaturePet:
            spawn_voice(330.0f, 495.0f, 0.22f, 0.22f, 0.0f);
            spawn_voice(495.0f, 660.0f, 0.24f, 0.16f, 0.0f);
            break;
        case SfxKind::CreatureSlap:
            spawn_voice(190.0f, 75.0f, 0.14f, 0.36f, 0.65f);
            break;
        case SfxKind::MiracleFood:
            spawn_voice(392.0f, 523.25f, 0.28f, 0.24f, 0.0f);
            spawn_voice(587.33f, 783.99f, 0.34f, 0.18f, 0.0f);
            break;
        case SfxKind::MiracleRain:
            spawn_voice(260.0f, 180.0f, 0.55f, 0.22f, 0.85f);
            break;
        case SfxKind::MiracleFireball:
            spawn_voice(150.0f, 52.0f, 0.42f, 0.40f, 0.70f);
            break;
        case SfxKind::MiracleHeal:
            spawn_voice(523.25f, 659.25f, 0.32f, 0.22f, 0.0f);
            spawn_voice(783.99f, 1046.50f, 0.38f, 0.18f, 0.0f);
            break;
        case SfxKind::DuelClash:
            spawn_voice(240.0f, 95.0f, 0.20f, 0.35f, 0.55f);
            break;
        case SfxKind::TownConvert:
            spawn_voice(440.0f, 554.37f, 0.36f, 0.22f, 0.0f);
            spawn_voice(659.25f, 880.0f, 0.44f, 0.22f, 0.0f);
            break;
        }
    }

    int active_voice_count() const {
        int count = 0;
        for (const auto& v : voices_) {
            if (v.active) ++count;
        }
        return count;
    }

    /// Generate `frames` mono float samples in [-1.0, 1.0].
    void generate_samples(float* out, int frames, int sample_rate) {
        if (!out || frames <= 0 || sample_rate <= 0) return;

        const float dt = 1.0f / static_cast<float>(sample_rate);
        const float vol = muted ? 0.0f : std::max(0.0f, std::min(1.0f, master_volume));

        for (int i = 0; i < frames; ++i) {
            float sample = 0.0f;

            // Ambient bed: subtle wind + alignment-shifted harmonic pad + worship shimmer
            if (in_gameplay && vol > 0.001f) {
                float base_freq = 110.0f + ambient_alignment * 22.0f; // 88 Hz (wrath) .. 132 Hz (good)
                float fifth_freq = base_freq * 1.4983f;
                ambient_phase_a_ += kTwoPi * base_freq * dt;
                ambient_phase_b_ += kTwoPi * fifth_freq * dt;
                if (ambient_phase_a_ > kTwoPi) ambient_phase_a_ -= kTwoPi;
                if (ambient_phase_b_ > kTwoPi) ambient_phase_b_ -= kTwoPi;

                float pad = std::sin(ambient_phase_a_) * 0.035f
                          + std::sin(ambient_phase_b_) * (0.020f + 0.015f * std::max(0.0f, ambient_alignment));

                // Soft wind noise
                float wind = next_noise() * 0.012f;

                // Temple worship shimmer
                float worship = 0.0f;
                if (worship_intensity > 0.05f) {
                    worship_phase_ += kTwoPi * 392.0f * dt;
                    if (worship_phase_ > kTwoPi) worship_phase_ -= kTwoPi;
                    worship = std::sin(worship_phase_) * 0.025f * std::min(1.0f, worship_intensity);
                }

                sample += pad + wind + worship;
            }

            // Mix active SFX voices
            for (auto& v : voices_) {
                if (!v.active) continue;
                float t = v.age / std::max(0.001f, v.duration);
                if (t >= 1.0f) {
                    v.active = false;
                    continue;
                }
                float env = (t < 0.08f) ? (t / 0.08f) : (1.0f - (t - 0.08f) / 0.92f);
                float cur_freq = v.freq + (v.freq_end - v.freq) * t;
                v.phase += kTwoPi * cur_freq * dt;
                if (v.phase > kTwoPi) v.phase -= kTwoPi;

                float tone = std::sin(v.phase);
                float n = next_noise();
                float mixed = tone * (1.0f - v.noise_mix) + n * v.noise_mix;
                sample += mixed * v.gain * env;
                v.age += dt;
            }

            sample *= vol;
            // Soft tanh limiter to prevent clipping when multiple voices overlap
            out[i] = std::tanh(sample);
        }
    }

private:
    std::array<Voice, kMaxVoices> voices_{};
    float ambient_phase_a_ = 0.0f;
    float ambient_phase_b_ = 0.0f;
    float worship_phase_ = 0.0f;
    uint32_t rng_state_ = 0x12345678u;

    void spawn_voice(float freq_start, float freq_end, float duration, float gain, float noise_mix) {
        int slot = 0;
        float oldest_ratio = -1.0f;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (!voices_[i].active) {
                slot = i;
                break;
            }
            float ratio = voices_[i].age / std::max(0.001f, voices_[i].duration);
            if (ratio > oldest_ratio) {
                oldest_ratio = ratio;
                slot = i;
            }
        }
        voices_[slot] = Voice{true, freq_start, freq_end, 0.0f, 0.0f, duration, gain, noise_mix};
    }

    float next_noise() {
        rng_state_ ^= rng_state_ << 13;
        rng_state_ ^= rng_state_ >> 17;
        rng_state_ ^= rng_state_ << 5;
        return (static_cast<float>(rng_state_ & 0xFFFFu) / 32767.5f) - 1.0f;
    }
};

} // namespace bw
