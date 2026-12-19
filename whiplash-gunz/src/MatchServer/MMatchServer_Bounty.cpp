#include "stdafx.h"
#include "MMatchServer.h"
#include "MMatchObject.h"
#include "MMatchConfig.h"
#include "MSharedCommandTable.h"
#include "MCommandParameter.h"
#include "IDatabase.h"
#include <random>
#include <ctime>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>

static constexpr int64_t kDailyBountyDaySeconds = 86400;

static int GetDailyBountyClaimDay(int64_t unixTime)
{
	return static_cast<int>(unixTime / kDailyBountyDaySeconds);
}

// ---------------------------------------------------------------------------
// GenerateBountyCode
// Returns a code of the form "WHIP-XXXXXXXXXXXX" where X is uppercase hex.
// ---------------------------------------------------------------------------
static std::string GenerateBountyCode()
{
	std::random_device rd;
	std::mt19937 gen(rd());
	std::uniform_int_distribution<int> dist(0, 255);

	char buf[sizeof("WHIP-FFFFFFFFFFFF")];
	snprintf(buf, sizeof(buf), "WHIP-%02X%02X%02X%02X%02X%02X",
		dist(gen), dist(gen), dist(gen),
		dist(gen), dist(gen), dist(gen));
	return buf;
}

// ---------------------------------------------------------------------------
// SendDailyBountyResponse
// ---------------------------------------------------------------------------
void MMatchServer::SendDailyBountyResponse(const MUID& uidPlayer,
	int result, const char* code, int expiresInSec, int bpAmount,
	int kind, int boostPercent, int boostMinutes)
{
	MCommand* pCmd = CreateCommand(MC_MATCH_DAILY_BOUNTY_RESPONSE, uidPlayer);
	if (!pCmd) return;

	pCmd->AddParameter(new MCommandParameterInt(result));
	pCmd->AddParameter(new MCommandParameterString(code ? code : ""));
	pCmd->AddParameter(new MCommandParameterInt(expiresInSec));
	pCmd->AddParameter(new MCommandParameterInt(bpAmount));
	pCmd->AddParameter(new MCommandParameterInt(kind));
	pCmd->AddParameter(new MCommandParameterInt(boostPercent));
	pCmd->AddParameter(new MCommandParameterInt(boostMinutes));
	Post(pCmd);
}

// ---------------------------------------------------------------------------
// GetOrCreateDailyRoll
// Decides once per UTC day whether that day's codes are BP or an XP boost
// ticket, and stores the result so every player and every restart agrees.
// ---------------------------------------------------------------------------
static DailyRollRecord RollDaily(int claimDay)
{
	DailyRollRecord roll{};
	roll.ClaimDay = claimDay;
	roll.Kind = DAILY_KIND_BP;

	const MMatchConfig* cfg = MGetServerConfig();
	const auto& tiers = cfg->GetDailyBoostTiers();
	if (cfg->GetDailyBoostChancePct() <= 0 || tiers.empty())
		return roll;

	std::random_device rd;
	std::mt19937 gen(rd());

	if (std::uniform_int_distribution<int>(1, 100)(gen) > cfg->GetDailyBoostChancePct())
		return roll;

	int totalWeight = 0;
	for (const auto& tier : tiers)
		totalWeight += tier.Weight;

	int pick = std::uniform_int_distribution<int>(1, totalWeight)(gen);
	for (const auto& tier : tiers)
	{
		pick -= tier.Weight;
		if (pick <= 0)
		{
			roll.Kind = DAILY_KIND_XP_BOOST;
			roll.BoostPercent = tier.Percent;
			roll.BoostDurationMin = cfg->GetDailyBoostDurationMin();
			break;
		}
	}
	return roll;
}

bool MMatchServer::GetOrCreateDailyRoll(int claimDay, DailyRollRecord& out)
{
	bool bFound = false;
	if (!GetDBMgr()->GetDailyRoll(claimDay, out, bFound))
		return false;
	if (bFound)
		return true;

	out = RollDaily(claimDay);
	if (!GetDBMgr()->InsertDailyRoll(out))
		return false;

	MLog("DailyRoll: day %d is %s (boost +%d%% for %d min)\n", claimDay,
		out.Kind == DAILY_KIND_XP_BOOST ? "an XP boost day" : "a BP bounty day",
		out.BoostPercent, out.BoostDurationMin);
	return true;
}

// ---------------------------------------------------------------------------
// LoadCharacterXPBoost
// Restores a still-running boost into the in-memory character (login,
// re-login, server restart) and tells the player about it.
// ---------------------------------------------------------------------------
void MMatchServer::LoadCharacterXPBoost(MMatchObject* pObj)
{
	if (!pObj || !pObj->GetCharInfo())
		return;

	MMatchCharInfo* pCI = pObj->GetCharInfo();
	int percent = 0;
	int64_t expiresAt = 0;
	if (!GetDBMgr()->GetCharacterXPBoost(static_cast<int>(pCI->m_nCID), percent, expiresAt))
	{
		MLog("LoadCharacterXPBoost: DB error for CID=%d\n", static_cast<int>(pCI->m_nCID));
		return;
	}

	const int64_t now = static_cast<int64_t>(time(nullptr));
	if (expiresAt <= now)
	{
		pCI->SetXPBoost(0, 0);
		return;
	}

	pCI->SetXPBoost(percent, expiresAt);

	char szMsg[256];
	snprintf(szMsg, sizeof(szMsg), "XP +%d%% boost is active for %d more minutes.",
		percent, static_cast<int>((expiresAt - now + 59) / 60));
	Announce(pObj, szMsg);
}

// ---------------------------------------------------------------------------
// OnDailyBountyRequest  (called from the main game-loop thread)
// ---------------------------------------------------------------------------
void MMatchServer::OnDailyBountyRequest(const MUID& uidPlayer)
{
	MMatchObject* pObj = GetObject(uidPlayer);
	if (!pObj)
		return;

	// Player must be logged in with a character
	MMatchCharInfo* pCharInfo = pObj->GetCharInfo();
	if (!pCharInfo)
	{
		SendDailyBountyResponse(uidPlayer, 2, "", 0, 0);
		return;
	}

	int AID = pObj->GetAccountInfo()->m_nAID;
	int CID = static_cast<int>(pCharInfo->m_nCID);
	const char* charName = pCharInfo->m_szName;
	int64_t now = static_cast<int64_t>(time(nullptr));
	int claimDay = GetDailyBountyClaimDay(now);
	int expirySec = MGetServerConfig()->GetDailyBountyExpirySec();
	int bpAmount = MGetServerConfig()->GetDailyBountyBP();

	bool bAlreadyClaimed = false;
	if (!GetDBMgr()->HasDailyBountyClaimedByCIDDay(CID, claimDay, bAlreadyClaimed))
	{
		MLog("OnDailyBountyRequest: DB error checking daily claim for CID=%d\n", CID);
		SendDailyBountyResponse(uidPlayer, 2, "", 0, 0);
		return;
	}

	if (bAlreadyClaimed)
	{
		// Result 1 = already claimed today
		SendDailyBountyResponse(uidPlayer, 1, "", 0, 0);
		return;
	}

	// Rolled before any code is issued, so a code can never predate its day's roll.
	DailyRollRecord roll;
	if (!GetOrCreateDailyRoll(claimDay, roll))
	{
		MLog("OnDailyBountyRequest: DB error rolling daily reward for day %d\n", claimDay);
		SendDailyBountyResponse(uidPlayer, 2, "", 0, 0);
		return;
	}

	const bool bBoostDay = roll.Kind == DAILY_KIND_XP_BOOST;
	auto SendCode = [&](const char* code, int expiresInSec) {
		SendDailyBountyResponse(uidPlayer, 0, code, expiresInSec,
			bBoostDay ? 0 : bpAmount,
			roll.Kind, roll.BoostPercent, roll.BoostDurationMin);
	};

	DailyBountyRecord rec;
	bool bFoundExisting = false;
	if (!GetDBMgr()->GetDailyBountyByCIDDay(CID, claimDay, rec, bFoundExisting))
	{
		MLog("OnDailyBountyRequest: DB error loading daily bounty for CID=%d\n", CID);
		SendDailyBountyResponse(uidPlayer, 2, "", 0, 0);
		return;
	}

	if (bFoundExisting)
	{
		if (rec.ClaimedAt != 0)
		{
			SendDailyBountyResponse(uidPlayer, 1, "", 0, 0);
			return;
		}

		if (rec.ExpiresAt > now)
		{
			int expiresInSec = static_cast<int>(rec.ExpiresAt - now);
			MLog("OnDailyBountyRequest: reused code %s for %s (AID=%d, CID=%d)\n",
				rec.code, charName, AID, CID);
			SendCode(rec.code, expiresInSec);
			return;
		}

		std::string code = GenerateBountyCode();
		int64_t expiresAt = now + expirySec;

		if (!GetDBMgr()->RefreshDailyBounty(rec.id, code.c_str(), AID, CID,
			charName, expiresAt, claimDay))
		{
			MLog("OnDailyBountyRequest: DB error refreshing bounty code for CID=%d\n", CID);
			SendDailyBountyResponse(uidPlayer, 2, "", 0, 0);
			return;
		}

		MLog("OnDailyBountyRequest: refreshed code %s for %s (AID=%d, CID=%d)\n",
			code.c_str(), charName, AID, CID);
		SendCode(code.c_str(), expirySec);
		return;
	}

	std::string code = GenerateBountyCode();
	int64_t expiresAt = now + expirySec;

	if (!GetDBMgr()->InsertDailyBounty(code.c_str(), AID, CID, charName, expiresAt, claimDay))
	{
		MLog("OnDailyBountyRequest: DB error inserting bounty code for CID=%d\n", CID);
		SendDailyBountyResponse(uidPlayer, 2, "", 0, 0);
		return;
	}

	MLog("OnDailyBountyRequest: generated code %s for %s (AID=%d, CID=%d)\n",
		code.c_str(), charName, AID, CID);

	// Result 0 = success
	SendCode(code.c_str(), expirySec);
}

void MMatchServer::OnDailyBountyAutoIssue(const MUID& uidPlayer)
{
	MMatchObject* pObj = GetObject(uidPlayer);
	if (!pObj || !pObj->GetCharInfo())
		return;

	// Runs on every character select, so a running boost survives re-login and restarts.
	LoadCharacterXPBoost(pObj);

	int CID = static_cast<int>(pObj->GetCharInfo()->m_nCID);
	int claimDay = GetDailyBountyClaimDay(static_cast<int64_t>(time(nullptr)));
	bool bAlreadyClaimed = false;
	if (!GetDBMgr()->HasDailyBountyClaimedByCIDDay(CID, claimDay, bAlreadyClaimed))
	{
		MLog("OnDailyBountyAutoIssue: DB error checking daily claim for CID=%d\n", CID);
		return;
	}

	if (bAlreadyClaimed)
		return;

	OnDailyBountyRequest(uidPlayer);
}

// ---------------------------------------------------------------------------
// GrantDailyBountyByCode  (called from the match server run loop)
// ---------------------------------------------------------------------------
bool MMatchServer::GrantDailyBountyByCode(const char* code, const char* discordUID,
	AdminBountyClaimResult& out)
{
	int64_t now = static_cast<int64_t>(time(nullptr));
	int bpAmt = MGetServerConfig()->GetDailyBountyBP();
	DailyBountyRecord rec;
	if (!GetDBMgr()->ClaimDailyBountyByCode(code, now, bpAmt, discordUID, rec))
	{
		MLog("GrantDailyBountyByCode: claim failed for code=%s\n", code);
		return false;
	}

	const bool bBoost = rec.Kind == DAILY_KIND_XP_BOOST;

	// If the player is currently online, update their in-memory state and notify them
	for (auto& pair : *GetObjects())
	{
		MMatchObject* pObj = static_cast<MMatchObject*>(pair.second);
		if (!pObj) continue;
		MMatchCharInfo* pCI = pObj->GetCharInfo();
		if (!pCI) continue;
		if (static_cast<int>(pCI->m_nCID) != rec.CID) continue;

		char szMsg[256];
		if (bBoost)
		{
			pCI->SetXPBoost(rec.BoostPercent, rec.BoostExpiresAt);
			snprintf(szMsg, sizeof(szMsg),
				"Discord XP Boost ticket claimed! XP +%d%% for %d minutes.",
				rec.BoostPercent, rec.BoostDurationMin);
		}
		else
		{
			// The claim already added the BP to the database. Raise the in-memory
			// value only: IncBP would also queue the amount in the BP delta that is
			// flushed later with "BP = BP + delta" and grant it twice.
			pCI->m_nBP += rec.BPGranted;
			snprintf(szMsg, sizeof(szMsg),
				"Discord Daily Bounty claimed! +%d BP has been added to your account.", rec.BPGranted);
		}
		Announce(pObj, szMsg);
		break;
	}

	out.charName     = rec.CharName;
	out.bpGranted    = rec.BPGranted;
	out.kind         = rec.Kind;
	out.boostPercent = rec.BoostPercent;
	out.boostMinutes = rec.BoostDurationMin;

	if (bBoost)
		MLog("GrantDailyBountyByCode: granted XP +%d%% until %lld to %s (CID=%d) via Discord UID %s\n",
			rec.BoostPercent, static_cast<long long>(rec.BoostExpiresAt), rec.CharName, rec.CID,
			discordUID ? discordUID : "(none)");
	else
		MLog("GrantDailyBountyByCode: granted %d BP to %s (CID=%d) via Discord UID %s\n",
			rec.BPGranted, rec.CharName, rec.CID, discordUID ? discordUID : "(none)");

	return true;
}
