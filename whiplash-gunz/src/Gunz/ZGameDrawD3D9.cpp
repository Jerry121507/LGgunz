#include "stdafx.h"
#ifdef __EMSCRIPTEN__
#include "../wasm/MapQuality.h"
#include "../wasm/LocalHands.h"
#include "../wasm/PracticeFX.h"
#include "../wasm/PracticeCapsule.h"
#include "../wasm/Practice.h"
#include <emscripten.h>
#include <array>
#include "ZCamera.h"
#include "ZGlobal.h"
#endif
#include "ZGameDrawD3D9.h"
#include "ShaderGlobals.h"
#include "RealSpace2.h"
#include "Config.h"
#include "ZGame.h"
#include "ZMyCharacter.h"
#include "ZConfiguration.h"
#include "RDynamicLight.h"
#include "ZGameClient.h"
#include "ZWorldItem.h"
#include "RLenzFlare.h"
#include "ZEffectFlashBang.h"
#include "ZStencilLight.h"
#include "RGMain.h"
#include "Portal.h"
#include <fstream>
#include "defer.h"
#include "RUtil.h"
#include "RS2.h"
#include "Renderer.inl"
#include "RBspObject.h"
#include "Monochrome.h"
#include "ShaderUtil.h"

using namespace RealSpace2;

ZGameDrawD3D9::ZGameDrawD3D9(ZGame& Game) : Game(Game) {}

static void SetProjection()
{
#ifdef PORTAL
	if (g_pPortal->ForcingProjection())
		return;
#endif
	
	RSetProjection(GetFOV(), DEFAULT_NEAR_Z, g_fFarZ);
}

#ifdef __EMSCRIPTEN__
namespace Practice::Capsule {
// Join the two hemispheres at their equators with a straight wall. Draw
// just the camera-facing surface so alpha never doubles at the seams.
static void drawOne(ZCharacter* actor,bool self) {
    if(!actor || actor->IsDead() || !actor->IsVisible() || actor->IsAdminHide())return;
    const auto foot=actor->GetPosition(),eye=RCameraPosition-foot;
    const float scale=actor->GetScale();
    if(contains(eye,scale))return;
    constexpr int sides=48, rings=12;
    struct Point {v3 p; DWORD color;};
    static Point mesh[sides*(2*rings+1)*6];
    Point row[2][sides];
    int count=0;
    auto triangle=[&](Point a,Point b,Point c){
        const auto n=CrossProduct(b.p-a.p,c.p-a.p);
        if(DotProduct(n,RCameraPosition-a.p)<=0)return;
        mesh[count++]=a;mesh[count++]=b;mesh[count++]=c;
    };
    static const auto circle=[]{
        std::array<v3,sides> result;
        for(int i=0;i<sides;++i){
            const float a=2.f*PI_FLOAT*i/sides;
            result[i]=v3{cosf(a),sinf(a),0};
        }
        return result;
    }();
    for(int j=0;j<=2*rings+1;++j){
        const bool bottom=j<=rings;
        const int latitude=bottom ? j-rings : j-rings-1;
        const float angle=latitude*(.5f*PI_FLOAT/rings);
        const float width=std::abs(latitude)==rings ? 0.f : cosf(angle);
        const v3 vertical{0,0,sinf(angle)};
        const v3 center=foot+v3{0,0,(bottom?Lower:Upper)*scale};
        auto& current=row[j%2];
        for(int i=0;i<sides;++i){
            const v3 normal=circle[i]*width+vertical;
            const v3 pos=center+normal*(Radius*scale);
            const auto view=RCameraPosition-pos;
            const float rim=1.f-std::clamp(DotProduct(normal,view)/std::max(1.f,Magnitude(view)),0.f,1.f);
            const int alpha=68+int(103*rim*rim);
            current[i]={pos,(DWORD(self ? alpha*2/3 : alpha)<<24)|0x00e3f7ffu};
        }
        if(!j)continue;
        const auto& prev=row[(j-1)%2];
        for(int i=0;i<sides;++i){
            const int next=(i+1)%sides;
            if(j>1)triangle(prev[i],prev[next],current[i]);
            if(j<2*rings+1)triangle(current[i],prev[next],current[next]);
        }
    }
    if(count)RGetDevice()->DrawPrimitiveUP(D3DPT_TRIANGLELIST,count/3,mesh,sizeof(Point));
}
static void draw(ZGame& game) {
    if(!visible || !player || game.m_pMyCharacter!=player)return;
    auto* dev=RGetDevice();
    struct State { D3DRENDERSTATETYPE key; DWORD value,previous; };
    State states[]={{D3DRS_ZENABLE,TRUE},{D3DRS_ZWRITEENABLE,FALSE},
        {D3DRS_ALPHABLENDENABLE,TRUE},{D3DRS_ALPHATESTENABLE,FALSE},
        {D3DRS_SRCBLEND,D3DBLEND_SRCALPHA},{D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA},
        {D3DRS_CULLMODE,D3DCULL_NONE}};
    for(auto& s:states){
        dev->GetRenderState(s.key,&s.previous);
        dev->SetRenderState(s.key,s.value);
    }
    const auto world=RGetTransform(D3DTS_WORLD);
    RSetTransform(D3DTS_WORLD,GetIdentityMatrix());
    dev->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE);
    drawOne(target,false);
    if(ZGetCamera() && !ZGetCamera()->IsFirstPerson())drawOne(player,true);
    dev->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_TEX1);
    RSetTransform(D3DTS_WORLD,world);
    for(auto& s:states)dev->SetRenderState(s.key,s.previous);
}
}

namespace PracticeFX {
static bool hasMuzzle=false;
static v3 muzzle;
static void captureMuzzle(RVisualMesh* body) {
    v3 pos;
    if(!body->GetWeaponDummyPos(weapon_dummy_muzzle_flash,&pos,false))return;
    if(DotProduct(pos-RCameraPosition,RCameraDirection)<2.f)return;
    muzzle=RGetTransformCoord(pos);
    muzzle.x/=RGetScreenWidth();muzzle.y/=RGetScreenHeight();
    hasMuzzle=std::isfinite(muzzle.x) && std::isfinite(muzzle.y) && muzzle.z>=0 && muzzle.z<=1;
}
static void draw(ZGame& game){
    // Keep an up-to-date origin even between shots so the input handler
    // can light the beam immediately. World contact never moves the reticle.
    auto* player=game.m_pMyCharacter;
    if(Practice::laser && player && player==Practice::player && hasMuzzle){
        auto* gun=player->GetItems()->GetSelectedWeapon();
        auto* desc=gun?gun->GetDesc():nullptr;
        const auto slot=player->GetItems()->GetSelectedWeaponParts();
        const bool ready=desc && desc->m_nType==MMIT_RANGE && desc->m_nWeaponType!=MWT_ROCKET &&
            (slot==MMCIP_PRIMARY || slot==MMCIP_SECONDARY) &&
            (desc->m_nWeaponType!=MWT_SNIFER || player->m_bSniferMode) &&
            !player->IsDead() && player->GetStateUpper()!=ZC_STATE_UPPER_RELOAD &&
            player->GetStateUpper()!=ZC_STATE_UPPER_LOAD &&
            (Practice::unlimited || gun->GetBulletAMagazine()>0 || beam.remaining[slot==MMCIP_PRIMARY?0:1]>0);
        EM_ASM({
            if(window['practiceBeam'])window['practiceBeam']($0,$1,$2,$3);
        },muzzle.x,muzzle.y,int(beam.active),int(ready));
    }
    const auto now=GetGlobalTimeMS();
    for(auto& shot:shots){
        if(!shot.id)continue;
        float age=float(now-shot.birth);
        if(age>=(shot.mist?360.f:68.f)){shot.id=0;continue;}
        bool trace=shot.trace && hasMuzzle && age<68 && !Practice::laser;
        if(!trace && !shot.mist)continue;
        auto delta=shot.point-RCameraPosition;
        const float depth=DotProduct(delta,RCameraDirection);
        if(depth<1)continue;
        auto pixel=RGetTransformCoord(shot.point);
        float x=pixel.x/RGetScreenWidth(),y=pixel.y/RGetScreenHeight();
        if(!(x>-.5f && x<1.5f && y>-.5f && y<1.5f))continue;
        bool mist=shot.mist;
        if(mist && depth>12){
            auto end=shot.point-Normalized(delta)*5.f;
            if(game.GetWorld()->GetBsp()->CheckWall(RCameraPosition,end,1.f,0.f,RCW_SPHERE))mist=false;
        }
        // Project a 72 cm burst with the current world lens, independently of weapon FOV.
        float span=36.f*fabsf(RProjection._22)/depth;
        if(trace || mist)EM_ASM({
            if(window['practiceFX'])window['practiceFX']($0,$1,$2,$3,$4,$5,$6,$7,$8);
        }, shot.id,age,x,y,span,int(mist),int(trace),muzzle.x,muzzle.y);
    }
}
}

// Use the actual player mesh (including runtime part swaps) and weapon bindings.
// A separate projection keeps it clear of walls and independent of world FOV.
static void DrawLocalHands(ZGame& game)
{
    auto* player = game.m_pMyCharacter;
    if (!player || !ZGetCamera() || !ZGetCamera()->IsFirstPerson() ||
        player->IsDead() || !player->IsVisible() || player->IsAdminHide()) return;
    auto* body = player->GetVisualMesh();
    if (!body || !body->m_pMesh) return;
    switch (body->m_SelectWeaponMotionType) {
    case eq_ws_pistol: case eq_wd_pistol: case eq_wd_shotgun: case eq_wd_rifle:
    case eq_wd_rlauncher: case eq_ws_smg: case eq_wd_smg:
        break;
    default: return;
    }
    auto* weapon = body->GetSelectWeaponVMesh();
    if (!weapon || !weapon->m_pMesh) return;

    const auto eye = RCameraPosition, aim = RCameraDirection, up = RCameraUp;
    const auto world = RGetTransform(D3DTS_WORLD);
    const auto oldWeaponWorld = weapon->m_WorldMat;
    const auto& base = body->m_WorldMat;
    const v3 right{base._11,base._12,base._13};
    const v3 forward{-base._31,-base._32,-base._33};
    const v3 vertical{base._21,base._22,base._23};
    const float scale = player->GetScale();
    // The two base rigs shoulder long guns at different angles.
    const bool male = player->GetProperty()->nSex == MMS_MALE;
    const auto offset = male ? vertical*137.f - forward*48.f + right*9.f
                             : vertical*136.f - forward*38.f + right*10.f;
    const auto origin = GetTransPos(base) + offset*scale;
    const auto look = male ? forward - right*0.12f + vertical*0.045f
                           : forward - right*0.023f + vertical*0.008f;
    constexpr float fov = 74.f;
    auto* dev = RGetDevice();
    DWORD depth = TRUE, write = TRUE;
    dev->GetRenderState(D3DRS_ZENABLE, &depth);
    dev->GetRenderState(D3DRS_ZWRITEENABLE, &write);
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.f, 0);
    RSetProjection(FixedFOV(fov * PI_FLOAT / 180.f), 2.f, 1000.f);
    // Frame the original pose first. The hand pass aligns the view to the
    // resolved weapon socket without shifting the projection center.
    RSetCamera(origin, origin + Normalized(look)*100.f, vertical);
    player->Draw_SetLight(player->GetPosition());
    LocalHands::owner = body;
    body->Render(false, false);
    PracticeFX::captureMuzzle(body);
    LocalHands::owner = nullptr;
    dev->SetRenderState(D3DRS_ZENABLE, depth);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, write);
    weapon->SetWorldMatrix(oldWeaponWorld);
    RSetTransform(D3DTS_WORLD, world);
    RCameraPosition = eye;
    RCameraDirection = aim;
    RCameraUp = up;
    RUpdateCamera();
    SetProjection();
}
#endif

static void SetStatesPreDraw(ZGame& Game)
{
	auto profPreDraw = MBeginProfile("ZGame::OnPreDraw");

	SetProjection();

	bool bTrilinear = RIsTrilinear();

	RGetDevice()->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	RGetDevice()->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	RGetDevice()->SetSamplerState(0, D3DSAMP_MIPFILTER, bTrilinear ? D3DTEXF_LINEAR : D3DTEXF_NONE);
	RGetDevice()->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	RGetDevice()->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	RGetDevice()->SetSamplerState(1, D3DSAMP_MIPFILTER, bTrilinear ? D3DTEXF_LINEAR : D3DTEXF_NONE);

	if (Game.m_bShowWireframe) {
		RGetDevice()->SetRenderState(D3DRS_FILLMODE, D3DFILL_WIREFRAME);
		RGetDevice()->SetRenderState(D3DRS_LIGHTING, FALSE);
		Game.GetWorld()->SetFog(false);
	}
	else {
		RGetDevice()->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
		Game.GetWorld()->SetFog(true);
	}

	Game.GetWorld()->GetBsp()->SetWireframeMode(Game.m_bShowWireframe);

	auto Identity = GetIdentityMatrix();
	RSetTransform(D3DTS_WORLD, Identity);
	RGetDevice()->SetRenderState(D3DRS_ALPHABLENDENABLE, false);
	RGetDevice()->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	RGetDevice()->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	RGetDevice()->SetRenderState(D3DRS_ZWRITEENABLE, true);

	RGetDevice()->SetTexture(0, nullptr);
	RGetDevice()->SetTexture(1, nullptr);
	RGetDevice()->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	RGetDevice()->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	RGetDevice()->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
	RGetDevice()->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
	RGetDevice()->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
	RGetDevice()->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RGetDevice()->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RGetDevice()->SetFVF(D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1);

	RGetDevice()->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
	RGetDevice()->SetRenderState(D3DRS_NORMALIZENORMALS, TRUE);

	if (Game.m_pMyCharacter && ZGetConfiguration()->GetVideo()->bDynamicLight)
	{
		auto pos = Game.m_pMyCharacter->GetPosition();
		RGetDynamicLightManager()->SetPosition(pos);
	}

	MEndProfile(profPreDraw);
}

#define PROFILE_IMPL(expr, name) [&]{ auto name = MBeginProfile(#expr); { expr; } MEndProfile(name); }()
#define PROFILE(expr) PROFILE_IMPL(expr, TOKENIZE(prof, __COUNTER__))

void ZGameDrawD3D9::DrawScene()
{
	auto profZGameDraw = MBeginProfile("ZGame::Draw");

	// Draw portals. This must happen before the rest of the draw
	// so that there are no depth values overriding the render
	// of the world from the portals' perspectives.
#ifdef PORTAL
	g_pPortal->PreDraw();
#endif

	GetRGMain().OnPreDrawGame();

	SetStatesPreDraw(Game);

	GetRenderer().PostProcess.Begin();

	{
		// Save the world matrix because, apparently, something in this block mutates it.
		rmatrix OrigWorld = RGetTransform(D3DTS_WORLD);

		// Draw the world, i.e. the
		// - Skybox
		// - Static parts of the map
		// - Emblem flags (e.g. the red flags from Mansion).
		PROFILE(Game.GetWorld()->Draw());

		if (Game.GetMapDesc())
			Game.GetMapDesc()->DrawMapDesc();

		if (Game.GetMatch()->GetRoundState() != MMATCH_ROUNDSTATE_PREPARE)
		{
			// Draw all ZObjects, such as players and quest monsters.
			PROFILE(Game.m_ObjectManager.Draw());
			IF_DEBUG(Game.m_render_poly_cnt = RealSpace2::g_poly_render_cnt;);
		}

		RSetTransform(D3DTS_WORLD, OrigWorld);
	}

	// Draw world items, such as medkits on the ground and HP, AP, and ammo spawns.
	// This pass draws world items that are below water, since we haven't rendered it yet.
	ZGetWorldItemManager()->Draw(0, Game.GetWorld()->GetWaterHeight(), Game.GetWorld()->IsWaterMap());

	// Draw "weapons," such as grenades and medkits in flight.
	PROFILE(Game.m_WeaponManager.Render());
	// Draw map objects. Not sure what an example of these would be?
	{
#ifdef __EMSCRIPTEN__
		LocalMap::Pass scenery;
#endif
		PROFILE(Game.GetWorld()->GetBsp()->DrawObjects());
		PROFILE(Game.GetWorld()->GetWaters()->Render());
	}

	// Draw effects
	// TODO: Remove whatever code is using the time.
	if (Game.GetMatch()->GetRoundState() != MMATCH_ROUNDSTATE_PREPARE)
		PROFILE(ZGetEffectManager()->Draw(GetGlobalTimeMS()));

	// Draw world items above water.
	PROFILE(ZGetWorldItemManager()->Draw(1, Game.GetWorld()->GetWaterHeight(), Game.GetWorld()->IsWaterMap()));

	// Draw particles
	PROFILE(RGetParticleSystem()->Draw());

	// Draw lens flare from the sun.
	if (RReadyLenzFlare())
		PROFILE(RGetLenzFlare()->Render(RCameraPosition, Game.GetWorld()->GetBsp()));

	PROFILE(GetRGMain().OnDrawGame());

	SetProjection();
	RSetFog(FALSE);

#ifdef __EMSCRIPTEN__
	if (Game.GetMatch()->GetRoundState() != MMATCH_ROUNDSTATE_PREPARE)
    {
        Practice::Capsule::draw(Game);
        PracticeFX::hasMuzzle=false;
        const bool centeredOrigin = LocalHands::centered && ZGetCamera() &&
            (!ZGetCamera()->IsFirstPerson() || LocalHands::hideModel);
        if(centeredOrigin){
            PracticeFX::muzzle={.5f,1.f,0.f};
            PracticeFX::hasMuzzle=true;
        }else DrawLocalHands(Game);
        if(!centeredOrigin && Practice::laser && Practice::player && !Practice::player->IsDead() &&
           ZGetCamera() && !ZGetCamera()->IsFirstPerson()){
            if(auto* body=Practice::player->GetVisualMesh())PracticeFX::captureMuzzle(body);
        }
        PracticeFX::draw(Game);
    }
#endif

	// Draw the blinding effect of flashbangs
	if (IsActivatedFlashBangEffect())
		PROFILE(ShowFlashBangEffect());

	// Draw dynamic lighting
	if (Z_VIDEO_DYNAMICLIGHT)
		PROFILE(ZGetStencilLight()->Render());

	PROFILE(Game.GetMatch()->OnDrawGameMessage());

	PROFILE(g_pPortal->PostDraw());

	GetRenderer().PostProcess.End();

	MEndProfile(profZGameDraw);
}
#undef PROFILE

void ZGameDrawD3D9::Draw()
{
	// Don't render if the device is lost
	if (RIsReadyToRender() == R_NOTREADY)
		return;

	DrawScene();
}