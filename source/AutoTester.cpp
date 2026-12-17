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
#include <cstdio>
#include <cstring>
#ifdef PLATFORM_HTML5
#include <emscripten.h>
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
	STEP_QUIT_GAME,
	STEP_START_DINKC,
	STEP_WAIT_DINKC,
	STEP_QUIT_DINKC,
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
const int TOTAL_HEADLINE_TESTS = 8;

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

static void SetStep(eAutoTestStep step)
{
	s_step = step;
	s_stepStartMS = GetTick();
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

//writes the throwaway DMOD (dmod.diz + story/start.c) the DinkC test plays
static bool WriteDinkCTestDMOD(string &errorOut)
{
	string dmodDir = GetDMODRootPath() + AUTOTEST_DINKC_DMOD_DIR;
	CreateDirectoryRecursively(GetDMODRootPath(), string(AUTOTEST_DINKC_DMOD_DIR) + "/story");

	if (!WriteTextFile(dmodDir + "/dmod.diz", AUTOTEST_DINKC_DIZ)
		|| !WriteTextFile(dmodDir + "/story/start.c", AUTOTEST_DINKC_START_C))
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

	for (unsigned int i = 0; i < s_installedDmodDirs.size(); i++)
	{
		string path = GetDMODRootPath() + s_installedDmodDirs[i];
		if (!RemoveInstalledDMOD(GetDMODRootPath(), path, GetBaseAppPath()))
		{
			bCleanupOK = false;
			detail += "couldn't delete " + path + " ";
		}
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

	if (detail.empty()) detail = toString((int)s_installedDmodDirs.size()) + " test dmod(s) removed";
	RecordTestResult(TEST_CLEANUP, bCleanupOK, detail);
}

void AutoTesterInit()
{
	s_bActive = true;
	s_testStartMS = GetTick();

	s_outDir = GetSavePath() + "autotest/";
	CreateDirectoryRecursively(GetSavePath(), "autotest");

	RemoveFile(s_outDir + "autotest_mainmenu.png", false);
	RemoveFile(s_outDir + "autotest_newgame.png", false);
	RemoveFile(GetResultsFileName(), false);

	AppendToResults("AUTOTEST_VERSION: 5"); //2 added DINKC_SCRIPTS, 3 BMP32_DECODE, 4 renamed it BMP_DECODE (more formats), 5 PACKED_DECODE
	string platform = PlatformIDAsString(GetEmulatedPlatformID());
	if (platform.empty()) platform = "id " + toString((int)GetEmulatedPlatformID()); //proton has no name for html5 etc
	AppendToResults("PLATFORM: " + platform);
	AppendToResults("APP_VERSION: " + GetApp()->GetVersionString());

	{
		string bmpDetail;
		bool bBmpOK = CheckBMPDecode(bmpDetail);
		RecordTestResult(TEST_BMP, bBmpOK, bmpDetail);

		string packedDetail;
		bool bPackedOK = CheckPackedDecode(packedDetail);
		RecordTestResult(TEST_PACKED, bPackedOK, packedDetail);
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
	s_bDinkCRecorded = false;
	g_pDinkCDebugHook = OnDinkCDebug;

	LogMsg("AUTOTEST: starting, output dir is %s", s_outDir.c_str());
	SetStep(STEP_WAIT_MAINMENU);
}

void AutoTesterOnPostDraw()
{
	if (s_pendingScreenshotFile.empty()) return;

	int width = GetPrimaryGLX();
	int height = GetPrimaryGLY();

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
	if (s_condMetMS == 0) s_condMetMS = GetTick();
	return GetTick() >= s_condMetMS + dwellMS;
}

static bool StepTimedOut(unsigned int timeoutMS)
{
	return GetTick() >= s_stepStartMS + timeoutMS;
}

void AutoTesterUpdate()
{
	if (!s_bActive || s_step == STEP_INACTIVE || s_step == STEP_DONE) return;

	//global watchdog: whatever happens, a run may never hang forever
	if (s_step < STEP_CLEANUP && GetTick() > s_testStartMS + TIMEOUT_WATCHDOG_MS)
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
			SetStep(STEP_OPEN_DMOD_MENU);
			break;
		}

		if (StepTimedOut(5000))
		{
			RecordTestResult(TEST_MAINMENU_SHOT, false, "screenshot never got written");
			s_pendingScreenshotFile.clear();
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
			if (GetTick() < s_stepStartMS + 1200) break;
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
			if (GetTick() < s_stepStartMS + 5000) break;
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
			SetStep(STEP_QUIT_GAME);
			break;
		}

		if (StepTimedOut(TIMEOUT_DEFAULT_MS))
		{
			RecordTestResult(TEST_NEWGAME_SHOT, false, "screenshot never got written");
			s_pendingScreenshotFile.clear();
			SetStep(STEP_QUIT_GAME);
		}
		break;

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
			SetStep(STEP_QUIT_DINKC);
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
