#include "stdafx.h"
#include "ZApplication.h"
#include "ZEnemy.h"
#include "ZObject.h"
#include "ZObjectManager.h"
#include "Physics.h"
#include "ZReplay.h"
#include "ZTestGame.h"
#include "ZGameClient.h"
#include "MMath.h"
#include "ZMapDesc.h"

#include "ZModule_Skills.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "ZMyCharacter.h"
#include "ZModule_Movable.h"
#include "HitRegistration.h"
#include "RBspObject.h"
#include "RMeshMgr.h"
#include "../wasm/Practice.h"
#include "../wasm/PracticeHit.h"
#include "../wasm/PracticeFX.h"
#include <random>
#include "ZInput.h"
#include "ZActionDef.h"
#include "ZCamera.h"
#include "../wasm/PracticeFootwork.h"
#include "../wasm/LGChallenge.h"

namespace Practice {
class Target final : public ZCharacter {
    std::mt19937 rng{static_cast<unsigned>(GetGlobalTimeMS())};
    v3 course{1,0,0}, courseAxis{1,0,0};
    v3 towardPlayer() const {
        auto delta=player->GetPosition()-GetPosition();delta.z=0;
        return MagnitudeSq(delta)>.001f?Normalized(delta):GetDirection();
    }
    void facePlayer(){
        // Let GunZ turn the feet with the stride while aiming the torso at the player.
        auto forward=towardPlayer();
        auto motion=GetVelocity();motion.z=0;
        SetTargetDir(forward);
        SetAccel(motion);
        if(walk.s.lift>0)
            SetAnimationLower(walk.s.vertical>0?ZC_STATE_LOWER_JUMP_UP:ZC_STATE_LOWER_JUMP_DOWN);
        else if(MagnitudeSq(motion)<.001f)
            SetAnimationLower(ZC_STATE_LOWER_IDLE1);
        else
            SetAnimationLower(DotProduct(motion,forward)<-.7f*Magnitude(motion)?
                ZC_STATE_LOWER_RUN_BACK:ZC_STATE_LOWER_RUN_FORWARD);
    }
    float remaining=0, unseen=0, retry=0;
    float sample(float lo, float hi) {return std::uniform_real_distribution<float>(lo,hi)(rng);}
    auto* world() {return g_pGame->GetWorld()->GetBsp();}
    bool line(v3 from,v3 to) {
        auto end=to;
        return !world()->CheckWall(from,end,4.f,0.f,RCW_SPHERE);
    }
    bool stand(v3& p,float drop,float rise) {
        const float h=CHARACTER_HEIGHT*GetScale(), r=CHARACTER_RADIUS*GetScale();
        const auto floor=world()->GetFloor(p+v3{0,0,rise+36.f},r,35.f,nullptr);
        if (!std::isfinite(floor.z) || floor.z < p.z-drop || floor.z > p.z+rise+1.f) return false;
        p.z=floor.z;
        return !world()->CheckSolid(p+v3{0,0,h*.5f+3},r,h*.5f-3,RCW_CYLINDER);
    }
    bool step(v3& at, v3 delta) {
        auto next=at+delta;
        if(LG::round.phase!=LG::Free && !LG::inBounds(next.x,next.y))return false;
        if(!stand(next,48,38)) return false;
        if(LG::round.phase!=LG::Free && fabsf(next.z-LG::floorZ)>10.f)return false;
        auto a=at, b=next;
        a.z=b.z=std::max(a.z,b.z)+GetScale()*100;
        auto q=b;
        if(world()->CheckWall(a,q,34*GetScale(),52*GetScale(),RCW_CYLINDER)) return false;
        const auto diff=next-player->GetPosition();
        if(MagnitudeSq(diff)<130.f*130.f){
            // Preserve classic blocking. New modes can retreat if the player walked into them.
            if(walk.mode==Footwork::Original || MagnitudeSq(diff)<=MagnitudeSq(at-player->GetPosition()))return false;
        }
        at=next;
        return true;
    }
    // Probe short, walkable paths. Prefer strafing and stay near the player.
    void choose() {
        auto offset=player->GetPosition()-GetPosition(); offset.z=0;
        const float dist=Magnitude(offset);
        const auto axis=dist>1 ? offset/dist : v3{1,0,0};
        const auto side=CrossProduct(axis,v3{0,0,1});
        float best=-1e9f;
        for(int i=0;i<12;i++){
            const float a=sample(-3.142f,3.142f);
            auto dir=axis*cosf(a)+side*sinf(a);
            auto p=GetPosition();
            int steps=0;
            while(steps<7 && step(p,dir*37.f)) ++steps;
            if(!steps) continue;
            const auto toward=DotProduct(axis,dir);
            float score=steps*25+sample(0,100)+toward*(dist>980?215:dist<440?-190:0)
                -fabsf(toward)*90-DotProduct(course,dir)*60;
            if(score>best){course=dir;best=score;}
        }
        courseAxis=axis;
        remaining=sample(.45f,1.35f);
    }
    bool clearance(v3 base,float height) {
        if(height<=0)return true;
        float h=CHARACTER_HEIGHT*GetScale()+height;
        return !world()->CheckSolid(base+v3{0,0,h*.5f+3},CHARACTER_RADIUS*GetScale(),h*.5f-3,RCW_CYLINDER);
    }
    void moveBot(float dt,bool visible){
        walk.rotate(dt);
        auto& s=walk.s;
        auto p=GetPosition();p.z-=s.lift;
        const auto start=p;
        const float cap=400*pace;
        v3 desired=walk.wish(dt,player->GetPosition()-p,visible)*cap;
        if(walk.mode==Footwork::Advanced){
            if(!s.lift && (s.jump-=dt)<=0){
                s.jump=walk.draw(.85f,2.08f);
                if(clearance(p,104)){s.vertical=600;++s.jumps;}
            }
            if(s.lift>0){
                auto change=desired-s.velocity;
                float length=Magnitude(change);
                if(length>2800*dt)desired=s.velocity+change*(2800*dt/length);
                if(Magnitude(desired)>cap)desired=Normalized(desired)*cap;
            }
            if(s.lift>0 || s.vertical>0){
                float next=std::max(0.f,s.lift+dt*(s.vertical-900*dt));
                s.vertical-=1800*dt;
                if(next>s.lift && !clearance(p,next))s.vertical=0;
                else s.lift=next;
                if(!s.lift)s.vertical=0;
            }
        }
        float speed=Magnitude(desired);
        if(speed>.01f){
            v3 dir=desired/speed;
            auto safe=[&](v3& at,v3 delta){
                v3 next=at;
                if(!step(next,delta) || !clearance(next,s.lift))return false;
                at=next;
                return true;
            };
            // Probe ahead before committing, including narrow ledges and stairs.
            float stride=std::clamp(speed*.05f,12.f,32.f);
            auto clearSteps=[&](v3 heading){
                v3 probe=p;
                int n=0;
                while(n<3 && safe(probe,heading*stride))++n;
                return n;
            };
            if((s.avoidTime-=dt)>0)dir=s.avoid;
            if(clearSteps(dir)<2){
                walk.endFlank();
                float best=-100;
                v3 chosen=dir;
                auto radial=player->GetPosition()-p;radial.z=0;
                radial=MagnitudeSq(radial)>1?Normalized(radial):dir;
                const auto tangent=CrossProduct(radial,v3{0,0,1});
                for(float a:{0.f,.65f,-.65f,1.3f,-1.3f,1.95f,-1.95f,2.6f,-2.6f,3.14159f}){
                    v3 alt=dir*cosf(a)+CrossProduct(dir,v3{0,0,1})*sinf(a);
                    int n=clearSteps(alt);if(!n)continue;
                    float score=n*3+DotProduct(alt,dir)+fabsf(DotProduct(alt,tangent))-
                        DotProduct(alt,radial)*(s.escape?2.f:0.f);
                    if(score>best){best=score;chosen=alt;}
                }
                dir=chosen;
                if(DotProduct(dir,tangent)*s.side<-.2f)walk.reverse();
                s.avoid=dir;s.avoidTime=.17f;
            }
            for(float travel=dt*speed;travel>.001f;){
                float part=std::min(travel,18.f);
                if(!safe(p,dir*part)){s.avoidTime=0;s.stepTime=s.left=0;break;}
                travel-=part;
            }
        }
        v3 diff=p-start;diff.z=0;
        float length=Magnitude(diff);
        s.left-=length;
        s.velocity=dt>0?diff/dt:v3{0,0,0};
        p.z+=s.lift;SetPosition(p);
        SetVelocity(s.velocity+v3{0,0,s.vertical});
    }
public:
    Footwork walk;
    enum class Aim { Off, Body, Head };
    Aim aim=Aim::Off;
    void changeMode(int id){
        auto p=GetPosition();p.z-=walk.s.lift;SetPosition(p);
        walk.select(Footwork::Mode(id));
        remaining=0;unseen=0;SetVelocity(0,0,0);
    }
    bool enabled=false, custom=false;
    float pace=1;
    int hits=0;
    Target() {m_pModule_Movable->Active=false;}
    bool summon(){
        const auto base=player->GetPosition();
        auto f=player->GetDirection(); f.z=0;
        f=MagnitudeSq(f)>.01f?Normalized(f):v3{1,0,0};
        auto side=CrossProduct(f,v3{0,0,1});
        for(float angle:{0.f,.36f,-.36f,.72f,-.72f,1.4f,-1.4f,2.4f,-2.4f,3.14f}){
            const auto dir=f*cosf(angle)+side*sinf(angle);
            for(float range:{750.f,550.f,400.f,270.f,960.f}){
                auto p=base+dir*range;
                if(LG::round.phase!=LG::Free && !LG::inBounds(p.x,p.y))continue;
                if(!stand(p,380,155) || (LG::round.phase!=LG::Free && fabsf(p.z-LG::floorZ)>10.f) || !line(base+v3{0,0,125},p+v3{0,0,100*GetScale()})) continue;
                SetPosition(p);courseAxis=-dir;SetDirection(courseAxis);SetVisible(true);enabled=true;
                walk.restart();remaining=.45f;unseen=0;retry=0;course=side*(sample(-1,1)>0?1.f:-1.f);
                return true;
            }
        }
        return false;
    }
    void hide(){aim=Aim::Off;retry=0;enabled=false;SetVisible(false);SetVelocity(0,0,0);}
    void spawn(){
        if(!summon()){hide();retry=1;}
    }
    bool IsCollideable() override {return enabled;}
    bool IsAttackable() override {return enabled;}
    void OnKnockback(const rvector&,float) override {}
    void OnDamaged(ZObject* who,rvector,ZDAMAGETYPE type,MMatchWeaponType,float damage,float,int) override {
        if(!enabled || who!=player) return;
        const bool extend=laser && PracticeFX::beam.active && PracticeFX::beam.contactTime>0 &&
            (type==ZD_BULLET || type==ZD_BULLET_HEADSHOT);
        if(!extend)++hits;
        if(type==ZD_MELEE || type==ZD_KATANA_SPLASH)
            PracticeFX::emit(GetPosition()+v3{0,0,110*GetScale()},true,false);
        // The immortal target reports incoming damage without modifying HP or AP.
        if(damage>0 && std::isfinite(damage))
            EM_ASM({ if(window['practiceDamage']) window['practiceDamage']($0, $1, $2); },
                damage, int(type==ZD_BULLET_HEADSHOT), int(extend));
    }
    bool GetHistory(v3* p,v3* d,float,v3* cam=nullptr) override {
        if(p)*p=GetPosition();
        if(d)*d=m_Direction;
        if(cam)*cam=m_Direction;
        return enabled;
    }
    ZOBJECTHITTEST HitTest(const v3& from,const v3& to,float,v3* out) override {
        if(!enabled)return ZOH_NONE;
        return Practice::hit(GetPosition(),GetScale(),from,to,out);
    }
    void OnUpdate(float dt) override {
        if (!player) return;
        if(!enabled){
            // A high spawn or a narrow ledge can leave no free floor nearby.
            if(retry>0 && (retry-=dt)<=0) spawn();
            return;
        }
        UpdateTimeOffset(g_pGame->GetTime(),g_pGame->GetTime());
        if(LG::round.phase!=LG::Free && LG::round.phase!=LG::Live){
            SetVelocity(0,0,0);facePlayer();ZCharacter::OnUpdate(dt);return;
        }
        dt=std::clamp(dt,0.f,.08f);
        const auto pos=GetPosition();
        const auto eye=player->GetPosition()+v3{0,0,130};
        const bool visible=pace>0 && line(eye,pos+v3{0,0,110*GetScale()});
        if(pace>0 && (Magnitude(pos-eye)>2000 || !visible))unseen+=dt;
        else unseen=0;
        if(unseen>4 && LG::round.phase==LG::Free){unseen=0;summon();return;}
        if(walk.mode!=Footwork::Original && pace>0){
            moveBot(dt,visible);
        }else if(pace>0){
            v3 p=pos;
            remaining-=dt;
            if(remaining<=0)choose();
            // Keep the chosen wander angle relative to the moving player.
            const auto axis=towardPlayer();
            const auto up=v3{0,0,1};
            const auto direction=axis*DotProduct(course,courseAxis)
                +CrossProduct(axis,up)*DotProduct(course,CrossProduct(courseAxis,up));
            float travel=dt*400.f*pace;
            while(travel>.001f){
                float stride=std::min(travel,18.f);
                if(!step(p,direction*stride)){remaining=0;break;}
                travel-=stride;
            }
            SetPosition(p);
            SetVelocity(MagnitudeSq(p-pos)>.001f?direction*(400.f*pace):v3{0,0,0});
        }else{
            SetVelocity(0,0,0);
        }
        facePlayer();
        ZCharacter::OnUpdate(dt);
    }
};
static Target* bot(){return static_cast<Target*>(target);}

// Only the locally spawned practice target can own a lock. Let cover break
// tracking without losing the selected mode when the bot comes back into view.
bool aimPoint(const v3& eye, v3& point){
    auto* b=bot();
    if(!b || !b->enabled || b->aim==Target::Aim::Off)return false;
    const float height=b->aim==Target::Aim::Head ?
        (Capsule::Head+Capsule::Height)*.5f : (Capsule::Legs+Capsule::Head)*.5f;
    point=b->GetPosition()+v3{0,0,height*b->GetScale()};
    auto end=point;
    return !g_pGame->GetWorld()->GetBsp()->CheckWall(eye,end,1.f,0.f,RCW_SPHERE);
}
// Only requested while there are visible numbers. Project with the current
// camera and normalize against the render size, independent of CSS scaling.
extern "C" EMSCRIPTEN_KEEPALIVE void PracticeDamageAnchor(){
    if(!g_pGame || !target || !bot()->enabled) return;
    // At close range the head can be above the viewport. Anchor to the
    // top edge if a lower part of the target is still visible.
    for(float height : {180.f, 95.f, 10.f}){
        auto point=RGetTransformCoord(target->GetPosition()+v3{0,0,height*target->GetScale()});
        if(!(point.z>=0 && point.z<=1)) continue;
        float x=point.x/RGetScreenWidth(), y=point.y/RGetScreenHeight();
        if(x>=0 && x<=1 && y>=0 && y<=1){
            EM_ASM({ if(window['practiceAnchor']) window['practiceAnchor']($0, $1); },
                x, height==180.f ? y : 0.f);
            break;
        }
    }
}
static void start(const char* map){
    LG::round={};
    PracticeFX::shots={};
    PracticeFX::beam={};
    player=g_pGame->m_pMyCharacter;target=nullptr;unlimited=false;spread=true;laser=false;speed=1;
    if(!player || _stricmp(map,"Thunderstruck")!=0)return;
    auto* t=new Target;
    target=t;
    t->SetUID(MUID(0,0x71B07));t->SetTeamID(MMT_ALL);
    t->custom=ZGetMeshMgr()->AddXml("Model/woman/practice.xml","local_target",true)>=0;
    if(auto* mesh=ZGetMeshMgr()->Get("local_target"))mesh->ReloadAnimation();
    MTD_CharInfo data{};
    strcpy_safe(data.szName,"fx");
    data.nSex=MMS_FEMALE;data.nLevel=1;data.nHP=100;
    data.nEquipedItemDesc[MMCIP_MELEE]=2;
    t->Create(data);
    t->GetVisualMesh()->SelectWeaponMotion(eq_wd_katana);
    t->Revival();
    t->m_pModule_Movable->Active=false;
    g_pGame->m_CharacterManager.Add(t);
    t->spawn();
}
extern "C" EMSCRIPTEN_KEEPALIVE void WasmShowHitbox(int on){
    Capsule::visible=on!=0;
}
extern "C" EMSCRIPTEN_KEEPALIVE int PracticeSet(int key,float value){
    if(!g_pGame || !player || player!=g_pGame->m_pMyCharacter || !std::isfinite(value))return 0;
    if(LG::round.phase!=LG::Free)return 0;
    auto* b=bot();
    switch(key){
    case 1:player->SetScale(std::clamp(value,.5f,2.f));break;
    case 2:speed=std::clamp(value,.25f,3.f);break;
    case 3:{
        unlimited=value!=0;
        if(unlimited) for(auto slot:{MMCIP_PRIMARY,MMCIP_SECONDARY}){
            auto* item=player->GetItems()->GetItem(slot);
            if(!item || !item->GetDesc())continue;
            item->SetBulletAMagazine(item->GetDesc()->m_nMagazine);
            g_pGame->GetDataChecker()->RenewCheck((BYTE*)item->GetAMagazinePointer(),sizeof(int));
        }
        break;
    }
    case 4:if(!b)return -1;if(!value)b->hide();else if(!b->summon())return -2;break;
    case 5:if(!b)return -1;b->SetScale(std::clamp(value,.5f,2.f));break;
    case 6:if(!b)return -1;b->pace=std::clamp(value,0.f,3.f);break;
    case 9:
        if(!b)return -1;
        if(value<0 || value>Footwork::Hybrid || value!=int(value))return 0;
        b->changeMode(int(value));break;
    case 10:if(!b)return -1;b->walk.delay=std::clamp(value,80.f,600.f);b->walk.s.queue.clear();break;
    case 11:if(!b)return -1;b->walk.distance=std::clamp(value,6.f,14.f);b->walk.s.phaseTime=0;break;
    case 12:if(!b)return -1;b->walk.randomness=std::clamp(value,0.f,100.f);break;
    case 25:
        if(value!=0 && value!=1)return 0;
        if(laser!=(value!=0))PracticeFX::beam={};
        laser=value!=0;
        break;
    case 24:
        if(value!=0 && value!=1)return 0;
        spread=value!=0;break;
    case 23:
        if(!b)return -1;
        if(value!=0 && value!=1 && value!=2)return 0;
        if(value!=0 && !b->enabled)return -3;
        b->aim=Target::Aim(int(value));break;
    default:return 0;
    }
    return 1;
}
namespace LG {
static const v3 spawn{(x0+x1)*.5f,y0+315.f,floorZ};
static const v3 opponent{(x0+x1)*.5f,y1-315.f,floorZ};

void update(){
    if(!player || !target)return;
    const bool waiting=round.phase==Ready || round.phase==Countdown;
    if(round.phase==Countdown && emscripten_get_now()>=round.start)round.phase=Live;
    auto p=player->GetPosition(),v=player->GetVelocity();
    if(waiting || p.z<floorZ-60.f){
        p=spawn;v={0,0,0};
    } else {
        if(p.x<x0 || p.x>x1){p.x=std::clamp(p.x,x0,x1);v.x=0;}
        if(p.y<y0 || p.y>y1){p.y=std::clamp(p.y,y0,y1);v.y=0;}
        if(round.phase==Result)v={0,0,0};
    }
    player->SetPosition(p);
    player->SetVelocity(v);
}
}
extern "C" EMSCRIPTEN_KEEPALIVE int LGStart(int begin){
    if(!g_pGame || !player || !target || !ZGetCamera() || player!=g_pGame->m_pMyCharacter)return 0;
    auto* b=bot();
    LG::round={};
    player->SetScale(1);speed=1;
    player->ChangeWeapon(MMCIP_PRIMARY);
    PracticeSet(3,1);
    laser=true;PracticeFX::beam={};
    player->SetPosition(LG::spawn);player->SetVelocity(0,0,0);
    player->SetDirection(v3{0,1,0});player->SetTargetDir(v3{0,1,0});
    ZGetCamera()->SetDirection(Normalized(v3{0,1,-.04f}));
    b->aim=Target::Aim::Off;b->pace=1;b->SetScale(1);
    b->walk.distance=10;b->walk.delay=180;b->walk.randomness=85;
    b->changeMode(Footwork::Nacl);
    b->SetPosition(LG::opponent);b->SetDirection(v3{0,-1,0});
    b->SetTargetDir(v3{0,-1,0});b->SetVisible(true);b->enabled=true;b->hits=0;
    LG::round.phase=LG::Ready;
    if(begin)LG::round.begin();
    return 1;
}
extern "C" EMSCRIPTEN_KEEPALIVE double PracticeGet(int key){
    if(!g_pGame || !player || player!=g_pGame->m_pMyCharacter)return -1;
    auto* b=bot();
    switch(key){
    case 30:return int(LG::round.phase);
    case 31:return LG::round.remaining();
    case 32:return LG::round.contact;
    case 33:return LG::round.firing;
    case 1:return player->GetScale();
    case 2:return speed;
    case 3:return unlimited;
    case 24:return spread;
    case 25:return laser;
    case 28:{
        auto* gun=player->GetItems()->GetSelectedWeapon();
        return gun?gun->GetBulletAMagazine():-1;
    }
    case 26:return b?b->GetDirection().x:0;
    case 27:return b?b->GetDirection().y:0;
    case 4:return b?int(b->enabled):-1;
    case 5:return b?b->GetScale():0;
    case 6:return b?b->pace:0;
    case 7:return b?b->hits:0;
    case 8:return b && b->custom;
    case 9:return b?int(b->walk.selected):-1;
    case 22:return b?int(b->walk.mode):-1;
    case 23:return b?int(b->aim):-1;
    case 10:return b?b->walk.delay:-1;
    case 11:return b?b->walk.distance:-1;
    case 12:return b?b->walk.randomness:-1;
    case 13:return player->GetPosition().x;
    case 14:return player->GetPosition().y;
    case 15:return player->GetPosition().z;
    case 16:return b?b->GetPosition().x:0;
    case 17:return b?b->GetPosition().y:0;
    case 18:return b?b->GetPosition().z:0;
    case 19:return b?b->walk.s.lift:0;
    case 20:return b?b->walk.s.reactions:0;
    case 21:return b?b->walk.s.turns:0;
    default:return -1;
    }
}
}
#endif

void CreateTestGame(const char *mapname, int nDummyCharacterCount, bool bShot, bool bAITest, int nParam1)
{
	ZApplication::GetStageInterface()->SetMapName(mapname);
	ZGetGameClient()->GetMatchStageSetting()->SetMapName(mapname);
	ZGetGameInterface()->SetState(GUNZ_GAME);

	if(!g_pGame) return;

	g_pGame->SetReadyState(ZGAME_READYSTATE_RUN);

	g_pGame->GetMatch()->SetRoundState(MMATCH_ROUNDSTATE_PLAY);

	MTD_CharInfo info{};
	strcpy_safe(info.szName, "Dogs");
	info.szClanName[0]=0;
	info.nSex = MMS_FEMALE;
	info.nHP = 100;
	info.nAP = 100;
	info.nLevel = 0;

	std::fill(std::begin(info.nEquipedItemDesc), std::end(info.nEquipedItemDesc), 0);

	//info.nEquipedItemDesc[MMCIP_MELEE] = 1;		// 구식단검
	info.nEquipedItemDesc[MMCIP_MELEE] = 2;		// 구식장검
	//	info.nEquipedItemDesc[MMCIP_MELEE] = 31;		// 용월랑
	//	info.nEquipedItemDesc[MMCIP_PRIMARY] = 5018;
	//	info.nEquipedItemDesc[MMCIP_PRIMARY] = 4514;	// 자우르스 B x2
	info.nEquipedItemDesc[MMCIP_PRIMARY] = 7006;	// LX 44
	info.nEquipedItemDesc[MMCIP_PRIMARY] = 6001;// 9003;	// 월콤 L1 mk. II
	//	info.nEquipedItemDesc[MMCIP_SECONDARY] = 6001;	// 샷건
	info.nEquipedItemDesc[MMCIP_SECONDARY] = 8003;	// 머신건
	info.nEquipedItemDesc[MMCIP_CUSTOM1] = 30003;
	info.nEquipedItemDesc[MMCIP_CUSTOM2] = 30103;

	ZGetGameClient()->GetMatchStageSetting()->SetNetcode(NetcodeType::P2PLead);

	g_pGame->CreateMyCharacter(info);
	g_pGame->m_pMyCharacter->Revival();

	v3 pos{ 0, 0, 1000 }, dir{ 0, 1, 0 };

	auto* pSpawnData = ZGetGame()->GetMapDesc()->GetSpawnManager()->GetSoloRandomData();
	if (pSpawnData)
	{
		pos = pSpawnData->m_Pos;
		dir = pSpawnData->m_Dir;
	}

	g_pGame->m_pMyCharacter->SetPosition(pos);
	g_pGame->m_pMyCharacter->SetDirection(dir);
#ifdef __EMSCRIPTEN__
    Practice::start(mapname);
#endif

#ifndef _PUBLISH

	const int ids[] = { 2 };
 	g_pGame->m_pMyCharacter->AddModule<ZModule_Skills>()->Init(1, ids);

	if (nDummyCharacterCount != 0)
	{
		for (int i = 0; i < nDummyCharacterCount; i++)
		{

			ZCharacter *pChar= new ZDummyCharacter();
			pChar->SetUID(MUID(0,i+2));
			if (bShot) 
			{
				((ZDummyCharacter*)(pChar))->SetShotEnable(true);
			}

			g_pGame->m_CharacterManager.Add(pChar);

			rvector ranpos = rvector(RandomNumber(-500.0f, 500.0f), RandomNumber(-500.0f, 500.0f), 0);
			pChar->SetPosition(ranpos);
		}
	}
#endif
}