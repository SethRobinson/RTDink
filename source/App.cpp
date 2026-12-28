/*
 *  App.cpp
 *  Created by Seth Robinson on 3/6/09.
 *  For license info, check the license.txt file that should have come with this.
 *
 */
#include "PlatformPrecomp.h"
#include "App.h"
#ifdef _WIN32
#include <direct.h> //for _mkdir
#else
#include <sys/stat.h>
#endif
#include "GUI/MainMenu.h"
#include "GUI/MenuLayout.h"
#include "Entity/EntityUtils.h"//create the classes that our globally library expects to exist somewhere.
#include "dink/dink.h"
#include "GUI/GameMenu.h"
#include "util/archive/TarHandler.h"
#include "Renderer/SoftSurface.h"
#include "GUI/BrowseMenu.h"
#include "Entity/SliderComponent.h"
#include "GUI/OptionsMenu.h"
#include "FileSystem/FileSystemZip.h"
#include "Entity/ArcadeInputComponent.h"
#include "GUI/ExpiredMenu.h"
#include <time.h>
#include "Gamepad/GamepadManager.h"
#include "Gamepad/GamepadProvideriCade.h"
#include "GUI/PopUpMenu.h"
#include "GUI/PauseMenu.h"
#include "Component/EmulatedPointerComponent.h"
#include "AutoTester.h"
#include "MenuTest.h"

#ifdef PLATFORM_OSX
#include <crt_externs.h> //for _NSGetArgc/_NSGetArgv, the Cocoa entry path doesn't hand us argv
#endif


#ifdef PLATFORM_HTML5
#include "html5/HTML5Utils.h"
#include "html5/SharedJSLIB.h"
#endif

#ifdef WINAPI

extern HWND				g_hWnd;
extern int g_winVideoScreenX;
extern int g_winVideoScreenY;
extern bool g_bUseBorderlessFullscreenOnWindows;
#ifdef WINAPI
extern bool g_bKeepWindowForFullscreen;
#endif
void AddText(const char *tex, const char *filename);

#include "StackWalker/StackUtils.h"
#endif

#ifdef PLATFORM_OSX
bool g_bIsFullScreen = false;
#else
extern bool g_bIsFullScreen;
#endif

extern bool g_script_debug_mode;
extern Surface g_transitionSurf;

#ifdef RT_MOGA_ENABLED
#include "Gamepad/GamepadProviderMoga.h"
#endif

#ifdef RT_CHARTBOOST_ENABLED
#include "Ad/AdProviderChartBoost.h"
#endif

#ifdef RT_IOS_60BEAT_GAMEPAD_SUPPORT
#include "Gamepad/GamepadProvider60Beat.h"
#endif

//#define FORCE_DMOD_SUPPORT

MessageManager g_messageManager;
MessageManager * GetMessageManager() {return &g_messageManager;}

FileManager g_fileManager;
FileManager * GetFileManager() {return &g_fileManager;}

GamepadManager g_gamepadManager;
GamepadManager * GetGamepadManager() {return &g_gamepadManager;}

#ifdef __APPLE__

#if TARGET_OS_IPHONE == 1
  //it's an iPhone or iPad
  //#include "Audio/AudioManagerOS.h"
  //AudioManagerOS g_audioManager;
	//#include "Audio/AudioManagerDenshion.h"

  //AudioManagerDenshion g_audioManager;

  #include "Gamepad/GamepadProviderIOS.h"
  #include "Audio/AudioManagerFMODStudio.h"
  AudioManagerFMOD g_audioManager;
#else
  //it's being compiled as a native OSX app
#include "Audio/AudioManagerSDL.h"
#include "Gamepad/GamepadProviderGCController.h"
#include <SDL2/SDL.h>
  AudioManagerSDL g_audioManager;

  // g_sig_SDLEvent is defined in SDL2Main.cpp for SDL-main builds (Linux/Win).
  // For the OSX Cocoa build which doesn't use SDL2Main.cpp, define it here.
  boost::signals2::signal<void(VariantList*)> g_sig_SDLEvent;

// Returns the path containing dink/ game data.
// Checks inside the bundle first, then falls back to the folder next to the .app
// so users can place GOG/Steam data alongside the app without modifying the bundle.
#include <CoreFoundation/CoreFoundation.h>
static string GetGameDataPath()
{
	string bundlePath = GetBaseAppPath();

	struct stat st;
	if (stat((bundlePath + "dink").c_str(), &st) == 0 && S_ISDIR(st.st_mode))
	{
		LogMsg("Game data found in bundle: %s", bundlePath.c_str());
		return bundlePath;
	}

	// Fall back to the directory containing the .app
	CFBundleRef mainBundle = CFBundleGetMainBundle();
	CFURLRef bundleURL = CFBundleCopyBundleURL(mainBundle);
	CFURLRef parentURL = CFURLCreateCopyDeletingLastPathComponent(NULL, bundleURL);
	char parentPath[PATH_MAX];
	CFURLGetFileSystemRepresentation(parentURL, TRUE, (UInt8 *)parentPath, PATH_MAX);
	CFRelease(bundleURL);
	CFRelease(parentURL);

	string externalPath = string(parentPath) + "/";
	if (stat((externalPath + "dink").c_str(), &st) == 0 && S_ISDIR(st.st_mode))
	{
		LogMsg("Game data found next to .app: %s", externalPath.c_str());
		return externalPath;
	}

	LogMsg("Warning: dink/ not found in bundle or next to .app, defaulting to bundle path");
	return bundlePath;
}

  //in theory, CocosDenshion should work for the Mac builds, but right now it seems to want a big chunk of
  //Cocos2d included so I'm not fiddling with it for now

  //#include "Audio/AudioManagerDenshion.h"
  //AudioManagerDenshion g_audioManager;
#endif

#else

#if defined RT_WEBOS || defined RTLINUX
#include "Audio/AudioManagerSDL.h"
  #include "Gamepad/GamepadProviderSDL2.h"
  AudioManagerSDL g_audioManager; //sound in windows and WebOS
  //AudioManager g_audioManager; //to disable sound
#elif defined ANDROID_NDK
//#include "Audio/AudioManagerAndroid.h"
//  AudioManagerAndroid g_audioManager; //sound for android

#include "Audio/AudioManagerFMODStudio.h"
AudioManagerFMOD g_audioManager;
#elif defined PLATFORM_BBX
#include "Audio/AudioManagerBBX.h"
  //AudioManager g_audioManager; //to disable sound
  AudioManagerBBX g_audioManager;
#elif defined PLATFORM_HTML5
#include "Audio/AudioManagerFMODStudio.h"
AudioManagerFMOD g_audioManager;

//AudioManager g_audioManager; //to disable sound

#elif defined PLATFORM_FLASH
  //AudioManager g_audioManager; //to disable sound
#include "Audio/AudioManagerFlash.h"
  AudioManagerFlash g_audioManager;
#else

  //in windows
  //AudioManager g_audioManager; //to disable sound

#ifdef RT_FLASH_TEST
	#include "Audio/AudioManagerFlash.h"
    AudioManagerFlash g_audioManager;
#else
	// #include "Audio/AudioManagerAudiere.h"
	// AudioManagerAudiere g_audioManager;  //Use Audiere for audio

	#include "Gamepad/GamepadProviderDirectX.h"
	#include "Gamepad/GamepadProviderXInput.h"
	#include "Audio/AudioManagerFMODStudio.h"

	 AudioManagerFMOD g_audioManager; //if we wanted FMOD sound in windows
#endif

#endif
#endif

#ifdef ANDROID_NDK
void SetPreferSDCardForStorage(bool bNew);
#endif

AudioManager * GetAudioManager(){return &g_audioManager;}

App *g_pApp = NULL;
BaseApp * GetBaseApp() 
{
	if (!g_pApp)
	{
		g_pApp = new App;
	}

	return g_pApp;
}

App * GetApp() 
{
	return g_pApp;
}

void UpdateTitleBar()
{

#ifdef WINAPI

	//Shouldn't do this because this name can also be used to decide the app save directory and it won't match between
	//But I don't use RT_WIN_USE_APPDATA_SAVE_PATH so we should be ok
	if (GetApp())
	{
		static char name[128];
		string extra;
#ifdef RT_IS_BETA
		extra = " BETA";
#endif

		sprintf(name, "Dink Smallwood HD %s%s", GetApp()->GetVersionString().c_str(), extra.c_str());
		SetWindowTextA(g_hWnd, name);
	}
#endif
	
}

const char * GetAppName()
{
	return "Dink Smallwood HD";
};

#if defined(RTLINUX) || defined(PLATFORM_LINUX) || defined(PLATFORM_OSX)

#include <SDL2/SDL.h>

SDL_Window* GetSDLWindow() {
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window) {
        LogMsg("Failed to get SDL window: %s", SDL_GetError());
    }
    return window;
}

void UpdateViewport(int width, int height) {
    glViewport(0, 0, width, height);

    float gameAspect = GetScreenSizeXf() / GetScreenSizeYf();
    float windowAspect = (float)width / (float)height;

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    if (windowAspect > gameAspect) {
        // Window wider than game: add horizontal margins (letterbox)
        float scaledHeight = width / gameAspect;
        float offsetY = (scaledHeight - height) / 2.0f;
        glOrtho(0, width, height + offsetY, -offsetY, -1.0, 1.0);
    } else {
        // Window taller than game: add vertical margins (pillarbox)
        float scaledWidth = height * gameAspect;
        float offsetX = (scaledWidth - width) / 2.0f;
        glOrtho(-offsetX, width + offsetX, height, 0, -1.0, 1.0);
    }

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}


#if defined(RTLINUX) || defined(PLATFORM_LINUX)
// Linux: SDL owns the window - use SDL fullscreen toggle
void OnFullscreenToggleRequestMultiplatform() {
    SDL_Window* window = GetSDLWindow();
    if (!window) return;

    Uint32 flags = SDL_GetWindowFlags(window);
    bool isFullscreen = (flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP)) != 0;

    if (isFullscreen) {
        SDL_SetWindowFullscreen(window, 0);
    } else {
        SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }

    SDL_ShowCursor(SDL_ENABLE);
    SDL_SetRelativeMouseMode(SDL_FALSE);

    g_bIsFullScreen = !isFullscreen;
    GetApp()->GetVar("fullscreen")->Set(uint32(g_bIsFullScreen));

    int width, height;
    SDL_GetWindowSize(window, &width, &height);

    SetPrimaryScreenSize(width, height);
    SetupScreenInfo(width, height, ORIENTATION_PORTRAIT);
    SetupFakePrimaryScreenSizeToFit(C_MENU_SCREEN_X, C_MENU_SCREEN_Y);
    UpdateViewport(width, height);
}
#endif // RTLINUX || PLATFORM_LINUX
#endif // RTLINUX || PLATFORM_LINUX || PLATFORM_OSX

#if defined(PLATFORM_OSX)

// macOS: Cocoa owns the window - implemented in OSXUtils.mm (Objective-C++ required)
void OSXToggleFullscreen();

// dink.cpp calls OnFullscreenToggleRequestMultiplatform() on all desktop platforms
void OnFullscreenToggleRequestMultiplatform() {
    OSXToggleFullscreen();
}

#elif !defined(RTLINUX) && !defined(PLATFORM_LINUX) //linux already defined its own version above

// Windows and other platforms: BaseApp handles fullscreen via OS messages.
// dink.cpp calls this so we need a stub that routes correctly.
void OnFullscreenToggleRequestMultiplatform() {
    if (GetApp()) GetApp()->OnFullscreenToggleRequest();
}

#endif // platform fullscreen

void App::OnFullscreenToggleRequest()
{
#if defined(RTLINUX) || defined(PLATFORM_LINUX)
    OnFullscreenToggleRequestMultiplatform();
#elif defined(PLATFORM_OSX)
    OSXToggleFullscreen();
#else
    BaseApp::OnFullscreenToggleRequest();
#endif
}

App::App()
{
	m_logFileHandle = NULL;

	//https://www.rtsoft.com

	m_bGhostMode = false;
#ifdef ANDROID_NDK
	SetPreferSDCardForStorage(true);
#endif
	
	m_bDidPostInit = false;
	m_bHasDMODSupport = true;
	//for mobiles
	m_version = 2.09f;
	m_versionString = "V2.09";
	m_build = 1;
	m_bCheatsEnabled = false;

	//for Win/mac
	m_desktopVersion = m_version;
	m_desktopVersionString = m_versionString; 
	m_desktopBuild = 1;
	m_bForceAspectRatio = true;

}

App::~App()
{

//	assert(m_logFileHandle);
	if (m_logFileHandle)
		fclose(m_logFileHandle);

	//L_ParticleSystem::deinit();
}


void App::AddIcadeProvider()
{
	GamepadProvider * pProv = GetGamepadManager()->AddProvider(new GamepadProvideriCade); //use iCade, this actually should work with any platform...
	GetBaseApp()->SetAllowScreenDimming(false);
	if (pProv)
	{
		pProv->m_sig_failed_to_connect.connect(1, boost::bind(&App::OniCadeDisconnected, this, _1));
	}
}

bool App::GetForceAspectRatio()
{
	return m_bForceAspectRatio;
}

bool App::UseClassicEscapeMenu()
{

	/*
	if (GetEmulatedPlatformID() == PLATFORM_ID_HTML5 && !GetApp()->GetUsingTouchScreen())
	{
		return true;
	}

	if (IsDesktop())
	{
		return true;
	}
	*/
	
	return true;
}

void App::OniCadeDisconnected(GamepadProvider *pProvider)
{
	LogMsg("Dealing with icade disconnect");
	GetGamepadManager()->RemoveProviderByName("iCade");
	GetApp()->RemoveAndroidKeyboardKeys();

	GetApp()->GetVar("check_icade")->Set(uint32(0));

	Entity *pOptions = GetEntityRoot()->GetEntityByName("OptionsMenu");
	if (pOptions)
	{
        LogMsg("Found options");
		Entity *pCheckBox = pOptions->GetEntityByName("check_icade");
		if (pCheckBox)
		{
            LogMsg("Found checkbox");
			SetCheckBoxChecked(pCheckBox, false, true);
		}
	}
}

bool App::DoesCommandLineParmExist(string parm)
{
	vector<string> parms = GetBaseApp()->GetCommandLineParms();
	parm = ToLowerCaseString(parm);
	for (int i = 0; i < parms.size(); i++)
	{
		if (ToLowerCaseString(parms[i]) == parm) return true;
	}
	return false;
}

//True when the game was started by a test that plays it by itself.  Such a run makes no noise, somebody may be sitting
//next to the device, and never becomes the player's Continue.  "-silent" is only the first of the two.
static bool IsTestRun(bool bOrSilent)
{
	vector<string> parms = GetBaseApp()->GetCommandLineParms();
#ifdef PLATFORM_OSX
	//App::Init adds these later
	for (int i = 1; i < *_NSGetArgc(); i++) parms.push_back((*_NSGetArgv())[i]);
#endif
	for (size_t i = 0; i < parms.size(); i++)
	{
		const string parm = ToLowerCaseString(parms[i]);
		if ((bOrSilent && parm == "-silent") || parm == "-autotest" || parm == "-showmenu" || parm == "-tour") return true;
	}
	return false;
}

bool App::Init()
{
#if defined(RTLINUX) || defined(PLATFORM_LINUX) || defined(PLATFORM_OSX)
	if (IsTestRun(true)) setenv("SDL_AUDIODRIVER", "dummy", 1); //plays into nothing, in real time
#endif

#ifdef WINAPI
	InitUnhandledExceptionFilter();
#endif

	//GetBaseApp()->SetDisableSubPixelBlits(true);
	SetDefaultButtonStyle(Button2DComponent::BUTTON_STYLE_CLICK_ON_TOUCH_RELEASE);
	SetManualRotationMode(false);

	//Everything is laid out for a virtual screen that is at least this big.  It has the shape of the real
	//screen, so nothing gets stretched.
	bool bScaleScreenActive = true;

	GetBaseApp()->GetConsole()->SetMaxLines(200);

	switch (GetEmulatedPlatformID())
	{
		//special handling for certain platforms to tweak the video settings

	case PLATFORM_ID_WEBOS:
		//if we do this, everything will be stretched/zoomed to fit the screen
		if (IsIPADSize)
		{
			//doesn't need rotation
			SetLockedLandscape(false);  //because it's set in the app manifest, we don't have to rotate ourselves
			SetupScreenInfo(GetPrimaryGLX(), GetPrimaryGLY(), ORIENTATION_PORTRAIT);
			if (bScaleScreenActive)
				SetupFakePrimaryScreenSizeToFit(C_MENU_SCREEN_X, C_MENU_SCREEN_Y); //game will think it's this size, and will be scaled up
		} 
		else
		{
			//but the phones do
			SetLockedLandscape(true); //we don't allow portrait mode for this game
			if (bScaleScreenActive)
				SetupFakePrimaryScreenSizeToFit(C_MENU_SCREEN_X, C_MENU_SCREEN_Y); //game will think it's this size, and will be scaled up
		}

		break;

	case PLATFORM_ID_IOS:
		SetLockedLandscape(true); //we stay in portrait but manually rotate, gives better fps on older devices
		if (bScaleScreenActive)
			SetupFakePrimaryScreenSizeToFit(C_MENU_SCREEN_X, C_MENU_SCREEN_Y); //game will think it's this size, and will be scaled up
		break;

	default:

		//Default settings for other platforms

		SetLockedLandscape(false); //we don't allow portrait mode for this game
		SetupScreenInfo(GetPrimaryGLX(), GetPrimaryGLY(), ORIENTATION_PORTRAIT);
		if (bScaleScreenActive)
			SetupFakePrimaryScreenSizeToFit(C_MENU_SCREEN_X, C_MENU_SCREEN_Y); //game will think it's this size, and will be scaled up
	}

	//L_ParticleSystem::init(2000);
	SetInputMode(INPUT_MODE_SEPARATE_MOVE_TOUCHES); //this game has so much move touching, I handle them separately for performance reasons

	if (m_bInitted)	
	{
		return true;
	}
	
	if (!BaseApp::Init())
	{
		return false;
	}

	LogMsg("Initializing Dink HD %s", GetVersionString().c_str());
	UpdateTitleBar();

#ifdef PLATFORM_OSX
	//unlike the Windows and SDL entry points, Cocoa's main() never feeds us argv, so grab it
	//ourselves.  Makes -autotest/-window/-skip/-game etc work on Mac too.
	{
		int argc = *_NSGetArgc();
		char **argv = *_NSGetArgv();
		for (int i = 1; i < argc; i++)
		{
			GetBaseApp()->AddCommandLineParm(argv[i]);
		}
	}
#endif

	//add fake parms

#ifdef PLATFORM_HTML5
	
	
	char *pStringTemp = JLIB_GetURL();

	string crap = pStringTemp;
	free(pStringTemp); //emscripten thing, trust me

	int n = crap.find_first_of('?'); //? might be used later in the link, so let's do the first_of, although this could cause problems as well if a website URL used it?
	if (n == string::npos)
	{
		//I thought maybe this would be useful later to use # instead of ? to prevent caching? Dunno, doesn't hurt to add though
		//n = crap.find_first_of('#');
	}
	if (n != string::npos)
	{
		//we should fake add whatever this command is
		string final = crap.substr(n + 1, crap.length() - n);
		GetBaseApp()->AddCommandLineParm(final);
	}
	

#endif
	//string crap = "http://www.rtsoft.com/web/dink/?-game http://www.rtsoft.com/web/srchmili.dmod";

	vector<string> parm = GetBaseApp()->GetCommandLineParms();

	string parms;
	for (int i = 0; i < parm.size(); i++)
	{
		if (i != 0) parms += " ";
		parms += parm[i];
	}

	if (!parm.empty())
	{
		string text = string("Run with parms: " + string(parms) + "\r\n\r\n");

#ifdef WINAPI
		OutputDebugString(text.c_str());
#endif
		AddTextToLog(text.c_str(), (GetSavePath() + "log.txt").c_str());
	}

	m_adManager.Init();

#ifdef RT_CHARTBOOST_ENABLED
	AdProviderChartBoost *pProvider = new AdProviderChartBoost;

#ifdef PLATFORM_ANDROID
	assert(!"No longer using chartboost!");

	pProvider->SetupInfo("", ""); //Dink HD Android

#else
	
	pProvider->SetupInfo("", ""); //Dink HD iOS 

#endif
	
	m_adManager.AddProvider(pProvider);
	pProvider->CacheShowInterstitial();
//	pProvider->CacheShowMoreApps();

	m_adManager.GetProviderByType(AD_PROVIDER_CHARTBOOST)->ShowInterstitial();
	//m_adManager.GetProviderByType(AD_PROVIDER_CHARTBOOST)->ShowMoreApps();
#endif

	LogMsg("Save path is %s", GetSavePath().c_str());

	if (GetEmulatedPlatformID() == PLATFORM_ID_HTML5)
	{
		//g_dglo.m_bUsingDinkPak = true; //but we're not tho
	}

	if (GetPlatformID() == PLATFORM_ID_ANDROID)
	{
		//g_dglo.m_bUsingDinkPak = true; //I don't think we ever did it this way
	}
	
	if (g_dglo.m_bUsingDinkPak)
	{
		FileSystemZip *pFileSystem = new FileSystemZip ();
		if (!pFileSystem->Init(GetBaseAppPath()+ "dink/dink.pak"))
		{
			LogMsg("Error finding APK file to load resources");
		}

		//pFileSystem->SetRootDirectory("dink");
		GetFileManager()->MountFileSystem(pFileSystem);
	}

	if (GetPlatformID() != PLATFORM_ID_ANDROID)
	{
	/*
			FileSystemZip *pFileSystem = new FileSystemZip();
			if (!pFileSystem->Init(GetBaseAppPath()+ "dink/dink.pak"))
			{
				LogMsg("Error finding APK file to load resources");
			}

			GetFileManager()->MountFileSystem(pFileSystem);
			*/
	/*	
			vector<string> contents = pFileSystem->GetContents();
			LogMsg("Listing all %d files.", contents.size());
			
			for (int i=0; i < contents.size(); i++)
			{
				LogMsg("%s", contents[i].c_str());
			}
	*/

		RemoveFile(GetDMODRootPath()+"temp.dmod", false);
		RemoveFile("temp.dmod");

	}

	
	switch (GetPlatformID())
	{
	case PLATFORM_ID_WINDOWS:
	case PLATFORM_ID_LINUX:
	case PLATFORM_ID_BBX:
	case PLATFORM_ID_WEBOS:
	case PLATFORM_ID_HTML5:
		CreateDirectoryRecursively(GetSavePath(), GetDMODRootPath());
		break;

	//OSX can't be in the group above: its GetDMODRootPath() returns the absolute
	//save path (GetAppCachePath), not a relative dir, so prepending GetSavePath()
	//would recreate the whole save path inside itself
	default:

		CreateAppCacheDirIfNeeded();
		break;
	}

	
	if (IsLargeScreen())
	{
		if (!GetFont(FONT_SMALL)->Load("interface/font_normalx2.rtfont")) return false;
		if (!GetFont(FONT_LARGE)->Load("interface/font_bigx2.rtfont")) return false;
	} else
	{
		if (!GetFont(FONT_SMALL)->Load("interface/font_normal.rtfont")) return false;
		if (!GetFont(FONT_LARGE)->Load("interface/font_big.rtfont")) return false;
	}

#ifdef PLATFORM_ANDROID
		string crtName = "curl-ca-bundle.crt";
		//LogMsg("Writing %s", (GetSavePath() + crtName).c_str());

		if (GetFileManager()->Copy(crtName, GetSavePath() + crtName, false))
		{
			if (FileExists(GetSavePath() + crtName))
			{
				//LogMsg("Setup crt ok.");
			}
			else
			{
				LogMsg("Can't read the crt we wrote");
			}
		}
		else
		{
			LogMsg("Failed to write .crt so libssl can read it");
		}
#endif

	//GetFont(FONT_SMALL)->SetSmoothing(false);
	#ifndef FORCE_DMOD_SUPPORT

		if (GetEmulatedPlatformID() == PLATFORM_ID_IOS)
		{
			//m_bHasDMODSupport = false;
		}
	#endif

	#ifdef _DEBUG
		GetBaseApp()->SetFPSVisible(true);
	#endif

	bool bFileExisted;
	m_varDB.Load("save.dat", &bFileExisted);
	
	GetApp()->GetVarWithDefault("smoothing",uint32(0))->GetUINT32();
	GetApp()->GetVarWithDefault("buttons",uint32(0));
	GetApp()->GetVarWithDefault("music_vol",0.7f)->GetFloat();
	GetApp()->GetVarWithDefault("gui_transparency",0.35f)->GetFloat();
	GetApp()->GetVarWithDefault("checkerboard_fix", uint32(1)); //default to on for Windows

	#ifdef PLATFORM_WINDOWS
	
	//XInput is newer and works better, doesn't require that the controller already be plugged in at start
	//XInput MUST be added first!
	GamepadProviderXInput* pTemp = new GamepadProviderXInput();
	//pTemp->PreallocateControllersEvenIfMissing(true); //no longer need this
	GetGamepadManager()->AddProvider(pTemp); //use XInput joysticks

	//do another scan for the older style directx devices, it will ignore any sticks that are already initialized as XInput
	GamepadProviderDirectX* pTempDirectX = new GamepadProviderDirectX;
	pTempDirectX->SetIgnoreXInputCapableDevices(true);
	GetGamepadManager()->AddProvider(pTempDirectX); //use directx joysticks
	#endif

#if defined(RTLINUX) || defined(PLATFORM_LINUX)
    GetGamepadManager()->AddProvider(new GamepadProviderSDL2());
#elif defined(PLATFORM_OSX)
    // Gamepads come from Apple's GameController framework; SDL is still used
    // for audio and events, but not joysticks.
    SDL_Init(SDL_INIT_EVENTS);
    GetGamepadManager()->AddProvider(new GamepadProviderGCController());
#endif
    if (GetVar("check_icade")->GetUINT32() != 0)
	{
		AddIcadeProvider();
	}

    
#if defined(PLATFORM_IOS)
        GetGamepadManager()->AddProvider(new GamepadProviderIOS);
        //GetBaseApp()->SetAllowScreenDimming(false); //I don't think this matters anymore,
        //the controller support will automatically handle that
#endif
    
    GetGamepadManager()->m_sig_gamepad_connected.connect(1, boost::bind(&App::OnGamepadConnected, this, _1));
    GetGamepadManager()->m_sig_gamepad_disconnected.connect(1, boost::bind(&App::OnGamepadDisconnected, this, _1));


#ifdef _DEBUG

//	GetApp()->SetCheatsEnabled(true);
	//g_script_debug_mode = true;
#endif
	
	if (GetEmulatedPlatformID() == PLATFORM_ID_WINDOWS || GetEmulatedPlatformID() == PLATFORM_ID_OSX || GetEmulatedPlatformID() == PLATFORM_ID_LINUX || GetEmulatedPlatformID() == PLATFORM_ID_HTML5)
	{
		//should we draw that onscreen GUI stuff for Dink?	
		m_bUsingTouchScreen = false;
	} else
	{
		m_bUsingTouchScreen = true;
	}

	if (IsIPADSize && GetEmulatedPlatformID() != PLATFORM_ID_WEBOS)
	{
		GetApp()->GetVarWithDefault("fpsLimit", Variant(uint32(VIDEO_FPS_LIMIT_OFF)))->GetUINT32();
	}
	
	UpdateVideoSettings();
	
	g_audioManager.SetDLS("dink/midi/GeneralUser GS 1.471_With Chaos Drums.dls");

#if !defined(RTLINUX) && !defined(PLATFORM_LINUX) && !defined(PLATFORM_OSX)
	if (IsTestRun(true) && g_audioManager.GetSystem())
	{
		FMOD::ChannelGroup *pMaster = NULL;
		if (g_audioManager.GetSystem()->getMasterChannelGroup(&pMaster) == FMOD_OK && pMaster) pMaster->setMute(true);
		LogMsg("Test run, sound is muted");
	}
#endif

#ifdef RTLINUX
	if (!getenv("SDL_SOUNDFONTS"))
	{
		string sf = GetBaseAppPath() + "dink/midi/TimGM6mb.sf2";
		setenv("SDL_SOUNDFONTS", sf.c_str(), 0);
	}
#endif

#ifdef _WIN32

	//temporary while I make movies
	//GetApp()->SetCheatsEnabled(true);
#endif
	
	bool bSound = m_varDB.GetVarWithDefault("sound", uint32(1))->GetUINT32() != 0;
	GetAudioManager()->SetSoundEnabled(bSound);

	//GetAudioManager()->SetMusicEnabled(!GetApp()->GetVar("musicDisabled")->GetUINT32());
	GetAudioManager()->SetMusicVol(GetApp()->GetVar("music_vol")->GetFloat());
	GetAudioManager()->SetMidiMusicModVol(0.3f);

	GetAudioManager()->Preload("audio/click.wav");
#ifdef PLATFORM_OSX
	InitDinkPaths(GetGameDataPath(), "dink", "");
#else
	InitDinkPaths(GetBaseAppPath(), "dink", "");
#endif
	
	GetBaseApp()->m_sig_pre_enterbackground.connect(1, boost::bind(&App::OnPreEnterBackground, this, _1));
	GetBaseApp()->m_sig_loadSurfaces.connect(1, boost::bind(&App::OnLoadSurfaces, this));
	//when screen size changes we'll unload surfaces
	GetBaseApp()->m_sig_unloadSurfaces.connect(1, boost::bind(&App::OnUnloadSurfaces, this));
	
#ifdef WINAPI

	if (DoesCommandLineParmExist("/?")|| DoesCommandLineParmExist("?") || DoesCommandLineParmExist("--help"))
	{
		std::string s;
		s = std::string("-game <dmod directory> (Example:  dink.exe -game c:\\dmods\\island) (this also sets - dmodpath automatically to the dmods parent directory)\n\n") +
		std::string("-dmodpath or --refdir <dir containing DMOD dirs> (Example:  dink.exe - game c:\\dmods)\n\n") +
		std::string("-debug (turns on extra debug mode options for dmod authors, available from Dink HD menu as well)\n\n") +
		std::string("-window (Forces windowed mode)\n\n") +
		std::string("-skip (skips latest version check)\n\n") +
		std::string("-autotest (runs the automated smoke test and quits, see AGENTS.md)\n\n") +
		std::string("If a.dmod file is put in the Dink HD directory(where the.exe is) it will be automatically installed and then deleted\n");
		std::string("dink.exe <dmod url> will install a dmod directly from the net.\n");

		MessageBox(GetForegroundWindow(), s.c_str(), "Command line options", MB_ICONSTOP);
	}

	if (DoesCommandLineParmExist("-window") || DoesCommandLineParmExist("-windowed") || DoesCommandLineParmExist("-autotest"))
	{
		GetApp()->GetVar("fullscreen")->Set(uint32(0));
	}
	if (DoesCommandLineParmExist("-skip") || DoesCommandLineParmExist("-autotest"))
	{
		SetSkipMode(true);
	}

	if (DoesCommandLineParmExist("-debug") )
	{
		GetApp()->SetCheatsEnabled(true);
		g_script_debug_mode = true;
	}

	//the window was made with the right size and as fullscreen or not already, see OnPreInitVideo

#elif defined(RTLINUX) || defined(PLATFORM_LINUX)
	// Linux video settings
	int fullscreen = GetApp()->GetVarWithDefault("fullscreen", uint32(0))->GetUINT32();

	if (DoesCommandLineParmExist("--help"))
	{
		std::string s;
		s = std::string("-game <dmod directory> (Example: dink -game /home/user/dmods/island) (this also sets -dmodpath automatically to the dmods parent directory)\n\n") +
		std::string("-dmodpath or --refdir <dir containing DMOD dirs> (Example: dink --refdir /home/user/dmods)\n\n") +
		std::string("-debug (turns on extra debug mode options for dmod authors, available from Dink HD menu as well)\n\n") +
		std::string("-window (Forces windowed mode)\n\n") +
		std::string("-skip (skips latest version check)\n\n") +
		std::string("-autotest (runs the automated smoke test and quits, see AGENTS.md)\n\n") +
		std::string("If a .dmod file is put in the Dink HD directory it will be automatically installed and then deleted\n") +
		std::string("dink <dmod url> will install a dmod directly from the net.\n");

		printf("%s", s.c_str());
	}

	if (DoesCommandLineParmExist("-window") || DoesCommandLineParmExist("-windowed") || DoesCommandLineParmExist("-autotest"))
	{
		fullscreen = false;
		GetApp()->GetVar("fullscreen")->Set(uint32(0));
	}
	if (DoesCommandLineParmExist("-skip") || DoesCommandLineParmExist("-autotest"))
	{
		SetSkipMode(true);
	}

	if (DoesCommandLineParmExist("-debug") )
	{
		GetApp()->SetCheatsEnabled(true);
		g_script_debug_mode = true;
	}

	if (fullscreen)
	{
		LogMsg("Setting fullscreen...");
		g_bIsFullScreen = false; //because we're using toggle..
		OnFullscreenToggleRequestMultiplatform();
	}

#elif defined(PLATFORM_OSX)
{
	// macOS video settings — read saved resolution and fullscreen preference
	int videox = GetApp()->GetVarWithDefault("video_x", uint32(1024))->GetUINT32();
	int videoy = GetApp()->GetVarWithDefault("video_y", uint32(768))->GetUINT32();
	int fullscreen = GetApp()->GetVarWithDefault("fullscreen", uint32(0))->GetUINT32();

	if (DoesCommandLineParmExist("-fullscreen"))
	{
		fullscreen = true;
	}
	if (DoesCommandLineParmExist("-window") || DoesCommandLineParmExist("-windowed") || DoesCommandLineParmExist("-autotest"))
	{
		fullscreen = false;
		GetApp()->GetVar("fullscreen")->Set(uint32(0));
	}
	if (DoesCommandLineParmExist("-skip") || DoesCommandLineParmExist("-autotest"))
	{
		SetSkipMode(true);
	}
	if (DoesCommandLineParmExist("-autotest"))
	{
		//force a consistent window size so the test screenshots are README-worthy
		videox = 1024;
		videoy = 768;
	}
	if (DoesCommandLineParmExist("-debug"))
	{
		GetApp()->SetCheatsEnabled(true);
		g_script_debug_mode = true;
	}

	// Apply saved window size (sends MESSAGE_SET_VIDEO_MODE to MyOpenGLView)
	SetVideoMode(videox, videoy, false, 0);

	if (fullscreen)
	{
		LogMsg("Setting fullscreen...");
		g_bIsFullScreen = false; //because we're using toggle..
		OnFullscreenToggleRequestMultiplatform();
	}
}

#endif

	//desktop branches above already did this; web and mobile only get parms from the URL or launch
	//arguments, so make -autotest skip the slow menu intro there too
	if (DoesCommandLineParmExist("-autotest"))
	{
		SetSkipMode(true);
	}

	return true;
}

void App::OnGamepadConnected(Gamepad* pPad)
{
	LogMsg("Pad was connected");
	RemoveAndAttachAllAvailableGamepads();
}

void App::OnGamepadDisconnected(eGamepadID id)
{
	LogMsg("Pad was disconnected");
}

void App::OnPreEnterBackground(VariantList *pVList)
{
	SaveAllData();
}

void App::OnExitApp(VariantList *pVarList)
{
	LogMsg("Exiting the app");

	OSMessage o;
	o.m_type = OSMessage::MESSAGE_FINISH_APP;
	GetBaseApp()->AddOSMessage(o);
}

void App::Kill()
{
	
	if (!IsInBackground())
	{
		SaveAllData();
	}
	
	finiObjects();
	
	BaseApp::Kill();
	g_pApp = NULL; //make sure nobody elses access this
}


void App::RemoveAndAttachAllAvailableGamepads()
{
	ArcadeInputComponent *pComp = (ArcadeInputComponent*) GetEntityRoot()->GetComponentByName("ArcadeInput");
	if (!pComp) return;
	
	assert(pComp);

	for (int i=0; i < GetGamepadManager()->GetGamepadCount(); i++)
	{
		Gamepad *pPad = GetGamepadManager()->GetGamepad(i);
		pPad->ConnectToArcadeComponent(pComp, true, true);

		//if we cared about the analog sticks too, we'd do this:
		//pPad->m_sig_left_stick.connect(1, boost::bind(&OnGamepadStickUpdate, this, _1));	
		//pPad->m_sig_right_stick.connect(1, boost::bind(&OnGamepadStickUpdate, this, _1));	
	}
}

void App::RemoveAndroidKeyboardKeys()
{
	ArcadeInputComponent *pComp = (ArcadeInputComponent*) GetEntityRoot()->GetComponentByName("ArcadeInput");
	//first clear out all old ones to be safe
	VariantList vList((string)"Keyboard");
	pComp->GetFunction("RemoveKeyBindingsStartingWith")->sig_function(&vList);
}

void App::AddDroidKeyboardKeys()
{
	if (GetEmulatedPlatformID() == PLATFORM_ID_ANDROID)
	{

	
	ArcadeInputComponent *pComp = (ArcadeInputComponent*) GetEntityRoot()->GetComponentByName("ArcadeInput");

	RemoveAndroidKeyboardKeys();

	//I think the ASWZ binding thing is for the control pad on the xperia play??

	/*
	AddKeyBinding(pComp, "KeyboardLeft",'A', VIRTUAL_KEY_DIR_LEFT);
	AddKeyBinding(pComp, "KeyboardRight",'S', VIRTUAL_KEY_DIR_RIGHT);
	AddKeyBinding(pComp, "KeyboardUp", 'W', VIRTUAL_KEY_DIR_UP);
	AddKeyBinding(pComp, "KeyboardDown", 'Z', VIRTUAL_KEY_DIR_DOWN);
	AddKeyBinding(pComp, "KeyboardAltMagic", 8, VIRTUAL_KEY_GAME_MAGIC);

	AddKeyBinding(pComp, "KeyboardInventory", 'I', VIRTUAL_KEY_GAME_INVENTORY);
	//AddKeyBinding(pComp, "KeyboardAltTalk", 13, VIRTUAL_KEY_GAME_TALK); //not sure what this was for, special android key?  It caused ineventory to open AND dink to talk so was bad I think
	//AddKeyBinding(pComp, "KeyboardFire", VIRTUAL_KEY_DIR_CENTER, VIRTUAL_KEY_GAME_FIRE);
	AddKeyBinding(pComp, "KeyboardFire2", 'X', VIRTUAL_KEY_GAME_FIRE);
	AddKeyBinding(pComp, "KeyboardAltFire", VIRTUAL_KEY_SHIFT, VIRTUAL_KEY_GAME_FIRE);
	*/
	}
}

//W, A, S and D press the arrow keys, so they do whatever those do: walk, pick a line in a conversation, move
//around in the inventory.  See WASDKeys.h
bool App::WASDIsAllowed()
{
	//In a browser Ctrl+W closes the tab and a page can't stop that.  Ctrl is attack, so somebody who fights
	//while walking up would lose the game.
	if (GetPlatformID() == PLATFORM_ID_HTML5) return false;

	if (GetDinkGameState() != DINK_GAME_STATE_PLAYING) return false;
	if (g_dglo.m_bFullKeyboardActive) return false; //typing on the on-screen keyboard
	if (m_wasd.IsShortcutKeyHeld()) return false;

	for (int i = 0; i < WASDKeys::DIR_COUNT; i++)
	{
		if (DinkScriptExists("key-" + toString(WASDKeys::GetKeyScriptNumber(i)))) return false;
	}
	return true;
}

void App::OnRawKeyboard(VariantList *pVList)
{
	const uint32 key = pVList->Get(0).GetUINT32();
	const bool bDown = pVList->Get(1).GetUINT32() == 1;

	if (key == VIRTUAL_KEY_ALT || key == VIRTUAL_KEY_COMMAND)
	{
		m_wasd.SetShortcutKeyHeld(bDown);
		return;
	}

#ifdef WINAPI
	const bool bSmallLettersToo = false;
#else
	const bool bSmallLettersToo = true;
#endif

	const int dir = WASDKeys::GetDirection(key, bSmallLettersToo);
	if (dir == WASDKeys::DIR_NONE) return;
	if (!m_wasd.OnKey(dir, bDown, bDown && WASDIsAllowed())) return;

	const uint32 arrows[WASDKeys::DIR_COUNT] = { VIRTUAL_KEY_DIR_UP, VIRTUAL_KEY_DIR_LEFT, VIRTUAL_KEY_DIR_DOWN, VIRTUAL_KEY_DIR_RIGHT };
	VariantList v(arrows[dir], uint32(bDown));
	m_sig_raw_keyboard(&v);
}

void App::Update()
{
	BaseApp::Update();
	m_adManager.Update();

#if defined(RTLINUX) || defined(PLATFORM_LINUX)
{
    // Linux: SDL owns the window, pump all events
    SDL_Event ev;
    while (SDL_PollEvent(&ev))
    {
        VariantList v;
        v.Get(0).Set((Entity*)&ev);
        g_sig_SDLEvent(&v);
    }
}
#elif defined(PLATFORM_OSX)
{
    // macOS Cocoa: SDL does not own the window, but we still need to pump
    // SDL joystick/gamepad events. SDL_PumpEvents() processes the SDL event
    // queue without touching the Cocoa window or event loop.
    SDL_PumpEvents();
    SDL_Event ev;
    // Drain all joystick/gamepad events in one pass (SDL_JOYAXISMOTION=0x600
    // through SDL_CONTROLLERDEVICEREMAPPED=0x657 covers all pad events)
    while (SDL_PeepEvents(&ev, 1, SDL_GETEVENT,
                          SDL_JOYAXISMOTION, SDL_CONTROLLERDEVICEREMAPPED) > 0)
    {
        VariantList v;
        v.Get(0).Set((Entity*)&ev);
        g_sig_SDLEvent(&v);
    }
}
#endif

	g_gamepadManager.Update();

	if (!m_bDidPostInit)
	{
		m_bDidPostInit = true;
		m_special = GetSystemData() != C_PIRATED_NO;
		
		
		
		//build a GUI node
		Entity *pGUIEnt = GetEntityRoot()->AddEntity(new Entity("GUI"));

#ifdef RT_EXPIRING
		time_t rawtime, expiretime;
		time(&rawtime);
	
		expiretime = 1290050035 + ((3600)*24)*8; //expire in 8 days from Nov 18
		bool bExpired = expiretime < rawtime;

		if (bExpired)
		{
			ExpiredMenuCreate(pGUIEnt);
			return;
		}
	
#endif

		ArcadeInputComponent *pComp = (ArcadeInputComponent*) GetEntityRoot()->AddComponent(new ArcadeInputComponent);
		
		RemoveAndAttachAllAvailableGamepads();

		//add key bindings, I may want to move these later if I add a custom key config...

		AddKeyBinding(pComp, "Left", VIRTUAL_KEY_DIR_LEFT, VIRTUAL_KEY_DIR_LEFT);
		AddKeyBinding(pComp, "Right", VIRTUAL_KEY_DIR_RIGHT, VIRTUAL_KEY_DIR_RIGHT);
		AddKeyBinding(pComp, "Up", VIRTUAL_KEY_DIR_UP, VIRTUAL_KEY_DIR_UP);
		AddKeyBinding(pComp, "Down", VIRTUAL_KEY_DIR_DOWN, VIRTUAL_KEY_DIR_DOWN);
		AddKeyBinding(pComp, "Talk", ' ', VIRTUAL_KEY_GAME_TALK);
		m_sig_raw_keyboard.connect(1, boost::bind(&App::OnRawKeyboard, this, _1));

		AddKeyBinding(pComp, "GamePadInventory", VIRTUAL_DPAD_SELECT, VIRTUAL_KEY_BACK);
		AddKeyBinding(pComp, "GamePadInventory2", VIRTUAL_DPAD_BUTTON_UP, VIRTUAL_KEY_GAME_INVENTORY);
		AddKeyBinding(pComp, "GamePadEscape", VIRTUAL_DPAD_START, VIRTUAL_KEY_F1);
		AddKeyBinding(pComp, "GamePadFire", VIRTUAL_DPAD_BUTTON_DOWN, VIRTUAL_KEY_GAME_FIRE);
		AddKeyBinding(pComp, "GamePadTalk", VIRTUAL_DPAD_BUTTON_RIGHT, VIRTUAL_KEY_GAME_TALK);
		AddKeyBinding(pComp, "GamePadMagic", VIRTUAL_DPAD_BUTTON_LEFT, VIRTUAL_KEY_GAME_MAGIC);
		
		AddKeyBinding(pComp, "GamePadSpeedup", VIRTUAL_DPAD_LBUTTON, 'M', true);
		AddKeyBinding(pComp, "GamePadSpeedup2", VIRTUAL_DPAD_RBUTTON, 9);
	
		if (GetEmulatedPlatformID() == PLATFORM_ID_ANDROID)
		{
			//certain joysticks might have shoulder buttons that don't work, but triggers do so...
			//AddKeyBinding(pComp, "GamePadInventory3", VIRTUAL_DPAD_LTRIGGER, VIRTUAL_KEY_GAME_INVENTORY);
			//AddKeyBinding(pComp, "GamePadPause", VIRTUAL_DPAD_RTRIGGER, VIRTUAL_KEY_BACK, true);
		}

		AddKeyBinding(pComp, "Inventory", 13, VIRTUAL_KEY_GAME_INVENTORY);
		AddKeyBinding(pComp, "Magic", VIRTUAL_KEY_SHIFT, VIRTUAL_KEY_GAME_MAGIC);
		AddKeyBinding(pComp, "Fire", VIRTUAL_KEY_CONTROL, VIRTUAL_KEY_GAME_FIRE);
		AddKeyBinding(pComp, "Speedup", 9, 9); //handle tab
		AddKeyBinding(pComp, "Quicksave", VIRTUAL_KEY_F5, VIRTUAL_KEY_F5);
		AddKeyBinding(pComp, "Quickload", VIRTUAL_KEY_F9, VIRTUAL_KEY_F9);
		AddKeyBinding(pComp, "DinkHDMenu", VIRTUAL_KEY_F1, VIRTUAL_KEY_F1);
		AddKeyBinding(pComp, "ToggleLog", VIRTUAL_KEY_BACKTICK, VIRTUAL_KEY_BACKTICK, false);

		if (GetEmulatedPlatformID() == PLATFORM_ID_HTML5)
		{
			AddKeyBinding(pComp, "HTML5Back", VIRTUAL_KEY_BACK, VIRTUAL_KEY_BACK, false);

		}
		if (GetVar("check_icade")->GetUINT32() == 0)
		{
			AddDroidKeyboardKeys();
		}

		//let's add our fake pointer so the gamepad can also be used to control things on the main menu
		Entity* pPointer = GetEntityRoot()->AddEntity(new Entity("Pointer"));
		pPointer->AddComponent(new EmulatedPointerComponent);
		AddFocusIfNeeded(pPointer, false, 0, 0, 2); //note the higher priority, so this will always render last
	
		if (DoesCommandLineParmExist("-autotest"))
		{
			AutoTesterInit(); //must run before MainMenuCreate so it can neutralize the continue-session popups
		}

#ifdef _DEBUG
//		BrowseMenuCreate(pGUIEnt);
		MainMenuCreate(pGUIEnt);
		GetEntityRoot()->PrintTreeAsText();
#else
		MainMenuCreate(pGUIEnt);
#endif
		MenuTestStart(pGUIEnt);

	}
	else
	{
		CheckForHotkeys();
	}

	if (AutoTesterIsActive()) AutoTesterUpdate();
	MenuTestUpdate();
	UpdateMenuInsets();
}

void App::Draw()
{
	BaseApp::Draw();

	AutoTesterOnPostDraw(); //only does something when a picture was asked for
}

void App::OnScreenSizeChange()
{
#ifdef _DEBUG
	LogMsg("Got OnScreenSizeChange");
#endif

	BaseApp::OnScreenSizeChange();
	if (GetPrimaryGLX() != 0)
	{
#if defined(RTLINUX) || defined(PLATFORM_LINUX) || defined(PLATFORM_OSX)
		UpdateViewport(GetPrimaryGLX(), GetPrimaryGLY());
#endif
		SetupOrtho();
		g_dglo.SetView(g_dglo.m_curView); //the game area depends on the shape of the screen
		DinkOnForeground(); //rebuild lost surfaces
		g_dglo.m_bForceControlsRebuild = true;
		if (GetDinkGameState() != DINK_GAME_STATE_PLAYING)
		{
			PrepareForGL();
		}
	}

	UpdateTitleBar();

#ifdef WINAPI
	GetApp()->GetVar("fullscreen")->Set(uint32(g_bIsFullScreen));
	if (!g_bIsFullScreen) //the size the window goes back to
	{
		GetApp()->GetVar("videox")->Set(uint32(GetPrimaryGLX()));
		GetApp()->GetVar("videoy")->Set(uint32(GetPrimaryGLY()));
	}
#ifdef _DEBUG
	LogMsg("Got OnScreenSizeChange:  Setting to %d, %d", uint32(GetPrimaryGLX()), uint32(GetPrimaryGLY()));
#endif
#elif defined(PLATFORM_OSX)
	GetApp()->GetVar("fullscreen")->Set(uint32(g_bIsFullScreen));
	GetApp()->GetVar("video_x")->Set(uint32(GetPrimaryGLX()));
	GetApp()->GetVar("video_y")->Set(uint32(GetPrimaryGLY()));
#ifdef _DEBUG
	LogMsg("Got OnScreenSizeChange:  Setting to %d, %d", uint32(GetPrimaryGLX()), uint32(GetPrimaryGLY()));
#endif
#endif
}

void App::GetServerInfo( string &server, uint32 &port )
{
#if defined (_DEBUG) && defined(WIN32)
//	server = "localhost";
//	port = 8080;

	server = "https://www.rtsoft.com";
	port = 80;

#elif !defined(RT_USE_LIBCURL)

	//native NetHTTP (mac and mobile) wants a bare hostname, it can't parse a scheme prefix
	//or do TLS anyway.  versions.php answers fine over plain http on port 80.
	server = "www.rtsoft.com";
	port = 80;

#else

	server = "https://www.rtsoft.com";
	port = 80;
#endif
}

int App::GetSpecial()
{
	return m_special; //1 means pirated copy
}

Variant * App::GetVar( const string &keyName )
{
	return GetShared()->GetVar(keyName);
}

std::string App::GetVersionString()
{
	if (IsDesktop()) return m_desktopVersionString;
	return m_versionString;
}

float App::GetVersion()
{
	if (IsDesktop()) return m_desktopVersion;
	return m_version;
}

int App::GetBuild()
{
	if (IsDesktop()) return m_desktopBuild;
	return m_build;
}

void App::OnMemoryWarning()
{
	BaseApp::OnMemoryWarning();

	GetAudioManager()->KillCachedSounds(false, true, 0, 1, false);
	DinkUnloadUnusedGraphicsByUsageTime(100); //unload anything not used in the last second
}

void App::UpdateVideoSettings()
{
	eVideoFPS v = (eVideoFPS)GetApp()->GetVarWithDefault("fpsLimit", Variant(uint32(VIDEO_FPS_LIMIT_OFF)))->GetUINT32();
	SetFPSLimit(60);

#ifdef _DEBUG
	//SetFPSLimit(20);

#endif
	//SetFPSLimit(v);
};

void App::SaveSettings()
{
	m_varDB.Save("save.dat");
}

void App::SaveAllData()
{

	//a test's throwaway games must never become the player's continue state
	if (GetDinkGameState() == DINK_GAME_STATE_PLAYING && !AutoTesterIsActive() && !IsTestRun(false))
	{
	//	SaveState(GetSavePath()+"state.dat");
		SaveState(g_dglo.m_savePath+"continue_state.dat", false);
		WriteLastPathSaved(g_dglo.m_savePath); //so we know what to reload
	}

	//GetAudioManager()->StopMusic();
	SaveSettings();
	SyncPersistentData();
}

void App::OnEnterBackground()
{
	//SaveAllData();
//	DinkUnloadGraphicsCache();

    /*
//I don't think we really need to uncache everything.  If low memory is a problem we could though..

	GetAudioManager()->KillCachedSounds(false, true, 0, 1, false);
	LogMsg("Unloading some graphics");
	DinkUnloadUnusedGraphicsByUsageTime(0); //unload anything not used in the last second
*/

	//the window may never hear that a key was let go of
	for (int i = 0; i < WASDKeys::DIR_COUNT; i++)
	{
		VariantList v(uint32(WASDKeys::GetKeyScriptNumber(i)), uint32(0));
		OnRawKeyboard(&v);
	}
	m_wasd.Reset();

	BaseApp::OnEnterBackground();
}

void App::OnEnterForeground()
{
	if (GetPrimaryGLX() == 0) return; //not ready, probably minimized on Windows

	BaseApp::OnEnterForeground();
    
}

bool App::GetIconsOnLeft()
{
	return GetShared()->GetVar("buttons")->GetUINT32() != 0;
}

//below is a sort of hack that allows "release" builds on windows to override the settings of whatever the shared main.cpp is telling
//us for window sizes
#ifdef _WINDOWS_
#include "win/app/main.h"
#endif



bool App::OnPreInitVideo()
{
	if (!BaseApp::OnPreInitVideo()) return false;

#ifdef PLATFORM_HTML5
	//don't do anything, we get the size from the browser
#endif


#ifdef _DEBUG

	//SetEmulatedPlatformID(PLATFORM_ID_IOS);
#endif

//#if !defined(_DEBUG) && defined(WINAPI)
#ifdef WINAPI

#ifdef RT_SCRIPT_BUILD
		
		SetEmulatedPlatformID(PLATFORM_ID_WINDOWS);
		g_winVideoScreenX = 1024;
		g_winVideoScreenY = 768;

#endif

//		g_winVideoScreenX = 800;
//		g_winVideoScreenY = 1280;

//windows only
		
		if (GetEmulatedPlatformID() == PLATFORM_ID_WINDOWS)
		{
			VariantDB temp;
			temp.Load("save.dat");
			Variant *pVarX = temp.GetVarIfExists("videox");
			Variant *pVarY = temp.GetVarIfExists("videoy");
			if (  (pVarX && pVarY && pVarX->GetUINT32() != 0 && pVarY->GetUINT32() != 0))
			{

				g_winVideoScreenX = pVarX->GetUINT32();
				g_winVideoScreenY = pVarY->GetUINT32();

				if (g_winVideoScreenX >= GetSystemMetrics(SM_CXSCREEN) && g_winVideoScreenY >= GetSystemMetrics(SM_CYSCREEN))
				{
					//before 2.09 the size of the fullscreen window was saved here too
					g_winVideoScreenX = 1024;
					g_winVideoScreenY = 768;
				}
			}
			else
			{
				g_winVideoScreenX = 1024;
				g_winVideoScreenY = 768;

			}

			g_bIsFullScreen = temp.GetVarWithDefault("fullscreen", uint32(1))->GetUINT32();

			if (DoesCommandLineParmExist("-window") || DoesCommandLineParmExist("-windowed"))
			{
				g_bIsFullScreen = false;
				GetApp()->GetVar("fullscreen")->Set(uint32(0));
			}

			//fullscreen never changes the resolution of the monitor, and it stays the same window
			g_bUseBorderlessFullscreenOnWindows = true;
			g_bKeepWindowForFullscreen = true;

			if (DoesCommandLineParmExist("-autotest"))
			{
				//force a consistent windowed size so the test screenshots are README-worthy
				g_winVideoScreenX = 1024;
				g_winVideoScreenY = 768;
				g_bIsFullScreen = false;
				GetApp()->GetVar("fullscreen")->Set(uint32(0));
			}

			int winX = 0, winY = 0;
			if (sscanf(GetParmAfter("-winsize").c_str(), "%dx%d", &winX, &winY) == 2 && winX > 0 && winY > 0)
			{
				g_winVideoScreenX = winX;
				g_winVideoScreenY = winY;
			}
		}

#endif

#if defined(RTLINUX) || defined(PLATFORM_LINUX)
		if (DoesCommandLineParmExist("-autotest"))
		{
			SetPrimaryScreenSize(1024, 768); //force a consistent window size for test screenshots
		}
		else
		{
			int winX = 0, winY = 0;
			if (sscanf(GetParmAfter("-winsize").c_str(), "%dx%d", &winX, &winY) == 2 && winX > 0 && winY > 0)
			{
				SetPrimaryScreenSize(winX, winY);
			}
		}
#endif
		return true;
}

//for palm webos and android
const char * GetBundlePrefix()
{

	const char * bundlePrefix = "com.rtsoft.";
	return bundlePrefix;
}

//applicable to Palm WebOS builds only
const char * GetBundleName()
{
	const char * bundleName = "rtdink";
	return bundleName;
}


void ImportSaveState(string physicalFname)
{

	Entity *pMenu = GetEntityRoot()->GetEntityByName("GameMenu");

	string originalDMODDir = g_dglo.m_dmodGameDir;
	string newDMODDir;

	bool bSuccess = GetDMODDirFromState(physicalFname, newDMODDir);
	//newDMODDir += "/";

	if (!bSuccess)
	{
		//RemoveFile(fName, false);
		GetAudioManager()->Play("audio/buzzer2.wav");
		PopUpCreate(pMenu, "Error loading save state.  Probably an older version, sorry.", "", "cancel", "Continue", "", "", true);
		SyncPersistentData();

	}
	else
	{
		LogMsg("We are in %s, but now we need %s", originalDMODDir.c_str(), newDMODDir.c_str());

		if (!newDMODDir.empty())
		{

			if (!FileExists(GetDMODRootPath() + newDMODDir + "dmod.diz"))
			{
				PopUpCreate(pMenu, "Can't find file " + newDMODDir + "dmod.diz" + ", maybe you need to install the DMOD first?", "", "cancel", "Continue", "", "", true);
				return;
			}
		}

		if (originalDMODDir == newDMODDir)
		{
			LoadStateWithExtra(physicalFname);
		}
		else
		{
			//whole different dmod, we need to get fancy here
			LogMsg("Switching to correct DMOD dir for this quicksave...");
			//SetDinkGameState(DINK_GAME_STATE_NOT_PLAYING);

			Entity *pNewMenu = DinkQuitGame();
			KillEntity(pMenu);

			DisableAllButtonsEntity(pNewMenu);
			SlideScreen(pNewMenu, false);
			GetMessageManager()->CallEntityFunction(pNewMenu, 500, "OnDelete", NULL);

#ifdef PLATFORM_OSX
			InitDinkPaths(GetGameDataPath(), "dink", RemoveTrailingBackslash(newDMODDir));
#else
			InitDinkPaths(GetBaseAppPath(), "dink", RemoveTrailingBackslash(newDMODDir));
#endif
			GameCreate(pNewMenu->GetParent(), 0, physicalFname);
			GetBaseApp()->SetGameTickPause(false);
		}
	}
}

void ImportNormalSaveSlot(string fileName, string outputFileName)
{
	//well... directly loading it is possible but.. uhh.. DMODs may need their own startup
	//scripts so I better just copy the file over instead.
	Entity *pMenu = GetEntityRoot()->GetEntityByName("GameMenu");

	string path = g_dglo.m_dmodGamePathWithDir;

	if (path.empty())
	{
		//must be dink and not a DMOD, special case
		path = GetSavePath()+"/dink/";
	}

	//fix outputfilename if it's wrong
	StripWhiteSpace(outputFileName);
	int index = (int)outputFileName.find_first_of('(');
	if (index != string::npos)
	{
		//it probably looks like "save2 (2).dat" due to chrome renaming if it existed, fix it
		outputFileName = outputFileName.substr(0, index - 1) + "."+GetFileExtension(outputFileName);
	}
	LogMsg("Copying %s to %s", fileName.c_str(), (path + outputFileName).c_str());

	if (!GetFileManager()->Copy(fileName, path + outputFileName, false))
	{

		PopUpCreate(pMenu, ("Error copying " + outputFileName + " into "+ g_dglo.m_dmodGamePathWithDir + outputFileName+"!").c_str(), "", "cancel", "Continue", "", "", true);

		return;
	}
	
	PopUpCreate(pMenu, "Ok, we've put " + outputFileName +" into the active game directory. You can now load this save slot like normal.", "", "cancel", "Continue", "", "", true);

}


void App::OnMessage( Message &m )
{
	m_adManager.OnMessage(m); //gives the AdManager a way to handle messages
	
	
	if (m.GetClass() == MESSAGE_CLASS_GUI)
	{
		if (m.GetType() == MESSAGE_TYPE_HTML5_GOT_UPLOAD)
		{
			string fName = m.GetStringParm();
			string physicalFname = "proton_temp.tmp";
			int fileSize = GetFileSize(physicalFname);
			LogMsg("Got uploaded file %s (as %s). %d bytes", m.GetStringParm().c_str(), physicalFname.c_str(),
				fileSize);
			

			if (fileSize > 1024 * 1000)
			{
				//well, it's big, let's assume it's a full save state
				ImportSaveState(physicalFname);
			}
			else
			{
				ImportNormalSaveSlot(physicalFname, fName);

			}
		}
	}

	BaseApp::OnMessage(m);
}


void App::OnLoadSurfaces()
{
	LogMsg("Reloading dink engine surfaces");
	DinkOnForeground();

}

void App::OnUnloadSurfaces()
{
	LogMsg("Unloading dink engine surfaces");
	DinkUnloadUnusedGraphicsByUsageTime(0);

	//g_transitionSurf.Kill();
}

void App::FlushLog()
{
	if (m_logFileHandle != NULL)
	{
		fflush(m_logFileHandle);
	}
	
}
void App::AddTextToLog(const char *tex, const char *filename)
	{
		if (strlen(tex) < 1) return;

		if (m_logFileHandle == NULL)
		{
			//open 'er up
			m_logFileHandle = fopen(filename, "ab");
			if (!m_logFileHandle)
			{
				// Save path may not exist yet, try to create it
				string savePath = GetSavePath();
				if (!savePath.empty())
				{
#ifdef _WIN32
					_mkdir(savePath.c_str());
#else
					mkdir(savePath.c_str(), 0755);
#endif
					m_logFileHandle = fopen(filename, "ab");
				}
				if (!m_logFileHandle)
				{
					return; // silently fail, don't crash
				}
			}
			return;
		}
		
		if (!m_logFileHandle) return;
			fwrite(tex, strlen(tex), 1, m_logFileHandle);
	
		
	}

#ifdef WINAPI
//our custom LogMsg that isn't slow as shit
void LogMsg(const char* traceStr, ...)
{
	va_list argsVA;
	const int logSize = 1024 * 10;
	char buffer[logSize];
	memset((void*)buffer, 0, logSize);

	va_start(argsVA, traceStr);
	vsnprintf_s(buffer, logSize - 2, _TRUNCATE, traceStr, argsVA); //room for the strcat'd \r\n below
	va_end(argsVA);


	OutputDebugString(buffer);
	OutputDebugString("\n");

	if (IsBaseAppInitted())
	{
		GetBaseApp()->GetConsole()->AddLine(buffer);
		strcat(buffer, "\r\n");
		//OutputDebugString( (string("writing to ")+GetSavePath()+"log.txt\n").c_str());
		//this is the slow part.  Or was...
		GetApp()->AddTextToLog(buffer, (GetSavePath() + "log.txt").c_str());
	}

}

#endif

#ifdef PLATFORM_OSX

//our custom LogMsg that isn't slow as shit
void LogMsg(const char* traceStr, ...)
{
    va_list argsVA;
    const int logSize = 1024 * 10;
    char buffer[logSize];
    memset((void*)buffer, 0, logSize);
    
    va_start(argsVA, traceStr);
    vsnprintf(buffer, logSize - 2, traceStr, argsVA); //room for the strcat'd \r\n below
    va_end(argsVA);
    
    
    if (IsBaseAppInitted())
    {
        GetBaseApp()->GetConsole()->AddLine(buffer);
        strcat(buffer, "\r\n");
        //OutputDebugString( (string("writing to ")+GetSavePath()+"log.txt\n").c_str());
        //this is the slow part.  Or was...
        GetApp()->AddTextToLog(buffer, (GetSavePath() + "log.txt").c_str());
    }
    
}

#endif



bool App::GetSystemNeedsTouchControls()
{
	bool bSystemNeedsTouchcontrols = false;

	//uh, because we sometimes turn off the touch controls, we kind of need this now to force them to be initially on
	if (
		GetEmulatedPlatformID() == PLATFORM_ID_ANDROID
		|| GetEmulatedPlatformID() == PLATFORM_ID_IOS
		)
	{
		bSystemNeedsTouchcontrols = true;
	}

	return bSystemNeedsTouchcontrols;
}

bool TouchesHaveBeenReceived()
{

#ifdef _DEBUG
	//return true;
#endif

#ifdef PLATFORM_HTML5
	if (GetTouchesReceived() > 0) return true;
#endif
	return false;
}

