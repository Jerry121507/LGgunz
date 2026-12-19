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
#include <random>

namespace Practice {
class Target final : public ZCharacter {
    std::mt19937 rng{static_cast<unsigned>(GetGlobalTimeMS())};
    v3 course{1,0,0};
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
        if(!stand(next,48,38)) return false;
        auto a=at, b=next;
        a.z=b.z=std::max(a.z,b.z)+GetScale()*100;
        auto q=b;
        if(world()->CheckWall(a,q,34*GetScale(),52*GetScale(),RCW_CYLINDER)) return false;
        const auto diff=next-player->GetPosition();
        if(MagnitudeSq(diff)<130.f*130.f) return false;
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
        remaining=sample(.45f,1.35f);
    }
public:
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
                if(!stand(p,380,155) || !line(base+v3{0,0,125},p+v3{0,0,100*GetScale()})) continue;
                SetPosition(p);SetDirection(-dir);SetVisible(true);enabled=true;
                remaining=.45f;unseen=0;retry=0;course=side*(sample(-1,1)>0?1.f:-1.f);
                return true;
            }
        }
        return false;
    }
    void hide(){retry=0;enabled=false;SetVisible(false);SetVelocity(0,0,0);}
    void spawn(){
        if(!summon()){hide();retry=1;}
    }
    bool IsCollideable() override {return enabled;}
    bool IsAttackable() override {return enabled;}
    void OnKnockback(const rvector&,float) override {}
    void OnDamaged(ZObject* who,rvector,ZDAMAGETYPE,MMatchWeaponType,float,float,int) override {
        if(enabled && who==player) ++hits;
    }
    bool GetHistory(v3* p,v3* d,float,v3* cam=nullptr) override {
        if(p)*p=GetPosition();
        if(d)*d=m_Direction;
        if(cam)*cam=m_Direction;
        return enabled;
    }
    ZOBJECTHITTEST HitTest(const v3& from,const v3& to,float,v3* out) override {
        if(!enabled)return ZOH_NONE;
        const auto p=GetPosition();const float s=GetScale();
        v3 hit{};
        auto result=PlayerHitTest({0,0,165},{0,0,0},(from-p)/s,(to-p)/s,&hit);
        if(out && result!=ZOH_NONE)*out=p+hit*s;
        return result;
    }
    void OnUpdate(float dt) override {
        if (!player) return;
        if(!enabled){
            // A high spawn or a narrow ledge can leave no free floor nearby.
            if(retry>0 && (retry-=dt)<=0) spawn();
            return;
        }
        UpdateTimeOffset(g_pGame->GetTime(),g_pGame->GetTime());
        dt=std::clamp(dt,0.f,.08f);
        const auto pos=GetPosition();
        const auto eye=player->GetPosition()+v3{0,0,130};
        if(pace>0 && (Magnitude(pos-eye)>2000 || !line(eye,pos+v3{0,0,110*GetScale()})))unseen+=dt;
        else unseen=0;
        if(unseen>4){unseen=0;summon();return;}
        v3 p=pos;
        if(pace>0){
            remaining-=dt;
            if(remaining<=0)choose();
            float travel=dt*400.f*pace;
            while(travel>.001f){
                float stride=std::min(travel,18.f);
                if(!step(p,course*stride)){remaining=0;break;}
                travel-=stride;
            }
        }
        auto diff=p-pos;diff.z=0;
        const bool moving=MagnitudeSq(diff)>.001f;
        if(moving){SetDirection(course);SetPosition(p);}
        SetVelocity(moving?course*(400.f*pace):v3{0,0,0});
        SetAnimationLower(moving?ZC_STATE_LOWER_RUN_FORWARD:ZC_STATE_LOWER_IDLE1);
        ZCharacter::OnUpdate(dt);
    }
};
static Target* bot(){return static_cast<Target*>(target);}
static void start(const char* map){
    player=g_pGame->m_pMyCharacter;target=nullptr;unlimited=false;speed=1;
    if(!player || _stricmp(map,"Thunderstruck")!=0)return;
    auto* t=new Target;
    target=t;
    t->SetUID(MUID(0,0x71B07));t->SetTeamID(MMT_ALL);
    t->custom=ZGetMeshMgr()->AddXml("Model/woman/practice.xml","local_target",true)>=0;
    if(auto* mesh=ZGetMeshMgr()->Get("local_target"))mesh->ReloadAnimation();
    MTD_CharInfo data{};
    strcpy_safe(data.szName,"Practice");
    data.nSex=MMS_FEMALE;data.nLevel=1;data.nHP=100;
    data.nEquipedItemDesc[MMCIP_MELEE]=2;
    t->Create(data);
    t->GetVisualMesh()->SelectWeaponMotion(eq_wd_katana);
    t->Revival();
    t->m_pModule_Movable->Active=false;
    g_pGame->m_CharacterManager.Add(t);
    t->spawn();
}
extern "C" EMSCRIPTEN_KEEPALIVE int PracticeSet(int key,float value){
    if(!g_pGame || !player || player!=g_pGame->m_pMyCharacter || !std::isfinite(value))return 0;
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
    default:return 0;
    }
    return 1;
}
extern "C" EMSCRIPTEN_KEEPALIVE double PracticeGet(int key){
    if(!g_pGame || !player || player!=g_pGame->m_pMyCharacter)return -1;
    auto* b=bot();
    switch(key){
    case 1:return player->GetScale();
    case 2:return speed;
    case 3:return unlimited;
    case 4:return b?int(b->enabled):-1;
    case 5:return b?b->GetScale():0;
    case 6:return b?b->pace:0;
    case 7:return b?b->hits:0;
    case 8:return b && b->custom;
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