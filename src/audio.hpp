#pragma once

#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif

#include "audio_synth.hpp"
#include "world.hpp"

#include <cstring>

namespace bw {

/// SDL2 audio device wrapper around AudioSynth.
/// Gracefully becomes a no-op if audio initialization fails (e.g. headless environments).
class AudioEngine {
public:
    bool init() {
        SDL_AudioSpec desired{};
        desired.freq = 44100;
        desired.format = AUDIO_F32SYS;
        desired.channels = 1;
        desired.samples = 1024;
        desired.callback = &AudioEngine::audio_callback;
        desired.userdata = this;

        SDL_AudioSpec obtained{};
        device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
        if (device_ == 0) {
            return false;
        }
        sample_rate_ = (obtained.freq > 0) ? obtained.freq : 44100;
        SDL_PauseAudioDevice(device_, 0);
        return true;
    }

    void shutdown() {
        if (device_ != 0) {
            SDL_CloseAudioDevice(device_);
            device_ = 0;
        }
    }

    void play(SfxKind kind) {
        if (device_ == 0) {
            synth_.trigger(kind);
            return;
        }
        SDL_LockAudioDevice(device_);
        synth_.trigger(kind);
        SDL_UnlockAudioDevice(device_);
    }

    void play_miracle(MiracleKind kind) {
        switch (kind) {
        case MiracleKind::FoodBounty: play(SfxKind::MiracleFood); break;
        case MiracleKind::RainCloud:  play(SfxKind::MiracleRain); break;
        case MiracleKind::Fireball:   play(SfxKind::MiracleFireball); break;
        case MiracleKind::HealWave:   play(SfxKind::MiracleHeal); break;
        case MiracleKind::None:       break;
        }
    }

    void sync_state(bool audio_enabled, float master_volume, float alignment, float worship_pulse, bool in_gameplay) {
        if (device_ == 0) {
            synth_.muted = !audio_enabled;
            synth_.master_volume = master_volume;
            synth_.ambient_alignment = alignment;
            synth_.worship_intensity = worship_pulse;
            synth_.in_gameplay = in_gameplay;
            return;
        }
        SDL_LockAudioDevice(device_);
        synth_.muted = !audio_enabled;
        synth_.master_volume = master_volume;
        synth_.ambient_alignment = alignment;
        synth_.worship_intensity = worship_pulse;
        synth_.in_gameplay = in_gameplay;
        SDL_UnlockAudioDevice(device_);
    }

private:
    SDL_AudioDeviceID device_ = 0;
    int sample_rate_ = 44100;
    AudioSynth synth_{};

    static void audio_callback(void* userdata, Uint8* stream, int len) {
        auto* self = static_cast<AudioEngine*>(userdata);
        int frames = len / static_cast<int>(sizeof(float));
        if (!self || frames <= 0) {
            std::memset(stream, 0, static_cast<size_t>(len));
            return;
        }
        auto* out = reinterpret_cast<float*>(stream);
        self->synth_.generate_samples(out, frames, self->sample_rate_);
    }
};

} // namespace bw
