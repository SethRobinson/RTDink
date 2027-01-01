#ifndef MenuTest_h__
#define MenuTest_h__

//Opens one menu directly, so scripts can take a picture of every menu at any window shape (see
//script\TestMenus.ps1).  Does nothing without the parm:
//
//  -showmenu <name>   main, about, options, dmod, browse, load, readtext, url, install, popup1, popup2,
//                     popup3, log, debug, game, loading, loadinglong, loadinglongest (long titles), pause.  Add "-touch" for the touch screen version.
//  -zoomview          the game fills the whole screen, without the status bar
//  -viewprompt        the question if you want that, as if the top of the screen was touched
//  -iconsleft         the touch controls for left handed players
//  -nowarning         the debug menu without its warning popup
//  -press About 3200  after that many ms, presses the button with that name.  To take a picture while one
//                     menu slides out and the next one slides in (that takes 500 ms)
//  -keys <list>       presses keys and takes pictures.  "5000+87;5400-87;6000p" presses key 87 (W) after 5000 ms,
//                     lets go of it at 5400 and writes keys_6000.png to the save dir at 6000 ("6000l" writes
//                     where Dink is to log.txt instead, "6000f" switches fullscreen like Alt-Enter).  The numbers are
//                     Proton's: capital letters, or VIRTUAL_KEY_... (500000 is Esc, which opens a choice menu)
//  -chat              opens the Esc key's choice menu 5 seconds in, a conversation has the same controls
//  -tour 120 100      visits the DMOD's screens (100 of them, evenly spread) and runs the scripts there, a step
//                     every 120 ms, with a picture tour_<screen>.png now and then; for use with -game <dir>
//  -notch <kind>      draws what covers the screen of a phone held sideways, on both sides since it can be held
//                     either way, and tells the game about it like the phone does.  "island" is an iPhone 17 Pro,
//                     "wide" an iPhone 12, "hole" an Android phone with a camera hole in a corner.  -checklayout
//                     fails if one of them or a round corner hides a button or text
//  -checklayout 3000  after that many ms, checks that every button and text label is completely on the
//                     screen (in a list: that it doesn't stick out sideways) and writes what it found to
//                     menutest.txt in the save dir.  Its last line is "SUMMARY: PASS (12 checked)" or FAIL.
//  -winsize 1280x720  (Windows and Linux, see App::OnPreInitVideo) the size of the window
//
//Included by App.cpp only.

#include "GUI/AboutMenu.h"
#include "GUI/DMODMenu.h"
#include "GUI/LoadMenu.h"
#include "GUI/ReadTextMenu.h"
#include "GUI/EnterURLMenu.h"
#include "GUI/DMODInstallMenu.h"
#include "GUI/LogMenu.h"
#include "GUI/DebugMenu.h"

extern SpriteStruct g_sprite[]; //dink.cpp

static string g_menuTestName;
static uint32 g_menuTestPauseAt = 0;
static uint32 g_menuTestZoomAt = 0;
static uint32 g_menuTestViewPromptAt = 0;
static uint32 g_menuTestCheckAt = 0;
static uint32 g_menuTestPressAt = 0;
static string g_menuTestPressName;
struct MenuTestKey { uint32 timeMS; char what; uint32 key; };
static vector<MenuTestKey> g_menuTestKeys;

//A phone's screen as fractions of its height when it's held sideways: the size of the round corners, how much of
//the side the phone says to keep free, and the cutout itself (in from the edge, and from top to bottom)
struct MenuTestNotch { const char *pName; float corner, inset, xStart, xEnd, yStart, yEnd; };
static const MenuTestNotch g_menuTestNotches[] =
{
	{ "island", 0.154f, 0.154f, 0.027f, 0.121f, 0.343f, 0.657f },
	{ "wide", 0.12f, 0.12f, 0.0f, 0.082f, 0.23f, 0.77f },
	{ "hole", 0.083f, 0.073f, 0.014f, 0.066f, 0.03f, 0.082f },
};
static const MenuTestNotch *g_pMenuTestNotch = NULL;

static vector<rtRectf> MenuTestGetNotches()
{
	vector<rtRectf> r;
	if (!g_pMenuTestNotch) return r;
	const MenuTestNotch &n = *g_pMenuTestNotch;
	const float w = GetScreenSizeXf(), h = GetScreenSizeYf();
	for (int bottom = 0; bottom < 2; bottom++)
	{
		//a hole is only in one corner, but turning the phone around puts it in the opposite one
		const float y1 = (bottom ? 1 - n.yEnd : n.yStart)*h, y2 = (bottom ? 1 - n.yStart : n.yEnd)*h;
		r.push_back(rtRectf(n.xStart*h, y1, n.xEnd*h, y2));
		r.push_back(rtRectf(w - n.xEnd*h, y1, w - n.xStart*h, y2));
	}
	return r;
}

static void MenuTestDrawNotch(VariantList *pVList)
{
	const uint32 C_COLOR = MAKE_RGBA(220, 0, 60, 255); //black would be hard to see next to the game
	vector<rtRectf> notches = MenuTestGetNotches();
	for (size_t i = 0; i < notches.size(); i++)
	{
		DrawFilledRect(notches[i].left, notches[i].top, notches[i].GetWidth(), notches[i].GetHeight(), C_COLOR);
	}
	const float radius = g_pMenuTestNotch->corner*GetScreenSizeYf();
	for (float y = 0; y < radius; y += 2)
	{
		const float width = radius - sqrtf(radius*radius - (radius - y)*(radius - y));
		for (int corner = 0; corner < 4; corner++)
		{
			DrawFilledRect(corner & 1 ? GetScreenSizeXf() - width : 0, corner & 2 ? GetScreenSizeYf() - y - 2 : y, width, 2, C_COLOR);
		}
	}
}

static void MenuTestSetupNotch(const string &name)
{
	for (size_t i = 0; i < sizeof(g_menuTestNotches)/sizeof(g_menuTestNotches[0]); i++)
	{
		if (name != g_menuTestNotches[i].pName) continue;
		g_pMenuTestNotch = &g_menuTestNotches[i];
		const int inset = int(g_pMenuTestNotch->inset*GetPrimaryGLY());
		SetScreenSafeInsets(inset, 0, inset, 0);
		GetBaseApp()->m_sig_render.connect(&MenuTestDrawNotch);
		return;
	}
	LogMsg("MenuTest: don't know the notch %s", name.c_str());
}

//what of the phone hides a part of this, "" for nothing.  Things in a list can be scrolled to any height
static string MenuTestWhatHides(CL_Vec2f vPos, CL_Vec2f vSize, bool bInList, bool bRound)
{
	if (!g_pMenuTestNotch) return "";
	const float slack = 1.5f;
	vector<rtRectf> notches = MenuTestGetNotches();
	for (size_t i = 0; i < notches.size(); i++)
	{
		const rtRectf &n = notches[i];
		if (vPos.x + slack >= n.right || vPos.x + vSize.x - slack <= n.left) continue;
		if (!bInList && (vPos.y + slack >= n.bottom || vPos.y + vSize.y - slack <= n.top)) continue;
		if (bRound)
		{
			const CL_Vec2f vMid = vPos + vSize/2;
			const float dx = vMid.x - rt_max(n.left, rt_min(n.right, vMid.x)), dy = vMid.y - rt_max(n.top, rt_min(n.bottom, vMid.y));
			if (sqrtf(dx*dx + dy*dy) + slack >= vSize.x/2) continue;
		}
		return "THE CAMERA";
	}
	if (bInList || bRound) return "";
	const float radius = g_pMenuTestNotch->corner*GetScreenSizeYf();
	const float dx = rt_max(radius - vPos.x, vPos.x + vSize.x - (GetScreenSizeXf() - radius));
	const float dy = rt_max(radius - vPos.y, vPos.y + vSize.y - (GetScreenSizeYf() - radius));
	if (dx > 0 && dy > 0 && sqrtf(dx*dx + dy*dy) > radius + slack) return "A ROUND CORNER";
	return "";
}

static string GetParmAfter(const string &name)
{
	vector<string> parms = GetBaseApp()->GetCommandLineParms();
	for (unsigned int i = 0; i + 1 < parms.size(); i++)
	{
		if (ToLowerCaseString(parms[i]) == name) return ToLowerCaseString(parms[i + 1]);
	}
	return "";
}

static void MenuTestCheckEntity(Entity *pEnt, CL_Vec2f vParentPos, bool bInList, int *pChecked, string *pProblems)
{
	CL_Vec2f vPos = vParentPos;
	CL_Vec2f vSize(0, 0);
	if (pEnt->GetShared()->GetVarIfExists("pos2d")) vPos += pEnt->GetVar("pos2d")->GetVector2();
	if (pEnt->GetShared()->GetVarIfExists("size2d")) vSize = pEnt->GetVar("size2d")->GetVector2();
	if (pEnt->GetShared()->GetVarIfExists("alignment")) vPos -= GetAlignmentOffset(vSize, eAlignment(pEnt->GetVar("alignment")->GetUINT32()));

	bool bText = pEnt->GetComponentByName("TextRender") != NULL;
	bool bBox = pEnt->GetComponentByName("InputTextRender") != NULL || pEnt->GetComponentByName("TextBoxRender") != NULL;

	bool bWholeScreen = vSize.x >= GetScreenSizeXf() && vSize.y >= GetScreenSizeYf(); //tap anywhere to continue

	const bool bPad = pEnt->GetName() == "arrow_gui";
	if (bPad)
	{
		const float scale = pEnt->GetVar("scale2d")->GetVector2().x*224/256; //the picture has an empty border
		const CL_Vec2f vPadSize = CL_Vec2f(256, 256)*scale;
		const string hides = MenuTestWhatHides(pEnt->GetVar("pos2d")->GetVector2() - vPadSize/2, vPadSize, false, true);
		(*pChecked)++;
		if (!hides.empty()) *pProblems += "HIDDEN BY " + hides + ": the joypad\n";
	}

	//the hotspots have no picture, it doesn't matter if a part of one is hidden
	const bool bHotSpot = pEnt->GetComponentByName("Button2D") && !pEnt->GetComponentByName("OverlayRender") && !bText;

	if (!bWholeScreen && !bPad && (bText || bBox || pEnt->GetComponentByName("Button2D")))
	{
		(*pChecked)++;
		const float slack = 1.5f;
		bool bOutX = vPos.x < -slack || vPos.x + vSize.x > GetScreenSizeXf() + slack;
		bool bOutY = !bInList && (vPos.y < -slack || vPos.y + vSize.y > GetScreenSizeYf() + slack);
		if (bOutX || bOutY)
		{
			char st[256];
			sprintf(st, " at %.0f,%.0f size %.0f,%.0f, the screen is %d,%d\n", vPos.x, vPos.y, vSize.x, vSize.y, GetScreenSizeX(), GetScreenSizeY());
			*pProblems += "OFF SCREEN: " + pEnt->GetName() + st;
		}
		const string hides = bHotSpot ? "" : MenuTestWhatHides(vPos, vSize, bInList, false);
		if (!hides.empty())
		{
			char st[256];
			sprintf(st, " at %.0f,%.0f size %.0f,%.0f\n", vPos.x, vPos.y, vSize.x, vSize.y);
			*pProblems += "HIDDEN BY " + hides + ": " + pEnt->GetName() + st;
		}
	}

	if (pEnt->GetComponentByName("Scroll")) bInList = true;

	EntityList *pChildren = pEnt->GetChildren();
	for (EntityList::iterator itor = pChildren->begin(); itor != pChildren->end(); itor++)
	{
		MenuTestCheckEntity(*itor, vPos, bInList, pChecked, pProblems);
	}
}

static void MenuTestCheckLayout()
{
	int checked = 0;
	string problems;
	MenuTestCheckEntity(GetEntityRoot(), CL_Vec2f(0, 0), false, &checked, &problems);

	string result = problems + "SUMMARY: " + (problems.empty() ? "PASS" : "FAIL") + " (" + toString(checked) + " checked)\n";
	LogMsg("MenuTest: %s", result.c_str());

	FILE *fp = fopen((GetSavePath() + "menutest.txt").c_str(), "wb");
	if (!fp) return;
	fwrite(result.c_str(), result.size(), 1, fp);
	fclose(fp);
}

//call after the main menu was made
static void MenuTestStart(Entity *pGUI)
{
	string name = GetParmAfter("-showmenu");
	vector<string> parms = GetBaseApp()->GetCommandLineParms();
	for (unsigned int i = 0; i < parms.size(); i++)
	{
		if (ToLowerCaseString(parms[i]) == "-touch") GetApp()->SetUsingTouchScreen(true);
		if (ToLowerCaseString(parms[i]) == "-chat")
		{
			const MenuTestKey chat = { 5000, 'c', 0 };
			g_menuTestKeys.push_back(chat);
		}
		if (ToLowerCaseString(parms[i]) == "-iconsleft") GetApp()->GetShared()->GetVar("buttons")->Set(uint32(1));
		if (ToLowerCaseString(parms[i]) == "-zoomview") g_menuTestZoomAt = GetTick(TIMER_SYSTEM) + 3500;
		if (ToLowerCaseString(parms[i]) == "-viewprompt") g_menuTestViewPromptAt = GetTick(TIMER_SYSTEM) + 5000;
		if (ToLowerCaseString(parms[i]) == "-press" && i + 2 < parms.size())
		{
			g_menuTestPressName = parms[i + 1];
			g_menuTestPressAt = GetTick(TIMER_SYSTEM) + atoi(parms[i + 2].c_str());
		}
		if (ToLowerCaseString(parms[i]) == "-nowarning") GetApp()->GetVar("cheat_warning")->Set(uint32(1));
	}
	const string notch = GetParmAfter("-notch");
	if (!notch.empty()) MenuTestSetupNotch(notch);
	vector<string> keys = StringTokenize(GetParmAfter("-keys"), ";");
	for (unsigned int i = 0; i < keys.size(); i++)
	{
		MenuTestKey k;
		k.timeMS = k.key = 0;
		k.what = 0;
		if (sscanf(keys[i].c_str(), "%u%c%u", &k.timeMS, &k.what, &k.key) >= 2) g_menuTestKeys.push_back(k);
	}
	int checkMS = atoi(GetParmAfter("-checklayout").c_str());
	if (checkMS > 0) g_menuTestCheckAt = GetTick(TIMER_SYSTEM) + checkMS;
	if (name.empty() || name == "main") return;

	g_menuTestName = name;
	Entity *pMain = pGUI->GetEntityByName("MainMenu");
	if (!pMain)
	{
		LogMsg("MenuTest: no main menu");
		return;
	}

	//these sit on top of the main menu
	const string longText = "This is a message that needs more than one line, to see how the text wraps in the box.";
	if (name == "options") { OptionsMenuCreate(pMain); return; }
	if (name == "popup1") { PopUpCreate(pMain, longText, "", "cancel", "`wContinue", "", "", true); return; }
	if (name == "popup2") { PopUpCreate(pMain, "Continue your last session?", "", "cancel", "`wCancel", "cancel", "`wContinue", true); return; }
	if (name == "popup3") { PopUpCreate(pMain, longText, "", "cancel", "Cancel", "cancel", "Continue", true, "cancel", "New Game"); return; }
	if (name == "log") { LogMenuCreate(pMain); return; }
	if (name == "debug") { DebugMenuCreate(pMain); return; }

	//the main menu may be asking "Continue your last session?", which stops the game's clock until it is answered
	if (Entity *pPopUp = GetEntityRoot()->GetEntityByName("pop_up")) KillEntity(pPopUp);
	if (Entity *pDarken = GetEntityRoot()->GetEntityByName("pop_up_darken")) KillEntity(pDarken);
	GetBaseApp()->SetGameTickPause(false);

	pMain->SetName("MainMenuDelete");
	GetMessageManager()->CallEntityFunction(pMain, 0, "OnDelete", NULL);

	if (name == "about") AboutMenuCreate(pGUI);
	else if (name == "dmod") DMODMenuCreate(pGUI);
	else if (name == "browse") BrowseMenuCreate(pGUI);
	else if (name == "load") { InitDinkPaths(GetBaseAppPath(), "dink", ""); LoadMenuCreate(pGUI); }
	else if (name == "readtext") ReadTextMenuCreate(pGUI, "version_history.txt", "Test");
	else if (name == "url") EnterURLMenuCreate(pGUI);
	else if (name == "install") DMODInstallMenuCreate(pGUI, "http://127.0.0.1:9/nothing.dmod", GetDMODRootPath(), "", true, "Test Quest");
	else if (name == "game" || name == "pause")
	{
		InitDinkPaths(GetBaseAppPath(), "dink", "");
		GameCreate(pGUI, 0, "");
		if (name == "pause") g_menuTestPauseAt = GetTick(TIMER_SYSTEM) + 6000;
	}
	else if (name == "loading" || name == "loadinglong" || name == "loadinglongest")
	{
		//the screen a game shows while it loads, held there
		InitDinkPaths(GetBaseAppPath(), "dink", "");
		string title;
		if (name == "loadinglong") title = "Loading Pilgrim's Quest - Redux ver 2.06";
		if (name == "loadinglongest") title = "Loading The Very Long and Winding Story of a DMOD Whose Author Did Not Know When to Stop Typing Its Name";
		GetMessageManager()->DeleteMessagesToEntity(GameCreate(pGUI, 0, "", title));
	}
	else LogMsg("MenuTest: don't know the menu %s", name.c_str());
}

static void MenuTestUpdate()
{
	if (g_menuTestZoomAt != 0 && GetTick(TIMER_SYSTEM) >= g_menuTestZoomAt)
	{
		g_menuTestZoomAt = 0;
		g_dglo.ToggleView();
	}

	if (g_menuTestViewPromptAt != 0 && GetTick(TIMER_SYSTEM) >= g_menuTestViewPromptAt)
	{
		g_menuTestViewPromptAt = 0;
		ViewPromptCreate();
	}

	if (g_menuTestPressAt != 0 && GetTick(TIMER_SYSTEM) >= g_menuTestPressAt)
	{
		g_menuTestPressAt = 0;
		Entity *pButton = GetEntityRoot()->GetEntityByName(g_menuTestPressName);
		if (pButton)
		{
			VariantList v(CL_Vec2f(0, 0), pButton);
			pButton->GetFunction("OnButtonSelected")->sig_function(&v);
		}
		else LogMsg("MenuTest: no button called %s", g_menuTestPressName.c_str());
	}

	static unsigned int s_nextTourStep = 5000;
	static int s_tourMS = -1, s_tourScreens = 100;
	if (s_tourMS == -1)
	{
		s_tourMS = atoi(GetParmAfter("-tour").c_str());
		vector<string> parms = GetBaseApp()->GetCommandLineParms();
		for (size_t i = 0; i + 2 < parms.size(); i++) if (ToLowerCaseString(parms[i]) == "-tour") s_tourScreens = rt_max(1, atoi(parms[i + 2].c_str()));
	}
	if (s_tourMS > 0 && GetTick(TIMER_SYSTEM) >= s_nextTourStep)
	{
		s_nextTourStep = GetTick(TIMER_SYSTEM) + s_tourMS;
		static int s_visited = 0, s_pictureOf = 0;
		if (s_pictureOf)
		{
			AutoTesterTakePicture(GetSavePath() + "tour_" + toString(s_pictureOf) + ".png");
			s_pictureOf = 0;
		}
		const int screen = DinkTourStep(s_tourScreens);
		if (screen > 0 && ++s_visited % 5 == 1) s_pictureOf = screen;
		if (screen == -1)
		{
			LogMsg("Tour: done, %d screens", s_visited);
			s_tourMS = 0;
			GetApp()->OnExitApp(NULL);
		}
	}

	while (!g_menuTestKeys.empty() && GetTick(TIMER_SYSTEM) >= g_menuTestKeys[0].timeMS)
	{
		MenuTestKey k = g_menuTestKeys[0];
		g_menuTestKeys.erase(g_menuTestKeys.begin());
		if (k.what == 'c')
		{
			DinkLoadPlayerScript("escape"); //the key itself does nothing while the intro plays
			continue;
		}
		if (k.what == 'f')
		{
			GetMessageManager()->SendGUI(MESSAGE_TYPE_GUI_TOGGLE_FULLSCREEN, 0.0f, 0.0f);
			continue;
		}
		if (k.what == 'l')
		{
			const SpriteStruct &dink = g_sprite[1];
			LogMsg("MenuTest: %u ms, map %d, Dink at %d,%d brain %d dir %d seq %d frame %d pseq %d pframe %d active %d nodraw %d freeze %d", k.timeMS,
				g_dglos.g_playerInfo.last_map, dink.x, dink.y, dink.brain, dink.dir, dink.seq, dink.frame, dink.pseq, dink.pframe, (int)dink.active, (int)dink.nodraw, dink.freeze);
			continue;
		}
		if (k.what == 'p')
		{
			AutoTesterTakePicture(GetSavePath() + "keys_" + toString(k.timeMS) + ".png");
			break; //one per frame
		}
		//the two messages a key press gives on every platform
		GetMessageManager()->SendGUI(MESSAGE_TYPE_GUI_CHAR_RAW, (float)k.key, k.what == '+' ? 1.0f : 0.0f);
		if (k.what == '+' && (k.key < 256 || k.key == VIRTUAL_KEY_BACK)) GetMessageManager()->SendGUI(MESSAGE_TYPE_GUI_CHAR, (float)k.key, 1.0f);
	}

	if (g_menuTestCheckAt != 0 && GetTick(TIMER_SYSTEM) >= g_menuTestCheckAt)
	{
		g_menuTestCheckAt = 0;
		MenuTestCheckLayout();
	}

	if (g_menuTestPauseAt == 0 || GetTick(TIMER_SYSTEM) < g_menuTestPauseAt) return;
	g_menuTestPauseAt = 0;
	Entity *pGame = GetEntityRoot()->GetEntityByName("GameMenu");
	if (pGame) PauseMenuCreate(pGame);
}

#endif // MenuTest_h__
