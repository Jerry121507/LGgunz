#pragma once
// Only the Mac host's local practice session sets these pointers.
class ZCharacter;
namespace Practice {
inline ZCharacter *player = nullptr, *target = nullptr;
inline bool unlimited = false;
inline bool spread = true;
inline bool laser = false;
inline bool useSpread() { return spread && !laser; }
inline float speed = 1.f;
bool aimPoint(const v3& eye, v3& point);
}
