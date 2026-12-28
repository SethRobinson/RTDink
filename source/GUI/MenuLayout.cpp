#include "PlatformPrecomp.h"
#include "MenuLayout.h"
#include "Entity/EntityUtils.h"
#include "Renderer/SurfaceAnim.h"
#include "BaseApp.h"
#include "dink/dink.h"

float MenuExtraX() { return rt_max(0.0f, GetScreenSizeXf() - C_MENU_SCREEN_X); }
float MenuExtraY() { return rt_max(0.0f, GetScreenSizeYf() - C_MENU_SCREEN_Y); }

//the same rounding as iPhoneMapX/Y
float MenuSizeX(float x) { return (int)(x*C_MENU_SCREEN_X)/480.0f; }
float MenuSizeY(float y) { return (int)(y*C_MENU_SCREEN_Y)/320.0f; }

static float GetColumnWidth()
{
	return C_MENU_SCREEN_X + rt_min(MenuExtraX()*0.5f, 376.0f);
}

float MenuColumnSizeX(float x) { return (int)(x*GetColumnWidth())/480.0f; }
float MenuColumnX(float x) { return (float)(int)((GetScreenSizeXf() - GetColumnWidth())/2) + MenuColumnSizeX(x); }
float MenuBottomY(float y) { return GetScreenSizeYf() - C_MENU_SCREEN_Y + MenuSizeY(y); }

float MenuSideInset()
{
	rtRectf r = GetScreenSafeInsets();
	return ceilf(rt_max(r.left, r.right));
}
float MenuTopInset() { return ceilf(GetScreenSafeInsets().top); }

static boost::signals2::signal<void ()> g_sigInsetsChanged;

void UpdateMenuInsets()
{
	static CL_Vec2f s_vLast(0, 0);
	CL_Vec2f vNow(MenuSideInset(), MenuTopInset());
	if (vNow == s_vLast) return;
	s_vLast = vNow;
	LogMsg("The camera and corners need %.0f at the sides and %.0f at the top", vNow.x, vNow.y);
	g_dglo.m_bForceControlsRebuild = true;
	g_sigInsetsChanged();
}

float MenuBarExtraX() { return (float)(int)rt_min(MenuExtraX()*0.6f, 420.0f); }
float MenuBarX(float x) { return (float)(int)((MenuExtraX() - MenuBarExtraX())/2) + MenuSizeX(x); }

//Draws a picture so it covers the whole screen (or a strip of it), or makes a bar wider.  It has the
//name and the variables of an OverlayRenderComponent that AnimateEntity and SetupAnimEntity need.
class WideImageComponent: public EntityComponent
{
public:

	enum eMode
	{
		MODE_MIRROR, //one copy at the bottom center of the screen, mirrored copies around it
		MODE_MIRROR_X, //the same, but only one row
		MODE_WIDE_BAR
	};

	WideImageComponent(eMode mode, float stretchStart = 0, float stretchEnd = 0, float extraWidth = 0)
	{
		SetName("OverlayRender");
		m_mode = mode;
		m_stretchStart = stretchStart;
		m_stretchEnd = stretchEnd;
		m_extraWidth = extraWidth;
		m_pTex = NULL;
	}

	virtual void OnAdd(Entity *pEnt)
	{
		EntityComponent::OnAdd(pEnt);
		m_pPos2d = &GetParent()->GetVar("pos2d")->GetVector2();
		m_pColor = &GetParent()->GetVarWithDefault("color", Variant(MAKE_RGBA(255,255,255,255)))->GetUINT32();
		m_pColorMod = &GetParent()->GetVarWithDefault("colorMod", Variant(MAKE_RGBA(255,255,255,255)))->GetUINT32();
		m_pAlpha = &GetParent()->GetVarWithDefault("alpha", Variant(1.0f))->GetFloat();
		m_pFrameX = &GetVar("frameX")->GetUINT32();
		m_pFrameY = &GetVar("frameY")->GetUINT32();

		GetFunction("SetupAnim")->sig_function.connect(1, boost::bind(&WideImageComponent::SetupAnim, this, _1));
		GetVar("fileName")->GetSigOnChanged()->connect(boost::bind(&WideImageComponent::OnFileNameChanged, this, _1));
		GetParent()->GetFunction("OnRender")->sig_function.connect(1, boost::bind(&WideImageComponent::OnRender, this, _1));
	}

private:

	void OnFileNameChanged(Variant *pDataObject)
	{
		m_pTex = GetResourceManager()->GetSurfaceAnim(pDataObject->GetString());
		if (!m_pTex || !m_pTex->IsLoaded()) return;

		CL_Vec2f vSize = m_pTex->GetFrameSize();
		if (m_mode == MODE_WIDE_BAR) vSize.x += m_extraWidth;
		GetParent()->GetVar("size2d")->Set(vSize);
	}

	void SetupAnim(VariantList *pVList)
	{
		if (!m_pTex) return;
		GetVar("totalFramesX")->Set(pVList->m_variant[0].GetUINT32());
		GetVar("totalFramesY")->Set(pVList->m_variant[1].GetUINT32());
		m_pTex->SetupAnim(pVList->m_variant[0].GetUINT32(), pVList->m_variant[1].GetUINT32());
	}

	void OnRender(VariantList *pVList)
	{
		if (!m_pTex || !m_pTex->IsLoaded() || *m_pAlpha <= 0.01f) return;

		unsigned int color = ColorCombine(*m_pColor, *m_pColorMod, *m_pAlpha);
		CL_Vec2f vPos = pVList->m_variant[0].GetVector2() + *m_pPos2d;
		CL_Vec2f vSize = m_pTex->GetFrameSize();

		if (m_mode == MODE_WIDE_BAR)
		{
			if (m_extraWidth <= 0)
			{
				m_pTex->BlitAnim(vPos.x, vPos.y, 0, 0, color);
				return;
			}
			DrawPart(vPos, 0, 0, m_stretchStart, 0, color);
			DrawPart(vPos, m_stretchStart, 0, m_stretchEnd - m_stretchStart, m_extraWidth, color);
			DrawPart(vPos, m_stretchEnd, m_extraWidth, vSize.x - m_stretchEnd, 0, color);
			return;
		}

		//the middle one is where it always was on a 4:3 screen
		float startX = (float)(int)((GetScreenSizeXf() - vSize.x)/2);
		float startY = GetScreenSizeYf() - vSize.y;
		int columns = (int)ceilf(rt_max(0.0f, startX)/vSize.x);
		int rows = m_mode == MODE_MIRROR ? (int)ceilf(rt_max(0.0f, startY)/vSize.y) : 0;

		for (int row = 0; row <= rows; row++)
		{
			for (int column = -columns; column <= columns + 1; column++)
			{
				float x = startX + column*vSize.x;
				if (x >= GetScreenSizeXf()) break;

				if (row == 0 && column == 0)
				{
					m_pTex->BlitAnim(vPos.x + x, vPos.y + startY, *m_pFrameX, *m_pFrameY, color);
				}
				else
				{
					DrawCopy(vPos, CL_Vec2f(x, startY - row*vSize.y), (column & 1) != 0, (row & 1) != 0, color);
				}
			}
		}
	}

	//Only the part that is inside the menu's own screen.  When menus slide, the one next to it is there, and
	//anything sticking out would cover it.
	void DrawCopy(CL_Vec2f vMenuPos, CL_Vec2f vOffset, bool bFlipX, bool bFlipY, unsigned int color)
	{
		CL_Vec2f vSize = m_pTex->GetFrameSize();
		float left = rt_max(0.0f, -vOffset.x);
		float top = rt_max(0.0f, -vOffset.y);
		float right = rt_min(vSize.x, GetScreenSizeXf() - vOffset.x);
		float bottom = rt_min(vSize.y, GetScreenSizeYf() - vOffset.y);
		if (left >= right || top >= bottom) return;

		CL_Vec2f vStart = vMenuPos + vOffset;
		rtRectf dst(vStart.x + left, vStart.y + top, vStart.x + right, vStart.y + bottom);

		rtRectf src(left, top, right, bottom);
		if (bFlipX) { src.left = vSize.x - left; src.right = vSize.x - right; }
		if (bFlipY) { src.top = vSize.y - top; src.bottom = vSize.y - bottom; }
		src.AdjustPosition(vSize.x * *m_pFrameX, vSize.y * *m_pFrameY);

		m_pTex->BlitEx(dst, src, color);
	}

	void DrawPart(CL_Vec2f vPos, float srcX, float offsetX, float width, float extraWidth, unsigned int color)
	{
		float height = m_pTex->GetFrameHeight();
		rtRectf src(srcX, 0, srcX + width, height);
		rtRectf dst(vPos.x + srcX + offsetX, vPos.y, vPos.x + srcX + offsetX + width + extraWidth, vPos.y + height);
		m_pTex->BlitEx(dst, src, color);
	}

	eMode m_mode;
	float m_stretchStart, m_stretchEnd, m_extraWidth;
	SurfaceAnim *m_pTex; //belongs to the resource manager
	CL_Vec2f *m_pPos2d;
	uint32 *m_pColor, *m_pColorMod;
	float *m_pAlpha;
	uint32 *m_pFrameX, *m_pFrameY;
};

static Entity * CreateWideImage(Entity *pParentEnt, const string &name, const string &fileName, WideImageComponent *pComp)
{
	Entity *pEnt = pParentEnt->AddEntity(new Entity(name));
	pEnt->AddComponent(pComp);
	pComp->GetVar("fileName")->Set(fileName);
	return pEnt;
}

Entity * CreateMenuBackground(Entity *pParentEnt, string name)
{
	return CreateWideImage(pParentEnt, name, ReplaceWithDeviceNameInFileName("interface/iphone/bkgd_stone.rttex"),
		new WideImageComponent(WideImageComponent::MODE_MIRROR));
}

Entity * CreateMenuBottomBar(Entity *pParentEnt)
{
	return CreateWideImage(pParentEnt, "bottom_bar", ReplaceWithDeviceNameInFileName("interface/iphone/bg_stone_overlay.rttex"),
		new WideImageComponent(WideImageComponent::MODE_MIRROR_X));
}

Entity * CreateMenuFire(Entity *pParentEnt, string name)
{
	Entity *pEnt = CreateWideImage(pParentEnt, name, ReplaceWithDeviceNameInFileName("interface/iphone/bkgd_anim_fire.rttex"),
		new WideImageComponent(WideImageComponent::MODE_MIRROR_X));
	SetupAnimEntity(pEnt, 1, 4, 0, 0);
	AnimateEntity(pEnt, 0, 3, 125, InterpolateComponent::ON_FINISH_REPEAT, 0);
	return pEnt;
}

Entity * CreateMenuWideBar(Entity *pParentEnt, string name, string fileName, float x, float y, float stretchStart, float stretchEnd, float extraWidth)
{
	Entity *pEnt = CreateWideImage(pParentEnt, name, fileName,
		new WideImageComponent(WideImageComponent::MODE_WIDE_BAR, stretchStart, stretchEnd, extraWidth));
	pEnt->GetVar("pos2d")->Set(CL_Vec2f(x, y));
	return pEnt;
}

class MenuLayoutComponent: public EntityComponent
{
public:

	MenuLayoutComponent(MenuLayoutFunc pFunc)
	{
		SetName("MenuLayout");
		m_pFunc = pFunc;
		m_vLastSize = GetScreenSize();
		m_bPending = false;
	}

	virtual void OnAdd(Entity *pEnt)
	{
		EntityComponent::OnAdd(pEnt);
		GetBaseApp()->m_sig_onScreenSizeChanged.connect(1, boost::bind(&MenuLayoutComponent::OnScreenSizeChanged, this));
		g_sigInsetsChanged.connect(1, boost::bind(&MenuLayoutComponent::RelayoutSoon, this));
		GetFunction("Relayout")->sig_function.connect(1, boost::bind(&MenuLayoutComponent::OnRelayout, this, _1));
		m_pFunc(GetParent(), false);
	}

private:

	void OnScreenSizeChanged()
	{
		if (m_vLastSize != GetScreenSize()) RelayoutSoon();
	}

	void RelayoutSoon()
	{
		if (m_bPending) return;

		//Not right now, the textures may not be back yet.  The system timer also runs while a popup pauses the game
		m_bPending = true;
		VariantList v;
		GetMessageManager()->CallComponentFunction(this, 0, "Relayout", &v, TIMER_SYSTEM);
	}

	void OnRelayout(VariantList *pVList)
	{
		m_bPending = false;
		m_vLastSize = GetScreenSize();
		m_pFunc(GetParent(), true);
	}

	MenuLayoutFunc m_pFunc;
	CL_Vec2f m_vLastSize;
	bool m_bPending;
};

void SetMenuLayout(Entity *pMenu, MenuLayoutFunc pLayoutFunc)
{
	pMenu->AddComponent(new MenuLayoutComponent(pLayoutFunc));
}

//it may still be sliding to its old place
static void StopSliding(Entity *pEnt)
{
	pEnt->RemoveComponentByName("ic_pos2d");
	pEnt->RemoveComponentByName("ic_pos"); //ZoomToPositionFromThisOffsetEntity calls it this
}

void MoveMenuEntity(Entity *pMenu, const string &name, float x, float y)
{
	Entity *pEnt = pMenu->GetEntityByName(name);
	if (!pEnt) return;
	StopSliding(pEnt);
	pEnt->GetVar("pos2d")->Set(CL_Vec2f(x, y));
}

void CenteredMenuLayout(Entity *pMenu, bool bScreenChanged)
{
	StopSliding(pMenu);
	pMenu->GetVar("pos2d")->Set((GetScreenSize()/2) - (pMenu->GetVar("size2d")->GetVector2()/2));
}

void DarkenLayout(Entity *pMenu, bool bScreenChanged)
{
	Entity *pEnt = pMenu->GetEntityByName("black_overlay");
	if (pEnt) pEnt->GetVar("size2d")->Set(GetScreenSize());
}

void LayoutMenuScrollArea(Entity *pMenu)
{
	Entity *pScroll = pMenu->GetEntityByName("scroll");
	if (!pScroll) return;

	CL_Vec2f vPos((float)(int)MenuSizeX(2), (float)(int)MenuSizeY(10)); //whole pixels keep the text sharp
	pScroll->GetVar("pos2d")->Set(vPos);
	pScroll->GetVar("size2d")->Set(GetScreenSize() - CL_Vec2f(0, MenuSizeY(42)) - vPos);
}

CL_Vec2f GetMenuScrollProgress(Entity *pMenu)
{
	Entity *pScroll = pMenu->GetEntityByName("scroll");
	if (!pScroll) return CL_Vec2f(0,0);
	return pScroll->GetComponentByName("Scroll")->GetVar("progress2d")->GetVector2();
}

void SetMenuScrollProgress(Entity *pMenu, CL_Vec2f vProgress)
{
	Entity *pScroll = pMenu->GetEntityByName("scroll");
	if (!pScroll) return;
	VariantList vList(vProgress);
	pScroll->GetComponentByName("Scroll")->GetFunction("SetProgress")->sig_function(&vList);
}
