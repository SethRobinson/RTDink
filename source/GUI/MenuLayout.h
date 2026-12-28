#ifndef MenuLayout_h__
#define MenuLayout_h__

//The menus were drawn for a 1024x768 screen.  The virtual screen now has the shape of the real one and
//is never smaller than that (see SetupFakePrimaryScreenSizeToFit in proton), so one side can be longer.
//These helpers place things on it.  On a 4:3 screen they all give the old positions.
//
//Like proton's iPhoneMapX/Y they take coordinates of the original 480x320 layout.  Don't use
//iPhoneMapX/Y in the menus: they grow with the screen, so spacing and sizes would too.

class Entity;

const int C_MENU_SCREEN_X = 1024;
const int C_MENU_SCREEN_Y = 768;

float MenuExtraX(); //how much wider than 1024 the screen is
float MenuExtraY(); //how much taller than 768 the screen is

//sizes and spacing, the same on every screen
float MenuSizeX(float x);
float MenuSizeY(float y);

//Text and buttons go in a centered column.  It gets wider on a wide screen, but not all the way: lines
//stay readable and nothing ends up behind the camera cutout of a phone.
float MenuColumnX(float x);
float MenuColumnSizeX(float x);

float MenuBottomY(float y); //the same distance from the bottom edge as in the original layout

//Phones have a camera cutout and round corners at the sides.  How far from the side of the screen buttons and text
//have to stay, 0 on a screen without them.  It's the same on both sides, so nothing jumps when the phone is turned
//around.  Anything that isn't in the column above needs this.
float MenuSideInset();
float MenuTopInset();
void UpdateMenuInsets(); //call each frame, lays out the menus and the touch controls again after a change

//The add-on lists: how much wider than their picture the bars are, and where they start
float MenuBarExtraX();
float MenuBarX(float x);

//Pictures that fill the screen whatever its shape is, without stretching anything
Entity * CreateMenuBackground(Entity *pParentEnt, string name); //the stone wall
Entity * CreateMenuBottomBar(Entity *pParentEnt); //the strip lists disappear behind
Entity * CreateMenuFire(Entity *pParentEnt, string name);

//a bar with a plain middle part (between stretchStart and stretchEnd in the picture) that gets wider by extraWidth
Entity * CreateMenuWideBar(Entity *pParentEnt, string name, string fileName, float x, float y, float stretchStart, float stretchEnd, float extraWidth);

//Calls pLayoutFunc now and again each time the screen gets another shape, until the menu is gone.  The
//first call is made while the menu is being built, bScreenChanged is false then.
typedef void (*MenuLayoutFunc)(Entity *pMenu, bool bScreenChanged);
void SetMenuLayout(Entity *pMenu, MenuLayoutFunc pLayoutFunc);

void MoveMenuEntity(Entity *pMenu, const string &name, float x, float y); //does nothing if it doesn't exist
void CenteredMenuLayout(Entity *pMenu, bool bScreenChanged); //for popups
void DarkenLayout(Entity *pMenu, bool bScreenChanged); //for the entity given to FadeScreen
void LayoutMenuScrollArea(Entity *pMenu); //the "scroll" entity of the menus with a list or a long text
void SetMenuScrollProgress(Entity *pMenu, CL_Vec2f vProgress); //after filling the scroll area again
CL_Vec2f GetMenuScrollProgress(Entity *pMenu);

#endif // MenuLayout_h__
