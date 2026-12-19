#pragma once
#include "PracticeCapsule.h"
#include "HitRegistration.h"
namespace Practice {
inline ZOBJECTHITTEST hit(const v3& foot,float scale,const v3& from,const v3& to,v3* out) {
    v3 point;
    if(!Capsule::intersect(foot,scale,from,to,point))return ZOH_NONE;
    if(out)*out=point;
    const float z=(point.z-foot.z)/scale;
    return z>=Capsule::Head ? ZOH_HEAD : z<Capsule::Legs ? ZOH_LEGS : ZOH_BODY;
}
}
