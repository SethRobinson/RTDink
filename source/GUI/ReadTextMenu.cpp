#include "PlatformPrecomp.h"
#include "GUI/MenuLayout.h"
#include "ReadTextMenu.h"
#include "MainMenu.h"
#include "GameMenu.h"
#include "Entity/EntityUtils.h"
#include "dink/dink.h"
#include "PopUpMenu.h"
#include "util/TextScanner.h"
#include "DMODMenu.h"



void ReadTextMenuAddScrollContent(Entity *pParent, TextScanner &t);


void ReadTextMenuOnSelect(VariantList *pVList) //0=vec2 point of click, 1=entity sent from
{
	Entity *pEntClicked = pVList->m_variant[1].GetEntity();
	LogMsg("Clicked %s entity at %s", pEntClicked->GetName().c_str(),pVList->m_variant[1].Print().c_str());
	Entity *pMenu = GetEntityRoot()->GetEntityByName("ReadTextMenu");

	//LogMsg("Clicked %s entity at %s", pEntClicked->GetName().c_str(),pVList->m_variant[0].Print().c_str());

	if (pEntClicked->GetName() == "Back")
	{
		DisableAllButtonsEntity(pMenu);	
		SlideScreen(pEntClicked->GetParent(), false);
		GetMessageManager()->CallEntityFunction(pEntClicked->GetParent(), 500, "OnDelete", NULL);
		DMODMenuCreate(pEntClicked->GetParent()->GetParent(), true);
		return;
	}

	//GetEntityRoot()->PrintTreeAsText(); //useful for debugging
}


void ReadTextMenuAddScrollContent(Entity *pParent)
{
	TextScanner t(pParent->GetVar("textfile")->GetString(), false);

	pParent = pParent->GetEntityByName("scroll_child");

	pParent->RemoveAllEntities();
	float x = 5;
	float y = 0;

	//Entity *pEnt;

	CL_Vec2f vTextBoxPos(MenuColumnX(20),MenuSizeY(y));
	CL_Vec2f vTextBounds(MenuColumnSizeX(434), MenuSizeY(200));
	

	CreateTextBoxEntity(pParent, "", vTextBoxPos, vTextBounds, t.GetAll());
	
    VariantList vList(pParent->GetParent());
	ResizeScrollBounds(&vList);
}


void ReadTextOnPostIntroTransition(VariantList *pVList)
{
	Entity *pBG = pVList->Get(0).GetEntity();
	ReadTextMenuAddScrollContent(pBG);
}

static void ReadTextMenuLayout(Entity *pMenu, bool bScreenChanged)
{
	MoveMenuEntity(pMenu, "Back", MenuColumnX(40), MenuBottomY(BACK_BUTTON_Y));
	if (!bScreenChanged) return;

	CL_Vec2f vProgress = GetMenuScrollProgress(pMenu);
	LayoutMenuScrollArea(pMenu);
	ReadTextMenuAddScrollContent(pMenu);
	SetMenuScrollProgress(pMenu, vProgress);
}

Entity * ReadTextMenuCreate( Entity *pParentEnt, string fileName, string prettyFileName )
{
	
	GetBaseApp()->ClearError();

	Entity *pBG = NULL;
	pBG =  CreateMenuBackground(pParentEnt, "ReadTextMenu");
	AddFocusIfNeeded(pBG, true, 500);
	pBG->AddComponent(new FocusRenderComponent);
	pBG->GetVar("textfile")->Set(fileName);
		
	Entity *pScroll = pBG->AddEntity(new Entity("scroll"));
	LayoutMenuScrollArea(pBG);
	pScroll->AddComponent(new TouchHandlerComponent);

	
	Entity *pLabel = CreateTextLabelEntity(pBG, "Reading "+prettyFileName, GetScreenSizeXf()/2, GetScreenSizeYf()/2, "Updating add-on ReadText list...");
	SetAlignmentEntity(pLabel, ALIGNMENT_CENTER);
	FadeOutAndKillEntity(pLabel, true, 300, 501);


	EntityComponent *pFilter = pScroll->AddComponent(new FilterInputComponent);

	EntityComponent *pScrollComp = pScroll->AddComponent(new ScrollComponent);
	EntityComponent *pScrollBarComp = pScroll->AddComponent(new ScrollBarRenderComponent); 	//also let's add a visual way to see the scroller position
	//pScroll->GetVar("color")->Set(MAKE_RGBA(61,155, 193, 255)); 
	Entity *pScrollChild = pScroll->AddEntity(new Entity("scroll_child"));
	pScrollComp->GetVar("fingerTracking")->Set(uint32(1));

	//EntityComponent *pClip = pScroll->AddComponent(new RenderClipComponent);
	//pClip->GetVar("clipMode")->Set(uint32(RenderClipComponent::CLIP_MODE_BOTTOM));

	CreateMenuBottomBar(pBG);


	//	ZoomFromPositionEntity(pBG, CL_Vec2f(0, -GetScreenSizeYf()), 500);
	//the continue button
	Entity *pEnt;

	//pEnt = CreateOverlayRectEntity(pBG, CL_Rectf(0, GetScreenSizeYf()-offsetFromBottom, GetScreenSizeXf(), 320), MAKE_RGBA(0,0,0,100));

	eFont fontID = FONT_SMALL;

	pEnt = CreateTextButtonEntity(pBG, "Back", 0, 0, "Back", false);
	pEnt->GetFunction("OnButtonSelected")->sig_function.connect(&ReadTextMenuOnSelect);
	SetupTextEntity(pEnt, fontID);
	AddHotKeyToButton(pEnt, VIRTUAL_KEY_BACK);

	SetMenuLayout(pBG, ReadTextMenuLayout);
	SlideScreen(pBG, true, 500);
	pBG->GetFunction("OnPostIntroTransition")->sig_function.connect(&ReadTextOnPostIntroTransition);
	VariantList vList(pBG, string(""));
    GetMessageManager()->CallEntityFunction(pBG, 500, "OnPostIntroTransition", &vList); 

	return pBG;
}