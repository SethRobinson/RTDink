#include "PlatformPrecomp.h"
#include "GUI/MenuLayout.h"
#include "EnterURLMenu.h"
#include "Entity/EntityUtils.h"
#include "DMODMenu.h"
#include "DMODInstallMenu.h"
#include "dink/dink.h"
#include "PopUpMenu.h"

void EnterURLMenuOnSelect(VariantList *pVList) //0=vec2 point of click, 1=entity sent from
{
	Entity *pEntClicked = pVList->m_variant[1].GetEntity();

	Entity *pMenu = pEntClicked->GetParent();
	//LogMsg("Clicked %s entity at %s", pEntClicked->GetName().c_str(),pVList->m_variant[0].Print().c_str());

	if (pEntClicked->GetName() == "Back")
	{
		//slide it off the screen and then kill the whole menu tree
		pEntClicked->GetParent()->RemoveComponentByName("FocusInput");
		DisableAllButtonsEntity(pMenu);
		SlideScreen(pEntClicked->GetParent(), false);
		GetMessageManager()->CallEntityFunction(pEntClicked->GetParent(), 500, "OnDelete", NULL);
		DMODMenuCreate(pEntClicked->GetParent()->GetParent(), true);
	}


	if (pEntClicked->GetName() == "Continue")
	{
		string name = GetEntityRoot()->GetEntityByName("name_input_box")->GetComponentByName("InputTextRender")->GetVar("text")->GetString();
		DisableAllButtonsEntity(pMenu);
		GetApp()->GetVar("dmod_download_url")->Set(name); //save it to our database so we can remember the default
		LogMsg("Read %s for the name", GetApp()->GetVar("name")->GetString().c_str());
		SlideScreen(pEntClicked->GetParent(), false);
		GetMessageManager()->CallEntityFunction(pEntClicked->GetParent(), 500, "OnDelete", NULL);
		
		DMODInstallMenuCreate(pEntClicked->GetParent()->GetParent(), GetApp()->GetVar("dmod_download_url")->GetString(), GetDMODRootPath() );
	}

	if (pEntClicked->GetName() == "paste")
	{
		string text = GetClipboardText();

		if (!text.empty())
		{
			GetEntityRoot()->GetEntityByName("name_input_box")->GetComponentByName("InputTextRender")->GetVar("text")->Set(""); //clear it first
			GetMessageManager()->SendGUI(MESSAGE_TYPE_GUI_PASTE, Variant(text), 0); 
		} else
		{
			//kill the keyboard
			GetEntityRoot()->GetEntityByName("name_input_box")->GetComponentByName("InputTextRender")->GetFunction("CloseKeyboard")->sig_function(NULL);
			PopUpCreate(pMenu, "Paste buffer is currently empty.", "", "cancel", "Continue", "", "", false);

		}
	}
}

static void AddEnterURLText(Entity *pMenu)
{
	string msg = "Enter a URL to a .dmod file to download and install.  (example: https://rtsoft.com/NewQuest.dmod )";

	switch (GetEmulatedPlatformID())
	{
		case PLATFORM_ID_WINDOWS:
			msg = "Enter a URL to a .dmod file to download and install.  (example: https://rtsoft.com/NewQuest.dmod ) Use Ctrl-V to paste from the clipboard.";
		break;

		default:
			break; //the default message is fine for the rest
	}

	CreateTextBoxEntity(pMenu, "text", CL_Vec2f(0, 0), CL_Vec2f(MenuColumnSizeX(384), MenuSizeY(234)), msg);
}

static void EnterURLMenuLayout(Entity *pMenu, bool bScreenChanged)
{
	//wrap it again for the new width
	pMenu->RemoveEntityByName("text");
	AddEnterURLText(pMenu);

	Entity *pInput = pMenu->GetEntityByName("name_input_box");
	pInput->GetVar("size2d")->Set(CL_Vec2f(MenuColumnSizeX(450), GetSize2DEntity(pInput).y));

	float x = (float)(int)MenuColumnX(25);
	float y = MenuSizeY(65);

	MoveMenuEntity(pMenu, "title", x, MenuSizeY(40));
	MoveMenuEntity(pMenu, "text", x, y);
	MoveMenuEntity(pMenu, "name_input_box", x, y + MenuSizeX(49));
	MoveMenuEntity(pMenu, "paste", x, y + MenuSizeX(80));
	MoveMenuEntity(pMenu, "Back", MenuColumnX(25), MenuBottomY(284));
	MoveMenuEntity(pMenu, "Continue", MenuColumnX(356), MenuBottomY(284));
}

Entity * EnterURLMenuCreate(Entity *pParentEnt)
{
	Entity *pBG = CreateMenuBackground(pParentEnt, "EnterURLMenu");
	AddFocusIfNeeded(pBG);

	Entity *pButtonEntity;
	CL_Vec2f vTextAreaPos(0, 0); //EnterURLMenuLayout does the placing

	string title = "`$Add-On Download from URL";
	pButtonEntity = CreateTextLabelEntity(pBG, "title", vTextAreaPos.x, vTextAreaPos.y, title);
	pButtonEntity->GetComponentByName("TextRender")->GetVar("font")->Set(uint32(FONT_LARGE));
	pButtonEntity->GetVar("scale2d")->Set(CL_Vec2f(0.6f, 0.6f));

	pButtonEntity = CreateTextButtonEntity(pBG, "Back", 0, 0, "Back", false);
	pButtonEntity->GetFunction("OnButtonSelected")->sig_function.connect(&EnterURLMenuOnSelect);
	AddHotKeyToButton(pButtonEntity, VIRTUAL_KEY_BACK);


	//the continue button
	pButtonEntity = CreateTextButtonEntity(pBG, "Continue", 0, 0, "Continue", false);
	pButtonEntity->GetShared()->GetFunction("OnButtonSelected")->sig_function.connect(&EnterURLMenuOnSelect);

	//create button for pasting
if (GetEmulatedPlatformID() != PLATFORM_ID_WEBOS)
{
	pButtonEntity = CreateTextButtonEntity(pBG, "paste", vTextAreaPos.x, vTextAreaPos.y, "[tap here to paste]");
	pButtonEntity->GetShared()->GetFunction("OnButtonSelected")->sig_function.connect(&EnterURLMenuOnSelect);
}

	//create input box

	pButtonEntity = CreateInputTextEntity(pBG, "name_input_box", vTextAreaPos.x, vTextAreaPos.y, GetApp()->GetShared()->GetVarWithDefault("dmod_download_url", string(""))->GetString(),
		MenuColumnSizeX(450), 0);
	pButtonEntity->GetComponentByName("InputTextRender")->GetVar("inputLengthMax")->Set(uint32(255));
	pButtonEntity->GetComponentByName("InputTextRender")->GetVar("filtering")->Set(uint32(InputTextRenderComponent::FILTERING_LOOSE));
	pButtonEntity->GetComponentByName("InputTextRender")->GetVar("inputType")->Set(uint32(InputTextRenderComponent::INPUT_TYPE_URL));
	//pButtonEntity->GetComponentByName("InputTextRender")->GetVar("font")->Set(uint32(FONT_LARGE));
	
	
	if (IsDesktop())
		pButtonEntity->GetComponentByName("InputTextRender")->GetFunction("ActivateKeyboard")->sig_function(NULL); //give it focus
	

	//a way to get our CreateTextBox function called in 500 seconds, but not called if the entity doesn't exist at that time

	SetMenuLayout(pBG, EnterURLMenuLayout);
	SlideScreen(pBG, true);
	return pBG;
}


