#pragma once

namespace gta::scenes {

/// Abstract polymorphic base class for all game scenes (Directed State Graph / FSM).
/// Demonstrates Inheritance, Polymorphism, and Open-Closed Principle cleanly.
class IScene {
public:
    virtual ~IScene() = default;

    virtual void onEnter() {}
    virtual void update(float dt) = 0;
    virtual void render() = 0;
    virtual void renderImGui() {}
    virtual void onExit() {}

    /// Whether global [M] mute hotkey should be active (disabled during text input).
    virtual bool allowMuteHotkey() const { return true; }
};

} // namespace gta::scenes
