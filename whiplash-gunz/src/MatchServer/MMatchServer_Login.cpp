#include "stdafx.h"
#include "MMatchServer.h"
#include "MSharedCommandTable.h"
#include "MAsyncDBJob_GoogleOAuth.h"
#include "MAsyncDBJob_LoginSession.h"
#include "MErrorTable.h"
#include "MBlobArray.h"
#include "MObject.h"
#include "MMatchObject.h"
#include "MMatchConfig.h"
#include "MCommandCommunicator.h"
#include "MDebug.h"
#include "MMatchAuth.h"
#include "MAsyncDBJob.h"
#include "MAsyncDBJob_GetLoginInfo.h"
#include "MAsyncDBJob_InsertConnLog.h"
#include "RTypes.h"
#include "MMatchUtil.h"
#include "MMatchPremiumIPCache.h"
#include "MCommandBuilder.h"
#include "MMatchStatus.h"
#include "MMatchLocale.h"
#include "sodium.h"

void MMatchServer::ConfigureResourceLimits()
{
	auto* pConfig = MGetServerConfig();

	LoginFailureTracker::Config Limits;
	Limits.MaxFailures = pConfig->GetMaxFailedPasswordLoginsPerIP();
	Limits.WindowSeconds = pConfig->GetLoginFailureWindowSeconds();
	Limits.BlockSeconds = pConfig->GetLoginFailureBlockSeconds();
	m_LoginFailureTracker.Configure(Limits);

	if (Limits.MaxFailures > 0 && !m_LoginFailureTracker.Enabled())
	{
		LOG(LOG_ALL, "Warning: MaxFailedPasswordLoginsPerIP is set but LoginFailureWindowSeconds and "
			"LoginFailureBlockSeconds are not both positive; the failed login limit is disabled.");
	}
	else if (m_LoginFailureTracker.Enabled())
	{
		auto Effective = m_LoginFailureTracker.GetConfig();
		LOG(LOG_ALL, "Failed password login limit: %d failures within %d s block an address for %d s",
			Effective.MaxFailures, int(Effective.WindowSeconds), int(Effective.BlockSeconds));
	}
}

// The address a login is counted against. Connections whose address is unknown
// (for example IPv6 behind a proxy) are not tracked, so they cannot be blocked together.
static bool GetLoginFailureKey(MCommObject* pCommObj, std::string& Key)
{
	if (pCommObj == NULL) return false;
	Key = pCommObj->GetIPString();
	return !Key.empty() && Key != "0.0.0.0";
}

bool MMatchServer::IsPasswordLoginBlocked(const MUID& uidComm)
{
	if (!m_LoginFailureTracker.Enabled()) return false;

	std::string Key;
	if (!GetLoginFailureKey((MCommObject*)m_CommRefCache.GetRef(uidComm), Key)) return false;
	return m_LoginFailureTracker.IsBlocked(Key, GetGlobalTimeMS() / 1000);
}

bool MMatchServer::RecordPasswordLoginFailure(const MUID& uidComm)
{
	if (!m_LoginFailureTracker.Enabled()) return false;

	std::string Key;
	if (!GetLoginFailureKey((MCommObject*)m_CommRefCache.GetRef(uidComm), Key)) return false;
	return m_LoginFailureTracker.RecordFailure(Key, GetGlobalTimeMS() / 1000);
}

void MMatchServer::DisconnectAfterResponse(const MUID& uidComm)
{
	constexpr u64 ResponseGraceMS = 500;
	constexpr size_t MaxPending = 1024;

	// Do not let the queue grow without bound; closing at once only risks losing the response.
	if (m_DelayedDisconnects.size() >= MaxPending)
	{
		Disconnect(uidComm);
		return;
	}
	m_DelayedDisconnects.emplace_back(uidComm, GetGlobalTimeMS() + ResponseGraceMS);
}

void MMatchServer::ProcessDelayedDisconnects()
{
	if (m_DelayedDisconnects.empty()) return;

	const auto Now = GetGlobalTimeMS();
	auto Due = std::vector<MUID>();
	for (auto It = m_DelayedDisconnects.begin(); It != m_DelayedDisconnects.end();)
	{
		if (It->second <= Now)
		{
			Due.push_back(It->first);
			It = m_DelayedDisconnects.erase(It);
		}
		else
			++It;
	}
	// Disconnect does nothing for a connection that is already gone. A connection that has
	// logged in since (for example with a Google or session login) is left alone.
	for (auto& uid : Due)
		if (GetObject(uid) == NULL)
			Disconnect(uid);
}

bool MMatchServer::IsInfrastructurePeer(const MUID& uidComm)
{
	MCommObject* pCommObj = (MCommObject*)m_CommRefCache.GetRef(uidComm);
	if (pCommObj == NULL) return false;
	if (pCommObj->IsViaWebSocket()) return false;
	return MGetServerConfig()->IsKeeperIP(pCommObj->GetIPString());
}

bool MMatchServer::CheckOnLoginPre(const MUID& CommUID, int nCmdVersion,
	bool& outbFreeIP, std::string& strCountryCode3)
{
	MCommObject* pCommObj = (MCommObject*)m_CommRefCache.GetRef(CommUID);
	if (pCommObj == NULL) return false;

	if (nCmdVersion != MCOMMAND_VERSION)
	{
		MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, MERR_COMMAND_INVALID_VERSION);
		Post(pCmd);	
		return false;
	}

	if( MGetServerConfig()->IsDebugServer() &&
		MGetServerConfig()->IsDebugLoginIPList(pCommObj->GetIPString()) )
	{
		outbFreeIP = true;
		return true;
	}

	bool bFreeLoginIP = false;
	if (MGetServerConfig()->CheckFreeLoginIPList(pCommObj->GetIPString()) == true) {
		bFreeLoginIP = true;
		outbFreeIP = true;
		return true;
	} else {
		outbFreeIP = false;

		if ((int)m_Objects.size() >= MGetServerConfig()->GetMaxUser())
		{
			MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, MERR_CLIENT_FULL_PLAYERS);
			Post(pCmd);	
			return false;
		}
	}

	return true;
}

void MMatchServer::OnMatchLogin(const MUID& CommUID, const char* UserID, const unsigned char *HashedPassword,
	int HashLength, int CommandVersion, u32 ChecksumPack,
	u32 Major, u32 Minor, u32 Patch, u32 Revision)
{
	if (HashLength != crypto_generichash_blake2b_BYTES)
		return;

	// Checked before any database lookup or password verification. The response is the same
	// as for a wrong password, so it reveals neither the block nor the account state.
	if (IsPasswordLoginBlocked(CommUID))
	{
		Post(CreateCmdMatchResponseLoginFailed(CommUID, MERR_CLIENT_WRONG_PASSWORD));
		DisconnectAfterResponse(CommUID);
		return;
	}

	int nMapID = 0;

	unsigned int nAID = 0;
	char szDBPassword[256]{};
	std::string strCountryCode3;

	bool bFreeLoginIP = false;

	if (MGetServerConfig()->VersionChecking)
	{
		const auto& ExpectedVersion = MGetServerConfig()->Version;
		if (Major != ExpectedVersion.Major ||
			Minor != ExpectedVersion.Minor ||
			Patch != ExpectedVersion.Patch ||
			Revision != ExpectedVersion.Revision)
		{
			char buf[4096];
			sprintf_safe(buf, "Your client is outdated.\n\nRun the launcher.exe in game directory to update it.\n\n(Server version: %d.%d.%d-%X, your version: %d.%d.%d-%X)",
				ExpectedVersion.Major, ExpectedVersion.Minor, ExpectedVersion.Patch, ExpectedVersion.Revision,
				Major, Minor, Patch, Revision);
			NotifyFailedLogin(CommUID, buf);
			return;
		}
	}

	if (!CheckOnLoginPre(CommUID, CommandVersion, bFreeLoginIP, strCountryCode3)) return;

	if (!GetDBMgr()->GetLoginInfo(UserID, &nAID, szDBPassword))
	{
		char buf[128];
		sprintf_safe(buf, "Couldn't find username %s", UserID);
		NotifyFailedLogin(CommUID, buf);
		// The failure that blocks the address also ends the connection, after the response.
		if (RecordPasswordLoginFailure(CommUID))
			DisconnectAfterResponse(CommUID);

		return;
	}

	MCommObject* pCommObj = (MCommObject*)m_CommRefCache.GetRef(CommUID);
	if (pCommObj)
	{
		if (!GetDBMgr()->UpdateLastConnDate(UserID, pCommObj->GetIPString()))
		{
			mlog("DB Query(OnMatchLogin > UpdateLastConnDate) Failed");
		}
	}

	if (crypto_pwhash_scryptsalsa208sha256_str_verify
		(szDBPassword, (char *)HashedPassword, HashLength) != 0) {
		MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, MERR_CLIENT_WRONG_PASSWORD);
		Post(pCmd);
		if (RecordPasswordLoginFailure(CommUID))
			DisconnectAfterResponse(CommUID);
		return;
	}

	MMatchAccountInfo accountInfo;
	if (!GetDBMgr()->GetAccountInfo(nAID, &accountInfo))
	{
		NotifyFailedLogin(CommUID, "Failed to retrieve account information");
		Disconnect(CommUID);
		return;
	}

#ifndef _DEBUG
	MMatchObject* pCopyObj = GetPlayerByAID(accountInfo.m_nAID);
	if (pCopyObj != NULL) 
	{
		DisconnectObject(pCopyObj->GetUID());
	}
#endif

	if ((accountInfo.m_nUGrade == MMUG_BLOCKED) || (accountInfo.m_nUGrade == MMUG_PENALTY))
	{
		MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, MERR_CLIENT_MMUG_BLOCKED);
		Post(pCmd);
		return;
	}

	AddObjectOnMatchLogin(CommUID, &accountInfo, bFreeLoginIP, strCountryCode3, ChecksumPack);
}

void MMatchServer::NotifyFailedLogin(const MUID& uidComm, const char *szReason)
{
	MCommand* pCmd = CreateCommand(MC_MATCH_RESPONSE_LOGIN_FAILED, uidComm);
	pCmd->AddParameter(new MCommandParameterString(szReason));
	Post(pCmd);
}

void MMatchServer::CreateAccount(const MUID &uidComm, const char *Username,
	const unsigned char *HashedPassword, int HashLength, const char *Email)
{
	if (Username[0] == 0)
	{
		CreateAccountResponse(uidComm, "Account creation failed: Empty username");
		return;
	}

	if (HashLength != crypto_generichash_blake2b_BYTES)
	{
		CreateAccountResponse(uidComm, "Account creation failed: Invalid hash");
		return;
	}

	char PasswordData[crypto_pwhash_scryptsalsa208sha256_STRBYTES];

	if (crypto_pwhash_scryptsalsa208sha256_str
		(PasswordData, (char *)HashedPassword, HashLength,
		crypto_pwhash_scryptsalsa208sha256_OPSLIMIT_INTERACTIVE,
		crypto_pwhash_scryptsalsa208sha256_MEMLIMIT_INTERACTIVE) != 0) {
		CreateAccountResponse(uidComm, "Account creation failed: Server ran out of memory");
		return;
	}

	auto ret = GetDBMgr()->CreateAccountNew(Username, PasswordData, std::size(PasswordData), Email);
	switch (ret)
	{
	case AccountCreationResult::Success:
		CreateAccountResponse(uidComm, "Account created!");
		break;
	case AccountCreationResult::UsernameAlreadyExists:
		CreateAccountResponse(uidComm, "Account creation failed: Username already exists");
		break;
	case AccountCreationResult::DBError:
		CreateAccountResponse(uidComm, "Account creation failed: Unknown database error");
		break;
	case AccountCreationResult::EmailAlreadyExists:
		CreateAccountResponse(uidComm, "Account creation failed: Email already exists");
		break;
	default:
		CreateAccountResponse(uidComm, "Account creation failed: Unknown error");
		break;
	};
}

void MMatchServer::CreateAccountResponse(const MUID& uidComm, const char *szReason)
{
	MCommand* pCmd = CreateCommand(MC_MATCH_RESPONSE_CREATE_ACCOUNT, uidComm);
	pCmd->AddParameter(new MCommandParameterString(szReason));
	Post(pCmd);
}

void MMatchServer::OnMatchLoginFromDBAgent(const MUID& CommUID, const char* szLoginID, const char* szName, int nSex, bool bFreeLoginIP, u32 nChecksumPack)
{
	MCommObject* pCommObj = (MCommObject*)m_CommRefCache.GetRef(CommUID);
	if (pCommObj == NULL) return;

	const char* pUserID = szLoginID;
	char szPassword[16] = "";
	char szCertificate[16] = "";
	const char* pName = szName;
	int nAge = 20;

	bool bCheckPremiumIP = MGetServerConfig()->CheckPremiumIP();
	const char* szIP = pCommObj->GetIPString();
	u32 dwIP = pCommObj->GetIP();

	// Async DB
	MAsyncDBJob_GetLoginInfo* pNewJob = new MAsyncDBJob_GetLoginInfo(CommUID);
	pNewJob->Input(new MMatchAccountInfo(), 
					pUserID, 
					szPassword, 
					szCertificate, 
					pName, 
					nAge, 
					nSex, 
					bFreeLoginIP, 
					nChecksumPack,
					bCheckPremiumIP,
					szIP,
					dwIP,
					"");
	PostAsyncJob(pNewJob);
}

void MMatchServer::OnMatchLoginFailedFromDBAgent(const MUID& CommUID, int nResult)
{
	MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, nResult);
	Post(pCmd);	
}

MCommand* MMatchServer::CreateCmdMatchResponseLoginOK(const MUID& uidComm, 
													  MUID& uidPlayer, 
													  const char* szUserID, 
													  MMatchUserGradeID nUGradeID, 
													  MMatchPremiumGradeID nPGradeID,
													  const char* szRandomValue)
{
	MCommand* pCmd = CreateCommand(MC_MATCH_RESPONSE_LOGIN, uidComm);
	pCmd->AddParameter(new MCommandParameterInt(MOK));
	pCmd->AddParameter(new MCommandParameterString(MGetServerConfig()->GetServerName()));
	pCmd->AddParameter(new MCommandParameterChar((char)MGetServerConfig()->GetServerMode()));
	pCmd->AddParameter(new MCommandParameterString(szUserID));
	pCmd->AddParameter(new MCommandParameterUChar((unsigned char)nUGradeID));
	pCmd->AddParameter(new MCommandParameterUChar((unsigned char)nPGradeID));
	pCmd->AddParameter(new MCommandParameterUID(uidPlayer));
	pCmd->AddParameter(new MCommandParameterString(szRandomValue));
	
	char blob[1]{};

	pCmd->AddParameter(new MCommandParameterBlob(blob, std::size(blob)));

	return pCmd;
}

MCommand* MMatchServer::CreateCmdMatchResponseLoginFailed(const MUID& uidComm, const int nResult)
{
	MCommand* pCmd = CreateCommand(MC_MATCH_RESPONSE_LOGIN, uidComm);
	pCmd->AddParameter(new MCommandParameterInt(nResult));
	pCmd->AddParameter(new MCommandParameterString(MGetServerConfig()->GetServerName()));
	pCmd->AddParameter(new MCommandParameterChar((char)MGetServerConfig()->GetServerMode()));
	pCmd->AddParameter(new MCommandParameterString("Ana"));
	pCmd->AddParameter(new MCommandParameterUChar((unsigned char)MMUG_FREE));
	pCmd->AddParameter(new MCommandParameterUChar((unsigned char)MMPG_FREE));
	pCmd->AddParameter(new MCommandParameterUID(MUID(0,0)));
	pCmd->AddParameter(new MCommandParameterString("A"));
	
	unsigned char tmp = 0;
	void* pBlob = MMakeBlobArray(sizeof(unsigned char), sizeof(unsigned char));
	unsigned char* pCmdBlock = (unsigned char*)MGetBlobArrayElement(pBlob, 0);
	memcpy(pCmdBlock, &tmp, sizeof(unsigned char));

	pCmd->AddParameter(new MCommandParameterBlob(pBlob, MGetBlobArraySize(pBlob)));
	MEraseBlobArray(pBlob);

	return pCmd;
}


bool MMatchServer::AddObjectOnMatchLogin(const MUID& uidComm, 
 										 MMatchAccountInfo* pSrcAccountInfo,
 										 bool bFreeLoginIP,
										 string strCountryCode3,
										 u32 nChecksumPack)
{
	MCommObject* pCommObj = (MCommObject*)m_CommRefCache.GetRef(uidComm);
	if (pCommObj == NULL) return false;

	// A connection may log in only once; a second login would overwrite the live object.
	if (GetObject(uidComm) != NULL) return false;

	MUID AllocUID = uidComm;
	int nErrCode = ObjectAdd(uidComm);
	if(nErrCode!=MOK){
		LOG(LOG_DEBUG, MErrStr(nErrCode) );
	}

	MMatchObject* pObj = GetObject(AllocUID);
	if (pObj == NULL) 
	{
		Disconnect(uidComm);
		return false;
	}

	pObj->AddCommListener(uidComm);
	pObj->SetObjectType(MOT_PC);
	memcpy(pObj->GetAccountInfo(), pSrcAccountInfo, sizeof(MMatchAccountInfo));
	pObj->SetFreeLoginIP(bFreeLoginIP);
	pObj->UpdateTickLastPacketRecved();

	if (pCommObj != NULL)
	{
		pObj->SetPeerAddr(pCommObj->GetIP(), pCommObj->GetIPString(), pCommObj->GetPort());
	}

	// The connection now has a player object, so it is no longer unauthenticated.
	OnConnectionAuthenticated(uidComm);
	
	SetClientClockSynchronize(uidComm);

	if (MGetServerConfig()->CheckPremiumIP())
	{
		if (pCommObj)
		{
			bool bIsPremiumIP = false;
			bool bExistPremiumIPCache = false;
			
			bExistPremiumIPCache = MPremiumIPCache()->CheckPremiumIP(pCommObj->GetIP(), bIsPremiumIP);

			if (!bExistPremiumIPCache)
			{
				if (GetDBMgr()->CheckPremiumIP(pCommObj->GetIPString(), bIsPremiumIP))
				{
					MPremiumIPCache()->AddIP(pCommObj->GetIP(), bIsPremiumIP);
				}
				else
				{
					MPremiumIPCache()->OnDBFailed();
				}

			}

			if (bIsPremiumIP) pObj->GetAccountInfo()->m_nPGrade = MMPG_PREMIUM_IP;
		}		
	}

	MCommand* pCmd = CreateCmdMatchResponseLoginOK(uidComm, 
												   AllocUID, 
												   pObj->GetAccountInfo()->m_szUserID,
												   pObj->GetAccountInfo()->m_nUGrade,
                                                   pObj->GetAccountInfo()->m_nPGrade,
												   pObj->GetAntiHackInfo()->m_szRandomValue);
	Post(pCmd);	

	MAsyncDBJob_InsertConnLog* pNewJob = new MAsyncDBJob_InsertConnLog();
	pNewJob->Input(pObj->GetAccountInfo()->m_nAID, pObj->GetIPString(), "" );
	PostAsyncJob(pNewJob);

	return true;
}

void MMatchServer::OnMatchLoginGoogle(const MUID& CommUID, const char* IdToken,
	int CommandVersion, u32 ChecksumPack,
	u32 Major, u32 Minor, u32 Patch, u32 Revision)
{
	if (!MGetServerConfig()->GoogleOAuthEnabled)
	{
		NotifyFailedLogin(CommUID, "Google OAuth is not enabled on this server");
		return;
	}

	bool bFreeLoginIP = false;
	std::string strCountryCode3;

	if (!CheckOnLoginPre(CommUID, CommandVersion, bFreeLoginIP, strCountryCode3)) return;

	MAsyncDBJob_GoogleOAuth* pNewJob = new MAsyncDBJob_GoogleOAuth();
	pNewJob->Input(CommUID, IdToken, CommandVersion, ChecksumPack,
		Major, Minor, Patch, Revision, bFreeLoginIP, strCountryCode3);
	PostAsyncJob(pNewJob);
}

void MMatchServer::OnMatchLoginSession(const MUID& CommUID, const char* SessionToken,
	int CommandVersion, u32 ChecksumPack,
	u32 Major, u32 Minor, u32 Patch, u32 Revision)
{
	bool bFreeLoginIP = false;
	std::string strCountryCode3;

	if (!CheckOnLoginPre(CommUID, CommandVersion, bFreeLoginIP, strCountryCode3)) return;

	MAsyncDBJob_LoginSession* pNewJob = new MAsyncDBJob_LoginSession();
	pNewJob->Input(CommUID, SessionToken, CommandVersion, ChecksumPack,
		Major, Minor, Patch, Revision, bFreeLoginIP, strCountryCode3);
	PostAsyncJob(pNewJob);
}

static MCommand* CreateCmdLoginGoogleResponse(MMatchServer* pServer, const MUID& uidComm,
	int errCode, const std::string& sessionToken, int64_t expiresAt)
{
	MCommand* pCmd = pServer->CreateCommand(MC_MATCH_RESPONSE_LOGIN_GOOGLE, uidComm);
	pCmd->AddParameter(new MCommandParameterInt(errCode));
	pCmd->AddParameter(new MCommandParameterString(sessionToken.c_str()));
	pCmd->AddParameter(new MCommandParameterInt(static_cast<int>(expiresAt)));
	return pCmd;
}

void MMatchServer::OnAsyncGoogleOAuthJob(MAsyncJob* pJobResult)
{
	MAsyncDBJob_GoogleOAuth* pJob = static_cast<MAsyncDBJob_GoogleOAuth*>(pJobResult);

	MUID CommUID = pJob->GetCommUID();

	if (!pJob->Verified || pJob->AID == 0)
	{
		NotifyFailedLogin(CommUID, pJob->ErrorMsg.empty()
			? "Google OAuth verification failed" : pJob->ErrorMsg.c_str());
		return;
	}

	MMatchAccountInfo accountInfo;
	if (!GetDBMgr()->GetAccountInfo(static_cast<int>(pJob->AID), &accountInfo))
	{
		NotifyFailedLogin(CommUID, "Failed to retrieve account information");
		return;
	}

#ifndef _DEBUG
	MMatchObject* pCopyObj = GetPlayerByAID(accountInfo.m_nAID);
	if (pCopyObj != NULL)
	{
		DisconnectObject(pCopyObj->GetUID());
	}
#endif

	if ((accountInfo.m_nUGrade == MMUG_BLOCKED) || (accountInfo.m_nUGrade == MMUG_PENALTY))
	{
		MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, MERR_CLIENT_MMUG_BLOCKED);
		Post(pCmd);
		return;
	}

	if (!AddObjectOnMatchLogin(CommUID, &accountInfo,
		pJob->IsFreeLoginIP(), pJob->GetCountryCode3(), pJob->GetChecksumPack()))
	{
		return;
	}

	// Send Google login response with session token
	MCommand* pCmd = CreateCmdLoginGoogleResponse(this, CommUID,
		0, pJob->SessionToken, pJob->SessionExpiresAt);
	Post(pCmd);
}

void MMatchServer::OnAsyncLoginSessionJob(MAsyncJob* pJobResult)
{
	MAsyncDBJob_LoginSession* pJob = static_cast<MAsyncDBJob_LoginSession*>(pJobResult);

	MUID CommUID = pJob->GetCommUID();

	if (pJob->AID == 0)
	{
		NotifyFailedLogin(CommUID, pJob->ErrorMsg.empty()
			? "Session login failed" : pJob->ErrorMsg.c_str());
		return;
	}

	MMatchAccountInfo accountInfo;
	if (!GetDBMgr()->GetAccountInfo(static_cast<int>(pJob->AID), &accountInfo))
	{
		NotifyFailedLogin(CommUID, "Failed to retrieve account information");
		return;
	}

#ifndef _DEBUG
	MMatchObject* pCopyObj = GetPlayerByAID(accountInfo.m_nAID);
	if (pCopyObj != NULL)
	{
		DisconnectObject(pCopyObj->GetUID());
	}
#endif

	if ((accountInfo.m_nUGrade == MMUG_BLOCKED) || (accountInfo.m_nUGrade == MMUG_PENALTY))
	{
		MCommand* pCmd = CreateCmdMatchResponseLoginFailed(CommUID, MERR_CLIENT_MMUG_BLOCKED);
		Post(pCmd);
		return;
	}

	if (!AddObjectOnMatchLogin(CommUID, &accountInfo,
		pJob->IsFreeLoginIP(), pJob->GetCountryCode3(), pJob->GetChecksumPack()))
	{
		return;
	}

	// Send session login response with renewed session token
	MCommand* pCmd = CreateCmdLoginGoogleResponse(this, CommUID,
		0, pJob->NewSessionToken, pJob->NewSessionExpiresAt);
	Post(pCmd);
}