#include "PlatformPrecomp.h"
#include "GUI/MenuLayout.h"
#include "LoadMenu.h"
#include "Entity/EntityUtils.h"
#include "MainMenu.h"
#include "dink/dink.h"
#include "GameMenu.h"

#define C_SAVE_GAME_COUNT 10

void LoadMenuOnSelect(VariantList *pVList) //0=vec2 point of click, 1=entity sent from
{
	Entity *pEntClicked = pVList->m_variant[1].GetEntity();
	Entity *pMenu = pEntClicked->GetParent()->GetParent(); //the buttons are in "slots"

	LogMsg("Clicked %s entity", pEntClicked->GetName().c_str());

	if (pEntClicked->GetName() == "Back")
	{
		//slide it off the screen and then kill the whole menu tree
		SlideScreen(pMenu, false);
		GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
		MainMenuCreate(pMenu->GetParent());
		//LoadMenuCreate(GetParent()
	}

	int num = (int)atol(pEntClicked->GetName().c_str());

	if (num > 0)
	{
		//let's load this sucka
		DisableAllButtonsEntity(pMenu);
		SlideScreen(pMenu, false);
		GetMessageManager()->CallEntityFunction(pMenu, 500, "OnDelete", NULL);
		
		if (num == 10)
		{
			string fName = GetSavePath()+"dink/"+"autosave.dat";
			GameCreate(pMenu->GetParent(), 0, fName);
			
		} else
		{
			GameCreate(pMenu->GetParent(), num, "");
		}
		
	}
	//GetEntityRoot()->PrintTreeAsText(); //useful for Loading
}

void SetupLoadButton(Entity *pParent, int x, float *pY, int gameID)
{
	gameID++; //it's 1 based, not 0 based

	const float ySpacer = 46;
	if (gameID > 5) x += 200;

	char stTemp[256];
	char stFormatted[256];
	string clickKey = ""; //none
	int gameTime;
	
	if (gameID == 10)
	{
		string autoSave = DinkGetSavePath() + "autosave.dat";

		if (!FileExists(autoSave))
		{
			sprintf(stFormatted, "Auto Save - None yet");
		} else
		{
			gameTime = 0;
			string description = "Unknown";

			VariantDB db;
			bool bFileExisted = false;

			if (db.Load(DinkGetSavePath()+"autosavedb.dat", &bFileExisted, false) && bFileExisted )
			{
				gameTime = db.GetVar("minutes")->GetUINT32();
				description = db.GetVar("description")->GetString();
			}


			sprintf(stFormatted, "Auto Save - %d:%02d - %s", (gameTime / 60), gameTime - ((gameTime / 60) * 60), description.c_str());
		clickKey = toString(gameID);
		}
	} else
	
	if (load_game_small(gameID, stTemp, &gameTime))
	{
		sprintf(stFormatted, "Slot %d - %d:%02d - %s", gameID, (gameTime / 60), gameTime - ((gameTime / 60) * 60) , stTemp);
		clickKey = toString(gameID);
	} else
	{
		sprintf(stFormatted, "Slot %d - Empty", gameID);
	}
	
	string butText = stFormatted;
	Entity * pButtonEntity = CreateTextButtonEntity(pParent, clickKey, MenuColumnX((float)x), MenuSizeY(*pY), butText, false); *pY += ySpacer;
	pButtonEntity->GetShared()->GetFunction("OnButtonSelected")->sig_function.connect(&LoadMenuOnSelect);
	//pButtonEntity->GetVar("alignment")->Set(uint32(ALIGNMENT_CENTER));
}

static void LoadMenuLayout(Entity *pMenu, bool bScreenChanged)
{
	Entity *pSlots = pMenu->GetEntityByName("slots");
	pSlots->RemoveAllEntities();
	pSlots->GetVar("pos2d")->Set(CL_Vec2f(0, (float)(int)(MenuExtraY()/2)));

	Entity *pButtonEntity;
	float x = 80;
	float yStart = 40;
	float y = yStart;

	for (int i=0; i < C_SAVE_GAME_COUNT; i++)
	{
		if (i == 5) y = yStart;

		SetupLoadButton(pSlots, (int)x, &y, i);
	}

	pButtonEntity = CreateTextButtonEntity(pSlots, "Back", MenuColumnX(x), MenuSizeY(y), "Back");
	pButtonEntity->GetShared()->GetFunction("OnButtonSelected")->sig_function.connect(&LoadMenuOnSelect);
}

Entity * LoadMenuCreate(Entity *pParentEnt)
{
	Entity *pBG = CreateMenuBackground(pParentEnt, "LoadMenu");
	AddFocusIfNeeded(pBG, true);

	pBG->AddEntity(new Entity("slots"));
	SetMenuLayout(pBG, LoadMenuLayout);

	SlideScreen(pBG, true, 500);
	return pBG;
}
