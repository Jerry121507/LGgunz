#include "stdafx.h"
#include "ZGame.h"
#include "ZCamera.h"
#include "RealSpace2.h"
#include "RBspObject.h"
#include "ZApplication.h"
#include "ZObserver.h"
#include "ZMatch.h"
#include "ZGameClient.h"
#include "ZMyCharacter.h"
#include "ZCharacter.h"
#include "Config.h"
#include "ZMyInfo.h"
#include "ZGameConst.h"
#include "ZInput.h"
#include "ZConfiguration.h"
#include "RGMain.h"
#ifdef __EMSCRIPTEN__
#include "../wasm/Practice.h"
#endif

#define CAMERA_TRACKSPEED			0.2f
#define CAMERA_WALL_TRACKSPEED		0.7f

ZCamera::ZCamera() : m_fAngleX(CAMERA_DEFAULT_ANGLEX), m_fAngleZ(CAMERA_DEFAULT_ANGLEZ),
m_fDist(CAMERA_DEFAULT_DISTANCE), m_fCurrentDist(CAMERA_DEFAULT_DISTANCE),
m_bShocked(false),
m_Position(0, 0, 0),
m_bAutoAiming(false),
m_nLookMode(ZCAMERA_DEFAULT)
{}

rvector ZCamera::GetCurrentDir()
{
	return rvector(cosf(m_fAngleZ)*sinf(m_fAngleX),
		sinf(m_fAngleZ)*sinf(m_fAngleX),
		cosf(m_fAngleX));
}

v3 ZCamera::GetTargetOffset(const v3& Dir, float Scale)
{
	v3 right;
	CrossProduct(&right, v3{ 0, 0, 1 }, Dir);

	// Height of the camera
	v3 Offset{ 0, 0, 170 };

	// Move to the right, so that we're looking over the player's right shoulder
	Offset += 30.f * right;

	if (Scale != 1)
		Offset *= Scale;

	return Offset;
};

void ZCamera::Update(float fElapsed)
{
	m_EyeViewActive = false;
	if (!g_pGame)
	{
		assert(false);
		return;
	}

	if (isnan(m_fAngleX) || isnan(m_fAngleZ))
	{
		DMLog("Camera angle is NaN!\n");
		m_fAngleX = CAMERA_DEFAULT_ANGLEX;
		m_fAngleZ = CAMERA_DEFAULT_ANGLEZ;
	}

	ZCombatInterface*	pCombatInterface = ZGetGameInterface()->GetCombatInterface();
	ZCharacter*			pTargetCharacter = g_pGame->m_pMyCharacter;
	if (TargetCharacterOverride)
	{
		pTargetCharacter = TargetCharacterOverride;
	}

	if (!pTargetCharacter) return;
	v3 PlayerPosition{ pTargetCharacter->m_Position };
	v3 PlayerDirection{ pTargetCharacter->CameraDir };
	bool Observing = false;

	auto&& Observer = *pCombatInterface->GetObserver();
	
	if (TargetCharacterOverride)
	{
		Observing = true;
		pTargetCharacter->GetHistory(&PlayerPosition, nullptr,
			g_pGame->GetTime(), &PlayerDirection);
	}
	else if (pCombatInterface->GetObserver()->IsVisible())
	{
		auto&& ObserverTarget = Observer.GetTargetCharacter();
		if (ObserverTarget)
		{
			pTargetCharacter = ObserverTarget;
			Observing = pTargetCharacter != nullptr;
		}

		if (pTargetCharacter)
			pTargetCharacter->GetHistory(&PlayerPosition, nullptr,
				g_pGame->GetTime() - Observer.GetDelay(), &PlayerDirection);
	}

	if (!pTargetCharacter) return;

	m_Target = PlayerPosition + GetTargetOffset(PlayerDirection, pTargetCharacter->GetScale());

	v3 dir;
	if (Observing && GetLookMode() == ZCAMERA_DEFAULT)
	{
		// If we're spectating someone, set the direction to their direction.
		dir = PlayerDirection;

		m_fAngleX = acosf(dir.z);
		v3 HorizontalDir{ dir.x, dir.y, 0.f };
		m_fAngleZ = GetAngleOfVectors(rvector(1, 0, 0), HorizontalDir);
	}
	else
		dir = GetCurrentDir();

	v3 shockoffset{ 0, 0, 0 };
	if (m_bShocked)
	{
		float fA = RANDOMFLOAT * 2 * PI_FLOAT;
		float fB = RANDOMFLOAT * 2 * PI_FLOAT;
		auto velocity = v3(sin(fA)*sin(fB), cos(fA)*sin(fB), cos(fB));

		float fPower = (g_pGame->GetTime() - m_fShockStartTime) / m_fShockDuration;
		if (fPower > 1.f)
		{
			StopShock();
		}
		else
		{
			fPower = 1.f - fPower;

			const float FFMAX_POWER = 300.f;

			float ffPower = fPower * m_fShockPower / FFMAX_POWER;
			ffPower = std::min(ffPower, 1.0f);
			ZGetInput()->SetDeviceForcesXY(ffPower, ffPower);

			fPower = pow(fPower, 1.5f);
			auto ShockVelocity = RANDOMFLOAT * m_fShockPower * velocity;
			shockoffset = fPower * fElapsed * ShockVelocity;
		}
	}

#ifdef __EMSCRIPTEN__
	// Track by rotating the local view only. Keep shot spread, gun position,
	// hit registration and input for firing entirely in the usual code path.
	v3 aim;
	const v3 eye = PlayerPosition + v3{ 0, 0, 165.f * pTargetCharacter->GetScale() };
	const bool tracking = pTargetCharacter == Practice::player && !Observing &&
		!Observer.IsVisible() && GetLookMode() == ZCAMERA_DEFAULT &&
		!pTargetCharacter->IsDead() && PlayerPosition.z > DIE_CRITICAL_LINE &&
		Practice::aimPoint(eye, aim);
	auto facePoint = [&](const v3& origin) {
		const v3 delta = aim - origin;
		const float xy = sqrtf(delta.x * delta.x + delta.y * delta.y);
		if (xy < .01f) return;
		m_fAngleZ = atan2f(delta.y, delta.x);
		m_fAngleX = std::clamp(atan2f(xy, delta.z), CAMERA_ANGLEX_MIN, CAMERA_ANGLEX_MAX);
		dir = GetCurrentDir();
	};
	if (tracking) facePoint(m_FirstPerson ? eye : m_Target);
#endif

	// Anchor to the collision body instead of the animated head so rolls and
	// wall runs don't rotate the horizon. No shoulder offset or trailing camera.
	if (m_FirstPerson && GetLookMode() == ZCAMERA_DEFAULT && !Observing &&
		!Observer.IsVisible() && pTargetCharacter == g_pGame->m_pMyCharacter &&
		!pTargetCharacter->IsDead() && PlayerPosition.z > DIE_CRITICAL_LINE)
	{
		m_EyeViewActive = true;
		m_Position = PlayerPosition + v3{ 0, 0, 165.f * pTargetCharacter->GetScale() };
		m_CurrentTarget = m_Target;
		RSetCamera(m_Position, m_Position + dir, v3{ 0, 0, 1 });
		return;
	}

	float fRealDist = m_fDist;
	rvector pos = m_CurrentTarget - dir*m_fDist;

	RBSPPICKINFO bpi;

	if (ZGetGame()->GetWorld()->GetBsp()->Pick(m_Target, -dir, &bpi)
		&& Magnitude(m_Target - bpi.PickPos) < Magnitude(m_Target - pos))
	{
		float fColDist = Magnitude(bpi.PickPos - pos);
		float fTargetDist = Magnitude(m_Target - pos);
		pos = bpi.PickPos + dir;

		fRealDist = Magnitude(m_Target - pos) - 10.f;
	}

	if (pTargetCharacter && pTargetCharacter->GetScale() != 1.0f)
		fRealDist *= pTargetCharacter->GetScale();

	m_CurrentTarget = m_Target;

	bool bCollisionWall = CheckCollisionWall(fRealDist, pos, dir);

	float fAddedZ = 0.0f;
	CalcMaxPayneCameraZ(fRealDist, fAddedZ, m_fAngleX);

	if (bCollisionWall)
	{
		m_fCurrentDist += CAMERA_WALL_TRACKSPEED*(fRealDist - m_fCurrentDist);
	}
	else
	{
		m_fCurrentDist += CAMERA_TRACKSPEED*(fRealDist - m_fCurrentDist);
	}

	if (GetLookMode() == ZCAMERA_DEFAULT || GetLookMode() == ZCAMERA_FREEANGLE) {

		m_Position = m_CurrentTarget - dir*m_fCurrentDist;
		m_Position.z += fAddedZ;

		// Lock the camera height if the player has fallen into the abyss
		if (m_Position.z <= DIE_CRITICAL_LINE)
		{
			rvector campos = pTargetCharacter->GetCenterPos() - pTargetCharacter->GetDirection() * 20.0f;
			m_Position.x = campos.x;
			m_Position.y = campos.y;
			m_Position.z = DIE_CRITICAL_LINE;

			if (GetLookMode() == ZCAMERA_DEFAULT)
			{
				rvector tar = pTargetCharacter->GetCenterPos();
				if (tar.z < (DIE_CRITICAL_LINE - 1000.0f)) tar.z = DIE_CRITICAL_LINE - 1000.0f;
				dir = tar - m_Position;
				Normalize(dir);
			}
		}
	}

#ifdef __EMSCRIPTEN__
	// Third-person shoulder offset, height and collision correction affect the final ray.
	if (tracking) facePoint(m_Position + shockoffset);
#endif
	v3 up{ 0, 0, 1 };
	if (m_bShocked)
	{
		rvector CameraPos = m_Position + shockoffset;
		RSetCamera(CameraPos, CameraPos + dir, up);
	}
	else
	{
		RSetCamera(m_Position, m_Position + dir, up);
	}

	if (GetLookMode() == ZCAMERA_FREELOOK)
	{
		if (!isnan(RCameraDirection.x) && !isnan(RCameraDirection.y) && !isnan(RCameraDirection.z))
		{
			ZGetGameInterface()->GetCombatInterface()->GetObserver()->SetFreeLookTarget(RCameraDirection);
		}
	}
}

void ZCamera::Shock(float fPower, float fDuration, const rvector& vDir)
{
	m_bShocked = true;

	m_fShockStartTime = g_pGame->GetTime();
	m_fShockPower = fPower;
	m_fShockDuration = fDuration;
}

void ZCamera::StopShock()
{
	m_bShocked = false;
	ZGetInput()->SetDeviceForcesXY(0, 0);
}

void ZCamera::SetDirection(const rvector& dir)
{
	rvector a_dir = dir;
	Normalize(a_dir);

	float fAngleX = 0.0f, fAngleZ = 0.0f;

	fAngleX = acosf(a_dir.z);
	float fSinX = sinf(fAngleX);

	if (fSinX == 0) fAngleZ = 0.0f;
	else
	{
		float fT = (a_dir.x / fSinX);
		if (fT > 1.0f) fT = 1.0f;
		else if (fT < -1.0f) fT = -1.0f;

		float fZ1 = acosf(fT);

		if (IS_EQ((sinf(fZ1) * fSinX), dir.y))
		{
			fAngleZ = fZ1;
		}
		else
		{
			fAngleZ = 2 * PI_FLOAT - fZ1;
		}

	}

	m_fAngleX = fAngleX;
	m_fAngleZ = fAngleZ;
}

void ZCamera::Init()
{
	m_EyeViewActive = false;
	m_fAngleX = CAMERA_DEFAULT_ANGLEX;
	m_fAngleZ = CAMERA_DEFAULT_ANGLEZ;
	m_fDist = CAMERA_DEFAULT_DISTANCE;
	m_fCurrentDist = CAMERA_DEFAULT_DISTANCE;
	m_bShocked = false;
	m_Position = rvector(0, 0, 0);
	m_CurrentTarget = rvector(0, 0, 0);
}

bool ZCamera::CheckCollisionWall(float &fRealDist, rvector& pos, rvector& dir)
{
	RBSPPICKINFO bpi;
	float fNearZ = DEFAULT_NEAR_Z;
	rvector pos2 = pos;							// camera pos
	rvector tarpos = pos2 + (dir * fNearZ);		// near pos

	rvector up2, right2;
	up2 = rvector(0.0f, 0.0f, 1.0f);
	right2 = Normalized(CrossProduct(dir, up2));

	up2 = Normalized(CrossProduct(right2, dir));
	right2 = Normalized(CrossProduct(dir, up2));

	float fov = GetFOV();
	float e = 1 / (tanf(fov / 2));
	float fAspect = (float)RGetScreenWidth() / (float)RGetScreenHeight();
	float fPV = (fAspect * fNearZ / e);
	float fPH = (fNearZ / e);

	bool bCollisionWall = false;

	pos2 = pos;
	rvector tar = tarpos + (up2 * fPV);
	rvector dir2;
	dir2 = tar - pos2;
	Normalize(dir2);
	// NOTE: This was using dir as at??? Figure out why
	auto matView = ViewMatrix(pos2, Normalized(dir - pos2), up2);

	if (ZGetGame()->GetWorld()->GetBsp()->Pick(pos2, dir2, &bpi))
	{
		if (Magnitude(tar - bpi.PickPos) < Magnitude(tar - pos2))
		{
			rvector v1, v2, v3;

			v1 = bpi.PickPos;
			v3 = tar;

			if (ZGetGame()->GetWorld()->GetBsp()->Pick(tarpos, up2, &bpi))
			{
				v2 = bpi.PickPos;

				float fD = Magnitude(tarpos - v2);
				if (fD < fPH)
				{
					rvector vv1 = v1 - v2, vv2 = v2 - v3;
					D3DXVECTOR4 rV4;
					vv1 = Transform(vv1, matView);
					v2 = Transform(vv2, matView);

					float fAng = GetAngleOfVectors(vv1, vv2);
					if (fAng < 0.0f) fAng = -fAng;

					if (fAng < PI_FLOAT)
					{
						bCollisionWall = true;

						float fX = fPV - fD;
						float fY = fX * tanf(fAng);

						float fMyRealDist = fRealDist - fY;
						fRealDist = min(fMyRealDist, fRealDist);
					}
				}
			}
		}
	}

	pos2 = pos;
	tar = tarpos + (right2 * fPH);
	dir2 = Normalized(tar - pos2);

	if (ZGetGame()->GetWorld()->GetBsp()->Pick(pos2, dir2, &bpi))
	{
		if (Magnitude(tar - bpi.PickPos) < Magnitude(tar - pos2))
		{
			rvector v1, v2, v3;

			v1 = bpi.PickPos;
			v3 = tar;

			if (ZGetGame()->GetWorld()->GetBsp()->Pick(tarpos, right2, &bpi))
			{
				v2 = bpi.PickPos;

				float fD = Magnitude(tarpos - v2);
				if (fD < fPH)
				{
					rvector vv1 = v1 - v2, vv2 = v2 - v3;
					float fAng = GetAngleOfVectors(vv1, vv2);
					if (fAng < 0.0f) fAng = -fAng;

					if (fAng < (PI_FLOAT / 2))
					{
						bCollisionWall = true;

						float fX = fPH - fD;
						float fY = fX * tanf(fAng);

						float fMyRealDist = fRealDist - fY;
						fRealDist = min(fMyRealDist, fRealDist);
					}
				}
			}
		}
	}

	pos2 = pos;
	tar = tarpos - (up2 * fPV);
	dir2 = Normalized(tar - pos2);
	matView = ViewMatrix(pos2, Normalized(dir2 - pos2), up2);

	if (ZGetGame()->GetWorld()->GetBsp()->Pick(pos2, dir2, &bpi))
	{
		if (Magnitude(tar - bpi.PickPos) < Magnitude(tar - pos2))
		{
			rvector v1, v2, v3;

			v1 = bpi.PickPos;
			v3 = tar;

			if (ZGetGame()->GetWorld()->GetBsp()->Pick(tarpos, -up2, &bpi))
			{
				v2 = bpi.PickPos;

				float fD = Magnitude(tarpos - v2);
				if (fD < fPH)
				{
					bCollisionWall = true;

					rvector vv1 = v1 - v2, vv2 = v2 - v3;
					vv1 = Transform(vv1, matView);
					vv2 = Transform(vv2, matView);

					float fAng = GetAngleOfVectors(vv1, vv2);
					if (fAng < 0.0f) fAng = -fAng;

					if (fAng < (PI_FLOAT / 2))
					{
						float fX = fPV - fD;
						float fY = fX * tanf(fAng);

						float fMyRealDist = fRealDist - fY;
						fRealDist = min(fMyRealDist, fRealDist);
					}
				}
			}
		}
	}

	pos2 = pos;
	tar = tarpos - (right2 * fPH);
	dir2 = Normalized(tar - pos2);

	if (ZGetGame()->GetWorld()->GetBsp()->Pick(pos2, dir2, &bpi))
	{
		if (Magnitude(tar - bpi.PickPos) < Magnitude(tar - pos2))
		{
			rvector v1, v2, v3;

			v1 = bpi.PickPos;
			v3 = tar;

			if (ZGetGame()->GetWorld()->GetBsp()->Pick(tarpos, -right2, &bpi))
			{
				v2 = bpi.PickPos;

				float fD = Magnitude(tarpos - v2);
				if (fD < fPH)
				{
					bCollisionWall = true;

					rvector vv1 = v1 - v2, vv2 = v2 - v3;
					float fAng = GetAngleOfVectors(vv1, vv2);
					if (fAng < 0.0f) fAng = -fAng;

					if (fAng < (PI_FLOAT / 2))
					{
						float fX = fPH - fD;
						float fY = fX * tanf(fAng);

						float fMyRealDist = fRealDist - fY;
						fRealDist = min(fMyRealDist, fRealDist);
					}
				}
			}
		}
	}

	if (fRealDist < 0) fRealDist = 0.0f;

	return bCollisionWall;
}

void ZCamera::CalcMaxPayneCameraZ(float &fRealDist, float& fAddedZ, float fAngleX)
{
	ZMyCharacter* pMyCharacter = ZGetGameInterface()->GetGame()->m_pMyCharacter;

	float fPayneDist = fRealDist;

	if (fAngleX < PI_FLOAT / 2.f)
	{
		float fOffset = (PI_FLOAT / 2.f - fAngleX) / (PI_FLOAT / 2.f);
		float fOffset2 = 1.0f - sinf(((PI_FLOAT / 4.0f) * fOffset));
		fPayneDist = fOffset2 * (m_fDist - 80.0f) + 80.0f;
	}

	if (fAngleX > PI_FLOAT / 2.f)
	{
		float fOffset = (fAngleX - PI_FLOAT / 2.f) / (PI_FLOAT / 2.f);
		float fOffset2 = 1.0f - (cosf(PI_FLOAT + ((PI_FLOAT / 2.0f) * fOffset)) + 1.0f);
		fPayneDist = fOffset2 * (m_fDist - 100.0f) + 100.0f;
	}

	if (fAngleX < 1.3f)
	{
		float fOffset = (1.3f - fAngleX) / 1.3f;
		fOffset = fOffset * (PI_FLOAT / 2.0f);
		float fOffset2 = 1.0f + sinf(PI_FLOAT + (PI_FLOAT / 2.0f) + fOffset);
		fAddedZ = fOffset * 103.0f;
	}

	fRealDist = min(fRealDist, fPayneDist);
}

void ZCamera::SetLookMode(ZCAMERALOOKMODE mode)
{
	/*if (mode == ZCAMERA_FREELOOK) {
		ZObserver* pObserver = ZApplication::GetGameInterface()->GetCombatInterface()->GetObserver();
		assert(pObserver->IsVisible() && pObserver->GetTargetCharacter() != NULL);

		ZCharacter *pTargetCharacter = pObserver->GetTargetCharacter();
		rvector a_pos;
		rvector a_dir;
		bool bHistory = pTargetCharacter->GetHistory(&a_pos, &a_dir, g_pGame->GetTime() - pObserver->GetDelay());
		assert(bHistory);

		rvector newPos = a_pos + rvector(0, 0, 140);

		rvector targetPosition;
		if (m_nLookMode == ZCAMERA_MINIMAP)
			targetPosition = m_Target - m_fCurrentDist * a_dir;
		else
			targetPosition = m_Position;

		ZGetGame()->GetWorld()->GetBsp()->CheckWall(newPos, targetPosition,
			ZFREEOBSERVER_RADIUS + 1, 0.f, RCW_SPHERE);

		SetPosition(targetPosition);

		bool bCameraInSolid2 = ZGetGame()->GetWorld()->GetBsp()->CheckSolid(GetPosition(),
			ZFREEOBSERVER_RADIUS, 0.f, RCW_SPHERE);
		assert(!bCameraInSolid2);
	}*/

	m_nLookMode = mode;

	if (mode == ZCAMERA_MINIMAP) {
		if (!ZGetGameInterface()->OpenMiniMap())
			SetNextLookMode();
	}
}

void ZCamera::SetNextLookMode()
{
	ZCAMERALOOKMODE mode = ZCAMERALOOKMODE(m_nLookMode + 1);
	if (mode >= ZCAMERA_FREELOOK)
		mode = ZCAMERA_DEFAULT;
	SetLookMode(mode);
}