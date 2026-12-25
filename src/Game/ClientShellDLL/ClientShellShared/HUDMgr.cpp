// ----------------------------------------------------------------------- //
//
// MODULE  : HUDMgr.cpp
//
// PURPOSE : Implementation of CHUDMgr class
//
// CREATED : 07/17/01
//
// (c) 2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "stdafx.h"
#include "HUDMgr.h"
#include "GameClientShell.h"


CHUDMgr*			g_pHUDMgr = LTNULL;
CHUDChatMsgQueue*	g_pChatMsgs = LTNULL;
CHUDPickupMsgQueue*	g_pPickupMsgs = LTNULL;
CHUDChatInput*		g_pChatInput = LTNULL;
CHUDTransmission*	g_pTransmission = LTNULL;
CHUDMissionText*	g_pMissionText = LTNULL;
CHUDSubtitles*		g_pSubtitles = LTNULL;
CHUDDecision*		g_pDecision = LTNULL;
CHUDPopup*			g_pPopup = LTNULL;
CHUDRadar*			g_pRadar = LTNULL;
CHUDRewardMsgQueue*	g_pRewardMsgs = LTNULL;
CHUDPaused*			g_pPaused = LTNULL;
CHUDDisplayMeter*	g_pDisplayMeter = LTNULL;
CHUDScores*			g_pScores = LTNULL;
#ifdef NOLF2SRC_MODERN

// MODERN.md M-G44: the frame rate, at the top of the screen, averaged over
// the last 30 frames, while ShowFramerate is set (a console variable; 0
// unless set): 1 at the top centre, 2 at the top left, 3 at the top right
// (issue #9), in the corners of the screen itself, not of the 4:3 page.
namespace
{
	const int					kModernFpsFrames = 30;
	float						s_afModernFrameTimes[kModernFpsFrames];
	int							s_nModernFrame = 0;
	CUIFormattedPolyString*		s_pModernFpsStr = LTNULL;
}

static void ModernRenderFramerate()
{
	s_afModernFrameTimes[s_nModernFrame] = g_pLTClient->GetFrameTime();
	s_nModernFrame = (s_nModernFrame + 1) % kModernFpsFrames;

	int nShowFramerate = GetConsoleInt("ShowFramerate",0);
	if (nShowFramerate == 0)
		return;

	float fTotal = 0.0f;
	for (int i = 0; i < kModernFpsFrames; i++)
		fTotal += s_afModernFrameTimes[i];
	float fFps = (fTotal > 0.0f) ? ((float)kModernFpsFrames / fTotal) : 0.0f;

	char szFps[32];
	sprintf(szFps,"%.0f fps",fFps);
	if (!s_pModernFpsStr)
	{
		s_pModernFpsStr = g_pFontManager->CreateFormattedPolyString(g_pInterfaceResMgr->GetFont(0),szFps);
		if (!s_pModernFpsStr)
			return;
	}
	else
		s_pModernFpsStr->SetText(szFps);

	s_pModernFpsStr->SetCharScreenHeight((uint8)(12.0f * g_pInterfaceResMgr->GetYRatio()));
	float fMargin = 4.0f * g_pInterfaceResMgr->GetYRatio();
	float x;
	if (nShowFramerate == 2)
	{
		s_pModernFpsStr->SetAlignmentH(CUI_HALIGN_LEFT);
		x = fMargin;
	}
	else if (nShowFramerate == 3)
	{
		s_pModernFpsStr->SetAlignmentH(CUI_HALIGN_RIGHT);
		x = (float)g_pInterfaceResMgr->GetScreenWidth() - fMargin;
	}
	else
	{
		s_pModernFpsStr->SetAlignmentH(CUI_HALIGN_CENTER);
		x = 320.0f * g_pInterfaceResMgr->GetXRatio() + (float)g_pInterfaceResMgr->GetXOffset();
	}
	float y = 2.0f * g_pInterfaceResMgr->GetYRatio();
	s_pModernFpsStr->SetPosition(x + 1.0f, y + 1.0f);
	s_pModernFpsStr->SetColor(argbBlack);
	s_pModernFpsStr->Render();
	s_pModernFpsStr->SetPosition(x, y);
	s_pModernFpsStr->SetColor(argbWhite);
	s_pModernFpsStr->Render();
}

static void ModernTermFramerate()
{
	if (s_pModernFpsStr)
	{
		g_pFontManager->DestroyPolyString(s_pModernFpsStr);
		s_pModernFpsStr = LTNULL;
	}
}
#endif

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CHUDMgr::CHUDMgr()
//
//	PURPOSE:	Constructor
//
// ----------------------------------------------------------------------- //

CHUDMgr::CHUDMgr()
{
	m_itemArray.reserve(12);
	m_eLevel = kHUDRenderNone;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CHUDMgr::~CHUDMgr()
//
//	PURPOSE:	Destructor
//
// ----------------------------------------------------------------------- //

CHUDMgr::~CHUDMgr()
{
	Term();
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CHUDMgr::Init()
//
//	PURPOSE:	Initialize
//
// ----------------------------------------------------------------------- //

LTBOOL CHUDMgr::Init()
{
	m_itemArray.push_back(&m_RewardMsgs);
	m_itemArray.push_back(&m_Popup);
	m_itemArray.push_back(&m_Decision);
	m_itemArray.push_back(&m_Subtitles);
	m_itemArray.push_back(&m_ChatMsgs);
	m_itemArray.push_back(&m_ChatInput);
	m_itemArray.push_back(&m_MissionText);
	m_itemArray.push_back(&m_Transmission);
	m_itemArray.push_back(&m_PickupMsgs);
	m_itemArray.push_back(&m_Damage);
	m_itemArray.push_back(&m_Radar);
	m_itemArray.push_back(&m_DisplayMeter);
	m_itemArray.push_back(&m_Scores);
	
	g_pPopup = &m_Popup;
	g_pDecision = &m_Decision;
	g_pSubtitles = &m_Subtitles;
	g_pChatMsgs = &m_ChatMsgs;
	g_pChatInput = &m_ChatInput;
	g_pMissionText = &m_MissionText;
	g_pTransmission = &m_Transmission;
	g_pPickupMsgs = &m_PickupMsgs;
	g_pRadar = &m_Radar;
	g_pRewardMsgs = &m_RewardMsgs;
	g_pPaused = &m_Paused;
	g_pDisplayMeter = &m_DisplayMeter;
	g_pScores = &m_Scores;

	m_nCurrentLayout = GetConsoleInt("HUDLayout",0);
	
	ItemArray::iterator iter = m_itemArray.begin();
	while (iter != m_itemArray.end())
	{
		if (!(*iter)->Init())
			return LTFALSE;
		iter++;
	}

	m_UpdateFlags = kHUDAll;

	g_pHUDMgr = this;

	m_bVisible = LTTRUE;

    return LTTRUE;
}

// ----------------------------------------------------------------------- //
//
//	ROUTINE:	CHUDMgr::Term()
//
//	PURPOSE:	Terminate the HUD
//
// ----------------------------------------------------------------------- //

void CHUDMgr::Term()
{
	ItemArray::iterator iter = m_itemArray.begin();

	while (iter != m_itemArray.end())
	{
		(*iter)->Term();
		iter++;
	}

	m_itemArray.clear();
#ifdef NOLF2SRC_MODERN
	ModernTermFramerate();	// MODERN.md M-G44
#endif

	g_pHUDMgr = LTNULL;
}


void CHUDMgr::Update()
{

	int nLayout = GetConsoleInt("HUDLayout",0);
	if (nLayout != m_nCurrentLayout)
	{
		m_nCurrentLayout = nLayout;
		UpdateLayout();
	}
	m_UpdateFlags |= kHUDFrame;

	ItemArray::iterator iter = m_itemArray.begin();

	while (iter != m_itemArray.end())
	{
		if (m_UpdateFlags & (*iter)->GetUpdateFlags())
			(*iter)->Update();
		iter++;
	}

	m_UpdateFlags = kHUDNone;

}

void CHUDMgr::Render()
{
	if (!m_bVisible) return;

	ItemArray::iterator iter = m_itemArray.begin();

	while (iter != m_itemArray.end())
	{
		//we need to make sure that this hud item is up to date though
		if (m_UpdateFlags & (*iter)->GetUpdateFlags())
			(*iter)->Update();

		if ((*iter)->GetRenderLevel() <= m_eLevel)
			(*iter)->Render();
		iter++;
	}
#ifdef NOLF2SRC_MODERN
	ModernRenderFramerate();	// MODERN.md M-G44
#endif
	
}


void CHUDMgr::QueueUpdate(uint32 nUpdateFlag)
{
	m_UpdateFlags |= nUpdateFlag;
}

void CHUDMgr::ScreenDimsChanged()
{
	m_UpdateFlags = kHUDAll;
#ifdef NOLF2SRC_MODERN
	// MODERN.md M-G2: the items read their places again, for the new
	// screen's margins (CInterfaceResMgr::GetHUDBaseShift)
	UpdateLayout();
#endif
}

void CHUDMgr::NextLayout()
{
	m_nCurrentLayout++;
	if (m_nCurrentLayout >= g_pLayoutMgr->GetNumHUDLayouts())
		m_nCurrentLayout = 0;
    WriteConsoleInt("HUDLayout",m_nCurrentLayout);
	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
	pProfile->m_nLayout = m_nCurrentLayout;
	pProfile->Save();
	UpdateLayout();
}

void CHUDMgr::PrevLayout()
{
	if (m_nCurrentLayout == 0)
		m_nCurrentLayout =  g_pLayoutMgr->GetNumHUDLayouts() - 1;
	else
		m_nCurrentLayout--;
    WriteConsoleInt("HUDLayout",m_nCurrentLayout);
	CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
	pProfile->m_nLayout = m_nCurrentLayout;
	pProfile->Save();
	UpdateLayout();
}

void CHUDMgr::UpdateLayout()
{
	ItemArray::iterator iter = m_itemArray.begin();

	while (iter != m_itemArray.end())
	{
		(*iter)->UpdateLayout();
		iter++;
	}


	m_UpdateFlags = kHUDAll;

}




