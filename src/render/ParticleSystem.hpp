#pragma once
#include <raylib.h>
#include <algorithm>
#include <cmath>
#include "core/FixedPool.hpp"

namespace gta::render {

struct Particle {
    float x      = 0.0f;
    float y      = 0.0f;
    float vx     = 0.0f;
    float vy     = 0.0f;
    float radius = 4.0f;
    float ttl    = 0.0f;
    float maxTtl = 0.35f;
    Color color  = SKYBLUE;
};

/// Zero-heap-allocation particle system backed by core::FixedPool<Particle, 256>.
class ParticleSystem {
public:
    void emitDriftSparks(float wheelX, float wheelY, Color sparkColor, float steerDir) {
        for (int i = 0; i < 3; ++i) {
            Particle p;
            p.x      = wheelX + static_cast<float>(GetRandomValue(-18, 18));
            p.y      = wheelY + static_cast<float>(GetRandomValue(-6, 8));
            p.vx     = (-steerDir * 90.0f) + static_cast<float>(GetRandomValue(-70, 70));
            p.vy     = static_cast<float>(GetRandomValue(-120, -35));
            p.radius = static_cast<float>(GetRandomValue(3, 6));
            p.maxTtl = 0.28f;
            p.ttl    = p.maxTtl;
            p.color  = sparkColor;
            pool_.push(p);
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
            pool_.push(p);
        }
    }

    void update(float dt) {
        for (auto& p : pool_) {
            p.x   += p.vx * dt;
            p.y   += p.vy * dt;
            p.vy  += 320.0f * dt;
            p.ttl -= dt;
        }
        pool_.removeIf([](const Particle& p) { return p.ttl <= 0.0f; });
    }

    void draw() const {
        for (const auto& p : pool_) {
            const float alpha = std::clamp(p.ttl / std::max(0.01f, p.maxTtl), 0.0f, 1.0f);
            DrawCircleV(Vector2{p.x, p.y}, p.radius * (0.4f + 0.6f * alpha), Fade(p.color, alpha));
        }
    }

    void clear() { pool_.clear(); }
    size_t activeCount() const { return pool_.size(); }

private:
    core::FixedPool<Particle, 256> pool_;
};

} // namespace gta::render
