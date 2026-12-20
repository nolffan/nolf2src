// ----------------------------------------------------------------------- //
//
// MODULE  : regmgr_ini.cpp
//
// PURPOSE : CRegMgr of the modern build (MODERN.md M-G71): the same class
//           (regmgr.h), with the values in launcher.ini beside the
//           program, not in the registry (settings_ini.h). CVersionMgr
//           uses it in CShell.dll, Object.lto and NOLF2Srv.exe: Language,
//           NetRegionCode, ProfileName, EndGame.
//           src/libs/RegMgr/regmgr.cpp compiles this file in its
//           NOLF2SRC_MODERN block, in place of the retail code.
//
//           m_sKey is the key without the subkey ("Software\Monolith
//           Productions\No One Lives Forever 2\1.0"), m_sSubKey the
//           subkey or "". Init makes no registry key: retail made each
//           level of the path with RegCreateKeyEx.
//
//           Modern build only (NOLF2SRC_MODERN).
//
// ----------------------------------------------------------------------- //

#include "../modern/settings/settings_ini.h"

// The key in use: m_sKey, and m_sSubKey under it if there is one.
static void RegMgrIni_Path(const char* pKey, const char* pSubKey, char* pPath, int nPathLen)
{
	if (pSubKey && pSubKey[0])
		_snprintf(pPath, nPathLen - 1, "%s\\%s", pKey, pSubKey);
	else
		_snprintf(pPath, nPathLen - 1, "%s", pKey);
	pPath[nPathLen - 1] = '\0';
}

BOOL CRegMgr::Init(const char* sCompany, const char* sApp, const char* sVersion, const char* sSubKey, HANDLE hRootKey, char* sRoot2)
{
  if (!sCompany || !sApp || !sVersion) return FALSE;
  strncpy(m_sApp, sApp, sizeof(m_sApp) - 1);
  m_sApp[sizeof(m_sApp) - 1] = '\0';
  m_sSubKey[0] = '\0';
  m_hRootKey = (HKEY)hRootKey;
  m_hSoftwareKey = m_hCompanyKey = m_hAppKey = m_hVersionKey = m_hSubKey = NULL;
  _snprintf(m_sKey, sizeof(m_sKey) - 1, "%s\\%s\\%s\\%s", sRoot2 ? sRoot2 : "Software", sCompany, sApp, sVersion);
  m_sKey[sizeof(m_sKey) - 1] = '\0';
  m_bInitialized = TRUE;
  return SetSubKey(sSubKey);
}

void CRegMgr::Term() {
  m_bInitialized = FALSE;
}

BOOL CRegMgr::SetSubKey(const char* sSubKey) {
  if (!m_bInitialized) return FALSE;
  if (sSubKey == NULL) m_sSubKey[0] = '\0';
  else {
    strncpy(m_sSubKey, sSubKey, sizeof(m_sSubKey) - 1);
    m_sSubKey[sizeof(m_sSubKey) - 1] = '\0';
  }
  return TRUE;
}

BOOL CRegMgr::Set(const char* sKey, const char* sValue) {
  if (!m_bInitialized || sKey == NULL || sValue == NULL) return FALSE;
  char sPath[1300];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  return SettingsIni_WriteString(sPath, sKey, sValue);
}

BOOL CRegMgr::Set(const char* sKey, void* pValue, int nLen) {
  if (!m_bInitialized || sKey == NULL || pValue == NULL) return FALSE;
  char sPath[1300];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  return SettingsIni_WriteBinary(sPath, sKey, pValue, nLen);
}

BOOL CRegMgr::Set(const char* sKey, DWORD nValue) {
  if (!m_bInitialized || sKey == NULL) return FALSE;
  char sPath[1300];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  return SettingsIni_WriteNumber(sPath, sKey, nValue);
}

// The file first, then the registry key (read only), then the default.
char* CRegMgr::Get(const char* sKey, char* sBuf, UINT32& nBufSize, const char* sDef) {
  if (m_bInitialized && sKey != NULL && sBuf != NULL && nBufSize > 0) {
    char sPath[1300];
    RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
    DWORD dwSize = nBufSize;
    int nFile = SettingsIni_GetString(sPath, sKey, sBuf, dwSize);
    BOOL bOK = (nFile > 0);
    if (nFile < 0) {
      HKEY hKey = SettingsIni_OpenRegistry(m_hRootKey, sPath);
      bOK = SettingsIni_RegistryValue(hKey, sKey, REG_SZ, sBuf, dwSize);
      if (hKey) RegCloseKey(hKey);
    }
    if (bOK) {
      nBufSize = dwSize;
      return sBuf;
    }
  }
  if (sDef != NULL && sBuf != NULL) {
    strcpy(sBuf, sDef);
    nBufSize = strlen(sBuf);
    return sBuf;
  }
  nBufSize = 0;
  return NULL;
}

void* CRegMgr::Get(const char* sKey, void* pBuf, UINT32& nBufSize, void* pDef, UINT32 nDefSize) {
  if (m_bInitialized && sKey != NULL && pBuf != NULL && nBufSize > 0) {
    char sPath[1300];
    RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
    DWORD dwSize = nBufSize;
    int nFile = SettingsIni_GetBinary(sPath, sKey, pBuf, dwSize);
    BOOL bOK = (nFile > 0);
    if (nFile < 0) {
      HKEY hKey = SettingsIni_OpenRegistry(m_hRootKey, sPath);
      bOK = SettingsIni_RegistryValue(hKey, sKey, REG_BINARY, pBuf, dwSize);
      if (hKey) RegCloseKey(hKey);
    }
    if (bOK) {
      nBufSize = dwSize;
      return pBuf;
    }
  }
  if ((pDef != NULL) && (nDefSize > 0) && pBuf != NULL) {
    memcpy(pBuf, pDef, nDefSize);
    nBufSize = nDefSize;
    return pBuf;
  }
  nBufSize = 0;
  return NULL;
}

DWORD CRegMgr::Get(const char* sKey, DWORD nDef) {
  if (!m_bInitialized || sKey == NULL) return nDef;
  char sPath[1300];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  DWORD nVal;
  int nFile = SettingsIni_GetNumber(sPath, sKey, &nVal);
  if (nFile > 0) return nVal;
  if (nFile == 0) return nDef;
  HKEY hKey = SettingsIni_OpenRegistry(m_hRootKey, sPath);
  DWORD dwSize = sizeof(nVal);
  BOOL bOK = SettingsIni_RegistryValue(hKey, sKey, REG_DWORD, &nVal, dwSize);
  if (hKey) RegCloseKey(hKey);
  return bOK ? nVal : nDef;
}

// Removes the value from the file. A value in the registry stays, and the
// next read finds it there.
BOOL CRegMgr::Delete(const char* sKey) {
  if (!m_bInitialized || sKey == NULL) return FALSE;
  char sPath[1300];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  return SettingsIni_Delete(sPath, sKey);
}

// Never called: retail made the registry path here (RegCreateKeyEx).
BOOL CRegMgr::CreateKey(HKEY hKey, const char* sSubKey, HKEY& hNewKey) {
  hNewKey = NULL;
  return FALSE;
}

// The three deletes remove the file's sections only.
BOOL CRegMgr::DeleteApp() {
  if (!m_bInitialized) return FALSE;
  return SettingsIni_Delete(m_sKey, NULL);
}

BOOL CRegMgr::DeleteSubKey() {
  if (!m_bInitialized || !m_sSubKey[0]) return FALSE;
  char sPath[1300];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  return SettingsIni_Delete(sPath, NULL);
}

BOOL CRegMgr::DeleteUnderSubKey(const char* sSubKey) {
  if (!m_bInitialized || sSubKey == NULL) return FALSE;
  char sPath[1300], sUnder[1600];
  RegMgrIni_Path(m_sKey, m_sSubKey, sPath, sizeof(sPath));
  RegMgrIni_Path(sPath, sSubKey, sUnder, sizeof(sUnder));
  return SettingsIni_Delete(sUnder, NULL);
}
