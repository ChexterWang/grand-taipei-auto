#pragma once
#include <raylib.h>
#include <array>
#include <string>

namespace gta::audio {

/// Raylib miniaudio-backed arcade audio engine with dynamic engine RPM pitch,
/// police pursuit siren loop, polyphonic graze/pickup aliases, and mute toggle.
class AudioManager {
public:
    AudioManager() = default;
    ~AudioManager() { shutdown(); }

    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;

    void init(const std::string& audioDir = "assets/audio");
    void shutdown();

    void setMuted(bool muted);
    bool isMuted() const { return muted_; }
    void toggleMute() { setMuted(!muted_); }

    /// Call every frame during gameplay to drive engine RPM pitch & police siren loop.
    void updateGameplayLoops(bool playing, float speedKmh, bool policePursuitActive);

    void playGraze();
    void playBoost(int tier);
    void playCrash();
    void playCamera();
    void playMegaphone();
    void playPowerup();
    void playStageClear();

private:
    bool initialized_ = false;
    bool muted_       = false;

    Sound engineLoop_{};
    Sound sirenLoop_{};
    Sound sfxGraze_{};
    std::array<Sound, 4> grazeAliases_{};
    size_t grazeCursor_ = 0;

    Sound sfxBoost_{};
    Sound sfxCrash_{};
    Sound sfxCamera_{};
    Sound sfxMegaphone_{};
    Sound sfxPowerup_{};
    Sound sfxClear_{};
};

} // namespace gta::audio
