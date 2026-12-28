//  ***************************************************************
//  FPSControlComponent - Creation date: ?/?/2009
//  -------------------------------------------------------------
//  Robinson Technologies Copyright (C) 2009 - All Rights Reserved
//
//  ***************************************************************
//  Programmer(s):  Seth A. Robinson (seth@rtsoft.com)
//  ***************************************************************

#ifndef FPSControlComponent_h__
#define FPSControlComponent_h__

#include "Entity/Component.h"
#include "Entity/Entity.h"
#include "../dink/dink.h"
#include "../TouchStick.h"

//The on-screen joypad (see TouchStick.h for how it feels), and moving with the keyboard or a gamepad
class FPSControlComponent: public EntityComponent
{
public:
	FPSControlComponent();
	virtual ~FPSControlComponent();

	virtual void OnAdd(Entity *pEnt);
	virtual void OnRemove();

private:

	void OnUpdate(VariantList *pVList);
	void OnInput(VariantList *pVList);
	void OnKillingControls(VariantList *pVList);
	void OnArcadeInput(VariantList *pVList);

	void SetupPosition();
	bool IsShowingStatusBar();
	bool IsInPadArea(CL_Vec2f vPos);
	void TakeFinger(int finger);
	void LetGo();
	void SendDirection();
	void ClearKeyInput();
	void UpdatePicture();

	TouchStick m_stick;
	int m_finger; //the touch that steers, or -1
	float m_scale;
	CL_Vec2f m_vDrawPos;
	float m_restTransparency;
	float m_touchTransparency;

	Entity *m_pArrowEnt; //NULL if there is no touch screen
	Entity *m_pKnobEnt;
};

void SendKey(eDinkInput key, bool bIsDown);

#endif // FPSControlComponent_h__