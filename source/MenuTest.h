#ifndef MenuTest_h__
#define MenuTest_h__

//Opens one menu directly, so scripts can take a picture of every menu at any window shape (see
//script\TestMenus.ps1).  Does nothing without the parm:
//
//  -showmenu <name>   main, about, options, dmod, browse, load, readtext, url, install, popup1, popup2,
//                     popup3, log, debug, game, loading, pause.  Add "-touch" for the touch screen version.
//  -zoomview          the game fills the whole screen, without the status bar
//  -iconsleft         the touch controls for left handed players
//  -nowarning         the debug menu without its warning popup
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

static string g_menuTestName;
static uint32 g_menuTestPauseAt = 0;
static uint32 g_menuTestZoomAt = 0;
static uint32 g_menuTestCheckAt = 0;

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

	if (!bWholeScreen && (bText || bBox || pEnt->GetComponentByName("Button2D")))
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
		if (ToLowerCaseString(parms[i]) == "-iconsleft") GetApp()->GetShared()->GetVar("buttons")->Set(uint32(1));
		if (ToLowerCaseString(parms[i]) == "-zoomview") g_menuTestZoomAt = GetTick(TIMER_SYSTEM) + 3500;
		if (ToLowerCaseString(parms[i]) == "-nowarning") GetApp()->GetVar("cheat_warning")->Set(uint32(1));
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
	else if (name == "loading")
	{
		//the screen a game shows while it loads, held there
		InitDinkPaths(GetBaseAppPath(), "dink", "");
		GetMessageManager()->DeleteMessagesToEntity(GameCreate(pGUI, 0, ""));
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
