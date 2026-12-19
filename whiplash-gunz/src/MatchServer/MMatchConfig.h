#pragma once

#include <string>
#include <list>
#include <vector>
#include <set>
#include <vector>

#include "MMatchMap.h"
#include "MMatchGlobal.h"
#include "IDatabase.h"

struct DailyBoostTier {
	int Percent; // XP bonus in percent, e.g. 50 = +50%
	int Weight;  // relative chance among the tiers
};

class MMatchConfig
{
private:
	char Server[256];
	char Database[256];
	char				m_szDB_DNS[64];
	char				m_szDB_UserName[64];
	char				m_szDB_Password[64];

	int					m_nMaxUser;
	int					m_nServerID;
	char				m_szServerName[256];

	MMatchServerMode	m_nServerMode;
	bool				m_bRestrictionMap;
	std::set<int>			m_EnableMaps;
	std::list<std::string>		m_FreeLoginIPList;
	bool				m_bCheckPremiumIP;
	std::string				m_strCountry;
	std::string				m_strLanguage;

	bool				m_bEnabledCreateLadderGame;

	char				m_NJ_szDBAgentIP[64];
	int					m_NJ_nDBAgentPort;
	int					m_NJ_nGameCode;

	// filter
	bool				m_bUseFilter;
	bool				m_bAcceptInvalidIP;

	// environment.
	bool				m_bIsUseEvent;
	bool				m_bIsUseFileCrc;
	bool				m_bIgnoreQuestLevelRequirements;

	// debug.
	std::list<std::string>		m_DebugLoginIPList;
	bool				m_bIsDebugServer;

	// keeper ip.
	std::string				m_strKeeperIP;

	// Resource limits ([SECURITY]); 0 disables a limit.
	int					m_nWsMaxMessageBytes = 0;
	int					m_nMaxUnauthenticatedConnections = 0;
	int					m_nUnauthenticatedTimeoutSeconds = 0;
	int					m_nMaxFailedPasswordLoginsPerIP = 0;
	int					m_nLoginFailureWindowSeconds = 0;
	int					m_nLoginFailureBlockSeconds = 0;

	// WebSocket listener / reverse proxy.
	std::string				m_strWsBindAddress = "0.0.0.0";
	std::vector<std::string>	m_TrustedProxies;
	std::string				m_strForwardedHeader = "X-Forwarded-For";

	std::string GameDirectory = "";
	bool bIsMasterServer = true;
	DatabaseType DBType = DatabaseType::SQLite;

	bool				m_bIsComplete;

	char  m_szAdminApiSecret[128];
	int   m_nDailyBountyBP;
	int   m_nAdminHttpPort;
	int   m_nDailyBountyExpirySec;
	int   m_nDailyBoostChancePct;
	int   m_nDailyBoostDurationMin;
	std::vector<DailyBoostTier> m_DailyBoostTiers;

	void AddFreeLoginIP(const char* szIP);
	void AddDebugLoginIP( const char* szIP );
	void TrimStr(const char* szSrcStr, char* outStr, int maxlen);

public:
	MMatchConfig();
	bool Create();
	void Destroy();
	void Clear();

	const int GetMaxUser()							{ return m_nMaxUser; }
	const int GetServerID()							{ return m_nServerID; }
	const char* GetServerName()						{ return m_szServerName; }
	const MMatchServerMode		GetServerMode()		{ return m_nServerMode; }
	bool IsResMap()									{ return m_bRestrictionMap; }
	bool IsEnableMap(const MMATCH_MAP nMap)
	{
		if (!m_bRestrictionMap) return true;
		if (m_EnableMaps.find(nMap) != m_EnableMaps.end()) return true;
		return false;
	}
	const bool IsDebugServer()							{ return m_bIsDebugServer; }
	bool CheckFreeLoginIPList(const char* pszIP);
	bool IsDebugLoginIPList( const char* pszIP );
	bool CheckPremiumIP()							{ return m_bCheckPremiumIP; }

	bool IsEnabledCreateLadderGame()				{ return m_bEnabledCreateLadderGame; }
	void SetEnabledCreateLadderGame(bool bVal)		{ m_bEnabledCreateLadderGame = bVal; }

	const char* GetNJDBAgentIP()					{ return m_NJ_szDBAgentIP; }
	int GetNJDBAgentPort()							{ return m_NJ_nDBAgentPort; }
	int GetNJDBAgentGameCode()						{ return m_NJ_nGameCode; }

	const bool IsUseFilter() const						{ return m_bUseFilter; }
	const bool IsAcceptInvalidIP() const				{ return m_bAcceptInvalidIP; }
	void SetUseFilterState( const bool bUse )			{ m_bUseFilter = bUse; }
	void SetAcceptInvalidIPState( const bool bAccept )	{ m_bAcceptInvalidIP = bAccept; }

	const bool IsUseEvent() const	{ return m_bIsUseEvent; }
	const bool IsUseFileCrc() const { return m_bIsUseFileCrc; }
	const bool IsIgnoringQuestLevelRequirements() const { return m_bIgnoreQuestLevelRequirements; }

	bool IsKeeperIP( const std::string& strIP )				{ return m_strKeeperIP == strIP; }

	const std::string& GetKeeperIP() { return m_strKeeperIP; }

	int GetWsMaxMessageBytes() const { return m_nWsMaxMessageBytes; }
	int GetMaxUnauthenticatedConnections() const { return m_nMaxUnauthenticatedConnections; }
	int GetUnauthenticatedTimeoutSeconds() const { return m_nUnauthenticatedTimeoutSeconds; }
	int GetMaxFailedPasswordLoginsPerIP() const { return m_nMaxFailedPasswordLoginsPerIP; }
	int GetLoginFailureWindowSeconds() const { return m_nLoginFailureWindowSeconds; }
	int GetLoginFailureBlockSeconds() const { return m_nLoginFailureBlockSeconds; }

	const std::string& GetWsBindAddress() const { return m_strWsBindAddress; }
	const std::vector<std::string>& GetTrustedProxies() const { return m_TrustedProxies; }
	const std::string& GetForwardedHeader() const { return m_strForwardedHeader; }

	const std::string& GetCountry()	{ return m_strCountry; }
	const std::string& GetLanguage() { return m_strLanguage; }

	const bool IsComplete() { return m_bIsComplete; }

	const char* GetGameDirectory() const { return GameDirectory.c_str(); }
	bool HasGameData() const { return !GameDirectory.empty(); }

	bool IsMasterServer() const { return bIsMasterServer; }
	auto GetPort() const { return 6000; }
	auto GetDatabaseType() const { return DBType; }

	struct VersionType {
		u32 Major, Minor, Patch, Revision;
	} Version;

	bool VersionChecking = true;

	bool        GoogleOAuthEnabled  = false;
	std::string GoogleOAuthClientId;
	int         SessionExpirySec    = 86400;

	std::string RegistrationSecret;

	const char* GetAdminApiSecret() const       { return m_szAdminApiSecret; }
	int GetDailyBountyBP() const               { return m_nDailyBountyBP; }
	int GetAdminHttpPort() const               { return m_nAdminHttpPort; }
	int GetDailyBountyExpirySec() const        { return m_nDailyBountyExpirySec; }
	int GetDailyBoostChancePct() const         { return m_nDailyBoostChancePct; }
	int GetDailyBoostDurationMin() const       { return m_nDailyBoostDurationMin; }
	const std::vector<DailyBoostTier>& GetDailyBoostTiers() const { return m_DailyBoostTiers; }
};

inline MMatchConfig* MGetServerConfig()
{
	static MMatchConfig m_MatchConfig;
	return &m_MatchConfig;
}

inline bool QuestTestServer() { return (MGetServerConfig()->GetServerMode() == MSM_TEST); }


#define SERVER_CONFIG_FILENAME			"./server.ini"

#define SERVER_CONFIG_DEFAULT_NJ_DBAGENT_IP			"210.174.197.180"
#define SERVER_CONFIG_DEFAULT_NJ_DBAGENT_PORT		7500
#define SERVER_CONFIG_DEFAULT_NJ_DBAGENT_GAMECODE	1013

#define SERVER_CONFIG_DEFAULT_USE_EVENT		1
#define SERVER_CONFIG_DEFAULT_USE_FILECRC	0

#define SERVER_CONFIG_DEBUG_DEFAULT			0
