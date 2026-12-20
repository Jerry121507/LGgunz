#pragma once

// Screen offsets persist between frames. Only the local viewmodel pass sets owner.
namespace RealSpace2 { class RVisualMesh; }
namespace LocalHands {
inline bool showHands = true;
inline bool centered = false, hideModel = false;
inline float offsetX = 0.f, offsetY = 0.f;
inline float depthCm = 0.f;
inline float rollRadians = 0.f;
inline const RealSpace2::RVisualMesh* owner = nullptr;
inline bool active() { return owner != nullptr; }
}
