//  ***************************************************************
//  AutoTester - see AutoTester.h for what this is
//  ***************************************************************

#include "PlatformPrecomp.h"
#include "AutoTester.h"
#include "App.h"
#include "dink/dink.h"
#include "DMODCleanup.h"
#include "GUI/MainMenu.h"
#include "GUI/BrowseMenu.h"
#include "GUI/DMODMenu.h"
#include "GUI/DMODInstallMenu.h"
#include "GUI/PauseMenu.h"
#include "GUI/GameMenu.h"
#include "AutoTesterDinkC.h"
#include "Entity/EntityUtils.h"
#include "Renderer/SoftSurface.h"
#include "util/RTFileFormat.h"
#include "dink/misc_util.h"
#include "dink/FFReader.h"
#include <cstdio>
#include <cstring>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if !defined(RTLINUX) && (!defined(__APPLE__) || TARGET_OS_IPHONE == 1)
#define RT_AUTOTEST_USES_FMOD //same platforms App.cpp uses AudioManagerFMOD on, the others use SDL
#include "Audio/AudioManagerFMODStudio.h"
#endif
#ifdef PLATFORM_HTML5
#include <emscripten.h>
#endif
#ifdef WINAPI
extern HWND g_hWnd; //proton's win/app/main.cpp
extern bool g_bIsFullScreen;
#endif

//The two test DMODs.  The browser test looks this name up in the live dinknetwork.com list, so it
//must match the "Title" field of the api response exactly (case-insensitive).  Keep both small.
const string AUTOTEST_BROWSER_DMOD_NAME = "Cycles of Evil";
//plain http with no redirect (the Mac build uses native NetHTTP, no TLS), tiny 24K download
const string AUTOTEST_URL_DMOD_URL = "http://dinknetwork.com/download/dmods/abcdefgh.dmod";

enum eAutoTestStep
{
	STEP_INACTIVE = 0,
	STEP_WAIT_MAINMENU,
	STEP_SHOT_MAINMENU,
	STEP_AUDIO_CHECK,
	STEP_OPEN_DMOD_MENU,
	STEP_OPEN_BROWSER,
	STEP_START_BROWSER_INSTALL,
	STEP_WAIT_BROWSER_INSTALL,
	STEP_DISMISS_INSTALL_1,
	STEP_WAIT_MAINMENU_2,
	STEP_START_URL_INSTALL,
	STEP_WAIT_URL_INSTALL,
	STEP_DISMISS_INSTALL_2,
	STEP_WAIT_MAINMENU_3,
	STEP_START_NEWGAME,
	STEP_WAIT_NEWGAME,
	STEP_SHOT_NEWGAME,
	STEP_WARP_CHECK,
	STEP_WASD_CHECK,
	STEP_FULLSCREEN_CHECK,
	STEP_QUIT_GAME,
	STEP_START_DINKC,
	STEP_WAIT_DINKC,
	STEP_WASD_DMOD_CHECK,
	STEP_QUIT_DINKC,
	STEP_START_PLAYDMOD,
	STEP_WAIT_PLAYDMOD,
	STEP_SHOT_PLAYDMOD,
	STEP_RECOVER,
	STEP_CLEANUP,
	STEP_FINISH,
	STEP_DONE
};

//the headline tests reported in the results file
const char *TEST_MAINMENU_SHOT = "MAINMENU_SCREENSHOT";
const char *TEST_BROWSER_INSTALL = "BROWSER_DMOD_INSTALL";
const char *TEST_URL_INSTALL = "URL_DMOD_INSTALL";
const char *TEST_NEWGAME_SHOT = "NEWGAME_SCREENSHOT";
const char *TEST_DINKC = "DINKC_SCRIPTS";
const char *TEST_CLEANUP = "CLEANUP";
const char *TEST_BMP = "BMP_DECODE";
const char *TEST_PACKED = "PACKED_DECODE";
const char *TEST_IMAGES = "IMAGE_FILES";
const char *TEST_SCRIPT_TEXT = "SCRIPT_TEXT";
const char *TEST_DIRFF = "DIR_FF";
const char *TEST_STATE = "STATE_ROUNDTRIP";
const char *TEST_WARP = "WARP_ANIMATED";
const char *TEST_AUDIO = "AUDIO_PLAYBACK";
const char *TEST_WASD = "WASD_KEYS";
const char *TEST_FULLSCREEN = "FULLSCREEN"; //Windows only
#ifdef WINAPI
const int TOTAL_HEADLINE_TESTS = 16;
#else
const int TOTAL_HEADLINE_TESTS = 15;
#endif

//the headline tests of the short "-playdmod <dir>" run, besides MAINMENU_SCREENSHOT and CLEANUP
const char *TEST_DMOD_PLAY = "DMOD_PLAY";
const char *TEST_DMOD_SAVE = "DMOD_SAVE";

//WARP_ANIMATED: where the test warp leads (on the same screen), and the map slot it uses
const int AUTOTEST_WARP_X = 300;
const int AUTOTEST_WARP_Y = 250;
static int s_warpBlock = 0;

const char *DINKC_LINE_PREFIX = "DINKC_TEST: ";

static bool s_bActive = false;
static eAutoTestStep s_step = STEP_INACTIVE;
static unsigned int s_stepStartMS = 0;
static unsigned int s_condMetMS = 0;      //when the current step's condition was first seen true, 0 if not yet
static unsigned int s_testStartMS = 0;    //for the global watchdog
static bool s_bStepEntryDone = false;

static string s_outDir;
static string s_pendingScreenshotFile;
static string s_screenshotError;

static int s_testsPassed = 0;
static int s_testsFailed = 0;

//cleanup bookkeeping
static vector<string> s_baselineDmodDirs;
static vector<string> s_installedDmodDirs; //dirs we created, to delete in cleanup
static bool s_bContinueStateExistedAtStart = false;
static bool s_bRenamedStateDat = false;
static bool s_bRenamedContinueState = false;
static string s_savedLastPath;

//DinkC script test
static vector<string> s_dinkcLines;   //every "DINKC_TEST: " debug() line the script printed, prefix stripped
static bool s_bDinkCRecorded = false;
static string s_wasdProblem = "never tried in the new game"; //empty when WASD worked there

//For the install tests (script/InstallTest*): "-keepdmod" leaves the DMOD installed from a URL in place, so there is
//something to find after a restart and an uninstall.  "-playdmod <dir>" is a short run that only plays and saves that
//DMOD; when it already has the save game an earlier run made, it continues from it and checks it's the same one.
static bool s_bKeepDmod = false;
static string s_keptDmodDir;
static string s_playDmodDir;
static bool s_bPlayDmodLoaded = false;
const int PLAYDMOD_SAVE_SLOT = 1;
const int PLAYDMOD_GOLD = 4321; //goes into the save, so a later run can tell it really loaded it
extern int32 *pgold; //dink.cpp
void save_game(int num); //dink.cpp

//per-attempt scratch
static string s_browserDmodURL;
static float s_browserDmodSize = 0;
static eAutoTestStep s_afterRecoverStep = STEP_CLEANUP;

const unsigned int TIMEOUT_DEFAULT_MS = 30000;
const unsigned int TIMEOUT_DOWNLOAD_MS = 180000;
const unsigned int TIMEOUT_WATCHDOG_MS = 10 * 60 * 1000;

bool AutoTesterIsActive()
{
	return s_bActive;
}

static string GetResultsFileName()
{
	return s_outDir + "autotest_results.txt";
}

static void AppendToResults(const string &line)
{
	LogMsg("AUTOTEST: %s", line.c_str());
	FILE *fp = fopen(GetResultsFileName().c_str(), "a");
	if (!fp) return;
	fprintf(fp, "%s\n", line.c_str());
	fclose(fp);
}

static void RecordTestResult(const string &testName, bool bPass, const string &detail)
{
	string line = "RESULT: " + testName + (bPass ? " PASS" : " FAIL");
	if (!detail.empty()) line += " (" + detail + ")";
	AppendToResults(line);
	if (bPass) s_testsPassed++; else s_testsFailed++;
}

//BMP decoding (proton's SoftSurface, RTDink issue #12 and what followed it), checked in memory so it needs no files.
//Each case is a 2x2 image, top row red + green, bottom row blue + white, loaded through both of SoftSurface's
//BMP loaders (Dink uses the checkerboard one).  The cases are what real tools write: 32 bit BI_RGB with the 4th
//byte zero (MS Paint) or alpha there (old Dink content), 32 bit BI_BITFIELDS with a 40 byte header (three masks,
//no alpha) or a V4 header with RGBA masks, 16 bit BI_RGB (X1R5G5B5), 16 bit BI_BITFIELDS R5G6B5 and A4R4G4B4,
//and top-down files (a negative height) at 8, 16, 24 and 32 bits.  16 bit channels widen by shifting (31 -> 248),
//as the loaders always did.
static void PutLE16(vector<uint8> &v, int pos, uint16 val) { v[pos] = uint8(val); v[pos + 1] = uint8(val >> 8); }
static void PutLE32(vector<uint8> &v, int pos, uint32 val) { for (int i = 0; i < 4; i++) v[pos + i] = uint8(val >> (i * 8)); }

enum eBMPTestFormat { BMPT_BGRA32, BMPT_RGBA32, BMPT_BGR24, BMPT_PAL8, BMPT_X555, BMPT_565, BMPT_ARGB4444 };

struct BMPTestCase
{
	const char *name;
	eBMPTestFormat format;
	uint32 headerSize;
	uint32 compression;
	bool bAlpha;
	bool bTopDown;
};

static uint8 TruncTo(uint8 c, int bits) { return uint8((c >> (8 - bits)) << (8 - bits)); }

static int BMPTestBitCount(eBMPTestFormat f)
{
	switch (f)
	{
	case BMPT_BGRA32: case BMPT_RGBA32: return 32;
	case BMPT_BGR24: return 24;
	case BMPT_PAL8: return 8;
	default: return 16;
	}
}

//the raw file value of pixel i (0-3, top-down image order) and what the loader should turn it into
static uint32 EncodeBMPTestPixel(const BMPTestCase &tc, int i, const glColorBytes &col, glColorBytes &expected)
{
	const uint8 alpha8[4] = { 128, 255, 64, 255 };
	const uint8 alpha4[4] = { 8, 15, 4, 15 }; //widened by scaling: 136, 255, 68, 255
	const uint8 alpha4Expected[4] = { 136, 255, 68, 255 };
	expected = glColorBytes(col.r, col.g, col.b, 255);

	switch (tc.format)
	{
	case BMPT_BGRA32: //BGRA in memory, which is 0xAARRGGBB little endian
	{
		uint32 a = tc.bAlpha ? alpha8[i] : 0;
		if (tc.bAlpha) expected.a = alpha8[i];
		return (a << 24) | (uint32(col.r) << 16) | (uint32(col.g) << 8) | uint32(col.b);
	}
	case BMPT_RGBA32: //RGBA masks: R in the top byte, A in the bottom one
	{
		uint32 a = tc.bAlpha ? alpha8[i] : 0;
		if (tc.bAlpha) expected.a = alpha8[i];
		return (uint32(col.r) << 24) | (uint32(col.g) << 16) | (uint32(col.b) << 8) | a;
	}
	case BMPT_BGR24:
		return (uint32(col.r) << 16) | (uint32(col.g) << 8) | uint32(col.b);
	case BMPT_PAL8:
		return uint32(i + 1); //palette entries 1-4 are the four colors
	case BMPT_X555:
		expected = glColorBytes(TruncTo(col.r, 5), TruncTo(col.g, 5), TruncTo(col.b, 5), 255);
		return (uint32(col.r >> 3) << 10) | (uint32(col.g >> 3) << 5) | uint32(col.b >> 3);
	case BMPT_565:
		expected = glColorBytes(TruncTo(col.r, 5), TruncTo(col.g, 6), TruncTo(col.b, 5), 255);
		return (uint32(col.r >> 3) << 11) | (uint32(col.g >> 2) << 5) | uint32(col.b >> 3);
	case BMPT_ARGB4444:
		expected = glColorBytes(TruncTo(col.r, 4), TruncTo(col.g, 4), TruncTo(col.b, 4), alpha4Expected[i]);
		return (uint32(alpha4[i]) << 12) | (uint32(col.r >> 4) << 8) | (uint32(col.g >> 4) << 4) | uint32(col.b >> 4);
	}
	return 0;
}

static vector<uint8> MakeTestBMP(const BMPTestCase &tc, const glColorBytes *pColors, glColorBytes *pExpected)
{
	const int bitCount = BMPTestBitCount(tc.format);
	const int bytesPerPixel = bitCount / 8;
	const int rowBytes = ((2 * bitCount + 31) / 32) * 4;
	const int paletteColors = tc.format == BMPT_PAL8 ? 5 : 0;

	uint32 masks[4] = { 0, 0, 0, 0 };
	int maskCount = 0;
	if (tc.compression == 3)
	{
		switch (tc.format)
		{
		case BMPT_BGRA32: masks[0] = 0x00FF0000; masks[1] = 0x0000FF00; masks[2] = 0x000000FF; maskCount = 3; break;
		case BMPT_RGBA32: masks[0] = 0xFF000000; masks[1] = 0x00FF0000; masks[2] = 0x0000FF00; masks[3] = 0x000000FF; maskCount = 4; break;
		case BMPT_565: masks[0] = 0xF800; masks[1] = 0x07E0; masks[2] = 0x001F; maskCount = 3; break;
		case BMPT_ARGB4444: masks[0] = 0x0F00; masks[1] = 0x00F0; masks[2] = 0x000F; masks[3] = 0xF000; maskCount = 4; break;
		default: break;
		}
	}

	int extraMasks = (tc.headerSize == 40 && tc.compression == 3) ? maskCount * 4 : 0; //masks follow a 40 byte header
	int pixelOffset = 14 + tc.headerSize + extraMasks + paletteColors * 4;
	vector<uint8> v(pixelOffset + rowBytes * 2, 0);
	v[0] = 'B'; v[1] = 'M';
	PutLE32(v, 2, (uint32)v.size());
	PutLE32(v, 10, (uint32)pixelOffset);
	PutLE32(v, 14, tc.headerSize);
	PutLE32(v, 18, 2); //width
	PutLE32(v, 22, tc.bTopDown ? uint32(-2) : 2u); //height, negative = top-down rows
	PutLE16(v, 26, 1);
	PutLE16(v, 28, uint16(bitCount));
	PutLE32(v, 30, tc.compression);
	PutLE32(v, 34, uint32(rowBytes * 2));
	PutLE32(v, 46, uint32(paletteColors));
	for (int i = 0; i < maskCount; i++) PutLE32(v, 14 + 40 + i * 4, masks[i]); //same spot for both header kinds
	for (int i = 1; i < paletteColors; i++) //BGRX entries, entry 0 stays black
	{
		const glColorBytes &c = pColors[i - 1];
		PutLE32(v, 14 + tc.headerSize + i * 4, (uint32(c.r) << 16) | (uint32(c.g) << 8) | uint32(c.b));
	}

	for (int i = 0; i < 4; i++)
	{
		int row = i / 2, x = i % 2;
		int fileRow = tc.bTopDown ? row : 1 - row;
		uint32 raw = EncodeBMPTestPixel(tc, i, pColors[i], pExpected[i]);
		for (int b = 0; b < bytesPerPixel; b++) v[pixelOffset + fileRow * rowBytes + x * bytesPerPixel + b] = uint8(raw >> (b * 8));
	}
	return v;
}

static bool CheckBMPDecode(string &detail)
{
	const glColorBytes colors[4] = { glColorBytes(255, 0, 0, 255), glColorBytes(0, 255, 0, 255), glColorBytes(0, 0, 255, 255), glColorBytes(255, 255, 255, 255) };
	const BMPTestCase cases[] =
	{
		{ "rgb32_alpha0", BMPT_BGRA32, 40, 0, false, false },
		{ "rgb32_alpha", BMPT_BGRA32, 40, 0, true, false },
		{ "bitfields32_40", BMPT_BGRA32, 40, 3, false, false },
		{ "bitfields32_v4_rgba", BMPT_RGBA32, 108, 3, true, false },
		{ "rgb32_alpha_topdown", BMPT_BGRA32, 40, 0, true, true },
		{ "rgb24", BMPT_BGR24, 40, 0, false, false },
		{ "rgb24_topdown", BMPT_BGR24, 40, 0, false, true },
		{ "pal8_topdown", BMPT_PAL8, 40, 0, false, true },
		{ "rgb16_x555", BMPT_X555, 40, 0, false, false },
		{ "bitfields16_565", BMPT_565, 40, 3, false, false },
		{ "bitfields16_565_topdown", BMPT_565, 40, 3, false, true },
		{ "bitfields16_v4_argb4444", BMPT_ARGB4444, 108, 3, true, false },
	};
	const int caseCount = int(sizeof(cases) / sizeof(cases[0]));

	for (int c = 0; c < caseCount; c++)
	{
		glColorBytes expected[4];
		vector<uint8> bmp = MakeTestBMP(cases[c], colors, expected);

		for (int checker = 0; checker < 2; checker++)
		{
			SoftSurface s;
			s.SetAutoPremultiplyAlpha(false);
			string where = string(cases[c].name) + (checker ? "/checkerboard" : "/plain");
			if (!s.LoadFileFromMemory(&bmp[0], SoftSurface::COLOR_KEY_NONE, (int)bmp.size(), false, checker == 1))
			{
				detail = where + ": load failed";
				return false;
			}
			if (s.GetWidth() != 2 || s.GetHeight() != 2)
			{
				detail = where + ": loaded as " + toString(s.GetWidth()) + "x" + toString(s.GetHeight());
				return false;
			}
			for (int i = 0; i < 4; i++)
			{
				glColorBytes got = s.GetPixel(i % 2, i / 2);
				const glColorBytes &exp = expected[i];
				if (got.r != exp.r || got.g != exp.g || got.b != exp.b || got.a != exp.a)
				{
					char buf[160];
					sprintf(buf, "%s: pixel %d is %d,%d,%d,%d, wanted %d,%d,%d,%d", where.c_str(), i,
						got.r, got.g, got.b, got.a, exp.r, exp.g, exp.b, exp.a);
					detail = buf;
					return false;
				}
			}
		}
	}
	detail = toString(caseCount) + " formats x 2 loaders";
	return true;
}

//Packed data (proton's RTPACK, what the .rttex and .rtfont files are and what any loaded file may claim to be),
//checked in memory so it needs no files.  A good one has to come back byte for byte; one whose header doesn't
//fit the data it sits on has to be turned down by the loader, not read.
static bool CheckPackedDecode(string &detail)
{
	string original;
	for (int i = 0; i < 5000; i++) original += char('a' + (i * 7 + i / 13) % 26);

	unsigned int packedSize = 0;
	uint8 *pPacked = CompressMemoryToRTPack((uint8*)original.data(), (unsigned int)original.size(), &packedSize);
	if (!pPacked || packedSize <= sizeof(rtpack_header))
	{
		SAFE_DELETE_ARRAY(pPacked);
		detail = "could not pack the test data";
		return false;
	}
	const vector<uint8> good(pPacked, pPacked + packedSize);
	SAFE_DELETE_ARRAY(pPacked);

	rtpack_header goodHeader;
	memcpy(&goodHeader, &good[0], sizeof(rtpack_header));

	enum eExpect { EXPECT_ALL, EXPECT_REFUSED, EXPECT_PADDED, EXPECT_START, EXPECT_REFUSED_OR_SIZE };
	struct PackedTestCase
	{
		const char *pName;
		unsigned int compressedSize, decompressedSize; //what the header says
		unsigned int memSize;                          //how much data there really is
		bool bDamageData;
		eExpect expect;
	};

	const unsigned int goodSize = (unsigned int)good.size();
	const PackedTestCase cases[] =
	{
		{ "good", goodHeader.compressedSize, goodHeader.decompressedSize, goodSize, false, EXPECT_ALL },
		{ "header_cut", goodHeader.compressedSize, goodHeader.decompressedSize, (unsigned int)sizeof(rtpack_header) - 1, false, EXPECT_REFUSED },
		{ "data_cut", goodHeader.compressedSize, goodHeader.decompressedSize, goodSize - 10, false, EXPECT_REFUSED },
		{ "compressed_size_past_end", goodHeader.compressedSize + 1, goodHeader.decompressedSize, goodSize, false, EXPECT_REFUSED },
		{ "compressed_size_huge", 0xffffffffu, goodHeader.decompressedSize, goodSize, false, EXPECT_REFUSED },
		{ "size_max", goodHeader.compressedSize, 0xffffffffu, goodSize, false, EXPECT_REFUSED },
		{ "size_near_max", goodHeader.compressedSize, 0xfffffffeu, goodSize, false, EXPECT_REFUSED },
		{ "size_impossible", goodHeader.compressedSize, 500u * 1024u * 1024u, goodSize, false, EXPECT_REFUSED },
		{ "size_bigger", goodHeader.compressedSize, goodHeader.decompressedSize + 100, goodSize, false, EXPECT_PADDED },
		{ "size_smaller", goodHeader.compressedSize, 100, goodSize, false, EXPECT_START },
		{ "data_damaged", goodHeader.compressedSize, goodHeader.decompressedSize, goodSize, true, EXPECT_REFUSED_OR_SIZE },
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const PackedTestCase &tc = cases[i];

		//the loader only gets memSize bytes to look at: anything it reads past them is not ours
		vector<uint8> data(good.begin(), good.begin() + tc.memSize);
		if (tc.memSize >= sizeof(rtpack_header))
		{
			rtpack_header header = goodHeader;
			header.compressedSize = tc.compressedSize;
			header.decompressedSize = tc.decompressedSize;
			memcpy(&data[0], &header, sizeof(rtpack_header));
		}
		if (tc.bDamageData)
		{
			for (size_t b = sizeof(rtpack_header) + 20; b < sizeof(rtpack_header) + 40 && b < data.size(); b++) data[b] ^= 0x5a;
		}

		unsigned int sizeOut = 12345;
		uint8 *pOut = DecompressRTPackToMemory(&data[0], (unsigned int)data.size(), &sizeOut);
		bool bOK = false;

		switch (tc.expect)
		{
		case EXPECT_ALL:
			bOK = pOut && sizeOut == original.size() && memcmp(pOut, original.data(), original.size()) == 0;
			break;
		case EXPECT_REFUSED:
			bOK = !pOut && sizeOut == 0;
			break;
		case EXPECT_PADDED:
			//said to be longer than it is: the real data, then zeros
			bOK = pOut && sizeOut == tc.decompressedSize && memcmp(pOut, original.data(), original.size()) == 0;
			for (unsigned int b = (unsigned int)original.size(); bOK && b < sizeOut; b++) bOK = (pOut[b] == 0);
			break;
		case EXPECT_START:
			//said to be shorter than it is: the start of it, or nothing
			bOK = !pOut || (sizeOut == tc.decompressedSize && memcmp(pOut, original.data(), sizeOut) == 0);
			break;
		case EXPECT_REFUSED_OR_SIZE:
			//scrambled data: usually turned down, but what matters is that it does nothing wild
			bOK = pOut ? (sizeOut == tc.decompressedSize) : (sizeOut == 0);
			break;
		}

		SAFE_DELETE_ARRAY(pOut);

		if (!bOK)
		{
			detail = string("case ") + tc.pName + " failed";
			return false;
		}
	}

	detail = toString((int)(sizeof(cases) / sizeof(cases[0]))) + " cases";
	return true;
}

//Ends the run.  On the web the files only exist in MEMFS, so they are POSTed back to whoever served
//the page (script\TestHTML5.ps1 runs a tiny local server that accepts them); the results file goes
//last and is the driver's "finished" signal.  The page stays up there, the driver closes the browser.
static void EndRun()
{
#ifdef PLATFORM_HTML5
	//careful: EM_ASM is a macro, so a comma outside parentheses (in [] or {} too) splits its arguments
	EM_ASM({
		var dir = UTF8ToString($0);
		var names = new Array("autotest_mainmenu.png", "autotest_newgame.png", "autotest_results.txt");
		var chain = Promise.resolve();
		names.forEach(function(n) {
			chain = chain.then(function() {
				var data;
				try { data = FS.readFile(dir + n); } catch (e) { return; }
				return fetch("autotest_upload?name=" + encodeURIComponent(n), ({ method: "POST", body: data }))
					.catch(function(e) { console.log("autotest upload failed: " + e); });
			});
		});
	}, s_outDir.c_str());
#else
	GetApp()->OnExitApp(NULL);
#endif
}

//not GetTick() alone: that can be the game's clock, which jumps when a save game with hours of play in it is loaded
static unsigned int TestTick() { return GetTick(TIMER_SYSTEM); }

static void SetStep(eAutoTestStep step)
{
	s_step = step;
	s_stepStartMS = TestTick();
	s_condMetMS = 0;
	s_bStepEntryDone = false;
}

static Entity * GetGUIRoot()
{
	return GetEntityRoot()->GetEntityByName("GUI");
}

static Entity * FindMenu(const string &name)
{
	return GetEntityRoot()->GetEntityByName(name);
}

static bool MainMenuIsReady()
{
	Entity *pMenu = FindMenu("MainMenu");
	if (!pMenu) return false;
	return pMenu->GetEntityByName("New") != NULL;
}

static void FireButton(Entity *pButton)
{
	VariantList v(CL_Vec2f(0, 0), pButton);
	pButton->GetFunction("OnButtonSelected")->sig_function(&v);
}

//returns "" if not found
static string GetInstallMenuTitleText()
{
	Entity *pMenu = FindMenu("DMODInstall");
	if (!pMenu) return "";
	Entity *pLabel = pMenu->GetEntityByName("title_label");
	if (!pLabel) return "";
	EntityComponent *pText = pLabel->GetComponentByName("TextRender");
	if (!pText) return "";
	return pText->GetVar("text")->GetString();
}

static int GetFileSizeBytes(const string &fName)
{
	FILE *fp = fopen(fName.c_str(), "rb");
	if (!fp) return 0;
	fseek(fp, 0, SEEK_END);
	int size = (int)ftell(fp);
	fclose(fp);
	return size;
}

//returns the first dir in the dmod root that isn't in our baseline snapshot and looks like a
//finished DMOD install (has dmod.diz), or "" if none yet
static string FindNewDmodDir()
{
	vector<string> dirs = GetDirectoriesAtPath(GetDMODRootPath());
	for (unsigned int i = 0; i < dirs.size(); i++)
	{
		bool bInBaseline = false;
		for (unsigned int j = 0; j < s_baselineDmodDirs.size(); j++)
		{
			if (dirs[i] == s_baselineDmodDirs[j]) { bInBaseline = true; break; }
		}
		if (bInBaseline) continue;

		bool bAlreadyRecorded = false;
		for (unsigned int j = 0; j < s_installedDmodDirs.size(); j++)
		{
			if (dirs[i] == s_installedDmodDirs[j]) { bAlreadyRecorded = true; break; }
		}
		if (bAlreadyRecorded) continue;

		if (FileExists(GetDMODRootPath() + dirs[i] + "/dmod.diz"))
		{
			return dirs[i];
		}
	}
	return "";
}

//kill any menus we might be stuck in and get back to a fresh main menu, then continue at afterStep
static void StartRecovery(eAutoTestStep afterStep)
{
	s_afterRecoverStep = afterStep;

	if (GetDinkGameState() == DINK_GAME_STATE_PLAYING && FindMenu("GameMenu"))
	{
		DinkQuitGame(); //also recreates the right menu itself
		SetStep(STEP_RECOVER);
		return;
	}

	const char *menusToKill[] = { "DMODInstall", "BrowseMenu", "DMODMenu", "MainMenu" };
	bool bKilledSomething = false;
	for (unsigned int i = 0; i < sizeof(menusToKill) / sizeof(menusToKill[0]); i++)
	{
		Entity *pMenu = FindMenu(menusToKill[i]);
		if (pMenu)
		{
			pMenu->SetName(string(menusToKill[i]) + "Delete");
			GetMessageManager()->CallEntityFunction(pMenu, 1, "OnDelete", NULL);
			bKilledSomething = true;
		}
	}

	(void)bKilledSomething;
	SetStep(STEP_RECOVER);
}

static void OnDinkCDebug(const char *pText)
{
	if (!pText) return;
	string line = pText;
	size_t prefixLen = strlen(DINKC_LINE_PREFIX);
	if (line.compare(0, prefixLen, DINKC_LINE_PREFIX) != 0) return;
	s_dinkcLines.push_back(line.substr(prefixLen));
}

//true if the script printed "<verdict> <check>", followed by the end of the line or a space
static bool DinkCLineSeen(const string &verdict, const string &check)
{
	string want = verdict + " " + check;
	for (unsigned int i = 0; i < s_dinkcLines.size(); i++)
	{
		const string &line = s_dinkcLines[i];
		if (line.compare(0, want.size(), want) == 0 && (line.size() == want.size() || line[want.size()] == ' '))
		{
			return true;
		}
	}
	return false;
}

static bool WriteTextFile(const string &fileName, const char *pText)
{
	FILE *fp = fopen(fileName.c_str(), "wb");
	if (!fp) return false;
	size_t len = strlen(pText);
	bool bOK = fwrite(pText, 1, len, fp) == len;
	if (fclose(fp) != 0) bOK = false;
	return bOK;
}

static bool FileStartsWith(const string &fileName, const char *pText)
{
	FILE *fp = fopen(fileName.c_str(), "rb");
	if (!fp) return false;
	size_t len = strlen(pText);
	string data(len, '\0');
	size_t got = fread(&data[0], 1, len, fp);
	fclose(fp);
	return got == len && data == pText;
}

//------------------------------------------------------------------------------------------------------------
//Files a DMOD ships, with contents that don't hold what they say they do.  Each loader gets exactly the bytes
//of the file and has to either load it or turn it down; reading or writing past either end is the bug these
//guard against.  (proton's tests/image_safety.cpp and tests/dmod_files.cpp go further, with guard pages.)

static vector<uint8> MakeImageTestBMP(int width, int height, int bitCount, uint32 compression, uint32 colorsUsed,
	int paletteEntries, const vector<uint8> &pixels)
{
	const int pixelOffset = 54 + paletteEntries * 4;
	vector<uint8> v(pixelOffset, 0);
	v[0] = 'B'; v[1] = 'M';
	PutLE32(v, 10, (uint32)pixelOffset);
	PutLE32(v, 14, 40);
	PutLE32(v, 18, (uint32)width);
	PutLE32(v, 22, (uint32)height);
	PutLE16(v, 26, 1);
	PutLE16(v, 28, uint16(bitCount));
	PutLE32(v, 30, compression);
	PutLE32(v, 46, colorsUsed);
	for (int i = 0; i < paletteEntries; i++) PutLE32(v, 54 + i * 4, 0x00010101u * uint32(i & 255));
	v.insert(v.end(), pixels.begin(), pixels.end());
	PutLE32(v, 2, (uint32)v.size());
	return v;
}

static vector<uint8> MakeImageTestRTTEX(int width, int height, int dataSize, int bytesInFile)
{
	rttex_header header;
	memset(&header, 0, sizeof(header));
	memcpy(header.rtFileHeader.fileTypeID, C_RTFILE_TEXTURE_HEADER, 6);
	header.width = header.originalWidth = width;
	header.height = header.originalHeight = height;
	header.format = 0x1401; //GL_UNSIGNED_BYTE
	header.bUsesAlpha = 1;
	header.mipmapCount = 1;

	rttex_mip_header mip;
	memset(&mip, 0, sizeof(mip));
	mip.width = width;
	mip.height = height;
	mip.dataSize = dataSize;

	vector<uint8> v(sizeof(header) + sizeof(mip) + bytesInFile, 0x55);
	memcpy(&v[0], &header, sizeof(header));
	memcpy(&v[sizeof(header)], &mip, sizeof(mip));
	return v;
}

static bool CheckImageFiles(string &detail)
{
	struct ImageTestCase
	{
		string name;
		vector<uint8> file;
		bool bShouldLoad;
	};
	vector<ImageTestCase> cases;

	#define ADD_IMAGE_CASE(caseName, fileData, shouldLoad) { ImageTestCase tc; tc.name = caseName; tc.file = fileData; tc.bShouldLoad = shouldLoad; cases.push_back(tc); }

	{
		//the color count is not the size of the palette
		const uint8 pixels[] = { 1,2,0,0, 3,4,0,0 };
		ADD_IMAGE_CASE("bmp_palette_count", MakeImageTestBMP(2, 2, 8, 0, 100000, 256, vector<uint8>(pixels, pixels + 8)), true);

		//rows missing at the end: a few old DMODs have such files and they have always loaded
		ADD_IMAGE_CASE("bmp8_cut_short", MakeImageTestBMP(64, 64, 8, 0, 0, 256, vector<uint8>(10, 0x33)), true);
		ADD_IMAGE_CASE("bmp24_cut_short", MakeImageTestBMP(64, 64, 24, 0, 0, 0, vector<uint8>(10, 0x33)), true);
		ADD_IMAGE_CASE("bmp32_cut_short_topdown", MakeImageTestBMP(64, -64, 32, 0, 0, 0, vector<uint8>(10, 0x33)), true);

		ADD_IMAGE_CASE("bmp_no_pixels", MakeImageTestBMP(64, 64, 24, 0, 0, 0, vector<uint8>()), false);
		ADD_IMAGE_CASE("bmp_huge", MakeImageTestBMP(0x40000001, 4, 24, 0, 0, 0, vector<uint8>(64, 0)), false);
		ADD_IMAGE_CASE("bmp_negative_width", MakeImageTestBMP(-8, 8, 24, 0, 0, 0, vector<uint8>(64, 0)), false);

		vector<uint8> header = MakeImageTestBMP(2, 2, 24, 0, 0, 0, vector<uint8>(16, 0));
		header.resize(20);
		ADD_IMAGE_CASE("bmp_header_cut", header, false);

		//compressed data that goes on past the picture: more rows, longer runs, and no end marker
		vector<uint8> rle;
		for (int i = 0; i < 300; i++) { rle.push_back(0); rle.push_back(0); } //300 "next row" codes for a 2 row image
		for (int i = 0; i < 40; i++) { rle.push_back(255); rle.push_back(7); } //runs of 255 pixels
		rle.push_back(0); rle.push_back(200); //"200 pixels follow", and they don't
		for (int i = 0; i < 9; i++) rle.push_back(5);
		ADD_IMAGE_CASE("bmp_rle_past_the_picture", MakeImageTestBMP(2, 2, 8, 1, 0, 256, rle), true);

		ADD_IMAGE_CASE("rttex_data_past_the_file", MakeImageTestRTTEX(4, 4, 0x100000, 64), false);
		ADD_IMAGE_CASE("rttex_data_bigger_than_image", MakeImageTestRTTEX(4, 4, 4096, 4096), true);
		ADD_IMAGE_CASE("rttex_negative_data", MakeImageTestRTTEX(4, 4, -1, 64), false);
		ADD_IMAGE_CASE("rttex_huge", MakeImageTestRTTEX(65536, 65536, 64, 64), false);

#ifdef RT_JPG_SUPPORT
		const uint8 jpg[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0xFF, 0xFF, 'J', 'F', 'I', 'F', 0, 1, 1 }; //a marker longer than the file
		ADD_IMAGE_CASE("jpg_marker_past_the_file", vector<uint8>(jpg, jpg + sizeof(jpg)), false);
#endif

#ifdef RT_PNG_SUPPORT
		const uint8 png[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0, 16 }; //stops inside its header
		ADD_IMAGE_CASE("png_cut_short", vector<uint8>(png, png + sizeof(png)), false);
#endif
	}

	#undef ADD_IMAGE_CASE

	int loads = 0;
	for (size_t i = 0; i < cases.size(); i++)
	{
		for (int checker = 0; checker < 2; checker++)
		{
			//a heap block of exactly the file's size, so tools that watch the heap see a read past it
			uint8 *pFile = new uint8[cases[i].file.size()];
			memcpy(pFile, &cases[i].file[0], cases[i].file.size());

			SoftSurface s;
			const bool bLoaded = s.LoadFileFromMemory(pFile, SoftSurface::COLOR_KEY_NONE, (int)cases[i].file.size(), false, checker == 1)
				&& s.GetPixelData() != NULL;
			delete [] pFile;
			loads++;

			if (bLoaded != cases[i].bShouldLoad)
			{
				detail = cases[i].name + (checker ? " (checkerboard loader)" : " (plain loader)")
					+ (bLoaded ? ": loaded, should have been refused" : ": refused, should have loaded");
				return false;
			}

			if (bLoaded && cases[i].name.find("cut_short") != string::npos && (s.GetWidth() != 64 || s.GetHeight() != 64))
			{
				detail = cases[i].name + ": loaded at the wrong size";
				return false;
			}
		}
	}

	detail = toString(loads) + " loads of " + toString((int)cases.size()) + " files";
	return true;
}

//Script text: the .d decoder and the two helpers every line of a script and of dink.ini goes through.
//Each writes into a buffer that is followed by guard bytes, which have to be untouched afterwards.
static bool CheckScriptText(string &detail)
{
	struct Guarded
	{
		vector<char> mem;
		int size;
		Guarded(int bufferSize) : mem(bufferSize + 64, 0x5A), size(bufferSize) { mem[0] = 0; }
		char * Get() { return &mem[0]; }
		bool Intact() const { for (size_t i = size; i < mem.size(); i++) if (mem[i] != 0x5A) return false; return true; }
	};

	//a .d file: byte 0x80 stands for the pair ('h', 'i')
	{
		uint8 packed[] = { 0x81, 'h', 'i', 0x80, ' ', 0x80, '\r', 0 };
		Guarded out(64);
		dink_decompress(packed, (int)sizeof(packed), out.Get(), out.size);
		if (strcmp(out.Get(), "hi hi\n") != 0) { detail = "plain .d file decoded as \"" + string(out.Get()) + "\""; return false; }
	}

	//a pair that holds itself never stops producing text
	{
		uint8 packed[] = { 0x81, 'A', 0x80, 0x80, 0 };
		Guarded out(100);
		dink_decompress(packed, (int)sizeof(packed), out.Get(), out.size);
		if (!out.Intact() || strlen(out.Get()) != 99) { detail = "endless .d file wasn't stopped at the buffer's end"; return false; }
	}

	//pairs of pairs, as deep as they go: the decoder's stack must not overflow
	{
		vector<uint8> packed;
		packed.push_back(0xFF); //127 pairs
		for (int i = 0; i < 127; i++) { packed.push_back(uint8(0x80 + (i + 1) % 127)); packed.push_back(uint8(0x80 + (i + 1) % 127)); }
		packed.push_back(0x80);
		packed.push_back(0);
		Guarded out(5000);
		dink_decompress(&packed[0], (int)packed.size(), out.Get(), out.size);
		if (!out.Intact()) { detail = "deep .d file wrote past the buffer"; return false; }
	}

	//a file that ends inside its pair table, and one that never has an ending 0
	{
		uint8 cut[] = { 0xFF, 'a', 'b', 'c' };
		Guarded out(64);
		dink_decompress(cut, (int)sizeof(cut), out.Get(), out.size);
		if (!out.Intact()) { detail = ".d file cut in its table wrote past the buffer"; return false; }

		vector<uint8> plain(500, 'x');
		Guarded out2(100);
		decompress_nocomp(&plain[0], (int)plain.size(), out2.Get(), out2.size);
		if (!out2.Intact() || strlen(out2.Get()) != 99) { detail = "long .c file wasn't cut to the buffer"; return false; }
	}

	//splitting a line into words
	{
		Guarded word(100);
		separate_string("say_stop(\"Hello there\", 1);", 1, '(', word.Get(), word.size);
		if (strcmp(word.Get(), "say_stop") != 0) { detail = "separate_string gave \"" + string(word.Get()) + "\""; return false; }

		separate_string("load_sequence_now graphics\\dink\\walk\\ds-w1- 71 43 38 72 -14 -9 14 9", 3, ' ', word.Get(), word.size);
		if (strcmp(word.Get(), "71") != 0) { detail = "separate_string word 3 is \"" + string(word.Get()) + "\""; return false; }

		const string longWord(700, 'w');
		separate_string(("a b " + longWord + " d").c_str(), 3, ' ', word.Get(), word.size);
		if (!word.Intact() || strlen(word.Get()) != 99) { detail = "a 700 character word wasn't cut to the buffer"; return false; }
	}

	//putting values into text
	{
		Guarded line(40);
		strcpy(line.Get(), "Gold: &gold and &GOLD");
		replace("&gold", "12345", line.Get(), line.size);
		if (strcmp(line.Get(), "Gold: 12345 and 12345") != 0) { detail = "replace gave \"" + string(line.Get()) + "\""; return false; }

		strcpy(line.Get(), "&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a&a");
		replace("&a", "1234567890", line.Get(), line.size);
		if (!line.Intact() || strlen(line.Get()) >= 40) { detail = "replace made the text longer than its buffer"; return false; }

		//a value that holds the name it replaces: it has to stop
		strcpy(line.Get(), "x &a x");
		replace("&a", "&a", line.Get(), line.size);
		replace("&a", "<&a>", line.Get(), line.size);
		if (!line.Intact()) { detail = "replace with its own name wrote past the buffer"; return false; }

		const string longLine(600, 'q');
		Guarded big(700);
		strcpy(big.Get(), (longLine + "\n").c_str());
		replace("\n", "", big.Get(), big.size);
		if (strlen(big.Get()) != 600) { detail = "replace on a 600 character line"; return false; }
	}

	detail = "decoder, separate_string, replace";
	return true;
}

//dir.ff, the sprite pack format: an index of names and offsets in front of the files.  Each of these has an
//index that doesn't match the file; the reader has to give nothing back for the entries that can't be right.
static bool CheckDirFF(string &detail)
{
	const string caseDir = s_outDir + "dirff/";
	CreateDirectoryRecursively(GetSavePath(), "autotest/dirff");

	struct FFTestEntry { int offset; const char *pName; };

	struct FFTestCase
	{
		const char *pCaseName;
		int count;              //what the file says, -1000 = the real count
		FFTestEntry entries[4]; //offset -1 = where the data really is, -2 = the real end of the file
		int entryCount;
		bool bNoNameEnd;        //the first name has no ending 0
		bool bShouldLoad;
	};

	const FFTestCase cases[] =
	{
		{ "good", -1000, { { -1, "a.bmp" }, { -2, "" } }, 2, false, true },
		{ "count_huge", 0x7fffffff, { { -1, "a.bmp" }, { -2, "" } }, 2, false, true },
		{ "count_negative", -5, { { -1, "a.bmp" }, { -2, "" } }, 2, false, true },
		{ "end_before_start", -1000, { { -1, "a.bmp" }, { 3, "" } }, 2, false, false },
		{ "end_past_the_file", -1000, { { -1, "a.bmp" }, { 0x7ffffff0, "" } }, 2, false, false },
		{ "start_negative", -1000, { { -50, "a.bmp" }, { -2, "" } }, 2, false, false },
		{ "no_end_entry", -1000, { { -1, "a.bmp" } }, 1, false, false },
		{ "name_without_end", -1000, { { -1, "a.bmpXXXXXXXX" }, { -2, "" } }, 2, true, false },
	};

	const char *pPayload = "these are the bytes of a.bmp";
	const int payloadSize = (int)strlen(pPayload);

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const FFTestCase &tc = cases[i];
		const int dataStart = 4 + tc.entryCount * 17;

		vector<uint8> file(dataStart, 0);
		PutLE32(file, 0, tc.count == -1000 ? (uint32)tc.entryCount : (uint32)tc.count);
		for (int e = 0; e < tc.entryCount; e++)
		{
			int offset = tc.entries[e].offset;
			if (offset == -1) offset = dataStart;
			if (offset == -2) offset = dataStart + payloadSize;
			PutLE32(file, 4 + e * 17, (uint32)offset);
			strncpy((char*)&file[8 + e * 17], tc.entries[e].pName, 13);
		}
		file.insert(file.end(), pPayload, pPayload + payloadSize);

		FILE *fp = fopen((caseDir + "dir.ff").c_str(), "wb");
		if (!fp) { detail = "can't write " + caseDir + "dir.ff"; return false; }
		fwrite(&file[0], 1, file.size(), fp);
		fclose(fp);

		{
			FFReader reader;
			reader.Init("", caseDir, "", false);
			int size = 0;
			uint8 *pData = reader.LoadFileIntoMemory("a.bmp", &size, "a.bmp");
			const bool bLoaded = pData != NULL;
			const bool bRight = bLoaded && size == payloadSize && memcmp(pData, pPayload, payloadSize) == 0;
			SAFE_DELETE_ARRAY(pData);

			if (bLoaded != tc.bShouldLoad || (bLoaded && !bRight))
			{
				detail = string(tc.pCaseName) + (bLoaded ? (bRight ? ": loaded, should have been refused" : ": loaded the wrong bytes") : ": refused, should have loaded");
				return false;
			}
		} //the reader closes its file here, before the file is removed

		RemoveFile(caseDir + "dir.ff", false);
	}

	detail = toString((int)(sizeof(cases) / sizeof(cases[0]))) + " index files";
	return true;
}

//A file that ends too early must be turned down before anything of it is loaded: the game used to load the first
//part, go on without the rest and crash.
static bool CutOffStatesAreRefused(const string &fileName, const string &cutFileName, string &detail)
{
	vector<char> data;
	if (FILE *fp = fopen(fileName.c_str(), "rb"))
	{
		data.resize(GetFileSizeBytes(fileName));
		if (data.empty() || fread(&data[0], data.size(), 1, fp) != 1) data.clear();
		fclose(fp);
	}
	if (data.empty()) { detail = "couldn't read the state file back"; return false; }

	const size_t sizes[] = { 3, 20, data.size()/10, data.size()/2, data.size() - 3000, data.size() - 4, data.size() - 1 };
	for (size_t i = 0; i < sizeof(sizes)/sizeof(sizes[0]); i++)
	{
		FILE *fp = fopen(cutFileName.c_str(), "wb");
		if (!fp) { detail = "couldn't write the cut off state"; return false; }
		fwrite(&data[0], sizes[i], 1, fp);
		fclose(fp);
		if (LoadState(cutFileName, true))
		{
			detail = "a state file cut off after " + toString((int)sizes[i]) + " of " + toString((int)data.size()) + " bytes wasn't refused";
			return false;
		}
	}
	return true;
}

//A state file (what quick save, auto save and "Continue" use) can come with a DMOD, so loading one checks and
//tidies what it read.  This is the guard against that changing a game that was fine: the tidying must leave the
//running game exactly as it is, and the game must load a state it just wrote with the player's data (variables,
//items, stats) byte for byte what it was.  The rest of a state isn't compared: a load renumbers the pictures.
//Then the other direction: a state file with numbers and text no game would write has to load into a game the
//tidying finds nothing left to fix in.  The good state goes back in afterwards.
static bool CheckStateRoundTrip(string &detail)
{
	const string fileName = s_outDir + "autotest_state.dat";
	const string badFileName = s_outDir + "autotest_state_bad.dat";
	const string cutFileName = s_outDir + "autotest_state_cut.dat";
	RemoveFile(fileName, false);
	RemoveFile(badFileName, false);

	const int changedBytes = CountBytesSanitizeLoadedStateChanges();

	vector<uint8> playerBefore(sizeof(g_dglos.g_playerInfo));
	memcpy(&playerBefore[0], &g_dglos.g_playerInfo, playerBefore.size());

	bool bOK = false;

	if (changedBytes != 0) detail = "checking a running game's state changed " + toString(changedBytes) + " bytes of it";
	else if (!SaveState(fileName, false)) detail = "couldn't save the state";
	else if (!LoadState(fileName, true)) detail = "the game turned down the header of its own state file";
	else if (!LoadState(fileName, false)) detail = "the game turned down its own state file";
	else if (memcmp(&playerBefore[0], &g_dglos.g_playerInfo, playerBefore.size()) != 0) detail = "the player's data changed in a save and load";
	else if (!SaveState(fileName, false)) detail = "couldn't save the state again after loading it";
	else if (!CutOffStatesAreRefused(fileName, cutFileName, detail)) {} //detail says why
	else if (!SaveStateWithBadValues(badFileName)) detail = "couldn't write the state with bad values";
	else if (CountBytesSanitizeLoadedStateChanges() != 0) detail = "writing the state with bad values changed the running game";
	else
	{
		LoadState(badFileName, false); //it may be turned down or loaded, either is fine
		const int leftToFix = CountBytesSanitizeLoadedStateChanges();
		const bool bGoodOneLoaded = LoadState(fileName, false);

		if (leftToFix != 0) detail = "a state with bad values loaded with " + toString(leftToFix) + " bytes of it still wrong";
		else if (!bGoodOneLoaded) detail = "the good state didn't load after the one with bad values";
		else if (memcmp(&playerBefore[0], &g_dglos.g_playerInfo, playerBefore.size()) != 0) detail = "the player's data changed after loading the good state again";
		else
		{
			detail = toString(GetFileSizeBytes(fileName)) + " byte state saved and loaded, one with bad values loaded clean";
			bOK = true;
		}
	}

	RemoveFile(fileName, false);
	RemoveFile(badFileName, false);
	RemoveFile(cutFileName, false);
	return bOK;
}

//a menu shows its tip the first time it's opened (a fresh install), a player clicks it away
static void DismissQuickTip()
{
	Entity *pTip = GetEntityRoot()->GetEntityByName("QuickTipMenu");
	Entity *pButton = pTip ? pTip->GetEntityByName("continue") : NULL;
	if (!pButton) return;
	VariantList vList(CL_Vec2f(0, 0), pButton);
	pButton->GetFunction("OnButtonSelected")->sig_function(&vList);
	pTip->SetName("QuickTipMenuDelete");
}

//WASD_KEYS: a key press, through the signal every platform's keyboard ends up in.  Returns if it pressed that direction, and lets go of it again.
static bool RawKeyMovesDink(uint32 key, int input)
{
	g_dglo.m_dirInput[input] = false;
	g_dglo.m_dirInputFinished[input] = false;
	VariantList down(key, uint32(1)), up(key, uint32(0));
	GetBaseApp()->m_sig_raw_keyboard(&down);
	const bool bPressed = g_dglo.m_dirInput[input];
	GetBaseApp()->m_sig_raw_keyboard(&up);
	if (bPressed && g_dglo.m_dirInput[input] && !g_dglo.m_dirInputFinished[input]) return false; //stuck
	return bPressed;
}

//empty if the arrow keys work and WASD does (or doesn't, as it should)
static string CheckWASDKeys(bool bShouldWork)
{
	const uint32 arrows[4] = { VIRTUAL_KEY_DIR_UP, VIRTUAL_KEY_DIR_LEFT, VIRTUAL_KEY_DIR_DOWN, VIRTUAL_KEY_DIR_RIGHT };
	const int inputs[4] = { DINK_INPUT_UP, DINK_INPUT_LEFT, DINK_INPUT_DOWN, DINK_INPUT_RIGHT };
	const char *letters = "WASD";
	for (int i = 0; i < 4; i++)
	{
		if (!RawKeyMovesDink(arrows[i], inputs[i])) return "arrow key " + toString(i) + " did nothing (" + (GetBaseApp()->GetGameTickPause() ? "clock stopped, " : "") + "game mode " + toString((int)GetDinkGameMode()) + ", " + toString((int)GetDinkSubGameMode()) + (GetEntityRoot()->GetEntityByName("Controls") ? ")" : ", no controls)");
		if (RawKeyMovesDink(letters[i], inputs[i]) != bShouldWork) return string(1, letters[i]) + (bShouldWork ? " did nothing" : " moved Dink");
	}
	return "";
}

//writes the throwaway DMOD (dmod.diz + story/start.c) the DinkC test plays
static bool WriteDinkCTestDMOD(string &errorOut)
{
	string dmodDir = GetDMODRootPath() + AUTOTEST_DINKC_DMOD_DIR;
	CreateDirectoryRecursively(GetDMODRootPath(), string(AUTOTEST_DINKC_DMOD_DIR) + "/story");

	//the version as DinkC's get_client_version should report it: the digits of "V2.09" are 209
	string clientVersion;
	for (char c : GetApp()->GetVersionString())
	{
		if (c >= '0' && c <= '9') clientVersion += c;
	}
	string script = AUTOTEST_DINKC_START_C;
	StringReplace(AUTOTEST_DINKC_VERSION_TOKEN, clientVersion, script);

	if (!WriteTextFile(dmodDir + "/dmod.diz", AUTOTEST_DINKC_DIZ)
		|| !WriteTextFile(dmodDir + "/story/start.c", script.c_str())
		|| !WriteTextFile(dmodDir + "/story/endless1.c", AUTOTEST_DINKC_ENDLESS1_C)
		|| !WriteTextFile(dmodDir + "/story/endless2.c", AUTOTEST_DINKC_ENDLESS2_C)
		|| !WriteTextFile(dmodDir + "/story/key-83.c", "void main( void )\r\n{\r\n  debug(\"DINKC_TEST: key S\");\r\n  kill_this_task();\r\n}\r\n")) //for WASD_KEYS
	{
		errorOut = "couldn't write the test DMOD to " + dmodDir;
		return false;
	}
	return true;
}

//scores what the script printed and records the DINKC_SCRIPTS result, once
static void FinishDinkCTest(const string &abortReason)
{
	if (s_bDinkCRecorded) return;
	s_bDinkCRecorded = true;

	const int checkCount = (int)(sizeof(AUTOTEST_DINKC_CHECKS) / sizeof(AUTOTEST_DINKC_CHECKS[0]));
	int passed = 0;
	string problems;

	for (int i = 0; i < checkCount; i++)
	{
		string check = AUTOTEST_DINKC_CHECKS[i];
		const char *pVerdict = "MISSING";
		if (DinkCLineSeen("FAIL", check)) pVerdict = "FAIL";
		else if (DinkCLineSeen("PASS", check)) { pVerdict = "PASS"; passed++; }

		AppendToResults("DINKC_CHECK: " + check + " " + pVerdict);
		if (string(pVerdict) != "PASS") problems += check + " " + ToLowerCaseString(pVerdict) + "; ";
	}

	//any FAIL line fails the run, even for a name that isn't in the list; copy them out for detail
	bool bDone = false;
	bool bFailLines = false;
	for (unsigned int i = 0; i < s_dinkcLines.size(); i++)
	{
		if (s_dinkcLines[i] == "done") bDone = true;
		if (s_dinkcLines[i].compare(0, 5, "FAIL ") == 0)
		{
			bFailLines = true;
			AppendToResults("DINKC_LINE: " + s_dinkcLines[i]);
		}
	}

	if (!bDone) problems += "script never reached its end; ";
	if (!abortReason.empty()) problems += abortReason + "; ";

	bool bOK = problems.empty() && !bFailLines;
	string detail = toString(passed) + "/" + toString(checkCount) + " checks passed";
	if (!problems.empty()) detail += ", " + problems.substr(0, problems.size() - 2);
	RecordTestResult(TEST_DINKC, bOK, detail);
}

static void DoCleanup()
{
	bool bCleanupOK = true;
	string detail;

	FinishDinkCTest("test never ran"); //no-op if it already recorded a result
	g_pDinkCDebugHook = NULL;
	InitDinkPaths(GetBaseAppPath(), "dink", ""); //back to the base game, the test DMOD is about to go

	int removedCount = 0;
	for (unsigned int i = 0; i < s_installedDmodDirs.size(); i++)
	{
		if (s_installedDmodDirs[i] == s_keptDmodDir) continue;
		string path = GetDMODRootPath() + s_installedDmodDirs[i];
		if (!RemoveInstalledDMOD(GetDMODRootPath(), path, GetBaseAppPath()))
		{
			bCleanupOK = false;
			detail += "couldn't delete " + path + " ";
		}
		else removedCount++;
	}

	RemoveFile(GetDMODRootPath() + "temp.dmod", false);

	if (s_bRenamedStateDat)
	{
		rename((GetSavePath() + "state.dat.autotest_bak").c_str(), (GetSavePath() + "state.dat").c_str());
	}

	WriteLastPathSaved(s_savedLastPath);

	//anything the test games left here is ours; the player's own file (if any) comes back from its backup
	string continueFile = GetSavePath() + "dink/continue_state.dat";
	if (FileExists(continueFile) && (s_bRenamedContinueState || !s_bContinueStateExistedAtStart))
	{
		RemoveFile(continueFile, false);
	}
	if (s_bRenamedContinueState)
	{
		rename((continueFile + ".autotest_bak").c_str(), continueFile.c_str());
	}

	if (detail.empty())
	{
		detail = toString(removedCount) + " test dmod(s) removed";
		if (!s_keptDmodDir.empty()) detail += ", kept " + s_keptDmodDir;
	}
	RecordTestResult(TEST_CLEANUP, bCleanupOK, detail);
}

void AutoTesterInit()
{
	s_bActive = true;
	s_testStartMS = TestTick();

	const vector<string> parms = GetBaseApp()->GetCommandLineParms();
	for (size_t i = 0; i < parms.size(); i++)
	{
		if (ToLowerCaseString(parms[i]) == "-keepdmod") s_bKeepDmod = true;
		if (ToLowerCaseString(parms[i]) == "-playdmod" && i + 1 < parms.size()) s_playDmodDir = parms[i + 1];
	}

	s_outDir = GetSavePath() + "autotest/";
	CreateDirectoryRecursively(GetSavePath(), "autotest");

	RemoveFile(s_outDir + "autotest_mainmenu.png", false);
	RemoveFile(s_outDir + "autotest_newgame.png", false);
	RemoveFile(s_outDir + "autotest_dmod.png", false);
	RemoveFile(GetResultsFileName(), false);

	AppendToResults("AUTOTEST_VERSION: 13"); //2 added DINKC_SCRIPTS, 3 BMP32_DECODE, 4 renamed it BMP_DECODE (more formats), 5 PACKED_DECODE, 6 IMAGE_FILES, SCRIPT_TEXT, DIR_FF, 7 WARP_ANIMATED, 8 client_version in DINKC_SCRIPTS, 9 AUDIO_PLAYBACK, 10 -keepdmod and -playdmod, 11 WASD_KEYS, 12 sprite_numbers, short_anim and endless_scripts in DINKC_SCRIPTS, 13 FULLSCREEN
	string platform = PlatformIDAsString(GetEmulatedPlatformID());
	if (platform.empty()) platform = "id " + toString((int)GetEmulatedPlatformID()); //proton has no name for html5 etc
	AppendToResults("PLATFORM: " + platform);
	AppendToResults("APP_VERSION: " + GetApp()->GetVersionString());

	if (s_playDmodDir.empty())
	{
		string bmpDetail;
		bool bBmpOK = CheckBMPDecode(bmpDetail);
		RecordTestResult(TEST_BMP, bBmpOK, bmpDetail);

		string packedDetail;
		bool bPackedOK = CheckPackedDecode(packedDetail);
		RecordTestResult(TEST_PACKED, bPackedOK, packedDetail);

		string imageDetail;
		bool bImagesOK = CheckImageFiles(imageDetail);
		RecordTestResult(TEST_IMAGES, bImagesOK, imageDetail);

		string textDetail;
		bool bTextOK = CheckScriptText(textDetail);
		RecordTestResult(TEST_SCRIPT_TEXT, bTextOK, textDetail);

		string ffDetail;
		bool bFFOK = CheckDirFF(ffDetail);
		RecordTestResult(TEST_DIRFF, bFFOK, ffDetail);
	}

	//a run that was killed mid-way can leave the player's files parked under their backup names: put them back first
	const char *parkedFiles[] = { "state.dat", "dink/continue_state.dat" };
	for (int i = 0; i < 2; i++)
	{
		string file = GetSavePath() + parkedFiles[i];
		if (!FileExists(file) && FileExists(file + ".autotest_bak"))
		{
			LogMsg("AUTOTEST: restoring %s left behind by an interrupted run", file.c_str());
			rename((file + ".autotest_bak").c_str(), file.c_str());
		}
	}

	//neutralize the main menu's startup interceptors, non-destructively

	if (FileExists(GetSavePath() + "state.dat"))
	{
		//the "Continue your last session?" popup would block us (and its Cancel deletes the file!)
		RemoveFile(GetSavePath() + "state.dat.autotest_bak", false);
		if (rename((GetSavePath() + "state.dat").c_str(), (GetSavePath() + "state.dat.autotest_bak").c_str()) == 0)
		{
			s_bRenamedStateDat = true;
		}
	}

	s_savedLastPath = ReadLastPathSaved();
	WriteLastPathSaved("");

	bool bIsCommandLineInstall = false;
	if (!GetNextDMODToInstall(bIsCommandLineInstall, false).empty())
	{
		//a stray .dmod (file or parm) would hijack the main menu with an install we didn't script
		AppendToResults("ABORT: a .dmod install is already pending (stray file or command line parm), can't test");
		AppendToResults("SUMMARY: FAIL (0/" + toString(TOTAL_HEADLINE_TESTS) + ")");
		SetStep(STEP_DONE);
		EndRun();
		return;
	}

	//park the player's continue state for the whole run: a game the test plays can write this file (the
	//OS "entering background" path saves it, which happens when the window isn't focused)
	s_bContinueStateExistedAtStart = FileExists(GetSavePath() + "dink/continue_state.dat");
	if (s_bContinueStateExistedAtStart)
	{
		string continueFile = GetSavePath() + "dink/continue_state.dat";
		RemoveFile(continueFile + ".autotest_bak", false);
		if (rename(continueFile.c_str(), (continueFile + ".autotest_bak").c_str()) == 0)
		{
			s_bRenamedContinueState = true;
		}
	}

	//a run that crashed or was killed can leave the DinkC test DMOD behind; remove it first so it is
	//neither part of the baseline nor mistaken for a fresh install
	string staleDinkCDir = GetDMODRootPath() + AUTOTEST_DINKC_DMOD_DIR;
	if (FileStartsWith(staleDinkCDir + "/dmod.diz", AUTOTEST_DINKC_DIZ)) //never touch a real DMOD that happens to share the name
	{
		RemoveInstalledDMOD(GetDMODRootPath(), staleDinkCDir, GetBaseAppPath());
	}

	s_baselineDmodDirs = GetDirectoriesAtPath(GetDMODRootPath());
	s_dinkcLines.clear();
	s_bDinkCRecorded = !s_playDmodDir.empty(); //the short run doesn't do that test
	g_pDinkCDebugHook = OnDinkCDebug;

	LogMsg("AUTOTEST: starting, output dir is %s", s_outDir.c_str());
	SetStep(STEP_WAIT_MAINMENU);
}

void AutoTesterTakePicture(const string &fileName)
{
	s_pendingScreenshotFile = fileName;
}

void AutoTesterOnPostDraw()
{
	if (s_pendingScreenshotFile.empty()) return;

	int width = GetPrimaryGLX();
	int height = GetPrimaryGLY();

#if defined(PLATFORM_IOS) || defined(PLATFORM_ANDROID)
	//the game is landscape only there.  An iPhone held in landscape while the game started once drew it
	//squashed into a portrait shape, and every other check passed
	if (height > width)
	{
		char st[128];
		snprintf(st, sizeof(st), "the picture is portrait, %dx%d", width, height);
		s_screenshotError = st;
		s_pendingScreenshotFile.clear();
		return;
	}
#endif

	SoftSurface s;
	if (!s.Init(width, height, SoftSurface::SURFACE_RGBA))
	{
		s_screenshotError = "low mem creating surface";
		s_pendingScreenshotFile.clear();
		return;
	}

	//read the whole framebuffer ourselves: SoftSurface::BlitFromScreenFixed positions its read with
	//GetScreenSizeY(), which on iOS is smaller than the GL framebuffer, so half the capture came back black
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, s.GetPixelData());

	//framebuffer alpha is undefined, force opaque or the png can render fully transparent
	uint8 *pPixels = s.GetPixelData();
	for (int i = 0; i < width * height; i++)
	{
		pPixels[i * 4 + 3] = 255;
	}

	s.FlipY(); //glReadPixels gives us bottom-up rows, png wants top-down
	s.WritePNGOut(s_pendingScreenshotFile, 6);
	LogMsg("AUTOTEST: wrote %s (%dx%d)", s_pendingScreenshotFile.c_str(), width, height);
	s_pendingScreenshotFile.clear();
}

//shared logic for the three screenshot-ish wait steps that need a dwell after their condition hits
static bool ConditionHeldFor(bool bCondition, unsigned int dwellMS)
{
	if (!bCondition)
	{
		s_condMetMS = 0;
		return false;
	}
	if (s_condMetMS == 0) s_condMetMS = TestTick();
	return TestTick() >= s_condMetMS + dwellMS;
}

static bool StepTimedOut(unsigned int timeoutMS)
{
	return TestTick() >= s_stepStartMS + timeoutMS;
}

//AUDIO_PLAYBACK: plays one file of each kind the game uses (a wav as a sound effect, an ogg and a midi as looping music),
//one after the other. Each must be playing after a moment, and where the game uses FMOD its level meter must have seen a
//signal, so a file that loads but plays as silence fails too. The meter reads before the volume is applied, the player's
//volume settings don't matter.
struct AudioCheckFile
{
	const char *pName;
	bool bMusic;
};

static const AudioCheckFile s_audioCheckFiles[] =
{
	{"dink/sound/save.wav", false},
	{"dink/sound/9.ogg", true},
	{"dink/sound/10.mid", true}, //has a note right at the start
};

const unsigned int AUDIO_CHECK_LISTEN_MS = 800;
const int AUDIO_CHECK_TRIES = 3;
const float AUDIO_CHECK_MIN_PEAK = 0.01f;

static int s_audioFile = 0;
static int s_audioTries = 0;
static AudioHandle s_audioHandle = AUDIO_HANDLE_BLANK;
static unsigned int s_audioStartMS = 0;
static float s_audioPeak = 0;
static bool s_bAudioOK = true;
static bool s_bAudioOldSound = true;
static bool s_bAudioOldMusic = true;
static string s_audioDetail;

static void UpdateAudioPeak()
{
#ifdef RT_AUTOTEST_USES_FMOD
	FMOD::DSP *pDSP = NULL;
	if (s_audioHandle == AUDIO_HANDLE_BLANK) return;
	if (((FMOD::Channel*)s_audioHandle)->getDSP(FMOD_CHANNELCONTROL_DSP_HEAD, &pDSP) != FMOD_OK || !pDSP) return;

	FMOD_DSP_METERING_INFO info;
	memset(&info, 0, sizeof(info));
	pDSP->setMeteringEnabled(true, false);
	if (pDSP->getMeteringInfo(&info, NULL) != FMOD_OK) return;

	for (int i = 0; i < info.numchannels && i < 32; i++)
	{
		if (info.peaklevel[i] > s_audioPeak) s_audioPeak = info.peaklevel[i];
	}
#endif
}

//true when the check is over (and its result recorded)
static bool UpdateAudioCheck()
{
	AudioManager *pAudio = GetAudioManager();
	const int fileCount = sizeof(s_audioCheckFiles) / sizeof(s_audioCheckFiles[0]);

	if (!s_bStepEntryDone)
	{
		s_bStepEntryDone = true;
		s_audioFile = 0;
		s_audioTries = 0;
		s_audioStartMS = 0;
		s_bAudioOK = true;
		s_bAudioOldSound = pAudio->GetSoundEnabled();
		s_bAudioOldMusic = pAudio->GetMusicEnabled();
#ifdef PLATFORM_HTML5
		//FMOD starts its web audio output on the page's first click and nobody clicks here, so send it one. (A real browser
		//also wants the click to come from the player, TestHTML5.ps1 turns that rule off)
		EM_ASM({ window.dispatchEvent(new Event("click")); });
#endif
		pAudio->SetSoundEnabled(true);
		pAudio->SetMusicEnabled(true);
		s_audioDetail = pAudio->GetAudioSystemName();

#ifdef RT_AUTOTEST_USES_FMOD
		unsigned int version = 0;
		FMOD_OUTPUTTYPE output = FMOD_OUTPUTTYPE_UNKNOWN;
		FMOD::System *pSystem = ((AudioManagerFMOD*)pAudio)->GetSystem();

		if (!pSystem || pSystem->getVersion(&version) != FMOD_OK || pSystem->getOutput(&output) != FMOD_OK)
		{
			s_audioDetail += " not running";
			s_bAudioOK = false;
			s_audioFile = fileCount;
		}
		else
		{
			char st[64];
			snprintf(st, sizeof(st), " %x.%02x.%02x, output type %d", version >> 16, (version >> 8) & 0xff, version & 0xff, (int)output);
			s_audioDetail += st;
		}
#endif
	}

#ifdef PLATFORM_HTML5
	if (TestTick() < s_stepStartMS + 2000) return false; //the output loads in the background after the click
#endif

	if (s_audioFile < fileCount)
	{
		const AudioCheckFile &file = s_audioCheckFiles[s_audioFile];

		if (s_audioStartMS == 0)
		{
			s_audioPeak = 0;
			s_audioHandle = pAudio->Play(file.pName, file.bMusic, file.bMusic);
			s_audioStartMS = TestTick();
			UpdateAudioPeak(); //turns the meter on
			return false;
		}

		UpdateAudioPeak();
		if (TestTick() < s_audioStartMS + AUDIO_CHECK_LISTEN_MS) return false;

		bool bOK = s_audioHandle != AUDIO_HANDLE_BLANK && pAudio->IsPlaying(s_audioHandle);
		s_audioDetail += string(", ") + file.pName + (bOK ? " playing" : " NOT PLAYING");
#ifdef RT_AUTOTEST_USES_FMOD
		if (s_audioPeak < AUDIO_CHECK_MIN_PEAK) bOK = false;
		char st[64];
		snprintf(st, sizeof(st), " (peak %.3f%s)", s_audioPeak, s_audioPeak < AUDIO_CHECK_MIN_PEAK ? ", SILENT" : "");
		s_audioDetail += st;
#endif
		if (file.bMusic) pAudio->StopMusic();
		else if (s_audioHandle != AUDIO_HANDLE_BLANK) pAudio->Stop(s_audioHandle);

		//an old music handle must be answered with no, not with a crash (it is a freed pointer with SDL_mixer)
		if (file.bMusic && s_audioHandle != AUDIO_HANDLE_BLANK && pAudio->IsPlaying(s_audioHandle))
		{
			s_audioDetail += " (still playing after StopMusic)";
			s_bAudioOK = false;
		}

		//losing or getting the focus starts the music again with a new handle, that isn't a failure
		if (!bOK && ++s_audioTries < AUDIO_CHECK_TRIES)
		{
			s_audioDetail += ", trying again";
			s_audioHandle = AUDIO_HANDLE_BLANK;
			s_audioStartMS = 0;
			return false;
		}
		s_audioTries = 0;
		if (!bOK) s_bAudioOK = false;

		s_audioHandle = AUDIO_HANDLE_BLANK;
		s_audioStartMS = 0;
		s_audioFile++;
		return false;
	}

	pAudio->SetMusicEnabled(s_bAudioOldMusic);
	pAudio->SetSoundEnabled(s_bAudioOldSound);
	RecordTestResult(TEST_AUDIO, s_bAudioOK, s_audioDetail);
	return true;
}

void AutoTesterUpdate()
{
	if (!s_bActive || s_step == STEP_INACTIVE || s_step == STEP_DONE) return;

	//global watchdog: whatever happens, a run may never hang forever
	DismissQuickTip();

	if (s_step < STEP_CLEANUP && TestTick() > s_testStartMS + TIMEOUT_WATCHDOG_MS)
	{
		AppendToResults("WATCHDOG: total time limit hit, jumping to cleanup");
		SetStep(STEP_CLEANUP);
		return;
	}

	switch (s_step)
	{

	case STEP_WAIT_MAINMENU:

		if (ConditionHeldFor(MainMenuIsReady(), 3000)) //3 secs so the dink logo finishes its slide, prettier screenshot
		{
			SetStep(STEP_SHOT_MAINMENU);
			break;
		}
		if (StepTimedOut(TIMEOUT_DEFAULT_MS))
		{
			RecordTestResult(TEST_MAINMENU_SHOT, false, "timed out waiting for main menu");
			if (!s_playDmodDir.empty())
			{
				SetStep(STEP_CLEANUP);
				break;
			}
			StartRecovery(STEP_WAIT_MAINMENU_2); //skip ahead to the URL test path... browser needs main menu too though
			//actually if the main menu never showed, the browser test can't run either
			RecordTestResult(TEST_BROWSER_INSTALL, false, "main menu never appeared");
		}
		break;

	case STEP_SHOT_MAINMENU:

		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			s_screenshotError.clear();
			s_pendingScreenshotFile = s_outDir + "autotest_mainmenu.png";
		}

		if (s_pendingScreenshotFile.empty())
		{
			string f = s_outDir + "autotest_mainmenu.png";
			bool bOK = s_screenshotError.empty() && GetFileSizeBytes(f) > 0;
			RecordTestResult(TEST_MAINMENU_SHOT, bOK, bOK ? f : s_screenshotError);
			SetStep(s_playDmodDir.empty() ? STEP_AUDIO_CHECK : STEP_START_PLAYDMOD);
			break;
		}

		if (StepTimedOut(5000))
		{
			RecordTestResult(TEST_MAINMENU_SHOT, false, "screenshot never got written");
			s_pendingScreenshotFile.clear();
			SetStep(s_playDmodDir.empty() ? STEP_AUDIO_CHECK : STEP_START_PLAYDMOD);
		}
		break;

	case STEP_AUDIO_CHECK:

		if (UpdateAudioCheck())
		{
			SetStep(STEP_OPEN_DMOD_MENU);
		}
		break;

	case STEP_OPEN_DMOD_MENU:

		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			Entity *pMenu = FindMenu("MainMenu");
			Entity *pBtn = pMenu ? pMenu->GetEntityByName("Add-ons") : NULL;
			if (!pBtn)
			{
				RecordTestResult(TEST_BROWSER_INSTALL, false, "no Add-ons button on main menu");
				StartRecovery(STEP_WAIT_MAINMENU_2);
				break;
			}
			FireButton(pBtn);
		}

		if (ConditionHeldFor(FindMenu("DMODMenu") != NULL, 800))
		{
			SetStep(STEP_OPEN_BROWSER);
			break;
		}
		if (StepTimedOut(TIMEOUT_DEFAULT_MS))
		{
			RecordTestResult(TEST_BROWSER_INSTALL, false, "DMOD menu never appeared");
			StartRecovery(STEP_WAIT_MAINMENU_2);
		}
		break;

	case STEP_OPEN_BROWSER:

		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			Entity *pMenu = FindMenu("DMODMenu");
			Entity *pBtn = pMenu ? pMenu->GetEntityByName("browse") : NULL;
			if (!pBtn)
			{
				RecordTestResult(TEST_BROWSER_INSTALL, false, "no browse button (DMOD downloads disabled?)");
				StartRecovery(STEP_WAIT_MAINMENU_2);
				break;
			}
			FireButton(pBtn);
		}

		//wait for the live list to be downloaded and parsed
		if (FindMenu("BrowseMenu") && BrowseMenuGetDMODCount() > 0)
		{
			SetStep(STEP_START_BROWSER_INSTALL);
			break;
		}
		if (StepTimedOut(60000))
		{
			RecordTestResult(TEST_BROWSER_INSTALL, false, "dmod list never downloaded from dinknetwork.com");
			StartRecovery(STEP_WAIT_MAINMENU_2);
		}
		break;

	case STEP_START_BROWSER_INSTALL:
	{
		if (!BrowseMenuGetDMODInfoByName(AUTOTEST_BROWSER_DMOD_NAME, s_browserDmodURL, s_browserDmodSize))
		{
			RecordTestResult(TEST_BROWSER_INSTALL, false, "'" + AUTOTEST_BROWSER_DMOD_NAME + "' not found in the live list");
			StartRecovery(STEP_WAIT_MAINMENU_2);
			break;
		}

		//replicate what clicking a bar's install icon does (BrowseMenuOnSelect)
		Entity *pMenu = FindMenu("BrowseMenu");
		Entity *pParent = pMenu->GetParent();
		DisableAllButtonsEntity(pMenu);
		SlideScreen(pMenu, false);
		GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
		DMODInstallMenuCreate(pParent, s_browserDmodURL, GetDMODRootPath(), "", true, AUTOTEST_BROWSER_DMOD_NAME, true, s_browserDmodSize);
		SetStep(STEP_WAIT_BROWSER_INSTALL);
		break;
	}

	case STEP_WAIT_BROWSER_INSTALL:
	case STEP_WAIT_URL_INSTALL:
	{
		const char *testName = (s_step == STEP_WAIT_BROWSER_INSTALL) ? TEST_BROWSER_INSTALL : TEST_URL_INSTALL;
		eAutoTestStep dismissStep = (s_step == STEP_WAIT_BROWSER_INSTALL) ? STEP_DISMISS_INSTALL_1 : STEP_DISMISS_INSTALL_2;
		eAutoTestStep failContinueStep = (s_step == STEP_WAIT_BROWSER_INSTALL) ? STEP_WAIT_MAINMENU_2 : STEP_WAIT_MAINMENU_3;

		string title = GetInstallMenuTitleText();

		if (IsInString(title, "successfully"))
		{
			//the unpacker is done; verify a new valid dmod dir actually exists
			string newDir = FindNewDmodDir();
			if (!newDir.empty())
			{
				s_installedDmodDirs.push_back(newDir);
				if (s_bKeepDmod && s_step == STEP_WAIT_URL_INSTALL)
				{
					s_keptDmodDir = newDir;
					AppendToResults("KEPT_DMOD: " + newDir); //the install tests read this line
				}
				RecordTestResult(testName, true, "dir=" + newDir);
			}
			else
			{
				RecordTestResult(testName, false, "install claimed success but no new dmod dir found");
			}
			SetStep(dismissStep);
			break;
		}

		if (IsInString(title, "Error!"))
		{
			Entity *pMenu = FindMenu("DMODInstall");
			Entity *pStatus = pMenu ? pMenu->GetEntityByName("status") : NULL;
			string statusText;
			if (pStatus && pStatus->GetComponentByName("TextRender"))
			{
				statusText = pStatus->GetComponentByName("TextRender")->GetVar("text")->GetString();
			}
			RecordTestResult(testName, false, "installer error: " + statusText);
			SetStep(dismissStep); //still need to dismiss the menu
			break;
		}

		if (StepTimedOut(TIMEOUT_DOWNLOAD_MS))
		{
			RecordTestResult(testName, false, "download/unpack timed out");
			StartRecovery(failContinueStep);
		}
		break;
	}

	case STEP_DISMISS_INSTALL_1:
	case STEP_DISMISS_INSTALL_2:
	{
		//don't click "Back": on success it's "Play it now" and would launch the DMOD.
		//kill the menu the same way the real handlers do, then bring the main menu back.
		Entity *pMenu = FindMenu("DMODInstall");
		if (pMenu)
		{
			Entity *pParent = pMenu->GetParent();
			SlideScreen(pMenu, false);
			pMenu->SetName("DMODInstallDelete");
			GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
			MainMenuCreate(pParent);
		}
		else
		{
			MainMenuCreate(GetGUIRoot());
		}
		SetStep(s_step == STEP_DISMISS_INSTALL_1 ? STEP_WAIT_MAINMENU_2 : STEP_WAIT_MAINMENU_3);
		break;
	}

	case STEP_WAIT_MAINMENU_2:
	case STEP_WAIT_MAINMENU_3:
	case STEP_RECOVER:
	{
		eAutoTestStep nextStep;
		if (s_step == STEP_WAIT_MAINMENU_2) nextStep = STEP_START_URL_INSTALL;
		else if (s_step == STEP_WAIT_MAINMENU_3) nextStep = STEP_START_NEWGAME;
		else nextStep = s_afterRecoverStep;

		if (s_step == STEP_RECOVER && !s_bStepEntryDone)
		{
			//give killed menus a moment to actually die, then create a fresh main menu if none exists
			if (TestTick() < s_stepStartMS + 1200) break;
			s_bStepEntryDone = true;
			if (!FindMenu("MainMenu"))
			{
				MainMenuCreate(GetGUIRoot());
			}
		}

		if (ConditionHeldFor(MainMenuIsReady(), 1000))
		{
			SetStep(nextStep);
			break;
		}
		if (StepTimedOut(TIMEOUT_DEFAULT_MS))
		{
			//can't get back to a working main menu; skip whatever tests remain
			if (nextStep <= STEP_START_URL_INSTALL) RecordTestResult(TEST_URL_INSTALL, false, "no main menu to start from");
			if (nextStep <= STEP_START_NEWGAME) RecordTestResult(TEST_NEWGAME_SHOT, false, "no main menu to start from");
			SetStep(STEP_CLEANUP);
		}
		break;
	}

	case STEP_START_URL_INSTALL:
	{
		//same thing EnterURLMenu's continue button does, minus typing the url
		Entity *pMenu = FindMenu("MainMenu");
		Entity *pParent = pMenu->GetParent();
		DisableAllButtonsEntity(pMenu);
		SlideScreen(pMenu, false);
		pMenu->SetName("MainMenuDelete");
		GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
		DMODInstallMenuCreate(pParent, AUTOTEST_URL_DMOD_URL, GetDMODRootPath());
		SetStep(STEP_WAIT_URL_INSTALL);
		break;
	}

	case STEP_START_NEWGAME:

		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			Entity *pMenu = FindMenu("MainMenu");
			Entity *pBtn = pMenu ? pMenu->GetEntityByName("New") : NULL;
			if (!pBtn)
			{
				RecordTestResult(TEST_NEWGAME_SHOT, false, "no New button on main menu");
				SetStep(STEP_START_DINKC);
				break;
			}
			FireButton(pBtn);
		}
		SetStep(STEP_WAIT_NEWGAME);
		break;

	case STEP_WAIT_NEWGAME:

		if (GetDinkGameState() == DINK_GAME_STATE_PLAYING && g_dglo.m_curLoadState == FINISHED_LOADING)
		{
			SetStep(STEP_SHOT_NEWGAME);
			break;
		}
		if (StepTimedOut(60000))
		{
			RecordTestResult(TEST_NEWGAME_SHOT, false, "game never reached playing state");
			StartRecovery(STEP_START_DINKC);
		}
		break;

	case STEP_SHOT_NEWGAME:

		if (!s_bStepEntryDone)
		{
			//let the intro render something representative first
			if (TestTick() < s_stepStartMS + 5000) break;
			s_bStepEntryDone = true;
			s_screenshotError.clear();
			s_pendingScreenshotFile = s_outDir + "autotest_newgame.png";
			break;
		}

		if (s_pendingScreenshotFile.empty())
		{
			string f = s_outDir + "autotest_newgame.png";
			bool bOK = s_screenshotError.empty() && GetFileSizeBytes(f) > 0;
			RecordTestResult(TEST_NEWGAME_SHOT, bOK, bOK ? f : s_screenshotError);

			string stateDetail;
			bool bStateOK = CheckStateRoundTrip(stateDetail);
			RecordTestResult(TEST_STATE, bStateOK, stateDetail);

			SetStep(STEP_WARP_CHECK);
			break;
		}

		if (StepTimedOut(TIMEOUT_DEFAULT_MS))
		{
			RecordTestResult(TEST_NEWGAME_SHOT, false, "screenshot never got written");
			s_pendingScreenshotFile.clear();
			SetStep(STEP_QUIT_GAME);
		}
		break;

	case STEP_WARP_CHECK:

		//an editor warp on a repeating (brain 6) sprite must finish its fade and warp, not fade forever
		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			string error;
			s_warpBlock = AutoTestTouchAnimatedWarp(AUTOTEST_WARP_X, AUTOTEST_WARP_Y, error);
			if (s_warpBlock == 0)
			{
				RecordTestResult(TEST_WARP, false, error);
				SetStep(STEP_QUIT_GAME);
			}
			break;
		}

		if (AutoTestWarpFinished(AUTOTEST_WARP_X, AUTOTEST_WARP_Y))
		{
			RecordTestResult(TEST_WARP, true, "warped after " + toString(TestTick() - s_stepStartMS) + " ms");
			SetStep(STEP_WASD_CHECK);
			break;
		}
		if (StepTimedOut(10000))
		{
			RecordTestResult(TEST_WARP, false, "the warp never finished (the screen kept fading)");
			AutoTestStopWarpAnimation(s_warpBlock); //lets it finish, so the game quits normally
			SetStep(STEP_WASD_CHECK);
		}
		break;

	case STEP_WASD_CHECK:

		//the controls are made again after the warp, so give them some time
		s_wasdProblem = CheckWASDKeys(GetPlatformID() != PLATFORM_ID_HTML5); //off on the web, see App::WASDIsAllowed
		if (s_wasdProblem.empty() || StepTimedOut(8000)) SetStep(STEP_FULLSCREEN_CHECK);
		break;

	case STEP_FULLSCREEN_CHECK:
	{
#ifdef WINAPI
		//into fullscreen and back three times.  It must stay the same window, cover the monitor, come back to the same
		//place, and the game must go on
		const int C_SWITCHES = 6;
		static HWND s_hWnd;
		static RECT s_before;
		static int s_switches;
		static unsigned int s_gameTick, s_switchedAt;
		static string s_problem;
		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			s_hWnd = g_hWnd;
			GetWindowRect(g_hWnd, &s_before);
			s_switches = 0;
			s_switchedAt = 0;
			s_problem = "";
		}
		if (s_switchedAt != 0)
		{
			if (TestTick() < s_switchedAt + 700) break;

			RECT now;
			GetWindowRect(g_hWnd, &now);
			const bool bShouldBeFull = (s_switches & 1) != 0;
			MONITORINFO mon;
			mon.cbSize = sizeof(mon);
			GetMonitorInfo(MonitorFromWindow(g_hWnd, MONITOR_DEFAULTTONEAREST), &mon);
			string problem;
			if (g_hWnd != s_hWnd) problem = "the window was made again";
			else if (g_bIsFullScreen != bShouldBeFull) problem = "it didn't switch";
			else if (bShouldBeFull && (now.left != mon.rcMonitor.left || now.top != mon.rcMonitor.top || now.right != mon.rcMonitor.right || now.bottom < mon.rcMonitor.bottom)) problem = "the window doesn't cover the monitor";
			else if (!bShouldBeFull && !EqualRect(&now, &s_before)) problem = "the window didn't go back to its place";
			else if (GetApp()->GetGameTick() < s_gameTick + 200) problem = "the game stands still";
			if (!problem.empty() && s_problem.empty()) s_problem = "switch " + toString(s_switches) + ": " + problem;
		}
		if (s_switches == C_SWITCHES || !s_problem.empty())
		{
			RecordTestResult(TEST_FULLSCREEN, s_problem.empty(), s_problem.empty() ? "switched " + toString(s_switches) + " times" : s_problem);
			SetStep(STEP_QUIT_GAME);
			break;
		}
		s_switches++;
		s_gameTick = GetApp()->GetGameTick();
		s_switchedAt = TestTick();
		GetMessageManager()->SendGUI(MESSAGE_TYPE_GUI_TOGGLE_FULLSCREEN, 0.0f, 0.0f); //what Alt-Enter does
#else
		SetStep(STEP_QUIT_GAME);
#endif
		break;
	}

	case STEP_QUIT_GAME:

		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			if (GetDinkGameState() == DINK_GAME_STATE_PLAYING)
			{
				//exits to the menu WITHOUT writing continue_state.dat (unlike the pause menu's Quit)
				DinkQuitGame();
			}
		}

		if (ConditionHeldFor(MainMenuIsReady(), 1000))
		{
			SetStep(STEP_START_DINKC);
			break;
		}
		if (StepTimedOut(20000))
		{
			SetStep(STEP_START_DINKC); //it can start without the menu
		}
		break;

	case STEP_START_PLAYDMOD:
	{
		//what clicking a DMOD in the DMOD menu does (or picking its save game, when an earlier run left one)
		if (s_playDmodDir.find_first_of("/\\:") != string::npos || !FileExists(GetDMODRootPath() + s_playDmodDir + "/dmod.diz"))
		{
			RecordTestResult(TEST_DMOD_PLAY, false, s_playDmodDir + " isn't installed in " + GetDMODRootPath());
			SetStep(STEP_CLEANUP);
			break;
		}

		InitDinkPaths(GetBaseAppPath(), "dink", GetDMODRootPath() + s_playDmodDir);
		s_bPlayDmodLoaded = FileExists(g_dglo.m_savePath + "save" + toString(PLAYDMOD_SAVE_SLOT) + ".dat");

		Entity *pMenu = FindMenu("MainMenu");
		Entity *pParent = pMenu ? pMenu->GetParent() : GetGUIRoot();
		if (pMenu)
		{
			DisableAllButtonsEntity(pMenu);
			SlideScreen(pMenu, false);
			pMenu->SetName("MainMenuDelete");
			GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
		}
		GameCreate(pParent, s_bPlayDmodLoaded ? PLAYDMOD_SAVE_SLOT : 0, "");
		SetStep(STEP_WAIT_PLAYDMOD);
		break;
	}

	case STEP_WAIT_PLAYDMOD:

		if (ConditionHeldFor(GetDinkGameState() == DINK_GAME_STATE_PLAYING && g_dglo.m_curLoadState == FINISHED_LOADING, 3000))
		{
			SetStep(STEP_SHOT_PLAYDMOD);
			break;
		}
		if (StepTimedOut(60000))
		{
			RecordTestResult(TEST_DMOD_PLAY, false, "game never reached playing state");
			SetStep(STEP_QUIT_DINKC);
		}
		break;

	case STEP_SHOT_PLAYDMOD:
	{
		string shotFile = s_outDir + "autotest_dmod.png";
		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			s_screenshotError.clear();
			s_pendingScreenshotFile = shotFile;
			break;
		}
		if (!s_pendingScreenshotFile.empty() && !StepTimedOut(5000)) break;

		if (!s_pendingScreenshotFile.empty()) s_screenshotError = "screenshot never got written";
		s_pendingScreenshotFile.clear();
		bool bOK = s_screenshotError.empty() && GetFileSizeBytes(shotFile) > 0;
		RecordTestResult(TEST_DMOD_PLAY, bOK, bOK ? s_playDmodDir + ", " + shotFile : s_screenshotError);

		//DMOD_SAVE: the first run makes the save game, a later one must have continued from it
		string saveFile = g_dglo.m_savePath + "save" + toString(PLAYDMOD_SAVE_SLOT) + ".dat";
		if (!pgold)
		{
			RecordTestResult(TEST_DMOD_SAVE, false, "the DMOD has no gold variable");
		}
		else if (s_bPlayDmodLoaded)
		{
			bOK = *pgold == PLAYDMOD_GOLD;
			RecordTestResult(TEST_DMOD_SAVE, bOK, bOK ? "continued from the earlier save" : "the earlier save has " + toString(*pgold) + " gold, wanted " + toString(PLAYDMOD_GOLD));
		}
		else
		{
			*pgold = PLAYDMOD_GOLD;
			save_game(PLAYDMOD_SAVE_SLOT);
			bOK = GetFileSizeBytes(saveFile) == (int)sizeof(g_dglos.g_playerInfo);
			RecordTestResult(TEST_DMOD_SAVE, bOK, (bOK ? "saved to " : "couldn't save to ") + saveFile);
		}
		SetStep(STEP_QUIT_DINKC);
		break;
	}

	case STEP_WASD_DMOD_CHECK:
	{
		//this DMOD has a script for the S key: S must run it and none of the four may walk
		string problem = CheckWASDKeys(false);
		if (problem.empty())
		{
			if (!s_bStepEntryDone && DinkCanRunScriptNow())
			{
				s_bStepEntryDone = true;
				GetMessageManager()->SendGUI(MESSAGE_TYPE_GUI_CHAR, (float)'S', 1.0f);
			}
			problem = s_bStepEntryDone ? "the DMOD's own S key script didn't run" : "the game never got ready for key scripts (game mode " + toString((int)GetDinkGameMode()) + ")";
			for (unsigned int i = 0; i < s_dinkcLines.size(); i++)
			{
				if (s_dinkcLines[i] == "key S") problem = "";
			}
		}
		if (!problem.empty() && !StepTimedOut(8000)) break;

		if (!problem.empty()) problem = "in a DMOD that uses S: " + problem;
		if (!s_wasdProblem.empty()) problem = "in a new game: " + s_wasdProblem + (problem.empty() ? "" : ", " + problem);
		RecordTestResult(TEST_WASD, problem.empty(), problem.empty() ? "walks in a normal game, left alone in a DMOD that uses S" : problem);
		SetStep(STEP_QUIT_DINKC);
		break;
	}

	case STEP_START_DINKC:
	{
		//write the test DMOD and play it the way the DMOD menu does
		string error;
		if (!WriteDinkCTestDMOD(error))
		{
			FinishDinkCTest(error);
			SetStep(STEP_CLEANUP);
			break;
		}
		s_installedDmodDirs.push_back(AUTOTEST_DINKC_DMOD_DIR); //cleanup deletes it
		s_dinkcLines.clear();

		InitDinkPaths(GetBaseAppPath(), "dink", GetDMODRootPath() + AUTOTEST_DINKC_DMOD_DIR);

		Entity *pMenu = FindMenu("MainMenu");
		Entity *pParent = pMenu ? pMenu->GetParent() : GetGUIRoot();
		if (pMenu)
		{
			DisableAllButtonsEntity(pMenu);
			SlideScreen(pMenu, false);
			pMenu->SetName("MainMenuDelete");
			GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
		}
		GameCreate(pParent, 0, "");
		SetStep(STEP_WAIT_DINKC);
		break;
	}

	case STEP_WAIT_DINKC:
	{
		bool bDone = false;
		for (unsigned int i = 0; i < s_dinkcLines.size(); i++)
		{
			if (s_dinkcLines[i] == "done") bDone = true;
		}

		if (bDone)
		{
			FinishDinkCTest("");
			SetStep(STEP_WASD_DMOD_CHECK);
			break;
		}
		if (StepTimedOut(TIMEOUT_DEFAULT_MS))
		{
			FinishDinkCTest("timed out waiting for the script");
			SetStep(STEP_QUIT_DINKC);
		}
		break;
	}

	case STEP_QUIT_DINKC:

		if (!s_bStepEntryDone)
		{
			s_bStepEntryDone = true;
			if (GetDinkGameState() == DINK_GAME_STATE_PLAYING && FindMenu("GameMenu"))
			{
				DinkQuitGame(); //no continue_state.dat; brings up the DMOD menu since a DMOD is loaded
			}
		}

		//the DMOD menu (or the main menu) means the game is gone; cleanup takes it from there
		if (ConditionHeldFor(FindMenu("DMODMenu") != NULL || MainMenuIsReady(), 1000) || StepTimedOut(20000))
		{
			SetStep(STEP_CLEANUP);
		}
		break;

	case STEP_CLEANUP:

		DoCleanup();
		SetStep(STEP_FINISH);
		break;

	case STEP_FINISH:
	{
		char summary[128];
		sprintf(summary, "SUMMARY: %s (%d/%d)", (s_testsFailed == 0) ? "PASS" : "FAIL", s_testsPassed, s_testsPassed + s_testsFailed);
		AppendToResults(summary);
		SetStep(STEP_DONE);
		EndRun();
		break;
	}

	default:
		break;
	}
}
