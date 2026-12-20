// ----------------------------------------------------------------------- //
//
// MODULE  : settings_ini.h
//
// PURPOSE : The modern build's settings file (MODERN.md M-L7, M-G71), for
//           the two registry classes: CRegMgr32 (src/libs/RegMgr32/: the
//           launcher, NOLF2Srv.exe) and CRegMgr (src/libs/RegMgr/:
//           CVersionMgr in CShell.dll, Object.lto and NOLF2Srv.exe).
//           Their NOLF2SRC_MODERN blocks keep the values in launcher.ini
//           beside the program, as nolfsrc's launcher.ini (its M-P1-28)
//           and avp2src's (its M-35):
//
//             - one section for each registry key, the key without
//               "SOFTWARE\" ([Monolith Productions\No One Lives Forever
//               2\1.0]);
//             - strings in quotes, numbers in decimal, binary values as
//               "hex:" and their bytes.
//
//           NOLF2.exe, NOLF2Launcher.exe, Lithtech.exe (which loads the
//           game DLLs) and NOLF2Srv.exe are all in the game directory, so
//           they all use the same file, as they all used the same key.
//
//           Read: the file first. When the file does not have the value,
//           the registry key that the caller names, opened to read only
//           (KEY_READ). Write: the file only. Nothing here makes, writes
//           or deletes a registry key or value.
//
//           Plain Win32: MFC (the launcher, the server) and non-MFC (the
//           game DLLs) code include it. Every function is static: a
//           program that links both classes gets two copies, and no
//           clash.
//
//           Modern build only (NOLF2SRC_MODERN).
//
// ----------------------------------------------------------------------- //

#ifndef __NOLF2SRC_SETTINGS_INI_H__
#define __NOLF2SRC_SETTINGS_INI_H__

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETTINGSINI_FILENAME	"launcher.ini"
#define SETTINGSINI_MISSING		"\x01"		// GetPrivateProfileString's default: no such value
#define SETTINGSINI_HEX			"hex:"
#define SETTINGSINI_MAXVALUE	4096

// launcher.ini beside the running program
static const char* SettingsIni_File()
{
	static char s_szFile[MAX_PATH] = "";
	if (!s_szFile[0])
	{
		char szDir[MAX_PATH];
		DWORD n = GetModuleFileName(NULL, szDir, sizeof(szDir));
		char* pSlash = (n && n < sizeof(szDir)) ? strrchr(szDir, '\\') : NULL;
		if (pSlash)
		{
			pSlash[1] = '\0';
			_snprintf(s_szFile, sizeof(s_szFile) - 1, "%s%s", szDir, SETTINGSINI_FILENAME);
		}
		else
		{
			strcpy(s_szFile, SETTINGSINI_FILENAME);
		}
		s_szFile[sizeof(s_szFile) - 1] = '\0';
	}
	return s_szFile;
}

// The section of a registry key path: the path without "SOFTWARE\".
static const char* SettingsIni_Section(const char* pKey)
{
	if (pKey && _strnicmp(pKey, "SOFTWARE\\", 9) == 0)
		return pKey + 9;
	return pKey ? pKey : "";
}

// TRUE when the file has the section of this key.
static BOOL SettingsIni_HasKey(const char* pKey)
{
	char szKeys[16];
	return GetPrivateProfileString(SettingsIni_Section(pKey), NULL, "", szKeys, sizeof(szKeys), SettingsIni_File()) > 0;
}

// A value as the file holds it; FALSE when there is none.
static BOOL SettingsIni_ReadRaw(const char* pKey, const char* pName, char* pBuf, DWORD nBufLen)
{
	GetPrivateProfileString(SettingsIni_Section(pKey), pName, SETTINGSINI_MISSING, pBuf, nBufLen, SettingsIni_File());
	return strcmp(pBuf, SETTINGSINI_MISSING) != 0;
}

static BOOL SettingsIni_WriteString(const char* pKey, const char* pName, const char* pValue)
{
	// in quotes, so that spaces at the start and at the end stay
	char szQuoted[SETTINGSINI_MAXVALUE + 3];
	_snprintf(szQuoted, sizeof(szQuoted) - 1, "\"%s\"", pValue);
	szQuoted[sizeof(szQuoted) - 1] = '\0';
	return WritePrivateProfileString(SettingsIni_Section(pKey), pName, szQuoted, SettingsIni_File());
}

static BOOL SettingsIni_WriteNumber(const char* pKey, const char* pName, DWORD nValue)
{
	char szNum[16];
	sprintf(szNum, "%lu", nValue);
	return WritePrivateProfileString(SettingsIni_Section(pKey), pName, szNum, SettingsIni_File());
}

static BOOL SettingsIni_WriteBinary(const char* pKey, const char* pName, const void* pValue, int nLen)
{
	char szHex[SETTINGSINI_MAXVALUE];
	int nPrefix = strlen(SETTINGSINI_HEX);
	if (nLen < 0 || nPrefix + 2 * nLen + 1 > (int)sizeof(szHex))
		return FALSE;
	strcpy(szHex, SETTINGSINI_HEX);
	for (int i = 0; i < nLen; i++)
		sprintf(szHex + nPrefix + 2 * i, "%02x", ((const unsigned char*)pValue)[i]);
	return WritePrivateProfileString(SettingsIni_Section(pKey), pName, szHex, SettingsIni_File());
}

// Removes a value (pName) or a whole section (pName NULL) from the file.
static BOOL SettingsIni_Delete(const char* pKey, const char* pName)
{
	return WritePrivateProfileString(SettingsIni_Section(pKey), pName, NULL, SettingsIni_File());
}

// The three kinds of value, from the file. Each answers 1 (the value, of
// this kind), 0 (the file has the name, but not a value of this kind: the
// same as a registry value of another type) or -1 (the file does not have
// the name).
static int SettingsIni_GetString(const char* pKey, const char* pName, char* pValue, DWORD& dwSize)
{
	char szValue[SETTINGSINI_MAXVALUE];
	if (!SettingsIni_ReadRaw(pKey, pName, szValue, sizeof(szValue))) return -1;
	if (strncmp(szValue, SETTINGSINI_HEX, strlen(SETTINGSINI_HEX)) == 0) return 0;
	DWORD nNeed = strlen(szValue) + 1;
	if (nNeed > dwSize) return 0;	// (the registry: ERROR_MORE_DATA)
	strcpy(pValue, szValue);
	dwSize = nNeed;
	return 1;
}

static int SettingsIni_GetBinary(const char* pKey, const char* pName, void* pValue, DWORD& dwSize)
{
	char szValue[SETTINGSINI_MAXVALUE];
	if (!SettingsIni_ReadRaw(pKey, pName, szValue, sizeof(szValue))) return -1;
	int nPrefix = strlen(SETTINGSINI_HEX);
	if (strncmp(szValue, SETTINGSINI_HEX, nPrefix) != 0) return 0;
	DWORD nLen = (DWORD)(strlen(szValue) - nPrefix) / 2;
	if (nLen > dwSize) return 0;
	for (DWORD i = 0; i < nLen; i++)
	{
		char szByte[3] = { szValue[nPrefix + 2 * i], szValue[nPrefix + 2 * i + 1], 0 };
		((unsigned char*)pValue)[i] = (unsigned char)strtoul(szByte, NULL, 16);
	}
	dwSize = nLen;
	return 1;
}

static int SettingsIni_GetNumber(const char* pKey, const char* pName, DWORD* pdwValue)
{
	char szValue[64];
	if (!SettingsIni_ReadRaw(pKey, pName, szValue, sizeof(szValue))) return -1;
	if (!szValue[0]) return 0;
	char* pEnd = NULL;
	DWORD nValue = strtoul(szValue, &pEnd, 10);
	if (!pEnd || *pEnd) return 0;
	*pdwValue = nValue;
	return 1;
}

// The registry key, opened to read only (NULL: none).
static HKEY SettingsIni_OpenRegistry(HKEY hRootKey, const char* pKey)
{
	HKEY hKey = NULL;
	if (!hRootKey || !pKey || RegOpenKeyEx(hRootKey, pKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
		return NULL;
	return hKey;
}

// A registry value of one type, from a key opened to read (FALSE: none).
static BOOL SettingsIni_RegistryValue(HKEY hKey, const char* pName, DWORD dwWantType, void* pValue, DWORD& dwSize)
{
	DWORD dwType;
	if (!hKey || dwSize <= 0) return FALSE;
	return RegQueryValueEx(hKey, pName, 0, &dwType, (unsigned char*)pValue, &dwSize) == ERROR_SUCCESS && dwType == dwWantType;
}

#endif // __NOLF2SRC_SETTINGS_INI_H__
