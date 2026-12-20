#pragma once

// The WebGL backend shares programs across map, character and interface draws.
// Keep the override scoped to geometry, including the second pass for map props.
namespace LocalMap {
enum Quality { Original, Medium, Low, Archetype, WhiteShaded, WhiteFlat, Sky };
inline Quality selected = Original;
inline Quality current = Original;
inline float textureStrength = 0.f;
inline bool textureColor = false;

struct Pass {
    Quality previous = current;
    explicit Pass(bool sky = false) {
        current = sky && selected >= WhiteShaded ? Sky : selected;
    }
    ~Pass() { current = previous; }
    Pass(const Pass&) = delete;
    Pass& operator=(const Pass&) = delete;
};
}
