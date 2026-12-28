#include "PlatformPrecomp.h"
#include "GUI/MenuLayout.h"
#include "FPSControlComponent.h"
#include "util/GLESUtils.h"
#include "Entity/EntityUtils.h"
#include "BaseApp.h"
#include "GUI/GameMenu.h"

#define C_GUI_FADE_OUT_TIMER 400
#define C_GUI_FADE_IN_TIMER 150

//joypad.rttex is 256x256, this is how far the arrows reach from its middle
const float C_PAD_IMAGE_RADIUS = 112;

//The controls are made again when the status bar, the view and such change.  This hands a thumb that is
//steering right then over to the new pad, otherwise Dink would stop until it's put down again.
struct PadHandOver
{
	bool m_bValid;
	uint32 m_finger;
	float m_baseX, m_baseY;
};

static PadHandOver g_padHandOver = { false, 0, 0, 0 };

static void OnInputWatchHandOver(VariantList *pVList)
{
	int msg = (int)pVList->Get(0).GetFloat();
	if (msg != MESSAGE_TYPE_GUI_CLICK_START && msg != MESSAGE_TYPE_GUI_CLICK_END) return;
	if (pVList->Get(2).GetUINT32() == g_padHandOver.m_finger) g_padHandOver.m_bValid = false; //not the same touch anymore
}

FPSControlComponent::FPSControlComponent()
{
	SetName("FPSControl");
	m_pArrowEnt = NULL;
	m_pKnobEnt = NULL;
	m_finger = -1;
	m_restTransparency = m_touchTransparency = 0;
}

FPSControlComponent::~FPSControlComponent()
{
}

void FPSControlComponent::OnAdd(Entity *pEnt)
{
	EntityComponent::OnAdd(pEnt);

	GetParent()->GetFunction("OnUpdate")->sig_function.connect(1, boost::bind(&FPSControlComponent::OnUpdate, this, _1));
	GetBaseApp()->m_sig_arcade_input.connect(1, boost::bind(&FPSControlComponent::OnArcadeInput, this, _1));	

	if (!GetApp()->GetUsingTouchScreen()) return;

	m_restTransparency = GetApp()->GetVar("gui_transparency")->GetFloat();
	m_touchTransparency = rt_max(0.5f, m_restTransparency);

	SetupPosition();

	m_pArrowEnt = CreateOverlayEntity(GetParent(), "arrow_gui", "interface/large/joypad.rttex", 0, 0);
	m_pKnobEnt = CreateOverlayEntity(GetParent(), "arrow_knob", "interface/large/joypad_knob.rttex", 0, 0);

	Entity *pParts[2] = { m_pArrowEnt, m_pKnobEnt };
	for (int i = 0; i < 2; i++)
	{
		SetAlignmentEntity(pParts[i], ALIGNMENT_CENTER);
		SetScale2DEntity(pParts[i], CL_Vec2f(m_scale, m_scale));
		SetAlphaEntity(pParts[i], 0);
		FadeEntity(pParts[i], true, m_restTransparency, 300, 0);
	}
	m_vDrawPos = CL_Vec2f(m_stick.GetBaseX(), m_stick.GetBaseY());
	UpdatePicture();

	//we do the touches ourselves, the pad can be used from a much bigger area than its picture
	GetParent()->GetFunction("OnInput")->sig_function.connect(1, boost::bind(&FPSControlComponent::OnInput, this, _1));

	//for speed, we've disabled movement message handling in App.cpp, but we actually want them just here, so we'll hardwire it
	AddInputMovementFocusIfNeeded(GetParent());
	GetParent()->GetParent()->GetFunction("OnKillingControls")->sig_function.connect(1, boost::bind(&FPSControlComponent::OnKillingControls, this, _1));	

	static bool bWatching = false;
	if (!bWatching)
	{
		bWatching = true;
		GetBaseApp()->m_sig_input.connect(&OnInputWatchHandOver);
	}

	ClearKeyInput();

	if (g_padHandOver.m_bValid)
	{
		g_padHandOver.m_bValid = false;
		TouchTrackInfo *pTouch = GetBaseApp()->GetTouch(g_padHandOver.m_finger);
		if (pTouch && pTouch->IsDown() && !pTouch->WasHandled())
		{
			TakeFinger(g_padHandOver.m_finger);
			m_stick.PressAround(g_padHandOver.m_baseX, g_padHandOver.m_baseY, pTouch->GetPos().x, pTouch->GetPos().y);
			SendDirection();
		}
	}
}

void FPSControlComponent::OnRemove()
{
	if (m_finger != -1)
	{
		TouchTrackInfo *pTouch = GetBaseApp()->GetTouch(m_finger);
		if (pTouch) pTouch->SetWasHandled(false);
		m_finger = -1;
		ClearKeyInput();
	}
	EntityComponent::OnRemove();
}

void FPSControlComponent::SetupPosition()
{
	//A phone is always about 65 mm high when it's held sideways, whatever its screen has to say about
	//pixels, so the pad needs a third of that to fit a thumb.  Tablets are at least twice as high.  They
	//can be told apart by their shape: phones are 16:9 or longer, tablets shorter than that.
	bool bTest = GetApp()->DoesCommandLineParmExist("-touch"); //the layout test, see MenuTest.h
	float phone = 0;
	if (!IsDesktop() || bTest) phone = rt_min(1.0f, rt_max(0.0f, (MenuExtraX() - 256.0f) / 80.0f));

	m_scale = 0.78f + phone*0.39f;
	float radius = C_PAD_IMAGE_RADIUS*m_scale;

	CL_Vec2f vHome(119, (float)(IsShowingStatusBar() ? 550 : 571));
	if (phone > 0)
	{
		//next to the game's picture if there is room, away from the camera cutout
		float strip = MenuExtraX()/2;
		float x = rt_max(radius + 20, rt_min(strip - radius - 8, 190.0f));
		vHome += (CL_Vec2f(x, 560) - vHome)*phone;
	}
	//It may still be too close to the cutout.  That's a pill in the middle of the side, so the round pad doesn't have
	//to stay out of the whole strip
	if (MenuSideInset() > 0) vHome.x = rt_max(vHome.x, MenuSideInset() + radius*0.78f);
	vHome.y += MenuExtraY();
	vHome.x = FlipXIfNeeded(vHome.x);

	m_stick.SetHome(vHome.x, vHome.y, radius);
	m_stick.SetLimits(radius*0.6f, radius*0.6f, GetScreenSizeXf() - radius*0.6f, GetScreenSizeYf() - radius*0.6f);
}

bool FPSControlComponent::IsShowingStatusBar()
{
	return g_dglo.GetActiveView() != DinkGlobals::VIEW_ZOOMED && IsDrawingDinkStatusBar();
}

//The part of the screen that belongs to the thumb: its side of the screen, without the top row and
//without the other things that can be touched there, like the magic icon in the status bar.
bool FPSControlComponent::IsInPadArea(CL_Vec2f vPos)
{
	if (vPos.y < MenuSizeY(95)) return false;
	if (FlipXIfNeeded(vPos.x) > GetScreenSizeXf()*0.42f) return false;

	EntityList *pChildren = GetParent()->GetParent()->GetChildren();
	for (EntityList::iterator itor = pChildren->begin(); itor != pChildren->end(); itor++)
	{
		if (!(*itor)->GetComponentByName("Button2D", true)) continue;
		CL_Vec2f vSize = (*itor)->GetVar("size2d")->GetVector2();
		CL_Vec2f vTopLeft = (*itor)->GetVar("pos2d")->GetVector2() - GetAlignmentOffset(vSize, eAlignment((*itor)->GetVar("alignment")->GetUINT32()));
		if (CL_Rectf(vTopLeft, CL_Sizef(vSize.x, vSize.y)).contains(vPos)) return false;
	}
	return true;
}

void FPSControlComponent::OnInput(VariantList *pVList)
{
	eMessageType msg = eMessageType(int(pVList->Get(0).GetFloat()));
	if (msg != MESSAGE_TYPE_GUI_CLICK_START && msg != MESSAGE_TYPE_GUI_CLICK_MOVE && msg != MESSAGE_TYPE_GUI_CLICK_END) return;
	if (!m_pArrowEnt || pVList->Get(2).GetType() != Variant::TYPE_UINT32) return;

	CL_Vec2f vPos = pVList->Get(1).GetVector2();
	int finger = (int)pVList->Get(2).GetUINT32();

	if (msg == MESSAGE_TYPE_GUI_CLICK_END)
	{
		if (finger == m_finger) LetGo();
		return;
	}

	if (finger == m_finger)
	{
		m_stick.Move(vPos.x, vPos.y);
		SendDirection();
		return;
	}

	//a new one.  A thumb that slides in from somewhere else and wasn't used by anything there is fine too
	if (m_finger != -1) return;
	TouchTrackInfo *pTouch = GetBaseApp()->GetTouch(finger);
	if (!pTouch || pTouch->WasHandled() || !IsInPadArea(vPos)) return;

	TakeFinger(finger);
	m_stick.Press(vPos.x, vPos.y);
	SendDirection();
}

void FPSControlComponent::TakeFinger(int finger)
{
	m_finger = finger;
	GetBaseApp()->GetTouch(finger)->SetWasHandled(true, GetParent());
	FadeEntity(m_pArrowEnt, false, m_touchTransparency, C_GUI_FADE_IN_TIMER);
	FadeEntity(m_pKnobEnt, false, m_touchTransparency, C_GUI_FADE_IN_TIMER);
}

void FPSControlComponent::LetGo()
{
	m_finger = -1;
	m_stick.Release();
	ClearKeyInput();
	FadeEntity(m_pArrowEnt, false, m_restTransparency, C_GUI_FADE_OUT_TIMER);
	FadeEntity(m_pKnobEnt, false, m_restTransparency, C_GUI_FADE_OUT_TIMER);
}

void FPSControlComponent::OnKillingControls(VariantList *pVList)
{
	if (m_finger != -1)
	{
		g_padHandOver.m_bValid = true;
		g_padHandOver.m_finger = m_finger;
		g_padHandOver.m_baseX = m_stick.GetBaseX();
		g_padHandOver.m_baseY = m_stick.GetBaseY();

		TouchTrackInfo *pTouch = GetBaseApp()->GetTouch(m_finger);
		if (pTouch) pTouch->SetWasHandled(false);
		m_finger = -1;
		ClearKeyInput(); //the new pad presses it again in the same frame if there is one
	}

	//it only fades out from here
	RemoveFocusIfNeeded(GetParent());
	m_pArrowEnt = NULL;
	m_pKnobEnt = NULL;
}

void FPSControlComponent::SendDirection()
{
	ClearKeyInput();
	switch (m_stick.GetDir())
	{
	case TouchStick::DIR_UP:  SendKey(DINK_INPUT_UP, true); break;
	case TouchStick::DIR_UP_RIGHT:  SendKey(DINK_INPUT_RIGHT, true); SendKey(DINK_INPUT_UP, true); break;
	case TouchStick::DIR_RIGHT:  SendKey(DINK_INPUT_RIGHT, true); break;
	case TouchStick::DIR_DOWN_RIGHT:  SendKey(DINK_INPUT_RIGHT, true); SendKey(DINK_INPUT_DOWN, true);  break;
	case TouchStick::DIR_DOWN:  SendKey(DINK_INPUT_DOWN, true);  break;
	case TouchStick::DIR_DOWN_LEFT:  SendKey(DINK_INPUT_DOWN, true);  SendKey(DINK_INPUT_LEFT, true);  break;
	case TouchStick::DIR_LEFT:  SendKey(DINK_INPUT_LEFT, true);  break;
	case TouchStick::DIR_UP_LEFT:  SendKey(DINK_INPUT_LEFT, true);  SendKey(DINK_INPUT_UP, true);  break;
	}
}

void FPSControlComponent::UpdatePicture()
{
	float knobX, knobY;
	m_stick.GetKnobOffset(&knobX, &knobY);
	m_pArrowEnt->GetVar("pos2d")->Set(m_vDrawPos);
	m_pKnobEnt->GetVar("pos2d")->Set(m_vDrawPos + CL_Vec2f(knobX, knobY));
}

void FPSControlComponent::OnUpdate(VariantList *pVList)
{
	if (!m_pArrowEnt) return;

	if (m_finger != -1)
	{
		TouchTrackInfo *pTouch = GetBaseApp()->GetTouch(m_finger);
		if (!pTouch || !pTouch->IsDown()) LetGo(); //something else on the screen got the message
	}

	CL_Vec2f vTarget(m_stick.GetBaseX(), m_stick.GetBaseY());
	if (m_finger != -1)
	{
		m_vDrawPos = vTarget;
	}
	else
	{
		m_vDrawPos += (vTarget - m_vDrawPos)*0.25f; //glide back
	}
	UpdatePicture();
}

void SendKey(eDinkInput key, bool bIsDown)
{
	if (bIsDown)
	{
		g_dglo.m_dirInput[key] = true;
		g_dglo.m_dirInputFinished[key] = false; //make sure it wasn't scheduled to stop pressing
	} else
	{
		g_dglo.m_dirInputFinished[key] = true;
	}
}

void FPSControlComponent::OnArcadeInput(VariantList *pVList)
{
	int vKey = pVList->Get(0).GetUINT32();
	bool bIsDown = pVList->Get(1).GetUINT32() != 0;

	//LogMsg("Key %d, down is %d", vKey, int(bIsDown));
	switch (vKey)
	{
	case VIRTUAL_KEY_DIR_LEFT:
		SendKey(DINK_INPUT_LEFT, bIsDown);
		break;

	case VIRTUAL_KEY_DIR_RIGHT:
		SendKey(DINK_INPUT_RIGHT, bIsDown);
		break;

	case VIRTUAL_KEY_DIR_UP:
		SendKey(DINK_INPUT_UP, bIsDown);
		break;

	case VIRTUAL_KEY_DIR_DOWN:
		SendKey(DINK_INPUT_DOWN, bIsDown);
		break;
	}
}

void FPSControlComponent::ClearKeyInput()
{
	SendKey(DINK_INPUT_UP, false);
	SendKey(DINK_INPUT_DOWN, false);
	SendKey(DINK_INPUT_LEFT, false);
	SendKey(DINK_INPUT_RIGHT, false);
}
