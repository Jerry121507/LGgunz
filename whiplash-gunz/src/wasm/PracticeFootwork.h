#pragma once
// Movement adapted from chris0214/Nacl-AimTrainingTool, a33655f7 (MIT).
// See Nacl-LICENSE.txt. Horizontal XY, Z up, 100 GunZ units per metre.
#include <deque>
#include <array>
#include <algorithm>
#include <random>
namespace Practice {
struct Footwork {
    enum Mode { Original, Nacl, Short, Long, Mixed, Reactive, Advanced, Stop, Hybrid };
    Mode mode=Original; // Current step pattern.
    Mode selected=Original; // Console selection stays stable across hybrid phases.
    std::array<Mode,7> sequence{{Nacl,Short,Long,Mixed,Reactive,Advanced,Stop}};
    unsigned cursor=7;
    float switchIn=0;
    void select(Mode choice){
        selected=mode=choice;
        cursor=sequence.size();switchIn=0;
        restart();
        rotate(0);
    }
    void rotate(float dt){
        if(selected!=Hybrid || (switchIn-=dt)>0 || s.lift>0)return;
        if(cursor==sequence.size()){
            std::shuffle(sequence.begin(),sequence.end(),rng);
            if(sequence[0]==mode)std::swap(sequence[0],sequence[1]);
            cursor=0;
        }
        mode=sequence[cursor++];
        const auto velocity=s.velocity;
        int turns=s.turns, reactions=s.reactions;
        restart();
        s.velocity=velocity;s.turns=turns;s.reactions=reactions;
        switchIn=mode==Advanced?draw(3.2f,4.6f):draw(1.9f,3.8f);
    }
    int delay=180;
    float distance=12, randomness=85;
    std::mt19937 rng{static_cast<unsigned>(GetGlobalTimeMS()) ^ 0x9183u};
    float draw(float a=0,float b=1){return std::uniform_real_distribution<float>(a,b)(rng);}
    enum Kind { Micro, Strafe, Burst, Feint };
    enum Phase { Close, Orbit, Retreat };
    struct Observation {float due; v3 move, view; bool fire;};
    struct State {
        float now=0, stepTime=0, left=0, pause=0, change=0, speed=1, side=1;
        float cooldown[4]={}, arc=0, limit=2, same=0, lastSide=0;
        int history[4]={-1,-1,-1,-1};
        Phase phase=Close;
        float phaseTime=0, goal=0, weight=1, near=0;
        int episodes=0, repeats=0;
        bool escape=false, fired=false, seen=false;
        bool lastFire=false; v3 lastMove{0,0,0};
        float nextSample=0, previous=0, lastStrafe=0, lastStrafeAt=-10, bias=0, opportunity=0, flank=0, nextFlank=0, faced=0;
        v3 view{1,0,0}, command{0,0,0}, velocity{0,0,0};
        std::deque<Observation> queue;
        std::deque<float> reversals;
        float lift=0, vertical=0, jump=1.3f, avoidTime=0;
        v3 avoid{0,0,0};
        int reactions=0, jumps=0, turns=0;
    } s;
    void restart(){
        s=State{};
        s.side=draw()<.5f?-1.f:1.f;
        s.jump=draw(.85f,2.08f);
    }
    bool pressure()const{return mode==Nacl || mode==Advanced;}
    bool responds()const{return pressure() || mode==Reactive;}
    float variety()const{return randomness*.01f;}
    float tendency()const{return std::min(1.f,s.reversals.size()/8.f);}
    void reverse(){s.side=-s.side;++s.turns;}
    void endFlank(){
        if(s.flank>0)s.nextFlank=s.now+draw(3.5f,6);
        s.flank=s.opportunity=s.faced=0;
    }
    void action(bool force=false){
        s.pause=0;
        if(mode==Short || mode==Long){
            reverse();s.left=mode==Short?draw(30,90):draw(250,500);
            s.speed=1;return;
        }
        const float v=variety();
        float w[]={38,43,13,6};
        float total=0;
        for(int i=0;i<4;i++){
            if(pressure()){
                if(s.now<s.cooldown[i] || (s.history[0]==i && s.history[1]==i))w[i]=0;
                for(int prev:s.history)if(prev==i)w[i]*=.55f;
                if(i==Strafe || i==Burst)w[i]*=1+.4f*tendency();
            }else if(i==s.history[0])w[i]=0;
            total+=w[i];
        }
        int k=0;
        for(float roll=draw(0,total); k<3 && roll>=w[k]; ++k)roll-=w[k];
        if(v==0)k=Strafe;
        for(int j=3;j>0;--j)s.history[j]=s.history[j-1];
        s.history[0]=k;
        s.cooldown[k]=s.now+(k==Burst?.65f:k==Feint?1.1f:0);
        if(force || draw() >= (pressure()?.24f*v:.20f))reverse();
        if(pressure()){
            constexpr float a[]={.18f,.55f,1.3f,.30f},b[]={.48f,1.25f,2.2f,.60f};
            s.stepTime=(1+v*(draw(a[k],b[k])-1))/1.5f;
        }else{
            constexpr float a[]={0,.25f,.7f,.15f},b[]={.25f,.7f,1,.55f};
            float fraction=.5f+(draw(a[k],b[k])-.5f)*std::min(v/.85f,1.f);
            s.left=30+420*fraction;
            s.stepTime=.18f+.62f*fraction;
            if(mode==Stop && !force && draw()<.45f)s.pause=draw(.08f,.30f);
        }
        if(k==Feint){
            s.speed=draw(.65f,1)*(1-.3f*v);
            s.change=pressure()?s.stepTime:draw(.25f,.85f);
        }
    }
    void pace(float dt){
        if(mode==Short || mode==Long || (s.change-=dt)>0)return;
        float roll=draw();
        float ratio=pressure()?(roll<.3f?draw(.22f,.42f):roll<.7f?draw(.85f,1):draw(.45f,.8f))
                              :draw(mode==Stop?.55f:.25f,1);
        s.speed=1+variety()*(ratio-1);
        s.change=draw(.25f,.85f)*(pressure()?1.1362f:1.f);
    }
    void spacing(float d,float dt){
        // Keep the pressure profile's distance band, scaled for custom engagement radii.
        float lo=distance*(6.4f/12),hi=distance*(13.75f/12);
        s.near=d<3.5f?s.near+dt:std::max(0.f,s.near-2*dt);
        if(d<2.6f || s.near>.8f)s.escape=true;
        else if(d>=4.8f && s.escape){s.escape=false;s.phaseTime=0;}
        bool reached=(s.phase==Close && d<=s.goal)||(s.phase==Retreat && d>=s.goal);
        if((s.phaseTime-=dt)>0 && !reached)return;
        Phase last=s.phase;
        if(s.escape)s.phase=Retreat;
        else if(d>hi)s.phase=Close;
        else if(d<lo)s.phase=last==Close?Orbit:Retreat;
        else if(!s.episodes)s.phase=Close;
        else{
            float roll=draw();
            s.phase=roll<.29f?Orbit:roll<.778125f?Close:Retreat;
            if(last==s.phase && s.repeats>=1)s.phase=last!=Orbit?Orbit:d>(lo+hi)*.5f?Close:Retreat;
        }
        ++s.episodes;s.repeats=last==s.phase?s.repeats+1:0;
        s.weight=draw(.75f,1.2f);
        s.goal=s.phase==Close?draw(lo,lo+.25f*(hi-lo)):s.phase==Retreat?draw(lo+.6f*(hi-lo),hi):d;
        s.phaseTime=s.phase==Close?draw(1.3f,2.5f):draw(s.phase==Retreat?.7f:.6f,1.5f);
    }
    void observe(float dt,v3 radial,v3 tangent,float d,bool visible){
        while(!s.reversals.empty() && s.reversals.front()<s.now-3)s.reversals.pop_front();
        if(!visible){s.queue.clear();s.seen=false;s.previous=0;s.bias*=expf(-dt);endFlank();return;}
        if(!ZGetInput() || !ZGetCamera())return;
        v3 view=ZGetCamera()->GetCurrentDir();view.z=0;
        view=MagnitudeSq(view)>.001f?Normalized(view):-radial;
        int x=int(ZIsActionKeyDown(ZACTION_RIGHT))-int(ZIsActionKeyDown(ZACTION_LEFT));
        int y=int(ZIsActionKeyDown(ZACTION_FORWARD))-int(ZIsActionKeyDown(ZACTION_BACK));
        v3 move=view*float(y)+CrossProduct(v3{0,0,1},view)*float(x);
        if(MagnitudeSq(move)>1)move=Normalized(move);
        bool fire=ZIsActionKeyDown(ZACTION_USE_WEAPON);
        if(!s.seen && s.queue.empty())s.nextSample=0;
        if(s.now>=s.nextSample || fire!=s.fired || MagnitudeSq(move-s.command)>.0225f){
            if(s.queue.size()>=256)s.queue.pop_front();
            s.queue.push_back({s.now+delay*.001f,move,view,fire});
            s.nextSample=s.now+.05f;s.command=move;s.fired=fire;
        }
        while(!s.queue.empty() && s.queue.front().due<=s.now){
            auto obs=s.queue.front();s.queue.pop_front();
            bool changed=!s.seen || obs.fire!=s.lastFire || MagnitudeSq(obs.move-s.lastMove)>.0225f;
            s.view=obs.view;s.seen=true;
            if(!changed)continue;
            s.lastFire=obs.fire;s.lastMove=obs.move;
            float lateral=DotProduct(obs.move,tangent);
            // An AD reversal often has a short neutral sample between key presses.
            if(fabsf(lateral)>.2f){
                if(s.now-s.lastStrafeAt<.4f && lateral*s.lastStrafe<-.1f)s.reversals.push_back(s.now);
                s.lastStrafe=lateral;s.lastStrafeAt=s.now;
            }
            s.previous=lateral;
            if(s.escape || s.flank>0 || draw()>=.585f)continue;
            if(fabsf(lateral)>.2f){
                float counter=std::clamp(.65f+fabsf(s.bias)*.15f-.2f*tendency(),.45f,.8f);
                float wanted=(lateral>0?1.f:-1.f)*(draw()<counter?-1.f:1.f);
                if(wanted!=s.side)reverse();
            }else if(obs.fire)reverse();
            else continue;
            ++s.reactions;
            s.stepTime=draw(.16f,.34f);
            if(mode==Reactive)s.left=s.stepTime*400.f;
            if(obs.fire && draw()<.5f){s.speed=draw(.8f,1);s.change=draw(.2f,.5f);}
        }
        s.bias+=(s.previous-s.bias)*(1-expf(-dt));
        if(!s.seen || !pressure())return;
        float alignment=DotProduct(s.view,-radial);
        if(s.flank>0){
            s.faced=alignment>.88f?s.faced+dt:0;
            if(s.escape || alignment<-.55f || s.faced>.2f || s.flank<=dt)endFlank();
            else s.flank-=dt;
        }else{
            s.opportunity=alignment<.65f && alignment>-.55f && !s.escape && d<distance+3?s.opportunity+dt:0;
            if(s.now>=s.nextFlank && s.opportunity>=.15f){
                s.nextFlank=s.now+draw(.4f,.7f);
                if(draw()<.4f){s.flank=3;s.side=DotProduct(tangent,-s.view)>=0?1.f:-1.f;}
            }
        }
    }
    v3 wish(float dt, v3 delta, bool visible){
        s.now+=dt;
        delta.z=0;
        float d=Magnitude(delta)*.01f;
        v3 radial=d>.001f?Normalized(delta):v3{1,0,0};
        v3 tangent=CrossProduct(radial,v3{0,0,1});
        if(pressure())spacing(d,dt);
        else s.escape=d<std::max(2.4f,distance*.36f);
        if(s.pause>0)s.pause=std::max(0.f,s.pause-dt);
        else if(s.flank<=0){
            bool timed=pressure() || mode==Stop;
            if(timed?(s.stepTime-=dt)<=0:s.left<=0)action();
        }
        if(responds())observe(dt,radial,tangent,d,visible);
        float lateral=DotProduct(s.velocity,tangent);
        if(fabsf(lateral)>25){
            float sign=lateral>0?1.f:-1.f;
            if(sign!=s.lastSide){s.lastSide=sign;s.arc=s.same=0;s.limit=draw(1.414f,2.513f);}
            s.arc+=fabsf(lateral)*dt/std::max(50.f,d*100);
            s.same+=dt;
            if(s.side==sign && (s.arc>s.limit || (pressure() && !s.flank && s.same>1.6f))){
                endFlank();action(true);
            }
        }
        pace(dt);
        float closing=0, side=s.side, rate=s.speed;
        if(pressure()){
            side*=1.15f;
            if(s.phase==Close && d>s.goal)closing=s.weight;
            if(s.phase==Retreat && d<s.goal)closing=-s.weight;
            if(d>distance*1.146f+2)closing=1;
            rate=std::max(rate,s.phase==Close?.65f:.50f);
        }else if(d>distance*1.15f)closing=.85f;
        else if(d<distance*.52f)closing=-.7f;
        if(s.flank>0){closing=0;rate=std::max(.85f,rate);}
        if(s.escape){closing=-1;side*=.7f;rate=1;}
        else if(s.pause>0)return {0,0,0};
        return Normalized(radial*closing+tangent*side)*rate;
    }
};
}
