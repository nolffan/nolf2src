// ----------------------------------------------------------------------- //
//
// MODULE  : regmgr32_ini.cpp
//
// PURPOSE : CRegMgr32 of the modern build (MODERN.md M-L7): the same class
//           (regmgr32.h), with the values in launcher.ini beside the
//           program, not in the registry (settings_ini.h). The launcher
//           (NOLF2.exe, NOLF2Launcher.exe) and NOLF2Srv.exe use it.
//           src/libs/RegMgr32/regmgr32.cpp compiles this file in its
//           NOLF2SRC_MODERN block, in place of the retail code.
//
//           m_csKey is the key in use (the full path, as retail); m_hKey
//           is that registry key, opened to read only, or NULL.
//
//           Modern build only (NOLF2SRC_MODERN).
//
// ----------------------------------------------------------------------- //

#include "../modern/settings/settings_ini.h"

BOOL CRegMgr32::Init()
{
	if (m_bIsInited)
		return FALSE;

	m_hKey = NULL;
	m_bIsInited = TRUE;
	return TRUE;
}

void CRegMgr32::Term()
{
	if (m_bIsInited)
	{
		CloseCurrentKey();
		m_bIsInited = FALSE;
	}
}

BOOL CRegMgr32::CloseCurrentKey()
{
	if (!m_bIsInited)
		return FALSE;

	if (m_hKey)
	{
		RegCloseKey(m_hKey);
		m_hKey = NULL;
	}
	m_csKey.Empty();
	return TRUE;
}

// The key is there when the file has its section, or the registry has it.
BOOL CRegMgr32::OpenKey(HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
					   char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!m_bIsInited || !hRootKey || !szKey1)
		return FALSE;

	CloseCurrentKey();

	m_csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	m_hKey = SettingsIni_OpenRegistry(hRootKey, m_csKey);

	if (m_hKey || SettingsIni_HasKey(m_csKey))
		return TRUE;

	m_csKey.Empty();
	return FALSE;
}

// As retail: FALSE when the key is there already. Only the key in use is
// set: the first value written makes the file's section.
BOOL CRegMgr32::CreateKey(HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
					   char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!m_bIsInited || !hRootKey || !szKey1)
		return FALSE;

	if (OpenKey(hRootKey, szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9))
	{
		CloseCurrentKey();
		return FALSE;
	}

	m_csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	return TRUE;
}

// Removes the file's section. The registry stays as it is.
BOOL CRegMgr32::DeleteKey(HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
					   char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!m_bIsInited || !hRootKey || !szKey1)
		return FALSE;

	CloseCurrentKey();

	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	return SettingsIni_Delete(csKey, NULL);
}

// ----------------------------------------------------------------------- //
//  The values of the key in use
// ----------------------------------------------------------------------- //

BOOL CRegMgr32::SetField(char *sField, char *sValue)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField || !sValue)
		return FALSE;
	return SettingsIni_WriteString(m_csKey, sField, sValue);
}

BOOL CRegMgr32::SetField(char *sField, void *pValue, int nLen)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField || !pValue)
		return FALSE;
	return SettingsIni_WriteBinary(m_csKey, sField, pValue, nLen);
}

BOOL CRegMgr32::SetField(char *sField, DWORD dwValue)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField)
		return FALSE;
	return SettingsIni_WriteNumber(m_csKey, sField, dwValue);
}

BOOL CRegMgr32::GetField(char *sField, char *sValue, DWORD &dwSize)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField || !sValue || dwSize <= 0)
		return FALSE;

	int nFile = SettingsIni_GetString(m_csKey, sField, sValue, dwSize);
	if (nFile >= 0)
		return nFile;
	return SettingsIni_RegistryValue(m_hKey, sField, REG_SZ, sValue, dwSize);
}

BOOL CRegMgr32::GetField(char *sField, void *pValue, DWORD &dwSize)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField || !pValue || dwSize <= 0)
		return FALSE;

	int nFile = SettingsIni_GetBinary(m_csKey, sField, pValue, dwSize);
	if (nFile >= 0)
		return nFile;
	return SettingsIni_RegistryValue(m_hKey, sField, REG_BINARY, pValue, dwSize);
}

BOOL CRegMgr32::GetField(char *sField, DWORD *pdwValue)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField || !pdwValue)
		return FALSE;

	int nFile = SettingsIni_GetNumber(m_csKey, sField, pdwValue);
	if (nFile >= 0)
		return nFile;
	DWORD dwSize = sizeof(DWORD);
	return SettingsIni_RegistryValue(m_hKey, sField, REG_DWORD, pdwValue, dwSize);
}

// Removes the value from the file. A value in the registry stays, and the
// next read finds it there.
BOOL CRegMgr32::DeleteField(char *sField)
{
	if (!m_bIsInited || m_csKey.IsEmpty() || !sField)
		return FALSE;
	return SettingsIni_Delete(m_csKey, sField);
}

// ----------------------------------------------------------------------- //
//  The values of a key named in the call
// ----------------------------------------------------------------------- //

BOOL CRegMgr32::SetField(char *sField, char *sValue, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !sValue || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	return SettingsIni_WriteString(csKey, sField, sValue);
}

BOOL CRegMgr32::SetField(char *sField, void *pValue, int nLen, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !pValue || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	return SettingsIni_WriteBinary(csKey, sField, pValue, nLen);
}

BOOL CRegMgr32::SetField(char *sField, DWORD dwValue, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	return SettingsIni_WriteNumber(csKey, sField, dwValue);
}

BOOL CRegMgr32::GetField(char *sField, char *sValue, DWORD &dwSize, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !sValue || dwSize <= 0 || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);

	int nFile = SettingsIni_GetString(csKey, sField, sValue, dwSize);
	if (nFile >= 0) return nFile;

	HKEY hKey = SettingsIni_OpenRegistry(hRootKey, csKey);
	BOOL bOK = SettingsIni_RegistryValue(hKey, sField, REG_SZ, sValue, dwSize);
	if (hKey) RegCloseKey(hKey);
	return bOK;
}

BOOL CRegMgr32::GetField(char *sField, void *pValue, DWORD &dwSize, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !pValue || dwSize <= 0 || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);

	int nFile = SettingsIni_GetBinary(csKey, sField, pValue, dwSize);
	if (nFile >= 0) return nFile;

	HKEY hKey = SettingsIni_OpenRegistry(hRootKey, csKey);
	BOOL bOK = SettingsIni_RegistryValue(hKey, sField, REG_BINARY, pValue, dwSize);
	if (hKey) RegCloseKey(hKey);
	return bOK;
}

BOOL CRegMgr32::GetField(char *sField, DWORD *pdwValue, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !pdwValue || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);

	int nFile = SettingsIni_GetNumber(csKey, sField, pdwValue);
	if (nFile >= 0) return nFile;

	HKEY hKey = SettingsIni_OpenRegistry(hRootKey, csKey);
	DWORD dwSize = sizeof(DWORD);
	BOOL bOK = SettingsIni_RegistryValue(hKey, sField, REG_DWORD, pdwValue, dwSize);
	if (hKey) RegCloseKey(hKey);
	return bOK;
}

BOOL CRegMgr32::DeleteField(char *sField, HKEY hRootKey, char *szKey1, char *szKey2, char *szKey3, char *szKey4,
				char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	if (!sField || !szKey1) return FALSE;
	CString csKey = CombineKeys(szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9);
	return SettingsIni_Delete(csKey, sField);
}

// As retail: the key strings joined with '\'
CString CRegMgr32::CombineKeys(char *szKey1, char *szKey2, char *szKey3, char *szKey4,
					   char *szKey5, char *szKey6, char *szKey7, char *szKey8, char *szKey9)
{
	char* apKeys[9] = { szKey1, szKey2, szKey3, szKey4, szKey5, szKey6, szKey7, szKey8, szKey9 };
	CString buf;
	for (int i = 0; i < 9 && apKeys[i]; i++)
	{
		if (i) buf += '\\';
		buf += apKeys[i];
	}
	return buf;
}
