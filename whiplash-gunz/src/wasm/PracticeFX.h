#pragma once
#include <array>
namespace PracticeFX {
// All points stay in world space until the corresponding frame has been rendered.
// The viewmodel has a separate camera, so its muzzle is projected in DrawLocalHands.
struct Shot {
    v3 point;
    unsigned long long birth;
    unsigned id;
    bool mist,trace;
};
inline std::array<Shot,32> shots{};
inline unsigned serial=0;
// One input request is consumed after each camera update. No laser lifetime
// or tracer queue: releasing the trigger leaves the next frame empty.
struct Beam {
    int requestedSlot=-1;
    bool active=false;
    v3 end{};
    float remaining[2]={}; // Paid beam time in the primary and secondary guns.
    float contactTime=0, mistDelay=0;
    bool head=false;
};
inline Beam beam{};
inline void emit(v3 point,bool mist,bool trace){
    if(!mist && !trace)return;
    ++serial;
    shots[serial%shots.size()]={point,GetGlobalTimeMS(),serial,mist,trace};
}
}
