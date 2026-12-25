// ServerDir.dll for the modern build: see CServerDir_Master.h and
// docs/MODERN.md M-E6.

#include "CServerDir_Master.h"

#include "iltcsbase.h"
#include "iltcommon.h"
#include "ClientResShared.h"

#pragma comment(lib, "wsock32.lib")

#define DEFAULT_MASTER			"master.333networks.com"
#define DEFAULT_GAMESPY_NAME	"nolf2"
#define DEFAULT_GAMESPY_KEY		"g3Fo6x"
#define DEFAULT_GAME_PORT		27888

#define MASTER_HEARTBEAT_PORT	27900	// UDP
#define MASTER_LIST_PORT		28900	// TCP

#define RESOLVE_TIME			15000	// ms
#define LIST_TIME				10000	// to connect, and for each answer
#define STATUS_TIME				1200	// for one status query
#define STATUS_TRIES			3
#define STATUS_AT_ONCE			32
#define DETAILS_TIME			1500
#define DETAILS_TRIES			4
#define HEARTBEAT_TIME			60000
#define SERVER_PORTS_TO_TRY		20
#define MAX_LISTED				1000
#define MAX_REPLY				1400

// The messages between two games (retail's numbers, CServerDir_Titan.h)
enum
{
	eMsg_DetailInfo_Query = 0,
	eMsg_DetailInfo_Response = 1
};

//////////////////////////////////////////////////////////////////////////////
// The master's address, looked up on a thread of its own: gethostbyname can
// wait for many seconds. The thread keeps this DLL loaded and frees the job
// if nobody waits for it any more.

struct SResolveJob
{
	char			m_szHost[128];
	volatile uint32	m_nIP;		// network order; 0 for none
	volatile LONG	m_bDone;
	LONG			m_nRefs;
	HMODULE			m_hModule;
};

static void Resolve_Release(SResolveJob *pJob)
{
	if (InterlockedDecrement(&pJob->m_nRefs) == 0)
		HeapFree(GetProcessHeap(), 0, pJob);
}

static DWORD WINAPI Resolve_Thread(void *pParam)
{
	SResolveJob *pJob = (SResolveJob*)pParam;
	HMODULE hModule = pJob->m_hModule;
	WSADATA cData;
	if (WSAStartup(MAKEWORD(1, 1), &cData) == 0)
	{
		hostent *pHost = gethostbyname(pJob->m_szHost);
		if (pHost && pHost->h_addr_list[0])
			pJob->m_nIP = *(uint32*)pHost->h_addr_list[0];
		WSACleanup();
	}
	InterlockedExchange((LONG*)&pJob->m_bDone, 1);
	Resolve_Release(pJob);
	if (hModule)
		FreeLibraryAndExitThread(hModule, 0);
	return 0;
}

static SResolveJob *Resolve_Start(const char *pHost)
{
	SResolveJob *pJob = (SResolveJob*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(SResolveJob));
	if (!pJob)
		return NULL;
	strncpy(pJob->m_szHost, pHost, sizeof(pJob->m_szHost) - 1);
	pJob->m_nRefs = 2;

	uint32 nIP = inet_addr(pJob->m_szHost);
	if (nIP != INADDR_NONE)
	{
		pJob->m_nIP = nIP;
		pJob->m_bDone = 1;
		pJob->m_nRefs = 1;
		return pJob;
	}

	// One more reference to this DLL, which the thread gives back
	MEMORY_BASIC_INFORMATION cInfo;
	char szModule[MAX_PATH];
	if (VirtualQuery((void*)&Resolve_Thread, &cInfo, sizeof(cInfo)) &&
		GetModuleFileName((HMODULE)cInfo.AllocationBase, szModule, sizeof(szModule)))
		pJob->m_hModule = LoadLibrary(szModule);

	DWORD nID;
	HANDLE hThread = CreateThread(NULL, 0, Resolve_Thread, pJob, 0, &nID);
	if (!hThread)
	{
		if (pJob->m_hModule)
			FreeLibrary(pJob->m_hModule);
		pJob->m_bDone = 1;
		pJob->m_nRefs = 1;
		return pJob;
	}
	CloseHandle(hThread);
	return pJob;
}

static void Resolve_Drop(SResolveJob *&pJob)
{
	if (pJob)
		Resolve_Release(pJob);
	pJob = NULL;
}

//////////////////////////////////////////////////////////////////////////////
// Helpers

static void CloseSocket(SOCKET &hSocket)
{
	if (hSocket != INVALID_SOCKET)
		closesocket(hSocket);
	hSocket = INVALID_SOCKET;
}

static bool SetNonBlocking(SOCKET hSocket)
{
	unsigned long nOn = 1;
	return ioctlsocket(hSocket, FIONBIO, &nOn) == 0;
}

static std::string AddressString(uint32 nIP, uint16 nPort)
{
	const uint8 *pIP = (const uint8*)&nIP;
	char szText[32];
	sprintf(szText, "%d.%d.%d.%d:%d", pIP[0], pIP[1], pIP[2], pIP[3], (int)nPort);
	return szText;
}

// "a.b.c.d" or "a.b.c.d:port"
static bool ParseAddress(const char *pText, uint32 *pIP, uint16 *pPort)
{
	char szHost[64];
	strncpy(szHost, pText, sizeof(szHost) - 1);
	szHost[sizeof(szHost) - 1] = '\0';
	*pPort = DEFAULT_GAME_PORT;
	char *pColon = strchr(szHost, ':');
	if (pColon)
	{
		int nPort = atoi(pColon + 1);
		if (nPort <= 0 || nPort > 65535)
			return false;
		*pPort = (uint16)nPort;
		*pColon = '\0';
	}
	*pIP = inet_addr(szHost);
	return *pIP != INADDR_NONE && *pIP != 0;
}

// The answer to a "\secure\" challenge: a keystream from the game's key,
// moved on by each character of the challenge, XORed into it; then base64
// without padding.
static std::string ChallengeAnswer(const std::string &sChallenge, const char *pKey)
{
	static const char s_szDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	uint8 aState[256];
	uint8 aMixed[66];
	uint8 a = 0, b = 0, t;
	int nKeyLen = strlen(pKey);
	int i, n;

	for (i = 0; i < 256; ++i)
		aState[i] = (uint8)i;
	for (i = 0; nKeyLen > 0 && i < 256; ++i)
	{
		b = (uint8)(b + aState[i] + (uint8)pKey[i % nKeyLen]);
		t = aState[i]; aState[i] = aState[b]; aState[b] = t;
	}
	b = 0;
	for (n = 0; n < (int)sChallenge.length() && n < 64; ++n)
	{
		uint8 c = (uint8)sChallenge[n];
		a = (uint8)(a + c + 1);
		b = (uint8)(b + aState[a]);
		t = aState[a]; aState[a] = aState[b]; aState[b] = t;
		aMixed[n] = (uint8)(c ^ aState[(uint8)(aState[a] + aState[b])]);
	}
	while (n % 3)
		aMixed[n++] = 0;

	std::string sResult;
	for (i = 0; i < n; i += 3)
	{
		sResult += s_szDigits[aMixed[i] >> 2];
		sResult += s_szDigits[((aMixed[i] & 3) << 4) | (aMixed[i + 1] >> 4)];
		sResult += s_szDigits[((aMixed[i + 1] & 15) << 2) | (aMixed[i + 2] >> 6)];
		sResult += s_szDigits[aMixed[i + 2] & 63];
	}
	return sResult;
}

// The value after "\<key>\" in a text; false if it is not there or (with
// bWhole) may not all have come yet.
static bool FindValue(const std::string &sText, const char *pKey, std::string *pValue, bool bWhole)
{
	std::string sKey = std::string("\\") + pKey + "\\";
	std::string::size_type nPos = sText.find(sKey);
	if (nPos == std::string::npos)
		return false;
	nPos += sKey.length();
	std::string::size_type nEnd = sText.find('\\', nPos);
	if (nEnd == std::string::npos)
	{
		if (bWhole)
			return false;
		nEnd = sText.length();
	}
	*pValue = sText.substr(nPos, nEnd - nPos);
	return true;
}

// A value from the network, for the game: no control characters, no '%'
// (the game formats some of its strings twice), no more than nMax.
static std::string Clean(const std::string &sText, uint32 nMax)
{
	std::string sResult;
	for (uint32 i = 0; i < sText.length() && sResult.length() < nMax; ++i)
	{
		if ((uint8)sText[i] >= ' ' && sText[i] != '%')
			sResult += sText[i];
	}
	return sResult;
}

static void AddKey(std::string &sReply, const std::string &sKey, const char *pValue)
{
	std::string sValue(pValue ? pValue : "");
	for (uint32 i = 0; i < sValue.length(); ++i)
	{
		if (sValue[i] == '\\')
			sValue[i] = '/';
	}
	// (leave room for the end)
	if (sReply.length() + sKey.length() + sValue.length() + 2 > MAX_REPLY - 32)
		return;
	sReply += "\\" + sKey + "\\" + sValue;
}

static void AddKey(std::string &sReply, const std::string &sKey, int nValue)
{
	char szValue[16];
	sprintf(szValue, "%d", nValue);
	AddKey(sReply, sKey, szValue);
}

//////////////////////////////////////////////////////////////////////////////
// The setting MasterServer: a host name or address, or "none". From the
// command line ("+MasterServer <host>"), else autoexec.cfg.

static const char *NextWord(const char *p, std::string *pWord)
{
	pWord->erase();
	while (*p == ' ' || *p == '\t')
		++p;
	bool bQuoted = (*p == '"');
	if (bQuoted)
		++p;
	while (*p && *p != '\r' && *p != '\n' && (bQuoted ? *p != '"' : (*p != ' ' && *p != '\t')))
		*pWord += *p++;
	if (bQuoted && *p == '"')
		++p;
	return p;
}

static std::string ReadMasterSetting()
{
	std::string sWord, sValue;
	bool bFound = false;

	const char *p = GetCommandLine();
	while (p && *p)
	{
		const char *pStart = p;
		p = NextWord(p, &sWord);
		if (p == pStart)
			break;
		if (stricmp(sWord.c_str(), "+MasterServer") == 0 || stricmp(sWord.c_str(), "-MasterServer") == 0)
		{
			p = NextWord(p, &sValue);
			bFound = true;
		}
	}

	if (!bFound)
	{
		FILE *pFile = fopen("autoexec.cfg", "r");
		if (pFile)
		{
			char szLine[512];
			while (fgets(szLine, sizeof(szLine), pFile))
			{
				const char *pLine = NextWord(szLine, &sWord);
				if (stricmp(sWord.c_str(), "MasterServer") == 0)
					NextWord(pLine, &sValue);
			}
			fclose(pFile);
		}
	}

	if (stricmp(sValue.c_str(), "none") == 0)
		return "";
	if (sValue.empty() || sValue.length() > 100 || sValue.find_first_of(" \t/\\:") != std::string::npos)
		return DEFAULT_MASTER;
	return sValue;
}

//////////////////////////////////////////////////////////////////////////////
// CServerDir_Master

CServerDir_Master::SPeer::SPeer() :
	m_nIP(0),
	m_nPort(DEFAULT_GAME_PORT),
	m_bHasName(false),
	m_bHasSummary(false),
	m_bHasDetails(false),
	m_bHasPing(false),
	m_bValidated(false),
	m_nPlayers(0),
	m_nMaxPlayers(0),
	m_nGameType(0),
	m_bPassword(false),
	m_nPing(0),
	m_fCreated(0.0f)
{
	m_cService.m_nCurNumPlayers = 0;
	m_cService.m_nMaxNumPlayers = 0;
	m_cService.m_bUsePassword = false;
	m_cService.m_nScoreLimit = 0;
	m_cService.m_nTimeLimit = 0;
}

CServerDir_Master::CServerDir_Master(bool bClientSide, ILTCSBase &cCSBase, HMODULE hResourceModule) :
	m_pCSBase(&cCSBase),
	m_bClientSide(bClientSide),
	m_hResources(hResourceModule),
	m_eStatus(eStatus_Waiting),
	m_eLast(eRequest_Nothing),
	m_eLastSuccess(eRequest_Nothing),
	m_eLastError(eRequest_Nothing),
	m_eLastResult(eRequestResult_Success),
	m_bPumping(false),
	m_nActivePeer(0),
	m_eStep(eStep_Start),
	m_nStepTime(0),
	m_nTries(0),
	m_pListResolve(NULL),
	m_hList(INVALID_SOCKET),
	m_hQuery(INVALID_SOCKET),
	m_nDetailsIP(0),
	m_nDetailsPort(0),
	m_bDetailsHere(false),
	m_hServer(INVALID_SOCKET),
	m_nServerPort(0),
	m_pServerResolve(NULL),
	m_nMasterIP(0),
	m_nHeartbeatTime(0),
	m_bHeartbeatDue(false),
	m_bMasterAsked(false)
{
	WSADATA cData;
	WSAStartup(MAKEWORD(1, 1), &cData);

	m_sMaster = ReadMasterSetting();
	m_sStatus = Text(IDS_WAITING, "Waiting");
	m_aPeers.resize(1);
}

CServerDir_Master::~CServerDir_Master()
{
	StopActive();
	StopServer();
	WSACleanup();
}

std::string CServerDir_Master::Text(int nID, const char *pDefault) const
{
	char szText[256];
	if (m_hResources && LoadString(m_hResources, nID, szText, sizeof(szText)) > 0)
		return szText;
	return pDefault;
}

const char *CServerDir_Master::GameSpyName() const
{
	return m_cStartupInfo.m_sGameSpyName.empty() ? DEFAULT_GAMESPY_NAME : m_cStartupInfo.m_sGameSpyName.c_str();
}

const char *CServerDir_Master::GameSpyKey() const
{
	return m_cStartupInfo.m_sGameSpySecretKey.empty() ? DEFAULT_GAMESPY_KEY : m_cStartupInfo.m_sGameSpySecretKey.c_str();
}

//////////////////////////////////////////////////////////////////////////////
// The requests

bool CServerDir_Master::Validate(ERequest eRequest) const
{
	switch (eRequest)
	{
		case eRequest_Validate_Client :
		case eRequest_Peer_Name :
		case eRequest_Peer_Summary :
		case eRequest_Peer_Details :
			return m_nActivePeer != 0;
		case eRequest_Remove_Server :
			return m_nActivePeer == 0;
		case eRequest_Publish_Server :
			return m_nActivePeer == 0 && m_aPeers[0].m_bHasName && m_aPeers[0].m_bHasSummary && m_aPeers[0].m_bHasDetails;
	}
	return true;
}

bool CServerDir_Master::QueueRequest(ERequest eNewRequest)
{
	if (!Validate(eNewRequest))
		return false;
	if (eNewRequest == eRequest_Peer_Details)
	{
		// (the active peer can change before it is this request's turn)
		m_nDetailsIP = m_aPeers[m_nActivePeer].m_nIP;
		m_nDetailsPort = m_aPeers[m_nActivePeer].m_nPort;
	}
	m_cQueue.push_back(eNewRequest);
	if (m_eStatus == eStatus_Waiting)
		StartProcessing();
	return true;
}

bool CServerDir_Master::QueueRequestList(const TRequestList &cNewRequests)
{
	uint32 i;
	for (i = 0; i < cNewRequests.size(); ++i)
	{
		if (!Validate(cNewRequests[i]))
			return false;
	}
	for (i = 0; i < cNewRequests.size(); ++i)
		QueueRequest(cNewRequests[i]);
	return true;
}

IServerDirectory::TRequestList CServerDir_Master::GetWaitingRequestList() const
{
	TRequestList cResult;
	for (uint32 i = 0; i < m_cQueue.size(); ++i)
		cResult.push_back(m_cQueue[i]);
	return cResult;
}

bool CServerDir_Master::ClearRequestList()
{
	StopActive();
	m_cQueue.clear();
	if (m_eStatus == eStatus_Processing || m_eStatus == eStatus_Error)
	{
		m_eStatus = eStatus_Waiting;
		m_sStatus = Text(IDS_WAITING, "Waiting");
	}
	return true;
}

// Runs one request now, before those that wait.
IServerDirectory::ERequestResult CServerDir_Master::ProcessRequest(ERequest eNewRequest, uint32 nTimeout)
{
	if (!Validate(eNewRequest))
		return eRequestResult_Failed;

	StopActive();
	std::deque<ERequest> cOldQueue = m_cQueue;
	EStatus eOldStatus = m_eStatus;
	std::string sOldStatus = m_sStatus;

	m_cQueue.clear();
	m_eStatus = eStatus_Waiting;
	QueueRequest(eNewRequest);
	ERequestResult eResult = WaitFor(NULL, false, nTimeout);

	StopActive();
	m_cQueue = cOldQueue;
	m_eStatus = eOldStatus;
	m_sStatus = sOldStatus;
	return eResult;
}

bool CServerDir_Master::PauseRequestList()
{
	if (m_eStatus == eStatus_Error)
		return false;
	StopActive();
	m_eStatus = eStatus_Paused;
	return true;
}

bool CServerDir_Master::ProcessRequestList()
{
	if (m_eStatus == eStatus_Processing || m_eStatus == eStatus_Waiting)
		return true;
	StartProcessing();
	return true;
}

void CServerDir_Master::StartProcessing()
{
	if (m_cQueue.empty())
	{
		m_eStatus = eStatus_Waiting;
		m_sStatus = Text(IDS_WAITING, "Waiting");
		return;
	}
	m_eStatus = eStatus_Processing;
}

IServerDirectory::ERequestResult CServerDir_Master::BlockOnActiveRequest(uint32 nTimeout)
{
	return m_cQueue.empty() ? eRequestResult_Aborted : WaitFor(NULL, true, nTimeout);
}

IServerDirectory::ERequestResult CServerDir_Master::BlockOnRequest(ERequest eBlockRequest, uint32 nTimeout)
{
	TRequestList cList;
	cList.push_back(eBlockRequest);
	return BlockOnRequestList(cList, nTimeout);
}

IServerDirectory::ERequestResult CServerDir_Master::BlockOnRequestList(const TRequestList &cBlockRequestList, uint32 nTimeout)
{
	return m_cQueue.empty() ? eRequestResult_Aborted : WaitFor(&cBlockRequestList, false, nTimeout);
}

IServerDirectory::ERequestResult CServerDir_Master::BlockOnProcessing(uint32 nTimeout)
{
	return m_cQueue.empty() ? eRequestResult_Success : WaitFor(NULL, false, nTimeout);
}

// Until one request ends (bAny), one of the list's ends, or all have ended.
IServerDirectory::ERequestResult CServerDir_Master::WaitFor(const TRequestList *pList, bool bAny, uint32 nTimeout)
{
	DWORD nStart = GetTickCount();
	if (m_eStatus == eStatus_Paused)
		StartProcessing();
	while (m_eStatus == eStatus_Processing)
	{
		uint32 nWaiting = m_cQueue.size();
		Pump();
		if (m_cQueue.size() < nWaiting)
		{
			if (bAny)
				return m_eLastResult;
			for (uint32 i = 0; pList && i < pList->size(); ++i)
			{
				if ((*pList)[i] == m_eLast)
					return m_eLastResult;
			}
			continue;
		}
		if (GetTickCount() - nStart >= nTimeout)
			return eRequestResult_InProgress;
		Sleep(5);
	}
	return m_eLastResult;
}

bool CServerDir_Master::IsRequestPending(ERequest ePendingRequest) const
{
	for (uint32 i = 0; i < m_cQueue.size(); ++i)
	{
		if (m_cQueue[i] == ePendingRequest)
			return true;
	}
	return false;
}

IServerDirectory::ERequest CServerDir_Master::GetActiveRequest() const
{
	return m_cQueue.empty() ? eRequest_Nothing : m_cQueue.front();
}

IServerDirectory::EStatus CServerDir_Master::GetCurStatus() const
{
	const_cast<CServerDir_Master*>(this)->Pump();
	return m_eStatus;
}

// The work of one frame: the published server's, and the requests'. One
// request ends at most, so that WaitFor sees each.
void CServerDir_Master::Pump()
{
	if (m_bPumping)
		return;
	m_bPumping = true;

	PumpServer();

	if (m_eStatus == eStatus_Processing)
	{
		if (m_cQueue.empty())
			StartProcessing();
		else
		{
			ERequest eRequest = m_cQueue.front();
			ERequestResult eResult = Step(eRequest);
			if (eResult != eRequestResult_InProgress)
				Finish(eRequest, eResult);
		}
	}

	m_bPumping = false;
}

void CServerDir_Master::Finish(ERequest eRequest, ERequestResult eResult)
{
	StopActive();
	m_cQueue.pop_front();

	if (eRequest == eRequest_Pause)
	{
		m_eStatus = eStatus_Paused;
		return;
	}

	m_eLast = eRequest;
	m_eLastResult = eResult;
	if (eResult == eRequestResult_Success)
	{
		m_eLastSuccess = eRequest;
		if (m_cQueue.empty())
			StartProcessing();
	}
	else
	{
		m_eLastError = eRequest;
		m_eStatus = eStatus_Error;
		m_sStatus = m_sLastResult;
	}
}

// Leaves the active request at its start.
void CServerDir_Master::StopActive()
{
	Resolve_Drop(m_pListResolve);
	CloseSocket(m_hList);
	CloseSocket(m_hQuery);
	m_sReceived.erase();
	m_aQueries.clear();
	m_eStep = eStep_Start;
}

IServerDirectory::ERequestResult CServerDir_Master::Step(ERequest eRequest)
{
	switch (eRequest)
	{
		case eRequest_Update_List :
			return Step_List();
		case eRequest_Peer_Details :
			return Step_Details();
		case eRequest_Publish_Server :
			if (StartServer())
			{
				m_sLastResult = Text(IDS_WON_PUB_SUCCESS, "Successfully published server");
				return eRequestResult_Success;
			}
			m_sLastResult = Text(IDS_WON_PUB_FAIL, "Error publishing server");
			return eRequestResult_Failed;
		case eRequest_Remove_Server :
			StopServer();
			m_sLastResult = Text(IDS_WON_REM_SUCCESS, "Successfully removed server");
			return eRequestResult_Success;
	}
	// The pings come with the list; there is nothing to ask for the rest.
	m_sLastResult.erase();
	return eRequestResult_Success;
}

//////////////////////////////////////////////////////////////////////////////
// The server list

IServerDirectory::ERequestResult CServerDir_Master::Step_List()
{
	DWORD nNow = GetTickCount();
	bool bLate = (nNow - m_nStepTime) > (DWORD)(m_eStep == eStep_Resolve ? RESOLVE_TIME : LIST_TIME);

	switch (m_eStep)
	{
		case eStep_Start :
		{
			if (m_sMaster.empty())
			{
				m_sLastResult = Text(IDS_WON_LIST_SUCCESS, "Successfully retrieved server list");
				return eRequestResult_Success;
			}
			m_sStatus = Text(IDS_WON_LIST_STATUS, "Retrieving server list");
			m_pListResolve = Resolve_Start(m_sMaster.c_str());
			m_eStep = eStep_Resolve;
			m_nStepTime = nNow;
			return eRequestResult_InProgress;
		}
		case eStep_Resolve :
		{
			if (m_pListResolve && !m_pListResolve->m_bDone && !bLate)
				return eRequestResult_InProgress;
			uint32 nIP = (m_pListResolve && m_pListResolve->m_bDone) ? m_pListResolve->m_nIP : 0;
			Resolve_Drop(m_pListResolve);
			if (nIP == 0)
				break;

			m_hList = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
			if (m_hList == INVALID_SOCKET || !SetNonBlocking(m_hList))
				break;
			sockaddr_in cAddr;
			memset(&cAddr, 0, sizeof(cAddr));
			cAddr.sin_family = AF_INET;
			cAddr.sin_port = htons(MASTER_LIST_PORT);
			cAddr.sin_addr.s_addr = nIP;
			if (connect(m_hList, (sockaddr*)&cAddr, sizeof(cAddr)) != 0 && WSAGetLastError() != WSAEWOULDBLOCK)
				break;
			m_eStep = eStep_Connect;
			m_nStepTime = nNow;
			return eRequestResult_InProgress;
		}
		case eStep_Connect :
		{
			fd_set cWrite, cExcept;
			timeval cNone = { 0, 0 };
			FD_ZERO(&cWrite);
			FD_ZERO(&cExcept);
			FD_SET(m_hList, &cWrite);
			FD_SET(m_hList, &cExcept);
			if (select(0, NULL, &cWrite, &cExcept, &cNone) == SOCKET_ERROR || FD_ISSET(m_hList, &cExcept))
				break;
			if (!FD_ISSET(m_hList, &cWrite))
			{
				if (bLate)
					break;
				return eRequestResult_InProgress;
			}
			m_eStep = eStep_Challenge;
			m_nStepTime = nNow;
			return eRequestResult_InProgress;
		}
		case eStep_Challenge :
		{
			bool bOpen = ReceiveList();
			std::string sChallenge;
			// (nothing need follow the challenge, which has 6 characters)
			if (!FindValue(m_sReceived, "secure", &sChallenge, false) || sChallenge.length() < 6)
			{
				if (!bOpen || bLate || m_sReceived.length() > 512)
					break;
				return eRequestResult_InProgress;
			}
			std::string sRequest = std::string("\\gamename\\") + GameSpyName() + "\\gamever\\" + m_sVersion +
				"\\location\\0\\validate\\" + ChallengeAnswer(sChallenge, GameSpyKey()) +
				"\\enctype\\0\\final\\\\queryid\\1.1\\\\list\\cmp\\gamename\\" + GameSpyName() + "\\final\\";
			if (send(m_hList, sRequest.data(), sRequest.length(), 0) != (int)sRequest.length())
				break;
			m_sReceived.erase();
			m_eStep = eStep_List;
			m_nStepTime = nNow;
			return eRequestResult_InProgress;
		}
		case eStep_List :
		{
			static const char s_szFinal[] = "\\final\\";
			const uint32 nFinal = sizeof(s_szFinal) - 1;
			bool bOpen = ReceiveList();

			// 6 bytes a server, then the end mark. An address can start
			// with a '\' (92.) too, so look only where a server starts.
			for (uint32 nPos = 0; nPos + nFinal <= m_sReceived.length(); nPos += 6)
			{
				if (memcmp(m_sReceived.data() + nPos, s_szFinal, nFinal) == 0)
				{
					CloseSocket(m_hList);
					m_sReceived.erase();
					QueryServers();
					m_eStep = eStep_Status;
					return eRequestResult_InProgress;
				}
				if (nPos / 6 < m_aQueries.size())
					continue;	// seen in an earlier frame
				SQuery cQuery;
				memcpy(&cQuery.m_nIP, m_sReceived.data() + nPos, 4);
				memcpy(&cQuery.m_nPort, m_sReceived.data() + nPos + 4, 2);
				cQuery.m_nTries = 0;
				cQuery.m_nSent = 0;
				cQuery.m_bDone = (cQuery.m_nIP == 0 || cQuery.m_nPort == 0);
				cQuery.m_nPing = 0;
				m_aQueries.push_back(cQuery);
			}
			// (a master that refuses the game closes without the mark)
			if (!bOpen || bLate || m_aQueries.size() > MAX_LISTED)
				break;
			return eRequestResult_InProgress;
		}
		case eStep_Status :
		{
			ReceiveStatus();
			QueryServers();
			for (uint32 i = 0; i < m_aQueries.size(); ++i)
			{
				if (!m_aQueries[i].m_bDone)
					return eRequestResult_InProgress;
			}
			AddListedServers();
			m_sLastResult = Text(IDS_WON_LIST_SUCCESS, "Successfully retrieved server list");
			return eRequestResult_Success;
		}
	}

	m_sLastResult = Text(IDS_WON_LIST_FAIL, "Error retrieving server list");
	return eRequestResult_Failed;
}

// What the master sent; false when it has closed the connection.
bool CServerDir_Master::ReceiveList()
{
	char aBuffer[2048];
	for (int i = 0; i < 16; ++i)
	{
		int nLength = recv(m_hList, aBuffer, sizeof(aBuffer), 0);
		if (nLength == SOCKET_ERROR)
			return WSAGetLastError() == WSAEWOULDBLOCK;
		if (nLength == 0)
			return false;
		m_sReceived.append(aBuffer, nLength);
	}
	return true;
}

// Asks the servers that have not answered, some at a time.
void CServerDir_Master::QueryServers()
{
	static const char s_szStatus[] = "\\status\\";
	uint32 i;

	if (m_hQuery == INVALID_SOCKET)
	{
		m_hQuery = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		if (m_hQuery == INVALID_SOCKET || !SetNonBlocking(m_hQuery))
		{
			for (i = 0; i < m_aQueries.size(); ++i)
				m_aQueries[i].m_bDone = true;
			return;
		}
	}

	DWORD nNow = GetTickCount();
	int nAsked = 0;
	for (i = 0; i < m_aQueries.size() && nAsked < STATUS_AT_ONCE; ++i)
	{
		SQuery &cQuery = m_aQueries[i];
		if (cQuery.m_bDone)
			continue;
		++nAsked;
		if (cQuery.m_nTries > 0 && nNow - cQuery.m_nSent < STATUS_TIME)
			continue;
		if (cQuery.m_nTries >= STATUS_TRIES)
		{
			cQuery.m_bDone = true;
			continue;
		}
		sockaddr_in cAddr;
		memset(&cAddr, 0, sizeof(cAddr));
		cAddr.sin_family = AF_INET;
		cAddr.sin_port = cQuery.m_nPort;
		cAddr.sin_addr.s_addr = cQuery.m_nIP;
		sendto(m_hQuery, s_szStatus, sizeof(s_szStatus) - 1, 0, (sockaddr*)&cAddr, sizeof(cAddr));
		cQuery.m_nTries++;
		cQuery.m_nSent = nNow;
	}
}

void CServerDir_Master::ReceiveStatus()
{
	char aBuffer[4096];
	for (int nPacket = 0; nPacket < 256 && m_hQuery != INVALID_SOCKET; ++nPacket)
	{
		sockaddr_in cFrom;
		int nFromLength = sizeof(cFrom);
		int nLength = recvfrom(m_hQuery, aBuffer, sizeof(aBuffer) - 1, 0, (sockaddr*)&cFrom, &nFromLength);
		if (nLength == SOCKET_ERROR)
		{
			if (WSAGetLastError() == WSAEWOULDBLOCK)
				return;
			continue;	// a port that is closed, and such
		}
		aBuffer[nLength] = '\0';

		for (uint32 i = 0; i < m_aQueries.size(); ++i)
		{
			SQuery &cQuery = m_aQueries[i];
			if (cQuery.m_bDone || cQuery.m_nTries == 0 ||
				cQuery.m_nIP != cFrom.sin_addr.s_addr || cQuery.m_nPort != cFrom.sin_port)
				continue;

			if (cQuery.m_cKeys.empty())
			{
				DWORD nPing = GetTickCount() - cQuery.m_nSent;
				cQuery.m_nPing = (uint16)(nPing > 65535 ? 65535 : nPing);
			}
			// "\key\value\key\value..."; the status can come in parts, the
			// last with a \final\.
			const char *p = aBuffer;
			while (*p == '\\')
			{
				const char *pKeyEnd = strchr(p + 1, '\\');
				if (!pKeyEnd)
				{
					if (strcmp(p + 1, "final") == 0)
						cQuery.m_bDone = true;
					break;
				}
				std::string sKey(p + 1, pKeyEnd - (p + 1));
				if (sKey == "final")
				{
					cQuery.m_bDone = true;
					break;
				}
				const char *pValueEnd = strchr(pKeyEnd + 1, '\\');
				if (!pValueEnd)
					pValueEnd = pKeyEnd + strlen(pKeyEnd);
				if (!sKey.empty() && cQuery.m_cKeys.size() < 512)
					cQuery.m_cKeys[sKey] = std::string(pKeyEnd + 1, pValueEnd - (pKeyEnd + 1));
				p = pValueEnd;
			}
			break;
		}
	}
}

static int KeyNumber(std::map<std::string, std::string> &cKeys, const char *pKey, int nDefault, int nMax)
{
	std::map<std::string, std::string>::iterator iKey = cKeys.find(pKey);
	if (iKey == cKeys.end() || iKey->second.empty())
		return nDefault;
	int nValue = atoi(iKey->second.c_str());
	return nValue < 0 ? 0 : (nValue > nMax ? nMax : nValue);
}

// NetDefs.h's GameType, from the name a server gives
static uint8 GameTypeNumber(const std::string &sName)
{
	static const char *s_aNames[] = { "Single", "Cooperative", "Deathmatch", "TeamDeathmatch", "DoomsDay" };
	for (int i = 0; i < sizeof(s_aNames) / sizeof(s_aNames[0]); ++i)
	{
		if (stricmp(sName.c_str(), s_aNames[i]) == 0)
			return (uint8)i;
	}
	return 0;
}

void CServerDir_Master::AddListedServers()
{
	for (uint32 i = 0; i < m_aQueries.size(); ++i)
	{
		SQuery &cQuery = m_aQueries[i];
		TKeys &cKeys = cQuery.m_cKeys;
		if (cKeys.find("hostname") == cKeys.end())
			continue;	// no answer
		TKeys::iterator iGame = cKeys.find("gamename");
		if (iGame != cKeys.end() && stricmp(iGame->second.c_str(), GameSpyName()) != 0)
			continue;

		// The game's port, which is one below the query port if a server
		// does not say (retail's was)
		int nPort = KeyNumber(cKeys, "hostport", 0, 65535);
		if (nPort == 0)
			nPort = ntohs(cQuery.m_nPort) - 1;

		uint32 nOldActive = m_nActivePeer;
		if (nPort <= 0 || !SetActivePeer(AddressString(cQuery.m_nIP, (uint16)nPort).c_str()))
			continue;
		SPeer &cPeer = m_aPeers[m_nActivePeer];
		m_nActivePeer = nOldActive;

		cPeer.m_sName = Clean(cKeys["hostname"], 100);
		cPeer.m_bHasName = true;
		// This project's servers give their build, which must be the
		// player's; the version tells others apart from it.
		cPeer.m_sBuild = Clean(cKeys.find("build") != cKeys.end() ? cKeys["build"] : cKeys["gamever"], 60);
		cPeer.m_sWorld = Clean(cKeys["mapname"], 100);
		cPeer.m_sMod = Clean(cKeys["modname"], 60);
		cPeer.m_nPlayers = (uint8)KeyNumber(cKeys, "numplayers", 0, 255);
		cPeer.m_nMaxPlayers = (uint8)KeyNumber(cKeys, "maxplayers", 0, 255);
		cPeer.m_bPassword = KeyNumber(cKeys, "password", 0, 1) != 0;
		cPeer.m_nGameType = GameTypeNumber(cKeys["gametype"]);
		cPeer.m_bHasSummary = true;
		cPeer.m_nPing = cQuery.m_nPing;
		cPeer.m_bHasPing = true;
	}
}

//////////////////////////////////////////////////////////////////////////////
// A server's details: asked for and given in the game's own packets, as in
// retail.

void CServerDir_Master::WriteHeader(ILTMessage_Write *pMsg)
{
	for (uint32 i = 0; i < m_aHeader.size(); ++i)
		pMsg->Writeuint8(m_aHeader[i]);
}

IServerDirectory::ERequestResult CServerDir_Master::Step_Details()
{
	DWORD nNow = GetTickCount();
	if (m_eStep == eStep_Start)
	{
		m_eStep = eStep_Details;
		m_nTries = 0;
		m_bDetailsHere = false;
	}

	if (m_bDetailsHere)
	{
		m_sLastResult = Text(IDS_WON_DETAIL_SUCCESS, "Server details queried successfully");
		return eRequestResult_Success;
	}
	if (m_nTries > 0 && nNow - m_nStepTime < DETAILS_TIME)
		return eRequestResult_InProgress;
	if (m_nTries >= DETAILS_TRIES)
	{
		m_sLastResult = Text(IDS_WON_DETAIL_FAIL, "Server is not responding");
		return eRequestResult_Failed;
	}

	ILTMessage_Write *pMsg;
	if (m_pCSBase->Common()->CreateMessage(pMsg) == LT_OK)
	{
		CLTMsgRef_Write cMsg(pMsg);
		WriteHeader(cMsg);
		cMsg->Writeuint8(eMsg_DetailInfo_Query);
		std::string sHost = AddressString(m_nDetailsIP, m_nDetailsPort);
		sHost.erase(sHost.find(':'));
		// The engine has no socket before a game starts, except after a
		// ping, which opens it (retail pinged each server this way).
		uint32 nPing;
		if (m_pCSBase->StartPing(sHost.c_str(), m_nDetailsPort, &nPing) == LT_OK)
			m_pCSBase->RemovePing(nPing);
		m_pCSBase->SendTo(cMsg->Read(), sHost.c_str(), m_nDetailsPort);
	}
	m_nTries++;
	m_nStepTime = nNow;
	return eRequestResult_InProgress;
}

bool CServerDir_Master::HandleNetMessage(ILTMessage_Read &cMsg, const char *pSender, uint16 nPort)
{
	uint8 nID = cMsg.Readuint8();

	if (nID == eMsg_DetailInfo_Query)
	{
		if (m_bClientSide)
			return false;
		TBytes &aDetails = m_aPeers[0].m_aDetails;
		ILTMessage_Write *pMsg;
		if (m_pCSBase->Common()->CreateMessage(pMsg) != LT_OK)
			return true;
		CLTMsgRef_Write cReply(pMsg);
		WriteHeader(cReply);
		cReply->Writeuint8(eMsg_DetailInfo_Response);
		cReply->Writeuint32(aDetails.size());
		if (!aDetails.empty())
			cReply->WriteData(&aDetails[0], aDetails.size() * 8);
		m_pCSBase->SendTo(cReply->Read(), pSender, nPort);
		return true;
	}

	if (nID == eMsg_DetailInfo_Response)
	{
		if (m_eStatus != eStatus_Processing || m_eStep != eStep_Details ||
			inet_addr(pSender) != m_nDetailsIP || nPort != m_nDetailsPort)
			return false;
		uint32 nLength = cMsg.Readuint32();
		uint32 nLeft = cMsg.TellEnd() / 8;
		if (nLength > nLeft)
			return false;	// cut short, or not what it says
		for (uint32 i = 1; i < m_aPeers.size(); ++i)
		{
			SPeer &cPeer = m_aPeers[i];
			if (cPeer.m_nIP != m_nDetailsIP || cPeer.m_nPort != m_nDetailsPort)
				continue;
			cPeer.m_aDetails.resize(nLength);
			if (nLength)
				cMsg.ReadData(&cPeer.m_aDetails[0], nLength * 8);
			cPeer.m_bHasDetails = true;
			m_bDetailsHere = true;
			break;
		}
		return true;
	}

	cMsg.Seek(-8);
	return false;
}

bool CServerDir_Master::SetNetHeader(ILTMessage_Read &cMsg)
{
	CLTMsgRef_Read cMsgRef(&cMsg);
	m_aHeader.clear();
	cMsg.SeekTo(0);
	for (uint32 nLeft = cMsg.Size() / 8; nLeft != 0; --nLeft)
		m_aHeader.push_back(cMsg.Readuint8());
	cMsg.SeekTo(0);
	return true;
}

//////////////////////////////////////////////////////////////////////////////
// This machine's server, on the list

// The query port is the one above the game's, or the first free one from
// there (as retail's, one above).
bool CServerDir_Master::StartServer()
{
	if (m_sMaster.empty() || m_hServer != INVALID_SOCKET)
		return true;

	m_hServer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (m_hServer == INVALID_SOCKET)
		return false;
	sockaddr_in cAddr;
	memset(&cAddr, 0, sizeof(cAddr));
	cAddr.sin_family = AF_INET;
	cAddr.sin_addr.s_addr = INADDR_ANY;
	m_nServerPort = 0;
	for (int i = 1; i <= SERVER_PORTS_TO_TRY && m_nServerPort == 0; ++i)
	{
		int nPort = m_aPeers[0].m_nPort + i;
		if (nPort > 65535)
			break;
		cAddr.sin_port = htons((uint16)nPort);
		if (bind(m_hServer, (sockaddr*)&cAddr, sizeof(cAddr)) == 0)
			m_nServerPort = (uint16)nPort;
	}
	if (m_nServerPort == 0 || !SetNonBlocking(m_hServer))
	{
		CloseSocket(m_hServer);
		return false;
	}

	m_bHeartbeatDue = true;
	m_bMasterAsked = false;
	m_nMasterIP = 0;
	m_pCSBase->CPrint("Internet server list: %s, query port UDP %d", m_sMaster.c_str(), (int)m_nServerPort);
	return true;
}

void CServerDir_Master::StopServer()
{
	if (m_hServer != INVALID_SOCKET && m_nMasterIP != 0)
		SendHeartbeat(true);
	CloseSocket(m_hServer);
	Resolve_Drop(m_pServerResolve);
	m_nMasterIP = 0;
}

void CServerDir_Master::SendHeartbeat(bool bStopping)
{
	char szText[128];
	_snprintf(szText, sizeof(szText), "\\heartbeat\\%d\\gamename\\%s%s", (int)m_nServerPort, GameSpyName(),
		bStopping ? "\\statechanged\\2" : "");
	szText[sizeof(szText) - 1] = '\0';
	sockaddr_in cAddr;
	memset(&cAddr, 0, sizeof(cAddr));
	cAddr.sin_family = AF_INET;
	cAddr.sin_port = htons(MASTER_HEARTBEAT_PORT);
	cAddr.sin_addr.s_addr = m_nMasterIP;
	sendto(m_hServer, szText, strlen(szText), 0, (sockaddr*)&cAddr, sizeof(cAddr));
}

void CServerDir_Master::PumpServer()
{
	if (m_hServer == INVALID_SOCKET)
		return;

	DWORD nNow = GetTickCount();
	if (m_pServerResolve)
	{
		if (m_pServerResolve->m_bDone)
		{
			m_nMasterIP = m_pServerResolve->m_nIP;
			Resolve_Drop(m_pServerResolve);
			if (m_nMasterIP != 0)
				SendHeartbeat(false);
			else
				m_pCSBase->CPrint("Internet server list: %s was not found; trying again in a minute", m_sMaster.c_str());
			m_nHeartbeatTime = nNow;
		}
	}
	else if (m_bHeartbeatDue || nNow - m_nHeartbeatTime >= HEARTBEAT_TIME)
	{
		m_bHeartbeatDue = false;
		m_nHeartbeatTime = nNow;
		if (m_nMasterIP != 0)
			SendHeartbeat(false);
		else
			m_pServerResolve = Resolve_Start(m_sMaster.c_str());
	}

	char aBuffer[512];
	for (int i = 0; i < 32; ++i)
	{
		sockaddr_in cFrom;
		int nFromLength = sizeof(cFrom);
		int nLength = recvfrom(m_hServer, aBuffer, sizeof(aBuffer) - 1, 0, (sockaddr*)&cFrom, &nFromLength);
		if (nLength == SOCKET_ERROR)
		{
			if (WSAGetLastError() == WSAEWOULDBLOCK)
				break;
			continue;
		}
		if (nLength > 0 && aBuffer[0] == '\\')
		{
			aBuffer[nLength] = '\0';
			AnswerQuery(aBuffer, cFrom);
		}
	}
}

// "\secure\<challenge>" gets its answer; any query but that one alone gets
// the status, whole.
void CServerDir_Master::AnswerQuery(const char *pQuery, const sockaddr_in &cFrom)
{
	std::string sQuery(pQuery), sReply, sChallenge;
	bool bStatus = true;

	if (cFrom.sin_addr.s_addr == m_nMasterIP && !m_bMasterAsked)
	{
		m_bMasterAsked = true;
		m_pCSBase->CPrint("Internet server list: %s asked for this server", m_sMaster.c_str());
	}

	if (FindValue(sQuery, "secure", &sChallenge, false) && !sChallenge.empty())
	{
		sReply = "\\validate\\" + ChallengeAnswer(sChallenge, GameSpyKey());
		std::string sOnly = "\\secure\\" + sChallenge;
		bStatus = (sQuery != sOnly && sQuery != sOnly + "\\");
	}

	if (bStatus)
	{
		SPeer &cPeer = m_aPeers[0];
		PeerInfo_Service_Titan &cInfo = cPeer.m_cService;
		AddKey(sReply, "gamename", GameSpyName());
		AddKey(sReply, "gamever", m_sVersion.c_str());
		AddKey(sReply, "location", "0");
		AddKey(sReply, "hostname", cInfo.m_sHostName.c_str());
		AddKey(sReply, "hostport", (int)cPeer.m_nPort);
		AddKey(sReply, "mapname", cInfo.m_sCurWorld.c_str());
		AddKey(sReply, "gametype", cInfo.m_sGameType.c_str());
		AddKey(sReply, "numplayers", (int)cInfo.m_nCurNumPlayers);
		AddKey(sReply, "maxplayers", (int)cInfo.m_nMaxNumPlayers);
		AddKey(sReply, "gamemode", "openplaying");
		AddKey(sReply, "password", cInfo.m_bUsePassword ? 1 : 0);
		AddKey(sReply, "fraglimit", (int)cInfo.m_nScoreLimit);
		AddKey(sReply, "timelimit", (int)cInfo.m_nTimeLimit);
		AddKey(sReply, "build", cPeer.m_sBuild.c_str());
		AddKey(sReply, "modname", cPeer.m_sMod.c_str());
		for (uint32 i = 0; i < cInfo.m_PlayerList.size(); ++i)
		{
			char szNumber[16];
			sprintf(szNumber, "%d", (int)i);
			AddKey(sReply, std::string("player_") + szNumber, cInfo.m_PlayerList[i].m_sName.c_str());
			AddKey(sReply, std::string("frags_") + szNumber, cInfo.m_PlayerList[i].m_nScore);
			AddKey(sReply, std::string("ping_") + szNumber, (int)cInfo.m_PlayerList[i].m_nPing);
		}
	}
	sReply += "\\final\\\\queryid\\1.1";
	sendto(m_hServer, sReply.data(), sReply.length(), 0, (const sockaddr*)&cFrom, sizeof(cFrom));
}

//////////////////////////////////////////////////////////////////////////////
// Startup information and the CD key

void CServerDir_Master::SetStartupInfo(ILTMessage_Read &cMsg)
{
	StartupInfo_Titan const *pInfo = (StartupInfo_Titan const*)cMsg.Readuint32();
	m_cStartupInfo = pInfo ? *pInfo : StartupInfo_Titan();
}

void CServerDir_Master::GetStartupInfo(ILTMessage_Write &cMsg)
{
	cMsg.Writeuint32((uint32)&m_cStartupInfo);
}

bool CServerDir_Master::GetCDKey(std::string *pKey)
{
	if (!pKey)
		return false;
	*pKey = m_sCDKey;
	return true;
}

//////////////////////////////////////////////////////////////////////////////
// The peers

bool CServerDir_Master::SetActivePeer(const char *pAddr)
{
	if (!pAddr)
	{
		m_nActivePeer = 0;
		return true;
	}

	uint32 nIP;
	uint16 nPort;
	if (!ParseAddress(pAddr, &nIP, &nPort))
		return false;
	for (uint32 i = 1; i < m_aPeers.size(); ++i)
	{
		if (m_aPeers[i].m_nIP == nIP && m_aPeers[i].m_nPort == nPort)
		{
			m_nActivePeer = i;
			return true;
		}
	}

	SPeer cPeer;
	cPeer.m_nIP = nIP;
	cPeer.m_nPort = nPort;
	cPeer.m_fCreated = m_pCSBase->GetTime();
	m_aPeers.push_back(cPeer);
	m_nActivePeer = m_aPeers.size() - 1;
	return true;
}

bool CServerDir_Master::GetActivePeer(std::string *pAddr, bool *pLocal) const
{
	if (!pAddr || !pLocal)
		return false;
	*pLocal = (m_nActivePeer == 0);
	*pAddr = *pLocal ? std::string() : AddressString(m_aPeers[m_nActivePeer].m_nIP, m_aPeers[m_nActivePeer].m_nPort);
	return true;
}

bool CServerDir_Master::RemoveActivePeer()
{
	if (m_nActivePeer == 0)
		return false;
	m_aPeers.erase(m_aPeers.begin() + m_nActivePeer);
	m_nActivePeer = 0;
	return true;
}

IServerDirectory::TPeerList CServerDir_Master::GetPeerList() const
{
	TPeerList cResult;
	for (uint32 i = 1; i < m_aPeers.size(); ++i)
		cResult.push_back(AddressString(m_aPeers[i].m_nIP, m_aPeers[i].m_nPort));
	return cResult;
}

void CServerDir_Master::ClearPeerList()
{
	m_aPeers.erase(m_aPeers.begin() + 1, m_aPeers.end());
	m_nActivePeer = 0;
}

static void ReadBytes(ILTMessage_Read &cMsg, std::vector<uint8> *pBytes)
{
	uint32 nBits = cMsg.Size();
	pBytes->resize((nBits + 7) / 8);
	if (nBits)
		cMsg.ReadData(&(*pBytes)[0], nBits);
}

bool CServerDir_Master::SetActivePeerInfo(EPeerInfo eInfoType, ILTMessage_Read &cMsg)
{
	CLTMsgRef_Read cMsgRef(&cMsg);
	SPeer &cPeer = m_aPeers[m_nActivePeer];
	char szText[256];

	cMsg.SeekTo(0);
	switch (eInfoType)
	{
		case ePeerInfo_Port :
			cPeer.m_nPort = cMsg.Readuint16();
			break;
		case ePeerInfo_Name :
			cMsg.ReadString(szText, sizeof(szText));
			cPeer.m_sName = szText;
			cPeer.m_bHasName = true;
			break;
		case ePeerInfo_Summary :
			ReadBytes(cMsg, &cPeer.m_aSummary);
			// What the status needs of it (TO2GameServerShell.cpp Update)
			cMsg.SeekTo(0);
			cMsg.ReadString(szText, sizeof(szText));
			cPeer.m_sBuild = szText;
			cMsg.ReadString(szText, sizeof(szText));
			cPeer.m_sWorld = szText;
			cPeer.m_nPlayers = cMsg.Readuint8();
			cPeer.m_nMaxPlayers = cMsg.Readuint8();
			cPeer.m_bPassword = cMsg.Readbool();
			cPeer.m_nGameType = cMsg.Readuint8();
			cMsg.ReadString(szText, sizeof(szText));
			cPeer.m_sMod = szText;
			cPeer.m_bHasSummary = true;
			break;
		case ePeerInfo_Details :
			ReadBytes(cMsg, &cPeer.m_aDetails);
			cPeer.m_bHasDetails = true;
			break;
		case ePeerInfo_Service :
		{
			PeerInfo_Service_Titan const *pInfo = (PeerInfo_Service_Titan const*)cMsg.Readuint32();
			if (!pInfo)
				return false;
			cPeer.m_cService = *pInfo;
			break;
		}
		case ePeerInfo_Validated :
			cPeer.m_bValidated = cMsg.Readuint8() != 0;
			break;
		case ePeerInfo_Age :
			cPeer.m_fCreated = m_pCSBase->GetTime() - cMsg.Readfloat();
			break;
		case ePeerInfo_Ping :
			cPeer.m_nPing = cMsg.Readuint16();
			cPeer.m_bHasPing = true;
			break;
		default :
			return false;
	}
	cMsg.SeekTo(0);
	return true;
}

bool CServerDir_Master::HasActivePeerInfo(EPeerInfo eInfoType) const
{
	const SPeer &cPeer = m_aPeers[m_nActivePeer];
	switch (eInfoType)
	{
		case ePeerInfo_Port :
		case ePeerInfo_Validated :
		case ePeerInfo_Age :
			return true;
		case ePeerInfo_Name :
			return cPeer.m_bHasName;
		case ePeerInfo_Summary :
			return cPeer.m_bHasSummary;
		case ePeerInfo_Details :
			return cPeer.m_bHasDetails;
		case ePeerInfo_Ping :
			return cPeer.m_bHasPing;
	}
	return false;
}

bool CServerDir_Master::GetActivePeerInfo(EPeerInfo eInfoType, ILTMessage_Write *pMsg) const
{
	if (!pMsg)
		return false;
	pMsg->Reset();

	const SPeer &cPeer = m_aPeers[m_nActivePeer];
	switch (eInfoType)
	{
		case ePeerInfo_Port :
			pMsg->Writeuint16(cPeer.m_nPort);
			return true;
		case ePeerInfo_Name :
			pMsg->WriteString(cPeer.m_sName.c_str());
			return true;
		case ePeerInfo_Summary :
			if (!cPeer.m_bHasSummary)
				return false;
			if (!cPeer.m_aSummary.empty())
			{
				pMsg->WriteData(&cPeer.m_aSummary[0], cPeer.m_aSummary.size() * 8);
				return true;
			}
			// As the server's game writes it (TO2GameServerShell.cpp Update)
			pMsg->WriteString(cPeer.m_sBuild.c_str());
			pMsg->WriteString(cPeer.m_sWorld.c_str());
			pMsg->Writeuint8(cPeer.m_nPlayers);
			pMsg->Writeuint8(cPeer.m_nMaxPlayers);
			pMsg->Writebool(cPeer.m_bPassword);
			pMsg->Writeuint8(cPeer.m_nGameType);
			pMsg->WriteString(cPeer.m_sMod.c_str());
			return true;
		case ePeerInfo_Details :
			if (cPeer.m_aDetails.empty())
				return false;
			pMsg->WriteData(&cPeer.m_aDetails[0], cPeer.m_aDetails.size() * 8);
			return true;
		case ePeerInfo_Service :
			pMsg->Writeuint32((uint32)&cPeer.m_cService);
			return true;
		case ePeerInfo_Validated :
			pMsg->Writeuint8(cPeer.m_bValidated ? 1 : 0);
			return true;
		case ePeerInfo_Age :
			pMsg->Writefloat(m_pCSBase->GetTime() - cPeer.m_fCreated);
			return true;
		case ePeerInfo_Ping :
			if (!cPeer.m_bHasPing)
				return false;
			pMsg->Writeuint16(cPeer.m_nPing);
			return true;
	}
	return false;
}

//////////////////////////////////////////////////////////////////////////////

SERVERDIR_API IServerDirectory *Factory_Create_IServerDirectory_Titan(bool bClientSide, ILTCSBase &ltCSBase, HMODULE hResourceModule)
{
	return new CServerDir_Master(bClientSide, ltCSBase, hResourceModule);
}
