#pragma once
#include <algorithm>
#include <emscripten/emscripten.h>

namespace Practice::LG {
// Bounds are character origins in map coordinates, so jumping is still legal.
constexpr float x0=249.4f, x1=2323.4f, y0=892.6f, y1=2537.8f, floorZ=643.2f;
constexpr double duration=60000, countdown=3000;
enum Phase { Free, Ready, Countdown, Live, Result };
struct Round {
    Phase phase=Free;
    double start=0, previous=0, contact=0, firing=0;
    double remaining() const {
        if(phase==Ready) return duration;
        if(phase==Result || phase==Free) return 0;
        return std::max(0.,start + (phase==Countdown ? 0. : duration) - emscripten_get_now());
    }
    void begin(){
        start=emscripten_get_now()+countdown;
        previous=start;
        contact=firing=0;
        phase=Countdown;
    }
    // Charge only the part of this simulation step inside the scoring window.
    // Throttled or suspended tabs must not award contact for missed frames.
    void sample(bool active,bool hit){
        if(phase!=Live) return;
        const double now=emscripten_get_now(), end=start+duration;
        double ms=std::clamp(std::min(now,end)-previous,0.,100.);
        previous=now;
        if(active) {
            firing+=ms;
            if(hit)contact+=ms;
        }
        if(now>=end)phase=Result;
    }
};
inline Round round;
inline bool inBounds(float x,float y){return x>=x0 && x<=x1 && y>=y0 && y<=y1;}
void update();
}
