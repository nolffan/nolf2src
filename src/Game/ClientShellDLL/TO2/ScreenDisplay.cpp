// ----------------------------------------------------------------------- //
//
// MODULE  : ScreenDisplay.cpp
//
// PURPOSE : Interface screen for setting display options
//
// (c) 1999-2001 Monolith Productions, Inc.  All Rights Reserved
//
// ----------------------------------------------------------------------- //

#include "stdafx.h"
#include "ScreenDisplay.h"
#include "ScreenMgr.h"
#include "ScreenCommands.h"
#include "ClientRes.h"

#include "GameClientShell.h"
#include "GameSettings.h"
extern CGameClientShell* g_pGameClientShell;

namespace
{
	int kGap = 0;
	int kWidth = 100;
	void AreYouSureCallBack(LTBOOL bReturn, void *pData)
	{
		CScreenDisplay *pThisScreen = (CScreenDisplay *)pData;
		if (pThisScreen)
		{
			pThisScreen->ConfirmHardwareCursor(bReturn);
		}
	}
	LTBOOL bInitTex;
	LTBOOL bInitLM;
#ifdef NOLF2SRC_MODERN
	// MODERN.md M-G4: the vertical field of view, in degrees (FovY; 78 in
	// retail), and M-E4: the frame rate limits on offer (MaxFPS; 0 is none)
	const int	kModernFovYMin = 50;
	const int	kModernFovYMax = 100;
	const int	kModernFrameLimits[] = { 30, 60, 75, 100, 120, 144, 165, 200, 240, 300, 0 };
	const int	kNumModernFrameLimits = sizeof(kModernFrameLimits) / sizeof(kModernFrameLimits[0]);
	const int	kModernDefaultFrameLimit = 8;	// 240 (g_CV_MaxFPS's default)
	// M-E13: antialiasing, samples per pixel (AntiAliasFSOverSample)
	const int	kModernAntiAlias[] = { 0, 2, 4, 8 };
	const int	kNumModernAntiAlias = sizeof(kModernAntiAlias) / sizeof(kModernAntiAlias[0]);

	// M-G70: the window mode -- the engine's Windowed (0 full screen) and,
	// for a window, WindowMode (1 framed, 2 borderless at the desktop's
	// resolution; 0, unset, borderless only when as large as the desktop:
	// MODERN.md M-E30)
	enum { kModernFullScreen = 0, kModernWindow, kModernBorderless };

	// the desktop's own resolution (the registry's, not the screen's, which
	// in full screen is the game's), as the engine takes it
	void ModernDesktopSize(uint32 *pWidth, uint32 *pHeight)
	{
		DEVMODE dm;
		memset(&dm, 0, sizeof(dm));
		dm.dmSize = sizeof(dm);
		if ((EnumDisplaySettings(NULL, ENUM_REGISTRY_SETTINGS, &dm) ||
			EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &dm)) && dm.dmPelsWidth && dm.dmPelsHeight)
		{
			*pWidth = dm.dmPelsWidth;
			*pHeight = dm.dmPelsHeight;
			return;
		}
		*pWidth = GetSystemMetrics(SM_CXSCREEN);
		*pHeight = GetSystemMetrics(SM_CYSCREEN);
	}

	uint8 ModernGetWindowMode()
	{
		if (GetConsoleInt("Windowed",0) != 1)
			return kModernFullScreen;

		int nWindowMode = GetConsoleInt("WindowMode",0);
		if (nWindowMode == 2)
			return kModernBorderless;
		if (nWindowMode == 1)
			return kModernWindow;

		RMode mode;
		uint32 nDeskW, nDeskH;
		ModernDesktopSize(&nDeskW, &nDeskH);
		if (g_pLTClient->GetRenderMode(&mode) == LT_OK && mode.m_Width >= nDeskW && mode.m_Height >= nDeskH)
			return kModernBorderless;
		return kModernWindow;
	}
#endif

	const int	kNumSteps = 50;
	const float	kBreakpoint = (float)(kNumSteps/3);
	const float	kUpperSteps = (float)kNumSteps - kBreakpoint;
	const float fLowerRange = 1.0f - kMinGamma;
	const float fUpperRange = kMaxGamma - 1.0f;
	float ConvertToGamma(int slider)
	{
		float gamma = 1.0f;
		if (slider < (int)kBreakpoint)
		{
			float fRatio = (float)slider / kBreakpoint;
			fRatio = (float)sqrt(fRatio);
			gamma = kMinGamma + fRatio * fLowerRange;
		}
		else
		{
			float fRatio = ((float)slider - kBreakpoint) / kUpperSteps;
			fRatio *= fRatio;
			gamma = 1.0f + fRatio * fUpperRange;
		}

//		g_pLTClient->CPrint("Gamma: %0.2f",gamma);
//		g_pLTClient->CPrint("Slider: %d",slider);
		return gamma;

	}

	int	ConvertToSlider(float gamma)
	{
		int slider = 5;
		if (gamma < 1.0f)
		{
			float underVal = gamma - kMinGamma;
			float fRatio = underVal / fLowerRange;
			fRatio *= fRatio;
			slider = (int)(0.5f + kBreakpoint * fRatio);
			
		}
		else
		{
			float overVal = gamma - 1.0f;
			float fRatio = overVal / fUpperRange;
			fRatio = (float)sqrt(fRatio);
			slider = (int)(0.5f + kBreakpoint + kUpperSteps * fRatio);
		}
//		g_pLTClient->CPrint("Gamma: %0.2f",gamma);
//		g_pLTClient->CPrint("Slider: %d",slider);
		return slider;
	}
}

//helper function used for sorting
int ScreenDisplayCompare( const void *arg1, const void *arg2 )
{
	ScreenDisplayResolution *pRes1=(ScreenDisplayResolution *)arg1;
	ScreenDisplayResolution *pRes2=(ScreenDisplayResolution *)arg2;

	if (pRes1->m_dwWidth < pRes2->m_dwWidth)
	{
		return -1;
	}
	else if (pRes1->m_dwWidth > pRes2->m_dwWidth)
	{
		return 1;
	}
	else
	{
		if ( pRes1->m_dwHeight < pRes2->m_dwHeight )
		{
			return -1;
		}
		else if ( pRes1->m_dwHeight > pRes2->m_dwHeight )
		{
			return 1;
		}
		else
		{
			if ( pRes1->m_dwBitDepth < pRes2->m_dwBitDepth )
			{
				return -1;
			}
			else if ( pRes1->m_dwBitDepth > pRes2->m_dwBitDepth )
			{
				return 1;
			}

		}
	}

	return 0;
}



//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CScreenDisplay::CScreenDisplay()
{

	m_bEscape		=	LTFALSE;

    m_pResolutionCtrl   = LTNULL;
	m_pHardwareCursor	= LTNULL;
#ifdef NOLF2SRC_MODERN
	// MODERN.md M-G70: the window mode
	m_pModernWindowMode	= LTNULL;
	m_nModernWindowMode	= kModernFullScreen;
#endif
}

CScreenDisplay::~CScreenDisplay()
{

}

// Build the screen
LTBOOL CScreenDisplay::Build()
{

	CreateTitle(IDS_TITLE_DISPLAYOPTIONS);

	kGap = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_DISPLAY,"ColumnWidth");
	kWidth = g_pLayoutMgr->GetScreenCustomInt(SCREEN_ID_DISPLAY,"SliderWidth");

	//background frame
	LTRect frameRect = g_pLayoutMgr->GetScreenCustomRect(SCREEN_ID_DISPLAY,"FrameRect");
	LTIntPt pos(frameRect.left,frameRect.top);
	int nHt = frameRect.bottom - frameRect.top;
	int nWd = frameRect.right - frameRect.left;

	char szFrame[128];
	g_pLayoutMgr->GetScreenCustomString(SCREEN_ID_DISPLAY,"FrameTexture",szFrame,sizeof(szFrame));
	HTEXTURE hFrame = g_pInterfaceResMgr->GetTexture(szFrame);
	CLTGUIFrame *pFrame = debug_new(CLTGUIFrame);
	pFrame->Create(hFrame,nWd,nHt+8,LTTRUE);
	pFrame->SetBasePos(pos);
	pFrame->SetBorder(2,m_SelectedColor);
	AddControl(pFrame);

	// Build the array of renderers
	GetRendererData();

	// Add the "resolution" control
    m_pResolutionCtrl = AddCycle(IDS_DISPLAY_RESOLUTION,IDS_HELP_RESOLUTION,kGap);

	// Setup the resolution control based on the current renderer
	SetupResolutionCtrl();

	m_pHardwareCursor = AddToggle(IDS_HARDWARE_CURSOR,IDS_HELP_HARDWARE_CURSOR,kGap,&m_bHardwareCursor);

	AddToggle(IDS_VSYNC,IDS_HELP_VSYNC,kGap,&m_bVSync);


	m_pGamma = AddSlider(IDS_GAMMA,IDS_HELP_GAMMA,kGap,kWidth,-1,&m_nGamma);
	m_pGamma->SetSliderRange(0,kNumSteps);
	m_pGamma->SetSliderIncrement(1);

	int nBaseGamma = ConvertToSlider(1.0f);
	float xoffset =  (m_pGamma->CalculateSliderOffset(nBaseGamma) / m_pGamma->GetScale());
	uint16 nHeight = m_pGamma->GetBarHeight();
	float yoffset = ((( (float)m_pGamma->GetBaseHeight()) - (float)nHeight)) / 2.0f;

	pos = m_pGamma->GetBasePos();
	pos.x += (int)(xoffset - 1.0f);
	pos.y += (int)(yoffset + 0.5f);

	CLTGUIFrame *pBar = debug_new(CLTGUIFrame);
	pBar->Create(0xBF000000,3,nHeight+1);
	pBar->SetBasePos(pos);
	pBar->SetScale(g_pInterfaceResMgr->GetXRatio());
	AddControl(pBar);
#ifdef NOLF2SRC_MODERN
	// MODERN.md M-G40, M-G70, M-G41, M-G4, M-E4: the window mode (full
	// screen, a window, or a borderless window, which is at the desktop's
	// resolution, so the resolution is greyed out for it), running in the
	// background, the field of view, the frame rate limit
	m_pModernWindowMode = AddCycle(IDS_MODERN_WINDOWMODE,IDS_HELP_MODERN_WINDOWMODE,kGap,&m_nModernWindowMode);
	m_pModernWindowMode->AddString(LoadTempString(IDS_MODERN_FULLSCREEN));
	m_pModernWindowMode->AddString(LoadTempString(IDS_MODERN_WINDOW));
	m_pModernWindowMode->AddString(LoadTempString(IDS_MODERN_BORDERLESS));
	m_pModernWindowMode->NotifyOnChange(CMD_UPDATE,this);
	CLTGUICycleCtrl *pWindowed = m_pModernWindowMode;
	CLTGUIToggle *pBackground = AddToggle(IDS_MODERN_BACKGROUND,IDS_HELP_MODERN_BACKGROUND,kGap,&m_bModernRunInBackground);

	CLTGUISlider *pFov = AddSlider(IDS_MODERN_FOV,IDS_HELP_MODERN_FOV,kGap,kWidth,-1,&m_nModernFovY);
	pFov->SetSliderRange(kModernFovYMin,kModernFovYMax);
	pFov->SetSliderIncrement(1);
	pFov->SetNumericDisplay(LTTRUE);

	CLTGUICycleCtrl *pLimit = AddCycle(IDS_MODERN_FRAMELIMIT,IDS_HELP_MODERN_FRAMELIMIT,kGap,&m_nModernFrameLimit);
	for (int nLimit = 0; nLimit < kNumModernFrameLimits; nLimit++)
	{
		char szLimit[16];
		if (kModernFrameLimits[nLimit] > 0)
			sprintf(szLimit,"%d",kModernFrameLimits[nLimit]);
		else
			SAFE_STRCPY(szLimit,LoadTempString(IDS_MODERN_UNLIMITED));
		pLimit->AddString(szLimit);
	}

	// M-E13: antialiasing (retail's name for it, which retail never showed)
	CLTGUICycleCtrl *pAntiAlias = AddCycle(IDS_ANTIALIAS,IDS_HELP_MODERN_ANTIALIAS,kGap,&m_nModernAntiAlias);
	for (int nAA = 0; nAA < kNumModernAntiAlias; nAA++)
	{
		char szAA[16];
		if (kModernAntiAlias[nAA] > 0)
			sprintf(szAA,"%dx",kModernAntiAlias[nAA]);
		else
			SAFE_STRCPY(szAA,LoadTempString(IDS_OFF));
		pAntiAlias->AddString(szAA);
	}

	// M-G36: cutscenes in 4:3
	CLTGUIToggle *pCine = AddToggle(IDS_MODERN_CINEMATICS43,IDS_HELP_MODERN_CINEMATICS43,kGap,&m_bModernCinematics43);

	// M-G44: the frame-rate counter, and where (issue #9)
	CLTGUICycleCtrl *pShowFps = AddCycle(IDS_MODERN_SHOWFPS,IDS_HELP_MODERN_SHOWFPS,kGap,&m_nModernShowFps);
	pShowFps->AddString(LoadTempString(IDS_OFF));
	pShowFps->AddString(LoadTempString(IDS_MODERN_LEFT));
	pShowFps->AddString(LoadTempString(IDS_MODERN_CENTRE));
	pShowFps->AddString(LoadTempString(IDS_MODERN_RIGHT));

	// Six more lines at the screen's size reach into the help text: the
	// modern lines take a smaller size, one under the other.
	uint8 nModernFontSize = (uint8)((g_pLayoutMgr->GetScreenFontSize((eScreenID)m_nScreenID) * 4) / 5);
	CLTGUICycleCtrl *apModernCycles[] = { pWindowed, pBackground, LTNULL, pLimit, pAntiAlias, pCine, pShowFps };
	LTIntPt modernPos = pWindowed->GetBasePos();
	for (int nModern = 0; nModern < sizeof(apModernCycles) / sizeof(apModernCycles[0]); nModern++)
	{
		CLTGUICtrl *pModernCtrl = apModernCycles[nModern];
		if (pModernCtrl)
			apModernCycles[nModern]->SetFont(LTNULL,nModernFontSize);
		else
		{
			pFov->SetFont(LTNULL,nModernFontSize);
			pModernCtrl = pFov;
		}
		pModernCtrl->SetBasePos(modernPos);
		modernPos.y += pModernCtrl->GetBaseHeight();
	}

	// the frame takes in the new lines
	int nModernBottom = pShowFps->GetBasePos().y + pShowFps->GetBaseHeight();
	if (nModernBottom > frameRect.bottom)
		pFrame->SetSize(nWd,(nModernBottom - frameRect.top) + 8);
#endif





 	// Make sure to call the base class
	if (!CBaseScreen::Build()) return LTFALSE;

	UseBack(LTTRUE,LTTRUE);

	return LTTRUE;

}

void CScreenDisplay::Escape()
{
	m_bEscape = LTTRUE;
	CBaseScreen::Escape();
}

uint32 CScreenDisplay::OnCommand(uint32 dwCommand, uint32 dwParam1, uint32 dwParam2)
{
#ifdef NOLF2SRC_MODERN
	// MODERN.md M-G70: a borderless window is at the desktop's resolution
	if (dwCommand == CMD_UPDATE)
	{
		UpdateData();
		if (m_pResolutionCtrl)
			m_pResolutionCtrl->Enable(m_nModernWindowMode != kModernBorderless);
		return 1;
	}
#endif
	return CBaseScreen::OnCommand(dwCommand,dwParam1,dwParam2);
};

// Setup the resolution control based on the currently selected resolution
void CScreenDisplay::SetupResolutionCtrl()
{
	if (!m_pResolutionCtrl)
	{
		return;
	}


	// Get the selected renderer
	int nResolutionIndex=m_pResolutionCtrl->GetSelIndex();

	// Clear the current resolutions
	m_pResolutionCtrl->RemoveAll();
    uint32 dwOldWidth=0;
    uint32 dwOldHeight=0;
    uint32 dwOldBitDepth=0;
    uint32 dwCurWidth = 0;
    uint32 dwCurHeight = 0;
    uint32 dwCurBitDepth = 0;
	int	 nNewRes = 0;

	unsigned int nResolutions=m_rendererData.m_resolutionArray.GetSize();

	if ((unsigned int)nResolutionIndex < nResolutions)
	{
		dwOldWidth=m_rendererData.m_resolutionArray[nResolutionIndex].m_dwWidth;
		dwOldHeight=m_rendererData.m_resolutionArray[nResolutionIndex].m_dwHeight;
		dwOldBitDepth=m_rendererData.m_resolutionArray[nResolutionIndex].m_dwBitDepth;
	}


	// Add each resolution
	unsigned int i;
	for (i=0; i < nResolutions; i++)
	{
        uint32 dwWidth=m_rendererData.m_resolutionArray[i].m_dwWidth;
        uint32 dwHeight=m_rendererData.m_resolutionArray[i].m_dwHeight;
        uint32 dwBitDepth=m_rendererData.m_resolutionArray[i].m_dwBitDepth;

        if (    LTDIFF(dwWidth,dwOldWidth) <= LTDIFF(dwCurWidth,dwOldWidth) &&
                LTDIFF(dwHeight,dwOldHeight) <= LTDIFF(dwCurHeight,dwOldHeight) &&
                LTDIFF(dwBitDepth,dwOldBitDepth) < LTDIFF(dwCurBitDepth,dwOldBitDepth)
				)
		{
			nNewRes = i;
			dwCurWidth = dwWidth;
			dwCurHeight = dwHeight;
			dwCurBitDepth = dwBitDepth;
		}
		// Load the resolution format string.  This is "Resolution: [%dx%dx%d]" in English
		m_pResolutionCtrl->AddString(FormatTempString(IDS_DMODE_RESOLUTION, dwWidth, dwHeight, dwBitDepth));
	}

	m_pResolutionCtrl->SetSelIndex(nNewRes);

}
// Build the array of renderers
void CScreenDisplay::GetRendererData()
{
	m_rendererData.m_description[0] = '\0';
	m_rendererData.m_internalName[0] = '\0';

	// Build the list of render modes
    RMode *pRenderModes=g_pLTClient->GetRenderModes();

	bool bHWTnL = true;

	RMode currentMode;
	if (g_pGameClientShell->IsRendererInitted() && g_pLTClient->GetRenderMode(&currentMode) == LT_OK)
	{
		bHWTnL = currentMode.m_bHWTnL;
	}


	// Iterate through the list of render modes adding each one to the array
	RMode *pCurrentMode=pRenderModes;
    while (pCurrentMode != LTNULL)
	{
		if (pCurrentMode->m_Width >= 640 && pCurrentMode->m_Height >= 480 && pCurrentMode->m_BitDepth == 32)
		{
			// disallow non-standard aspect ratios
			uint32 testWidth = (pCurrentMode->m_Height * 4 / 3);
#ifdef NOLF2SRC_MODERN
			// MODERN.md M-G1: widescreen resolutions. Every mode at least as
			// wide as 4:3 (the engine widens the view to match, M-E1); only
			// the narrower ones (5:4) are still left out.
			if (pCurrentMode->m_Width < testWidth)
#else
			if (pCurrentMode->m_Width != testWidth)
#endif
			{
			
				// Go to the next render mode
				pCurrentMode=pCurrentMode->m_pNext;
				continue;
			}

			//disallow any that aren't hardware TnL
			if(bHWTnL && !pCurrentMode->m_bHWTnL)
			{
				pCurrentMode=pCurrentMode->m_pNext;
				continue;
			}

			// Check to see if we need to add this renderer
			if (!m_rendererData.m_description[0])
			{
				m_rendererData.m_bHWTnL = pCurrentMode->m_bHWTnL;
				SAFE_STRCPY(m_rendererData.m_description, pCurrentMode->m_Description);
				SAFE_STRCPY(m_rendererData.m_internalName, pCurrentMode->m_InternalName);

			}

			// Add the display resolutions for this renderer
			ScreenDisplayResolution resolution;
			resolution.m_dwWidth=pCurrentMode->m_Width;
			resolution.m_dwHeight=pCurrentMode->m_Height;
			resolution.m_dwBitDepth=pCurrentMode->m_BitDepth;

			LTBOOL bFound = LTFALSE;
			uint32 i = 0;
			while (!bFound && i < m_rendererData.m_resolutionArray.GetSize())
			{
				bFound = (ScreenDisplayCompare(&(m_rendererData.m_resolutionArray[i]), &resolution) == 0);
				++i;
			}
			if (!bFound)
				m_rendererData.m_resolutionArray.Add(resolution);
		}

		// Go to the next render mode
		pCurrentMode=pCurrentMode->m_pNext;
	}

	// Free the linked list of render modes
    g_pLTClient->RelinquishRenderModes(pRenderModes);

	// Sort the render resolution based on screen width and height
	SortRenderModes();
}

// Sort the render resolution based on screen width and height
void CScreenDisplay::SortRenderModes()
{
	// Build a temporary array of render modes
	int nResolutions=m_rendererData.m_resolutionArray.GetSize();
	if ( nResolutions < 1 )
	{
		return;
	}

	ScreenDisplayResolution *pResolutions = new ScreenDisplayResolution[nResolutions];

	int i;
	for (i=0; i < nResolutions; i++)
	{
		pResolutions[i]=m_rendererData.m_resolutionArray[i];
	}

	// Sort the array
	qsort(pResolutions, nResolutions, sizeof(ScreenDisplayResolution), ScreenDisplayCompare);

	// Clear the current renderer resolutions array
	m_rendererData.m_resolutionArray.SetSize(0);

	// Copy the sorted array back to the resolutions array
	for (i=0; i < nResolutions; i++)
	{
		m_rendererData.m_resolutionArray.Add(pResolutions[i]);
	}

	delete []pResolutions;
}


// Gets a RMode structure based on a renderer index and a resolution index
RMode CScreenDisplay::GetRendererModeStruct(int nResolutionIndex)
{
	// Copy the renderer information from the renderer structure to the temporary RMode structure
	RMode mode;
	mode.m_bHWTnL = m_rendererData.m_bHWTnL;

	SAFE_STRCPY(mode.m_InternalName, m_rendererData.m_internalName);
	SAFE_STRCPY(mode.m_Description, m_rendererData.m_description);

	ScreenDisplayResolution resolution=m_rendererData.m_resolutionArray[nResolutionIndex];
	mode.m_Width=resolution.m_dwWidth;
	mode.m_Height=resolution.m_dwHeight;
	mode.m_BitDepth=resolution.m_dwBitDepth;

    mode.m_pNext=LTNULL;

	return mode;
}

// Returns TRUE if two renderers are the same

// Called when the screen gains or focus
void CScreenDisplay::OnFocus(LTBOOL bFocus)
{
		CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();

	if (bFocus)
	{
		m_bEscape = LTFALSE;

		pProfile->SetDisplay();

		m_bHardwareCursor = pProfile->m_bHardwareCursor;
		m_bVSync = pProfile->m_bVSync;


		float gamma = pProfile->m_fGamma;

		m_nGamma = ConvertToSlider(gamma);
#ifdef NOLF2SRC_MODERN
		ModernReadOptions();	// MODERN.md M-G40, M-G41, M-G4, M-E4
#endif

		

		m_pHardwareCursor->Enable(GetConsoleInt("DisableHardwareCursor",0) == 0);

		// The current render mode
		RMode currentMode;
		g_pLTClient->GetRenderMode(&currentMode);

		// Set the renderer controls so that they match the currently selected renderer
		unsigned int i;
		for (i=0; i < m_rendererData.m_resolutionArray.GetSize(); i++)
		{
			RMode mode=GetRendererModeStruct(i);

			if (IsRendererEqual(&currentMode, &mode))
			{
				// Setup the resolution control
				SetupResolutionCtrl();

				// Set the resolution index
				m_pResolutionCtrl->SetSelIndex(i);
			}
		}
			

        UpdateData(LTFALSE);

	}
	else
	{
		UpdateData();


		if (m_bEscape)
		{

			pProfile->m_bHardwareCursor = m_bHardwareCursor;
			pProfile->m_bVSync = m_bVSync;
			pProfile->m_fGamma = ConvertToGamma(m_nGamma);
			// Set the render mode if we are losing focus
#ifdef NOLF2SRC_MODERN
			// MODERN.md M-E31: and only if one is listed: with none (a
			// full-screen 5:4 mode, the only one the display has, M-G1)
			// retail read the empty list at index -1
			if (m_pResolutionCtrl &&
				(uint32)m_pResolutionCtrl->GetSelIndex() < m_rendererData.m_resolutionArray.GetSize())
#else
			if (m_pResolutionCtrl)
#endif
			{
				// Get the new renderer structure
				RMode newMode=GetRendererModeStruct(m_pResolutionCtrl->GetSelIndex());

				pProfile->m_nScreenWidth = newMode.m_Width;
				pProfile->m_nScreenHeight = newMode.m_Height;
				pProfile->m_nScreenDepth = newMode.m_BitDepth;
			}
	
#ifdef NOLF2SRC_MODERN
			// MODERN.md M-G70: a new window mode sets the mode itself
			bool bModernNewWindow = ModernPrepareWindowMode(pProfile);
#endif
			pProfile->ApplyDisplay();
#ifdef NOLF2SRC_MODERN
			ModernApplyOptions(bModernNewWindow);	// MODERN.md M-G40, M-G70, M-G41, M-G4, M-E4
#endif
					
			//display settings can affect performance sttings so update them here...
			g_pPerformanceMgr->GetPerformanceOptions(&pProfile->m_sPerformance);

			pProfile->Save();
				
		}




	}
	CBaseScreen::OnFocus(bFocus);
}


// Returns the currently selected resolution
ScreenDisplayResolution CScreenDisplay::GetCurrentSelectedResolution()
{
	int nResolutionIndex=m_pResolutionCtrl->GetSelIndex();

	_ASSERT(nResolutionIndex >= 0);
	if (nResolutionIndex >= 0)
		return m_rendererData.m_resolutionArray[nResolutionIndex];
	else
		return m_rendererData.m_resolutionArray[0];
}

// Set the resolution for the resolution control.  If it cannot be found the
// next highest resolution is selected.
void CScreenDisplay::SetCurrentCtrlResolution(ScreenDisplayResolution resolution)
{

	// Go through the resolutions searching for a match
	unsigned int i;
	for (i=0; i < m_rendererData.m_resolutionArray.GetSize(); i++)
	{
		ScreenDisplayResolution searchRes=m_rendererData.m_resolutionArray[i];

		if (resolution.m_dwWidth == searchRes.m_dwWidth &&
			resolution.m_dwHeight == searchRes.m_dwHeight &&
			resolution.m_dwBitDepth == searchRes.m_dwBitDepth)
		{
			m_pResolutionCtrl->SetSelIndex(i);
			return;
		}
	}

	// Since an exact match wasn't found, set it to the next highest resolution
	for (i=0; i < m_rendererData.m_resolutionArray.GetSize(); i++)
	{
		ScreenDisplayResolution searchRes=m_rendererData.m_resolutionArray[i];

		if (resolution.m_dwWidth > searchRes.m_dwWidth ||
			resolution.m_dwHeight > searchRes.m_dwHeight &&
			resolution.m_dwBitDepth == searchRes.m_dwBitDepth)
		{
			if (i > 0)
			{
				m_pResolutionCtrl->SetSelIndex(i-1);
			}
			else
			{
				m_pResolutionCtrl->SetSelIndex(0);
			}
			return;
		}
	}
}





LTBOOL CScreenDisplay::OnLButtonUp(int x, int y)
{
	uint16 nControlIndex=0;
	if (GetControlUnderPoint(x, y, &nControlIndex))
	{
		CLTGUICtrl* pCtrl = GetControl(nControlIndex);
		if (pCtrl == m_pHardwareCursor)
		{
			return OnRight();
		}
		if (pCtrl == m_pGamma)
		{
			if (!pCtrl->OnLButtonUp(x,y)) return LTFALSE;
			pCtrl->UpdateData();
			float fGamma = ConvertToGamma(m_nGamma);
			WriteConsoleFloat("GammaR",fGamma);
			WriteConsoleFloat("GammaG",fGamma);
			WriteConsoleFloat("GammaB",fGamma);
			return LTTRUE;
		}
	}
	return CBaseScreen::OnLButtonUp(x, y);
}

LTBOOL CScreenDisplay::OnRButtonUp(int x, int y)
{
	uint16 nControlIndex=0;
	if (GetControlUnderPoint(x, y, &nControlIndex))
	{
		CLTGUICtrl* pCtrl = GetControl(nControlIndex);
		if (pCtrl == m_pHardwareCursor)
		{
			return OnLeft();
		}
		if (pCtrl == m_pGamma)
		{
			if (!pCtrl->OnRButtonUp(x,y)) return LTFALSE;
			pCtrl->UpdateData();
			float fGamma = ConvertToGamma(m_nGamma);
			WriteConsoleFloat("GammaR",fGamma);
			WriteConsoleFloat("GammaG",fGamma);
			WriteConsoleFloat("GammaB",fGamma);
			return LTTRUE;
		}
	}
	return CBaseScreen::OnRButtonUp(x, y);
}


LTBOOL CScreenDisplay::OnLeft()
{
	if (!CBaseScreen::OnLeft()) return LTFALSE;
	CLTGUICtrl* pCtrl = GetSelectedControl();
	if (pCtrl == m_pHardwareCursor)
	{
		m_pHardwareCursor->UpdateData(LTTRUE);
		if (m_bHardwareCursor)
		{
			MBCreate mb;
			mb.eType = LTMB_YESNO;
			mb.pFn = AreYouSureCallBack;
			mb.pData = this;
			g_pInterfaceMgr->ShowMessageBox(IDS_CONFIRM_CURSOR,&mb,0,LTFALSE);
		}
		else
		{
			g_pCursorMgr->UseHardwareCursor(LTFALSE);
			WriteConsoleInt("HardwareCursor",0);
		}
	}
	if (GetSelectedControl() == m_pGamma)
	{
		pCtrl->UpdateData();
		float fGamma = ConvertToGamma(m_nGamma);
		WriteConsoleFloat("GammaR",fGamma);
		WriteConsoleFloat("GammaG",fGamma);
		WriteConsoleFloat("GammaB",fGamma);
	}

	return LTTRUE;
}
LTBOOL CScreenDisplay::OnRight()
{
	if (!CBaseScreen::OnRight()) return LTFALSE;
	CLTGUICtrl* pCtrl = GetSelectedControl();
	if (pCtrl == m_pHardwareCursor)
	{
		m_pHardwareCursor->UpdateData(LTTRUE);
		if (m_bHardwareCursor)
		{
			MBCreate mb;
			mb.eType = LTMB_YESNO;
			mb.pFn = AreYouSureCallBack;
			mb.pData = this;
			g_pInterfaceMgr->ShowMessageBox(IDS_CONFIRM_CURSOR,&mb,0,LTFALSE);
		}
		else
		{
			g_pCursorMgr->UseHardwareCursor(LTFALSE);
			WriteConsoleInt("HardwareCursor",0);
		}
	}
	if (pCtrl == m_pGamma)
	{
		pCtrl->UpdateData();
		float fGamma = ConvertToGamma(m_nGamma);
		WriteConsoleFloat("GammaR",fGamma);
		WriteConsoleFloat("GammaG",fGamma);
		WriteConsoleFloat("GammaB",fGamma);
	}
	return LTTRUE;
}
LTBOOL CScreenDisplay::OnEnter()
{
	return CBaseScreen::OnEnter();
}


void CScreenDisplay::ConfirmHardwareCursor(LTBOOL bReturn)
{
	UpdateData(LTTRUE);
	m_bHardwareCursor = bReturn;
	g_pCursorMgr->UseHardwareCursor(m_bHardwareCursor);
	WriteConsoleInt("HardwareCursor",(int)m_bHardwareCursor);
	UpdateData(LTFALSE);
}


#ifdef NOLF2SRC_MODERN
// MODERN.md M-G40, M-G41, M-G4, M-E4: the modern options' current values
void CScreenDisplay::ModernReadOptions()
{
	m_nModernWindowMode = ModernGetWindowMode();

	// M-G70: a window may be of a size the screen has no mode for (M-E2);
	// list it, or the screen would show (and its OK set) another resolution
	// (a borderless window on a 5:4 desktop, say, when no mode at all is
	// listed: then the renderer is the mode's, M-E31)
	RMode currentMode;
	if (m_nModernWindowMode != kModernFullScreen && g_pLTClient->GetRenderMode(&currentMode) == LT_OK &&
		currentMode.m_Width >= 640 && currentMode.m_Height >= 480)
	{
		if (!m_rendererData.m_description[0])
		{
			m_rendererData.m_bHWTnL = currentMode.m_bHWTnL;
			SAFE_STRCPY(m_rendererData.m_description, currentMode.m_Description);
			SAFE_STRCPY(m_rendererData.m_internalName, currentMode.m_InternalName);
		}
		ScreenDisplayResolution resolution;
		resolution.m_dwWidth = currentMode.m_Width;
		resolution.m_dwHeight = currentMode.m_Height;
		resolution.m_dwBitDepth = currentMode.m_BitDepth;
		LTBOOL bFound = LTFALSE;
		for (uint32 i = 0; !bFound && i < m_rendererData.m_resolutionArray.GetSize(); i++)
			bFound = (ScreenDisplayCompare(&(m_rendererData.m_resolutionArray[i]), &resolution) == 0);
		if (!bFound)
		{
			m_rendererData.m_resolutionArray.Add(resolution);
			SortRenderModes();
			SetupResolutionCtrl();
		}
	}
	if (m_pResolutionCtrl)
		m_pResolutionCtrl->Enable(m_nModernWindowMode != kModernBorderless);
	m_bModernRunInBackground = (GetConsoleInt("RunInBackground",0) != 0);
	m_bModernCinematics43 = (GetConsoleInt("RestrictCinematicsTo4x3",GetConsoleInt("Cinematics43",0)) != 0);
	// ShowFramerate: 0 off, 1 centre (as it always was), 2 left, 3 right;
	// the menu's order is off, left, centre, right
	switch (GetConsoleInt("ShowFramerate",0))
	{
		case 1:  m_nModernShowFps = 2; break;
		case 2:  m_nModernShowFps = 1; break;
		case 3:  m_nModernShowFps = 3; break;
		default: m_nModernShowFps = 0; break;
	}

	m_nModernFovY = (int)(GetConsoleFloat("FovY",78.0f) + 0.5f);
	m_nModernFovY = LTCLAMP(m_nModernFovY,kModernFovYMin,kModernFovYMax);

	int nMaxFPS = (int)(GetConsoleFloat("MaxFPS",240.0f) + 0.5f);
	m_nModernFrameLimit = kModernDefaultFrameLimit;
	for (int nLimit = 0; nLimit < kNumModernFrameLimits; nLimit++)
	{
		if (kModernFrameLimits[nLimit] == nMaxFPS)
			m_nModernFrameLimit = (uint8)nLimit;
	}

	int nSamples = GetConsoleInt("AntiAliasFSOverSample",0);
	m_nModernAntiAlias = 0;
	for (int nAA = 0; nAA < kNumModernAntiAlias; nAA++)
	{
		if (kModernAntiAlias[nAA] <= nSamples)
			m_nModernAntiAlias = (uint8)nAA;
	}
}

// M-G70: before the profile applies the resolution. A borderless window
// keeps the mode in use (the engine makes it the desktop's); a new window
// mode is set by restarting the renderer at the chosen resolution, once
// (ModernApplyOptions), so the profile is left to set no mode itself.
bool CScreenDisplay::ModernPrepareWindowMode(CUserProfile *pProfile)
{
	// A framed window as large as the desktop does not fit on it: take the
	// largest resolution listed that does.
	uint32 nDeskW, nDeskH;
	ModernDesktopSize(&nDeskW, &nDeskH);
	if (m_nModernWindowMode == kModernWindow && pProfile->m_nScreenWidth >= nDeskW && pProfile->m_nScreenHeight >= nDeskH)
	{
		for (uint32 i = 0; i < m_rendererData.m_resolutionArray.GetSize(); i++)
		{
			ScreenDisplayResolution res = m_rendererData.m_resolutionArray[i];
			if (res.m_dwWidth < nDeskW && res.m_dwHeight < nDeskH)
			{
				pProfile->m_nScreenWidth = res.m_dwWidth;
				pProfile->m_nScreenHeight = res.m_dwHeight;
				pProfile->m_nScreenDepth = res.m_dwBitDepth;
			}
		}
	}

	bool bNewWindow = (m_nModernWindowMode != ModernGetWindowMode());
	if (!bNewWindow && m_nModernWindowMode != kModernBorderless)
		return false;

	uint32 nWidth = pProfile->m_nScreenWidth;
	uint32 nHeight = pProfile->m_nScreenHeight;
	uint32 nDepth = pProfile->m_nScreenDepth;
	RMode currentMode;
	if (g_pLTClient->GetRenderMode(&currentMode) == LT_OK)
	{
		pProfile->m_nScreenWidth = currentMode.m_Width;
		pProfile->m_nScreenHeight = currentMode.m_Height;
		pProfile->m_nScreenDepth = currentMode.m_BitDepth;
	}
	if (!bNewWindow)
		return false;

	WriteConsoleInt("Windowed",m_nModernWindowMode != kModernFullScreen ? 1 : 0);
	if (m_nModernWindowMode != kModernFullScreen)
		WriteConsoleInt("WindowMode",m_nModernWindowMode == kModernBorderless ? 2 : 1);
	WriteConsoleInt("ScreenWidth",(int)nWidth);
	WriteConsoleInt("ScreenHeight",(int)nHeight);
	WriteConsoleInt("BitDepth",(int)nDepth);
	return true;
}

// ... and applied, when the screen is left with its OK
void CScreenDisplay::ModernApplyOptions(bool bNewWindow)
{
	WriteConsoleInt("RunInBackground",m_bModernRunInBackground ? 1 : 0);
	WriteConsoleInt("RestrictCinematicsTo4x3",m_bModernCinematics43 ? 1 : 0);
	{
		static const int s_anShowFramerate[] = { 0, 2, 1, 3 };	// menu order -> ShowFramerate
		WriteConsoleInt("ShowFramerate",s_anShowFramerate[m_nModernShowFps < 4 ? m_nModernShowFps : 0]);
	}
	WriteConsoleFloat("MaxFPS",(float)kModernFrameLimits[m_nModernFrameLimit]);

	// The horizontal angle keeps retail's shape (90 by 78: the tangents'
	// ratio); a wider screen widens it further (M-E1).
	float fFovY = (float)m_nModernFovY;
	float fShape = (float)tan(DEG2RAD(45.0f)) / (float)tan(DEG2RAD(39.0f));
	float fFovX = RAD2DEG(2.0f * (float)atan((float)tan(DEG2RAD(fFovY) / 2.0f) * fShape));
	WriteConsoleFloat("FovY",fFovY);
	WriteConsoleFloat("FovX",fFovX);
	if (g_pPlayerMgr && g_pPlayerMgr->GetCamera() && !g_pPlayerMgr->IsZoomed())
		g_pPlayerMgr->SetCameraFOV(DEG2RAD(fFovX),DEG2RAD(fFovY));

	// A change of window mode or antialiasing takes a new renderer.
	bool bRestart = bNewWindow;
	if (kModernAntiAlias[m_nModernAntiAlias] != GetConsoleInt("AntiAliasFSOverSample",0))
	{
		WriteConsoleInt("AntiAliasFSOverSample",kModernAntiAlias[m_nModernAntiAlias]);
		bRestart = true;
	}
	if (bRestart)
	{
		g_pInterfaceResMgr->DrawMessage(IDS_REINITIALIZING_RENDERER);
		g_pInterfaceMgr->SetSwitchingRenderModes(LTTRUE);
		g_pLTClient->RunConsoleString("RestartRender");
		g_pInterfaceMgr->SetSwitchingRenderModes(LTFALSE);
		g_pInterfaceMgr->ScreenDimsChanged();

		// M-G70: the mode may be another now (a new window mode), as after
		// the profile sets one (CUserProfile::ApplyDisplay)
		RMode mode;
		CUserProfile *pProfile = g_pProfileMgr->GetCurrentProfile();
		if (g_pLTClient->GetRenderMode(&mode) == LT_OK)
		{
			if (g_pPlayerMgr && g_pPlayerMgr->GetCamera())
				g_pLTClient->SetCameraRect(g_pPlayerMgr->GetCamera(), LTTRUE, 0, 0, mode.m_Width, mode.m_Height);
			if (pProfile)
			{
				pProfile->m_nScreenWidth = mode.m_Width;
				pProfile->m_nScreenHeight = mode.m_Height;
				pProfile->m_nScreenDepth = mode.m_BitDepth;
			}
		}
		if (pProfile)
			g_pCursorMgr->UseHardwareCursor(pProfile->m_bHardwareCursor,true);
	}
}
#endif
