#pragma once
#include <memory>
#include <utility>
#include "scenes/IScene.hpp"

namespace gta::scenes {

/// Owns the active polymorphic IScene via std::unique_ptr and applies transitions
/// safely at frame boundaries (preventing use-after-free when a scene switches itself).
class SceneManager {
public:
    void requestTransition(std::unique_ptr<IScene> nextScene) {
        pending_ = std::move(nextScene);
    }

    void applyPending() {
        if (!pending_) return;
        if (current_) {
            current_->onExit();
        }
        current_ = std::move(pending_);
        if (current_) {
            current_->onEnter();
        }
    }

    IScene* active() const noexcept { return current_.get(); }

    void shutdown() {
        if (current_) {
            current_->onExit();
            current_.reset();
        }
        pending_.reset();
    }

private:
    std::unique_ptr<IScene> current_;
    std::unique_ptr<IScene> pending_;
};

} // namespace gta::scenes
