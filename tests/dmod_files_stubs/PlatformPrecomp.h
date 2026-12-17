// Stand-in for Proton's PlatformPrecomp.h, for tests/dmod_files.cpp only: just enough of the engine for
// source/dink/misc_util.cpp and source/dink/FFReader.cpp to compile without it.
#ifndef dmod_files_stubs_PlatformPrecomp_h
#define dmod_files_stubs_PlatformPrecomp_h

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cassert>
#include <cctype>
#include <climits>
#include <string>
#include <vector>
#include <algorithm>

using namespace std;

typedef unsigned char uint8;
typedef int int32;
typedef unsigned int uint32;

#ifndef rt_max
#define rt_max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef rt_min
#define rt_min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef SAFE_DELETE_ARRAY
#define SAFE_DELETE_ARRAY(p) { delete [] (p); (p) = NULL; }
#endif

//what the code under test logs, so a test can look at it
inline string & GetTestLog() { static string log; return log; }

inline void LogMsg(const char *pFormat, ...)
{
	char buffer[2048];
	va_list args;
	va_start(args, pFormat);
	vsnprintf(buffer, sizeof(buffer), pFormat, args);
	va_end(args);
	GetTestLog() += buffer;
	GetTestLog() += "\n";
}

inline void LogError(const char *pFormat, ...)
{
	char buffer[2048];
	va_list args;
	va_start(args, pFormat);
	vsnprintf(buffer, sizeof(buffer), pFormat, args);
	va_end(args);
	GetTestLog() += buffer;
	GetTestLog() += "\n";
}

//as in Proton: no bound at all, the caller has to know the text fits
inline void strcpy_safe(char *pDest, const char *pSrc) { memmove(pDest, pSrc, strlen(pSrc)+1); }
inline void ToUpperCase(char *pText) { for (; *pText; pText++) *pText = (char)toupper((unsigned char)*pText); }
inline void ToLowerCase(char *pText) { for (; *pText; pText++) *pText = (char)tolower((unsigned char)*pText); }

inline bool FileExists(const string &fileName)
{
	FILE *fp = fopen(fileName.c_str(), "rb");
	if (!fp) return false;
	fclose(fp);
	return true;
}

inline string GetBaseAppPath() { return ""; }

class BaseApp
{
public:
	enum eErrorType { ERROR_NONE, ERROR_MEM };
	void SetLastError(eErrorType) {}
};

inline BaseApp * GetBaseApp() { static BaseApp app; return &app; }

class FileManager
{
public:
	uint8 * Get(const string &fileName, int *pSizeOut, bool)
	{
		FILE *fp = fopen(fileName.c_str(), "rb");
		if (!fp) return NULL;
		fseek(fp, 0, SEEK_END);
		const long size = ftell(fp);
		fseek(fp, 0, SEEK_SET);
		uint8 *pData = new uint8[size+1];
		pData[size] = 0;
		if (size && fread(pData, 1, size, fp) != (size_t)size) { delete [] pData; pData = NULL; }
		fclose(fp);
		if (pSizeOut) *pSizeOut = (int)size;
		return pData;
	}
};

inline FileManager * GetFileManager() { static FileManager manager; return &manager; }

#endif
