#pragma once
#include <raylib.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace gta::render {

struct Particle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 4.0f;
    float ttl = 0.0f;
    float maxTtl = 0.35f;
    Color color = SKYBLUE;
};

/// Lightweight pooled particle system for 3-tier drift sparks & graze feedback.
class ParticleSystem {
public:
    explicit ParticleSystem(size_t reserveCount = 256) {
        particles_.reserve(reserveCount);
    }

    void emitDriftSparks(float wheelX, float wheelY, Color sparkColor, float steerDir) {
        for (int i = 0; i < 3; ++i) {
            const float jitterX = static_cast<float>(GetRandomValue(-18, 18));
            const float jitterY = static_cast<float>(GetRandomValue(-6, 8));
            Particle p;
            p.x      = wheelX + jitterX;
            p.y      = wheelY + jitterY;
            p.vx     = (-steerDir * 90.0f) + static_cast<float>(GetRandomValue(-70, 70));
            p.vy     = static_cast<float>(GetRandomValue(-120, -35));
            p.radius = static_cast<float>(GetRandomValue(3, 6));
            p.maxTtl = 0.28f;
            p.ttl    = p.maxTtl;
            p.color  = sparkColor;
            particles_.push_back(p);
        }
    }

    void emitGrazeBurst(float cx, float cy) {
        for (int i = 0; i < 14; ++i) {
            const float ang = static_cast<float>(i) * (6.28318f / 14.0f);
            const float spd = static_cast<float>(GetRandomValue(110, 220));
            Particle p;
            p.x      = cx;
            p.y      = cy;
            p.vx     = std::cos(ang) * spd;
            p.vy     = std::sin(ang) * spd;
            p.radius = 4.5f;
            p.maxTtl = 0.32f;
            p.ttl    = p.maxTtl;
            p.color  = Color{56, 189, 248, 255};
            particles_.push_back(p);
        }
    }

    void update(float dt) {
        for (auto& p : particles_) {
            p.x  += p.vx * dt;
            p.y  += p.vy * dt;
            p.vy += 320.0f * dt; // subtle gravity
            p.ttl -= dt;
        }
        particles_.erase(
            std::remove_if(particles_.begin(), particles_.end(),
                           [](const Particle& p) { return p.ttl <= 0.0f; }),
            particles_.end()
        );
    }

    void draw() const {
        for (const auto& p : particles_) {
            const float alpha = std::clamp(p.ttl / std::max(0.01f, p.maxTtl), 0.0f, 1.0f);
            DrawCircleV(Vector2{p.x, p.y}, p.radius * (0.4f + 0.6f * alpha), Fade(p.color, alpha));
        }
    }

    size_t activeCount() const { return particles_.size(); }

private:
    std::vector<Particle> particles_;
};

} // namespace gta::render
