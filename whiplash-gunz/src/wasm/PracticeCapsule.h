#pragma once
#include <algorithm>
#include <cmath>

namespace Practice::Capsule {
// Original female bind pose: sole -0.15, crown 170.68, lateral reach 31.80.
// The poles, not the sphere centres, coincide with the feet and crown.
constexpr float Radius=32.f, Height=171.f, Head=148.f, Legs=85.f;
constexpr float Lower=Radius, Upper=Height-Radius;
static_assert(Upper>Lower);
inline bool visible=false;

template<class V>
bool contains(const V& p,float scale) {
    const double r=Radius*scale;
    const double dz=p.z-std::clamp(p.z,Lower*scale,Upper*scale);
    return double(p.x)*p.x+double(p.y)*p.y+dz*dz<=r*r;
}

// A finite shot enters through the middle wall or one of the two spheres.
// Test their union, retaining the first contact for occlusion and hit zones.
template<class V>
bool intersect(const V& foot,float scale,const V& from,const V& to,V& contact) {
    if(!(scale>0))return false;
    const auto p=from-foot, d=to-from;
    if(contains(p,scale)){contact=from;return true;}
    const double r=Radius*scale,low=Lower*scale,high=Upper*scale;
    const double x=p.x,y=p.y,z=p.z,dx=d.x,dy=d.y,dz=d.z;
    const double xy=dx*dx+dy*dy,len2=xy+dz*dz;
    if(len2==0.)return false;
    const double dot=x*dx+y*dy,cross=x*dy-y*dx;
    double first=2.;
    if(xy>0.) {
        const double disc=xy*r*r-cross*cross;
        if(disc>=0.) {
            const double t=(-dot-std::sqrt(disc))/xy;
            const double at=z+dz*t;
            if(t>=0. && t<=1. && at>=low && at<=high)first=t;
        }
    }
    for(double center:{low,high}) {
        const double h=z-center;
        const double u=y*dz-h*dy,v=h*dx-x*dz;
        const double disc=len2*r*r-(u*u+v*v+cross*cross);
        if(disc<0.)continue;
        const double t=(-(dot+h*dz)-std::sqrt(disc))/len2;
        if(t>=0. && t<first)first=t;
    }
    if(first>1.)return false;
    contact=from+d*float(first);
    return true;
}
}
