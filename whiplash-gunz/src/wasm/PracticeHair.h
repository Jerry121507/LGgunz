#pragma once
#include "RMath.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace PracticeHair {
// One guide per local actor. A chain of damped angular springs follows the
// moving body in world space. Keep the root fixed and integrate unit tangents
// so the ends rise as the hair swings, instead of stretching the strands.
constexpr int Segments=8;
struct Guide {
    struct Link { v3 lean{0,0,0}, rate{0,0,0}; };
    std::array<Link,Segments> links{};
    std::array<v3,Segments+1> bend{};
    v3 last{0,0,0}, air{0,0,0};
    double stamp=-1;
    float phase=0;
    void advance(double now,v3 pos,v3 side,v3 back,float scale) {
        float dt=float(now-stamp);
        const auto travel=(pos-last)/scale;
        if(stamp<0 || dt<0 || dt>.16f || RealSpace2::MagnitudeSq(travel)>150.f*150.f){
            air={0,0,0};
            for(auto& l:links)l={back*.105f,{0,0,0}};
            dt=0;
        }else if(dt<.0005f)return;
        stamp=now;last=pos;
        if(dt>0){
            auto flow=travel*(-1.f/(dt*510.f));
            flow=flow/std::max(1.f,RealSpace2::Magnitude(flow)/1.6f);
            air+=(flow-air)*(1.f-expf(-dt*17.f));
        }
        const float wind=std::min(RealSpace2::Magnitude(air),1.f);
        phase=fmodf(phase+dt*(6+wind*5),6.2831853f);
        const int steps=std::max(1,int(ceilf(dt*150.f)));
        const float step=dt/steps;
        for(int pass=0;pass<steps;++pass){
            for(int j=0;j<Segments;++j){
                auto& link=links[j];
                const float t=float(j+1)/Segments;
                v3 goal=air*(.48f+.55f*t);
                goal.z=0;
                // Downward travel lifts the tips. Limit forward swing so
                // reversing direction cannot feed the guide through the back.
                goal+=back*(.105f+.14f*wind+std::clamp(air.z,-.2f,.8f)*.38f);
                goal+=side*(wind*.10f*t*sinf(phase-t*4.5f));
                if(j)goal=goal*.46f+links[j-1].lean*.54f;
                const float omega=27.f-13.f*t;
                link.rate+=((goal-link.lean)*omega-link.rate*1.35f)*(omega*step);
                link.lean+=link.rate*step;
            }
        }
        bend[0]={0,0,0};
        for(int j=0;j<Segments;++j){
            const auto v=links[j].lean;
            const float dx=std::clamp(RealSpace2::DotProduct(v,side),-1.f,1.f);
            const float dz=std::clamp(RealSpace2::DotProduct(v,back),.06f,1.35f);
            const float inv=1.f/sqrtf(1+dx*dx+dz*dz);
            bend[j+1]=bend[j]+v3{dx*inv,1-inv,dz*inv}*(125.f/Segments);
        }
    }
    v3 offset(float depth) const {
        const float x=std::clamp(depth*(Segments/125.f),0.f,float(Segments));
        const int i=std::min(Segments-1,int(x));
        return bend[i]+(bend[i+1]-bend[i])*(x-i);
    }
};
inline Guide player,target;
inline Guide* active=nullptr;
inline double time=0;
inline float scale=1;
}
