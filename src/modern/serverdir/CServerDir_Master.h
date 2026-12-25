// ServerDir.dll for the modern build (docs/MODERN.md M-E6): IServerDirectory
// on a GameSpy "classic" master server, 333networks' by default, in place of
// Sierra's WON servers, which are gone. Written for this project; it has no
// WON or GameSpy code. src/Game/Libs/ServerDir/ is the retail one.
//
// The classic protocol is text, "\key\value\...":
//  - a server sends "\heartbeat\<query port>\gamename\nolf2" to the master
//    (UDP 27900) each minute; the master asks it "\secure\<challenge>" and
//    "\status\", at the query port, and so do players;
//  - a browser connects to the master (TCP 28900), which sends a challenge;
//    it answers and asks for the list, 6 bytes a server (address, port);
//    then it asks each server for its "\status\".
//
// There is no thread but the one that looks up the master's address. The
// game asks for the status each frame (its screens, and the server's
// update), and the work is done then (Pump).

#ifndef __CSERVERDIR_MASTER_H__
#define __CSERVERDIR_MASTER_H__

#pragma warning( disable : 4786 )
#pragma warning( disable : 4503 )

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock.h>
#include <stdio.h>

#include "iserverdir.h"
#include "iserverdir_titan.h"

#include <deque>
#include <map>
#include <string>
#include <vector>

struct SResolveJob;

class CServerDir_Master : public IServerDirectory
{
public:
	CServerDir_Master(bool bClientSide, ILTCSBase &cCSBase, HMODULE hResourceModule);
	virtual ~CServerDir_Master();

	virtual bool QueueRequest(ERequest eNewRequest);
	virtual bool QueueRequestList(const TRequestList &cNewRequests);
	virtual TRequestList GetWaitingRequestList() const;
	virtual bool ClearRequestList();
	virtual ERequestResult ProcessRequest(ERequest eNewRequest, uint32 nTimeout);
	virtual bool PauseRequestList();
	virtual bool ProcessRequestList();
	virtual ERequestResult BlockOnActiveRequest(uint32 nTimeout);
	virtual ERequestResult BlockOnRequest(ERequest eBlockRequest, uint32 nTimeout);
	virtual ERequestResult BlockOnRequestList(const TRequestList &cBlockRequestList, uint32 nTimeout);
	virtual ERequestResult BlockOnProcessing(uint32 nTimeout);
	virtual bool IsRequestPending(ERequest ePendingRequest) const;
	virtual ERequest GetLastSuccessfulRequest() const { return m_eLastSuccess; }
	virtual ERequest GetLastErrorRequest() const { return m_eLastError; }
	virtual ERequest GetActiveRequest() const;
	virtual ERequest GetLastRequest() const { return m_eLast; }
	virtual ERequestResult GetLastRequestResult() const { return m_eLastResult; }
	virtual const char* GetLastRequestResultString() const { return m_sLastResult.c_str(); }

	virtual EStatus GetCurStatus() const;
	virtual const char* GetCurStatusString() const { return m_sStatus.c_str(); }

	virtual void SetStartupInfo(ILTMessage_Read &cMsg);
	virtual void GetStartupInfo(ILTMessage_Write &cMsg);
	virtual void SetGameName(const char *pName) { m_sGameName = pName ? pName : ""; }
	virtual const char* GetGameName() const { return m_sGameName.c_str(); }

	// No CD keys (M-G17): every key is good.
	virtual bool SetCDKey(const char *pKey) { m_sCDKey = pKey ? pKey : ""; return true; }
	virtual bool GetCDKey(std::string *pKey);
	virtual bool IsCDKeyValid() const { return true; }

	// No version server: this version is the newest.
	virtual void SetVersion(const char *pVersion) { m_sVersion = pVersion ? pVersion : ""; }
	virtual void SetRegion(const char *pRegion) { m_sRegion = pRegion ? pRegion : ""; }
	virtual bool IsVersionValid() const { return true; }
	virtual bool IsVersionNewest() const { return true; }
	virtual bool IsPatchAvailable() const { return false; }

	// Nor messages of the day.
	virtual bool IsMOTDNew(EMOTD) const { return false; }
	virtual char const* GetMOTD(EMOTD) const { return ""; }

	virtual bool SetActivePeer(const char *pAddr);
	virtual bool GetActivePeer(std::string *pAddr, bool *pLocal) const;
	virtual bool RemoveActivePeer();
	virtual bool SetActivePeerInfo(EPeerInfo eInfoType, ILTMessage_Read &cMsg);
	virtual bool HasActivePeerInfo(EPeerInfo eInfoType) const;
	virtual bool GetActivePeerInfo(EPeerInfo eInfoType, ILTMessage_Write *pMsg) const;
	virtual TPeerList GetPeerList() const;
	virtual void ClearPeerList();

	virtual bool HandleNetMessage(ILTMessage_Read &cMsg, const char *pSender, uint16 nPort);
	virtual bool SetNetHeader(ILTMessage_Read &cMsg);

private:
	typedef std::vector<uint8> TBytes;
	typedef std::map<std::string, std::string> TKeys;

	// A server. The first is this machine's.
	struct SPeer
	{
		SPeer();

		uint32		m_nIP;			// network order
		uint16		m_nPort;		// the game's, host order
		bool		m_bHasName, m_bHasSummary, m_bHasDetails, m_bHasPing, m_bValidated;
		std::string	m_sName;
		// What the game wrote (this machine's server)...
		TBytes		m_aSummary;
		// ...or what the server's status said
		std::string	m_sBuild, m_sWorld, m_sMod;
		uint8		m_nPlayers, m_nMaxPlayers, m_nGameType;
		bool		m_bPassword;
		TBytes		m_aDetails;
		uint16		m_nPing;
		float		m_fCreated;
		PeerInfo_Service_Titan	m_cService;
	};

	// A listed server whose status is asked for.
	struct SQuery
	{
		uint32	m_nIP;		// network order
		uint16	m_nPort;	// the query port, network order
		int		m_nTries;
		DWORD	m_nSent;
		bool	m_bDone;
		uint16	m_nPing;
		TKeys	m_cKeys;
	};

	enum EStep { eStep_Start, eStep_Resolve, eStep_Connect, eStep_Challenge, eStep_List, eStep_Status, eStep_Details };

	void Pump();
	ERequestResult Step(ERequest eRequest);
	ERequestResult Step_List();
	ERequestResult Step_Details();
	void StopActive();
	ERequestResult WaitFor(const TRequestList *pList, bool bAny, uint32 nTimeout);
	void StartProcessing();
	bool Validate(ERequest eRequest) const;
	bool ReceiveList();
	void QueryServers();
	void ReceiveStatus();
	void AddListedServers();
	void Finish(ERequest eRequest, ERequestResult eResult);

	bool StartServer();
	void StopServer();
	void PumpServer();
	void AnswerQuery(const char *pQuery, const sockaddr_in &cFrom);
	void SendHeartbeat(bool bStopping);

	void WriteHeader(ILTMessage_Write *pMsg);
	const char *GameSpyName() const;
	const char *GameSpyKey() const;
	std::string Text(int nID, const char *pDefault) const;

	ILTCSBase			*m_pCSBase;
	bool				m_bClientSide;
	HMODULE				m_hResources;
	std::string			m_sMaster;		// the master's host name; empty for none

	std::deque<ERequest>	m_cQueue;
	EStatus				m_eStatus;
	std::string			m_sStatus;
	ERequest			m_eLast, m_eLastSuccess, m_eLastError;
	ERequestResult		m_eLastResult;
	std::string			m_sLastResult;
	bool				m_bPumping;

	StartupInfo_Titan	m_cStartupInfo;
	std::string			m_sGameName, m_sCDKey, m_sVersion, m_sRegion;
	TBytes				m_aHeader;

	std::vector<SPeer>	m_aPeers;
	uint32				m_nActivePeer;

	// The active request
	EStep				m_eStep;
	DWORD				m_nStepTime;
	int					m_nTries;
	SResolveJob			*m_pListResolve;
	SOCKET				m_hList;
	SOCKET				m_hQuery;
	std::string			m_sReceived;
	std::vector<SQuery>	m_aQueries;
	uint32				m_nDetailsIP;
	uint16				m_nDetailsPort;
	bool				m_bDetailsHere;

	// The published server
	SOCKET				m_hServer;
	uint16				m_nServerPort;	// the query port, host order
	SResolveJob			*m_pServerResolve;
	uint32				m_nMasterIP;	// network order; 0 while unknown
	DWORD				m_nHeartbeatTime;
	bool				m_bHeartbeatDue;
	bool				m_bMasterAsked;
};

#endif
