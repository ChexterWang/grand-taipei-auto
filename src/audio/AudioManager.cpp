#include "audio/AudioManager.hpp"
#include <algorithm>
#include <filesystem>

namespace gta::audio {

namespace fs = std::filesystem;

namespace {
Sound safeLoadSound(const std::string& path) {
    if (!fs::exists(path)) return Sound{};
    return LoadSound(path.c_str());
}
} // namespace

void AudioManager::init(const std::string& audioDir) {
    if (initialized_) return;
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;
    initialized_ = true;

    engineLoop_   = safeLoadSound(audioDir + "/engine_loop.wav");
    sirenLoop_    = safeLoadSound(audioDir + "/siren_loop.wav");
    sfxGraze_     = safeLoadSound(audioDir + "/sfx_graze.wav");
    sfxBoost_     = safeLoadSound(audioDir + "/sfx_boost.wav");
    sfxCrash_     = safeLoadSound(audioDir + "/sfx_crash.wav");
    sfxCamera_    = safeLoadSound(audioDir + "/sfx_camera.wav");
    sfxMegaphone_ = safeLoadSound(audioDir + "/sfx_megaphone.wav");
    sfxPowerup_   = safeLoadSound(audioDir + "/sfx_powerup.wav");
    sfxClear_     = safeLoadSound(audioDir + "/sfx_clear.wav");

    if (sfxGraze_.frameCount > 0) {
        for (auto& alias : grazeAliases_) {
            alias = LoadSoundAlias(sfxGraze_);
        }
    }

    if (engineLoop_.frameCount > 0) SetSoundVolume(engineLoop_, 0.25f);
    if (sirenLoop_.frameCount > 0)  SetSoundVolume(sirenLoop_, 0.30f);
    if (sfxBoost_.frameCount > 0)   SetSoundVolume(sfxBoost_, 0.55f);
    if (sfxCrash_.frameCount > 0)   SetSoundVolume(sfxCrash_, 0.65f);
    if (sfxMegaphone_.frameCount > 0) SetSoundVolume(sfxMegaphone_, 0.60f);
}

void AudioManager::shutdown() {
    if (!initialized_) return;
    for (auto& alias : grazeAliases_) {
        if (alias.frameCount > 0) UnloadSoundAlias(alias);
    }
    auto safeUnload = [](Sound& s) {
        if (s.frameCount > 0) { UnloadSound(s); s = Sound{}; }
    };
    safeUnload(engineLoop_);
    safeUnload(sirenLoop_);
    safeUnload(sfxGraze_);
    safeUnload(sfxBoost_);
    safeUnload(sfxCrash_);
    safeUnload(sfxCamera_);
    safeUnload(sfxMegaphone_);
    safeUnload(sfxPowerup_);
    safeUnload(sfxClear_);
    CloseAudioDevice();
    initialized_ = false;
}

void AudioManager::setMuted(bool muted) {
    muted_ = muted;
    if (!initialized_) return;
    SetMasterVolume(muted_ ? 0.0f : 1.0f);
}

void AudioManager::updateGameplayLoops(bool playing, float speedKmh, bool policePursuitActive) {
    if (!initialized_) return;
    if (engineLoop_.frameCount > 0) {
        if (playing && !muted_) {
            const float pitch = std::clamp(0.70f + (speedKmh / 90.0f), 0.65f, 2.15f);
            SetSoundPitch(engineLoop_, pitch);
            if (!IsSoundPlaying(engineLoop_)) PlaySound(engineLoop_);
        } else if (IsSoundPlaying(engineLoop_)) {
            StopSound(engineLoop_);
        }
    }
    if (sirenLoop_.frameCount > 0) {
        if (playing && policePursuitActive && !muted_) {
            if (!IsSoundPlaying(sirenLoop_)) PlaySound(sirenLoop_);
        } else if (IsSoundPlaying(sirenLoop_)) {
            StopSound(sirenLoop_);
        }
    }
}

void AudioManager::playGraze() {
    if (!initialized_ || muted_ || sfxGraze_.frameCount == 0) return;
    auto& s = grazeAliases_[grazeCursor_ % grazeAliases_.size()];
    grazeCursor_++;
    SetSoundPitch(s, 0.95f + static_cast<float>(GetRandomValue(0, 20)) * 0.01f);
    PlaySound(s);
}

void AudioManager::playBoost(int tier) {
    if (!initialized_ || muted_ || sfxBoost_.frameCount == 0) return;
    SetSoundPitch(sfxBoost_, 0.90f + static_cast<float>(tier) * 0.14f);
    PlaySound(sfxBoost_);
}

void AudioManager::playCrash() {
    if (!initialized_ || muted_ || sfxCrash_.frameCount == 0) return;
    PlaySound(sfxCrash_);
}

void AudioManager::playCamera() {
    if (!initialized_ || muted_ || sfxCamera_.frameCount == 0) return;
    PlaySound(sfxCamera_);
}

void AudioManager::playMegaphone() {
    if (!initialized_ || muted_ || sfxMegaphone_.frameCount == 0) return;
    PlaySound(sfxMegaphone_);
}

void AudioManager::playPowerup() {
    if (!initialized_ || muted_ || sfxPowerup_.frameCount == 0) return;
    PlaySound(sfxPowerup_);
}

void AudioManager::playStageClear() {
    if (!initialized_ || muted_ || sfxClear_.frameCount == 0) return;
    PlaySound(sfxClear_);
}

} // namespace gta::audio
