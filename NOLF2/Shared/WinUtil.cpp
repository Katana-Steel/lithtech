#include "StdAfx.h"
#include <stdio.h>
#include "WinUtil.h"
#include <sys/stat.h>
#ifndef __LINUX
#include <time.h>
#include <direct.h>
#include <IO.h>
#else
#include <fstream>
#include <string>
#include <vector>
#include <strings.h>
#include <iomanip>
#include <ctime>
#include <chrono>
#include <csignal>
#ifdef __LINUX
#include <dirent.h>
#include <cerrno>
#include <cstring>
#endif
#endif
#include "ltbasedefs.h"

BOOL CWinUtil::GetMoviesPath (char* strPath)
{
	if (strPath == nullptr)
		return FALSE;
    // never derefence a raw pointer before checking if it's valid
	strPath[0] = '\0';

	char strTemp[256];
	if (_getcwd (strTemp, 255))
	{
		char strFile[270];
		if (strTemp[strlen(strTemp) - 1] != '\\') strcat (strTemp, "\\");
		SAFE_STRCPY(strFile, strTemp);
		strcat (strFile, "intro.smk");

		if (FileExist (strFile))
		{
			SAFE_STRCPY(strPath, strTemp);
			return TRUE;
		}
	}
#ifndef __LINUX
	char chDrive   = 'A';

	while (chDrive <= 'Z')
	{
		sprintf(strPath, "%c:\\", chDrive);

		if (GetDriveType(strPath) == DRIVE_CDROM)
		{
			strcat(strPath, "Movies\\");
			if (DirExist (strPath)) return TRUE;
		}

		chDrive++;
	}

	strPath[0] = '\0';

#endif
	return FALSE;
}

BOOL CWinUtil::DirExist (char const* strPath)
{
	if (!strPath || !*strPath) return FALSE;

	BOOL bDirExists = FALSE;
	char szPath[MAX_PATH];
	SAFE_STRCPY( szPath, strPath );
    char last = szPath[strlen(szPath) - 1];
	if (last == '\\' || last == '/')
	{
		szPath[strlen(szPath) - 1] = '\0';
	}

#ifndef __LINUX
	UINT oldErrorMode = SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
	struct _stat64 statbuf;
	int error = _stat64(szPath, &statbuf);
	SetErrorMode (oldErrorMode);
	if (error != -1) bDirExists = TRUE;
#else
	struct stat statbuf;
	int error = stat(szPath, &statbuf);
	if (error != -1 && S_ISDIR(statbuf.st_mode)) bDirExists = TRUE;
#endif

	return bDirExists;
}

BOOL CWinUtil::CreateDir (char const* strPath)
{
	if (DirExist (strPath)) return TRUE;
	if (strPath[strlen(strPath) - 1] == ':') return FALSE;		// special case

	char strPartialPath[MAX_PATH];
	strPartialPath[0] = '\0';

	// Make a copy of the input since we're going to change it.
	char szPath[MAX_PATH];
	SAFE_STRCPY( szPath, strPath );

#ifndef __LINUX
	const char *path_sep = "\\";
#else
	const char *path_sep = "/";
#endif

	char* token = strtok (szPath, "\\/");
	while (token)
	{
		strcat (strPartialPath, token);
		if (!DirExist (strPartialPath) && strPartialPath[strlen(strPartialPath) - 1] != ':')
		{
#ifdef __LINUX
			if (mkdir(strPartialPath, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) != 0) return FALSE;
#else
			if (!CreateDirectory(strPartialPath, NULL)) return FALSE;
#endif
		}
		strcat (strPartialPath, path_sep);
		token = strtok (NULL, "\\/");
	}

	return TRUE;
}

BOOL CWinUtil::FileExist (char const* strPath)
{
#if defined(_WIN32)
	OFSTRUCT ofs;
	HFILE hFile = OpenFile(strPath, &ofs, OF_EXIST);
	if (hFile == HFILE_ERROR) return FALSE;

	return TRUE;
#elif defined (__LINUX)
	BOOL bFileExist = FALSE;

	struct stat statbuf;
	int error = stat(strPath, &statbuf);

	if (error != -1 && S_ISREG(statbuf.st_mode)) bFileExist = TRUE;

	return bFileExist;
#else
#error Please define your platform.
#endif
}

BOOL CWinUtil::CopyDir( char const* pSrc, char const* pDest )
{
	if( !pSrc || !pDest ) return FALSE;

	if( !DirExist( pSrc )) return FALSE;

	// CreateDir does not preserve the path...
	char szDir[MAX_PATH] = {0};
	strcpy( szDir, pDest );

	if( !DirExist( szDir ))
		CreateDir( szDir );

	char szDestFile[MAX_PATH] = {0};
	char szFiles[MAX_PATH] = {0};
	sprintf(szFiles, "%s\\*.*", pSrc);
#ifndef __LINUX
	struct _finddata_t file;
	intptr_t hFile;
	StringSet fileList;

	// find first file
	if((hFile = _findfirst(szFiles, &file)) != -1L)
	{
		do
		{
			sprintf( szFiles, "%s\\%s", pSrc, file.name );
			if( FileExist( szFiles ))
				fileList.insert(file.name);
		}
		while(_findnext(hFile, &file) == 0);
	}
	_findclose(hFile);

	StringSet::iterator iter = fileList.begin();
	while (iter != fileList.end())
	{
		sprintf(szFiles,"%s\\%s",pSrc,iter->c_str());
		sprintf(szDestFile, "%s\\%s", pDest, iter->c_str());
		
		if( !CopyFile( szFiles, szDestFile, FALSE ))
			return FALSE;

		iter++;
	}
#endif
	
	return TRUE;
}

BOOL CWinUtil::EmptyDir( char const* pDir )
{
	if( !pDir ) return FALSE;

	if( !DirExist( pDir )) return FALSE;

	char szDelFile[MAX_PATH] = {0};
	char szFiles[MAX_PATH] = {0};
	sprintf( szFiles, "%s\\*.*", pDir);
#ifndef __LINUX
	struct _finddata_t file;
	intptr_t hFile;
	StringSet fileList;

	// find first file...
	if( (hFile = _findfirst( szFiles, &file )) != -1L)
	{
		do
		{
			sprintf( szFiles, "%s\\%s", pDir, file.name );
			fileList.insert( szFiles );
		}
		while (_findnext( hFile, &file ) == 0 );
	}
	_findclose( hFile );

	// Remove each file...

	StringSet::iterator iter = fileList.begin();
	while( iter != fileList.end() )
	{
		remove( iter->c_str() );
		iter++;
	}
#else
	// As on Windows, remove the files of the folder, not its subfolders.
	DIR *pDirStream = opendir( pDir );
	if( !pDirStream ) return TRUE;
	std::vector<std::string> files;
	while( struct dirent *pEntry = readdir( pDirStream ))
	{
		std::string path = std::string( pDir ) + "/" + pEntry->d_name;
		struct stat st;
		if( stat( path.c_str(), &st ) == 0 && S_ISREG( st.st_mode ))
			files.push_back( path );
	}
	closedir( pDirStream );
	for( const std::string &path : files )
	{
		if( remove( path.c_str( )) != 0 )
			fprintf( stderr, "EmptyDir: cannot remove %s: %s\n", path.c_str( ), strerror( errno ));
	}
#endif
	return TRUE;
}

BOOL CWinUtil::RemoveDir( char const* pDir )
{
	if( !pDir ) return FALSE;

	// Make sure it exists and is empty...

	if( !DirExist( pDir )) return FALSE;
	if( !EmptyDir( pDir )) return FALSE;

#ifdef __LINUX
	// The callers expect the subfolders to go too (a profile save folder holds SinglePlayer/Working).
	if( DIR *pDirStream = opendir( pDir ))
	{
		std::vector<std::string> dirs;
		while( struct dirent *pEntry = readdir( pDirStream ))
		{
			if( !strcmp( pEntry->d_name, "." ) || !strcmp( pEntry->d_name, ".." )) continue;
			std::string path = std::string( pDir ) + "/" + pEntry->d_name;
			struct stat st;
			if( stat( path.c_str(), &st ) == 0 && S_ISDIR( st.st_mode ))
				dirs.push_back( path );
		}
		closedir( pDirStream );
		for( const std::string &path : dirs )
			RemoveDir( path.c_str( ));
	}
	if( _rmdir( pDir ) != 0 )
	{
		fprintf( stderr, "RemoveDir: cannot remove %s: %s\n", pDir, strerror( errno ));
		return FALSE;
	}
#else
	// Ok, delete it...
	_rmdir( pDir );
#endif

	return TRUE;
}

#ifdef __LINUX
namespace
{
	struct IniSection
	{
		std::string name;
		std::vector<std::string> lines;
	};

	bool IniNameEquals(const std::string &a, const char *b)
	{
		return strcasecmp(a.c_str(), b) == 0;
	}

	// The key of a "key=value" line, or an empty string.
	std::string IniLineKey(const std::string &line)
	{
		size_t eq = line.find('=');
		return eq == std::string::npos ? std::string() : line.substr(0, eq);
	}

	// Reads the file into sections. Sections with the same name merge into one, in file order,
	// so a key that occurs more than once keeps its last value.
	std::vector<IniSection> ReadIniFile(const char *pszFile)
	{
		std::vector<IniSection> sections;
		std::ifstream conf{pszFile};
		std::string line;
		IniSection *pCurrent = nullptr;
		while (std::getline(conf, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			if (!line.empty() && line[0] == '[')
			{
				size_t end = line.find(']');
				std::string name = line.substr(1, end == std::string::npos ? std::string::npos : end - 1);
				pCurrent = nullptr;
				for (IniSection &section : sections)
				{
					if (IniNameEquals(section.name, name.c_str()))
						pCurrent = &section;
				}
				if (!pCurrent)
				{
					sections.push_back(IniSection{name, {}});
					pCurrent = &sections.back();
				}
				continue;
			}
			if (pCurrent && line.find('=') != std::string::npos)
				pCurrent->lines.push_back(line);
		}
		return sections;
	}
}
#endif

DWORD CWinUtil::WinGetPrivateProfileString (const char* lpAppName, const char* lpKeyName, const char* lpDefault, char* lpReturnedString, DWORD nSize, const char* lpFileName)
{
#ifndef __LINUX
	return GetPrivateProfileString (lpAppName, lpKeyName, lpDefault, lpReturnedString, nSize, lpFileName);
#else
	if (!lpReturnedString || nSize == 0)
		return 0;

	const char *pszValue = lpDefault ? lpDefault : "";
	std::string value;
	if (lpAppName && lpKeyName && lpFileName)
	{
		for (const IniSection &section : ReadIniFile(lpFileName))
		{
			if (!IniNameEquals(section.name, lpAppName))
				continue;
			for (const std::string &line : section.lines)
			{
				if (IniNameEquals(IniLineKey(line), lpKeyName))
				{
					value = line.substr(line.find('=') + 1);
					pszValue = value.c_str();
				}
			}
		}
	}

	strncpy(lpReturnedString, pszValue, nSize - 1);
	lpReturnedString[nSize - 1] = '\0';
	return (DWORD)strlen(lpReturnedString);
#endif
}

DWORD CWinUtil::WinWritePrivateProfileString (const char* lpAppName, const char* lpKeyName, const char* lpString, const char* lpFileName)
{
#ifndef __LINUX
	return WritePrivateProfileString (lpAppName, lpKeyName, lpString, lpFileName);
#else
	if (lpAppName == NULL || lpKeyName == NULL || lpString == NULL || lpFileName == NULL)
	{
		return 0;
	}

	std::vector<IniSection> sections = ReadIniFile(lpFileName);
	IniSection *pSection = nullptr;
	for (IniSection &section : sections)
	{
		if (IniNameEquals(section.name, lpAppName))
			pSection = &section;
	}
	if (!pSection)
	{
		sections.push_back(IniSection{lpAppName, {}});
		pSection = &sections.back();
	}

	std::string newLine = std::string(lpKeyName) + "=" + lpString;
	bool bReplaced = false;
	std::vector<std::string> lines;
	for (const std::string &line : pSection->lines)
	{
		if (!IniNameEquals(IniLineKey(line), lpKeyName))
			lines.push_back(line);
		else if (!bReplaced)
		{
			lines.push_back(newLine);
			bReplaced = true;
		}
	}
	if (!bReplaced)
		lines.push_back(newLine);
	pSection->lines = lines;

	std::ofstream conf{lpFileName, std::ios_base::out | std::ios_base::trunc};
	if (!conf)
	{
		return 0;
	}
	for (const IniSection &section : sections)
	{
		conf << '[' << section.name << "]\n";
		for (const std::string &line : section.lines)
			conf << line << '\n';
		conf << '\n';
	}
	return conf ? 1 : 0;
#endif
}

void CWinUtil::DebugOut (char const* str)
{
#ifndef __LINUX
	OutputDebugString (str);
#else
	std::cerr << str << '\n';
#endif
}

void CWinUtil::DebugBreak()
{
#ifndef __LINUX
	::DebugBreak();
#else
	std::raise(SIGTRAP);
#endif
}

float CWinUtil::GetTime()
{
	return (float)SDL_GetTicks() / 1000.0f;
}

char* CWinUtil::GetFocusWindow()
{
	static char strText[128];
#ifndef __LINUX
	HWND hWnd = GetFocus();
	if (!hWnd)
	{
		hWnd = GetForegroundWindow();
		if (!hWnd) return NULL;
	}

	GetWindowText (hWnd, strText, 127);
#else
	strText[0] = '\0';
#endif
	return strText;
}

void CWinUtil::WriteToDebugFile (char const* strText)
{
#ifndef __LINUX
	FILE* pFile = fopen ("c:\\shodebug.txt", "a+t");
	if (!pFile) return;

	time_t seconds;
	time (&seconds);
	struct tm* timedate = localtime (&seconds);
	if (!timedate) return;

	char strTimeDate[128];
	sprintf (strTimeDate, "[%02d/%02d/%02d %02d:%02d:%02d]  ", timedate->tm_mon + 1, timedate->tm_mday, (timedate->tm_year + 1900) % 100, timedate->tm_hour, timedate->tm_min, timedate->tm_sec);
	fwrite (strTimeDate, strlen(strTimeDate), 1, pFile);

	fwrite (strText, strlen(strText), 1, pFile);
	fwrite ("\n", 1, 1, pFile);

	fclose (pFile);
#else
	std::ofstream file{"~/shodebug.log", std::ios_base::app};
	auto timestamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
	file << '[' << std::put_time(std::localtime(&timestamp), "%F %T") << "]  ";
    file << strText << '\n';
#endif
}

#ifdef __LINUX
void getLevelName(const std::string& path, char* worldname)
{
  auto f = split(split(path,'/').back(), '.');
  const std::string& szWorldTitle = f.front();
  strcpy(worldname, szWorldTitle.c_str());
}
#endif