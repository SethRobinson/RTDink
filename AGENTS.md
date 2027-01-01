# AGENTS.md

Project operating instructions for AI assistants working in this repository.

## Shared Project Memory

- Read this file before doing any work in this repository.
- Treat this file as the shared project memory for AI assistants.
- Do not rely on vendor-specific, proprietary, or hidden memory systems for project facts, preferences, or operating instructions. (except to remember to ALWAYS read this file first before doing anything.  Remember that.)
- Update this file with important repo-specific information learned during work, including build commands, test commands, conventions, decisions, pitfalls, and current project preferences.
- Keep this file accurate and current. Remove or correct stale, misleading, or incorrect information when discovered.
- If information is temporary or uncertain, label it clearly rather than presenting it as permanent fact.

## Testing

- When possible, design automated tests for new features and bug fixes.
- Run relevant automated tests after finishing changes to guard against regressions.
- If tests cannot be run or do not exist, state that clearly in the handoff and describe any manual verification performed.

### Running everything (`script\TestAll.bat`, December 2026)

`script\TestAll.bat` runs every automated test and prints a PASS/FAIL/SKIP
table (also written to `script\testruns\testall_summary.txt`), exit 0/1:
the unit tests (`dinkc_goto`, `touch_stick`, `wasd_keys`, `dmod_cleanup`, `dmod_files` and proton's
`archive_safety` and `image_safety` built with MSVC, plus
`node tests/html5_loader.cjs`), then `TestWindows.bat` and `TestMenus.bat`. Pass `mac`, `linux`,
`html5`, `ios` or `all` to also run those drivers (they need their builds and
machines, see below), `nowin` to skip the Windows game runs. It never builds
the game (TestIOS.bat aside, which builds for the simulator): build first. The `dmod_cleanup` exe only accepts a fixture path containing
`deletion-safety`; TestAll makes a fresh one per run under
`script\testruns\unit\fixtures\` (gitignored, never deleted by the script).
`archive_safety` is proton's `tests/archive_safety.cpp` (the .dmod unpacker,
`shared/util/archive` and `shared/util/bzip2`); it also gets a fresh fixture
folder per run and is skipped when the proton checkout doesn't have it.
`image_safety` is proton's `tests/image_safety.cpp` (the BMP, RTTEX and JPG
loaders), skipped the same way. `dmod_files` is `tests/dmod_files.cpp`: the
script text decoder, `separate_string`, `replace` and the dir.ff reader,
built from `source/dink/misc_util.cpp` and `FFReader.cpp` with
`tests/dmod_files_stubs/` standing in for the engine (build lines at the top
of the file; add `/fsanitize=address` when changing those readers).
Android has a driver (`TestAndroid.bat`, below); `all` doesn't include it,
since it needs an emulator or device running first.

Never run two install tests or autotests in the same game folder at once: they
write the same DMODs, saves and results. Runs side by side each need their own
copy of the game, which is what `TestWindows.bat` and `TestMenus.bat` make.

Test runs are silent and leave Continue alone (December 2026): `IsTestRun` in
`App.cpp` mutes the sound for `-autotest`, `-showmenu`, `-tour` and `-silent`,
and the first three never write the player's Continue file. Seth sits next to
the devices: close the game on every phone, tablet and simulator as soon as a
check is done (`adb shell am force-stop com.rtsoft.rtdink`, `xcrun devicectl
device process terminate`), and close crashed test windows yourself.

### Install tests (`script\TestInstall*.bat`, December 2026)

They install the finished package the way a player does, run it, and remove
it again: the smoke test in the installed game, a DMOD that stays installed,
a restart that plays and saves it, a reinstall or update that must continue
from that save, an uninstall that must keep the player's files (desktop) and
one that must leave nothing. All exit 0/1, honor `NO_PAUSE=1` and write
`script\testruns\install-<platform>\install_results.txt`.

- `TestInstallWindows.bat [nosign]`: the installer in `script\`, silently,
  into the default folder. Refuses if a real Dink HD is installed. `cleanup`
  removes what an interrupted run left. `nosign` tests the unsigned installer
  `BuildAndPackageWindows.bat nosign` puts in `script\builds\installtest\`.
- `TestInstallMac.bat [nonotarize]`: on the Mac in `~/rtdink_installtest` with
  its own home folder (`CFFIXED_USER_HOME`), never `/Applications`.
  `nonotarize` tests `script\builds\installtest\DinkSmallwoodHD-test.dmg`,
  where `BuildMac.bat nonotarize` leaves its DMG.
- `TestInstallLinux.bat [x86_64|aarch64]`: on glados, `HOME` is
  `~/rtdink_installtest/home-<arch>`, so the installed flatpak isn't touched
  (6 minutes, aarch64 9 in qemu; building the aarch64 bundle took 55). Each
  run starts with a new empty home and never adds Flathub to it, like a player
  who has only the system-wide one, and uses the README's install command. It
  also checks that the runtime is still supported and that the game may use
  gamepads (the permission only, no pad is pressed), and at the end installs
  the version that is live on rtsoft.com and updates it: saves must survive.
- `TestInstallAndroid.bat`: the release APK (`gradlew assembleRelease`).
  Refuses a real device that has Dink HD on it, since it would delete its
  saves. On an emulator it removes an existing copy without asking.
- `TestInstallIOS.bat <UDID> [build]`: a real iPhone or iPad through
  `devicectl`, which must be unlocked and reachable. It re-signs a copy of
  the archived app as `com.rtsoft.RTDink.installtest` ("Dink Test"), so a
  Dink HD on the device and its saves aren't touched. It also leaves the game
  for the Settings app and comes back. `build` compiles the Mac's checkout
  instead of using `BuildIOSRelease.sh`'s archive. A crash report is fetched
  and its top frames printed. Hold the device in landscape when it starts:
  that is how a wrong size (below) showed up, and no simulator did.

On iOS and Android the autotest's screenshots fail when the picture is
portrait. In December 2026 an iPhone in landscape drew the game squashed
into a portrait shape while all other checks passed. Look at the pictures of
a new platform or OS version once, a PASS doesn't say they look right.

The game side is two parms that go with `-autotest` (results version 10):
`-keepdmod` leaves the DMOD of the URL install in place (`KEPT_DMOD: <dir>`),
and `-playdmod <dir>` does a short run (4 tests) that plays it: the first
one saves to slot 1, a later one loads it and reports `DMOD_SAVE PASS
(continued from the earlier save)`.
With a player's own save in slot 1 it is loaded and left alone, `DMOD_PLAY`
says if it runs, and `DMOD_SAVE` fails because the gold isn't the test's 4321:
that is how to check an old save by hand. The autotest times itself with
`TestTick()`, never `GetTick()`: loading a save sets the game clock to its
hours of play, which made every wait time out at once (December 2026).

Save slots (`save*.dat`) load across versions, state files (Continue,
quicksave, autosave) don't: anything below `SAVE_FORMAT_VERSION` (3.3 since
March 2025, so 2.08 and later) is refused with "Probably an older version".
The update from the real 2.08 (installer in `~/dink_release_backups/20261228-193036-ea071d/`
on rtsoft.com) was tested by hand on Windows on December 27, 2026: 2.09 installed over it continued its session
and loaded its save slot.

Batch files that call a `.ps1`: save `%~dp0` before any `shift` (it moves `%0`
too) and test the result with `if not "%ERRORLEVEL%"=="0"`, not `if errorlevel
1`. PowerShell returns a negative code when it can't find the script, and
`TestInstallWindows.bat` once reported PASS that way without running.

`UploadWindowsVersion`, `UploadMacVersion` and `UploadFlatpakVersion` refuse
a file unless its install test passed with exactly that file (SHA256) and
skipped nothing, so test builds and stale results don't count.

### Menu layout test (`script\TestMenus.bat`, December 2026)

Opens every menu of the built Windows version at 4:3, 16:9, iPhone and tall
window shapes, fails if a button or label isn't completely on the screen, and
leaves a picture of each in `script\testruns\menus\` (about a minute; `-Sizes
1920x1080 -Menus main,about` picks). Look at the pictures after changing a
menu, a PASS doesn't say it looks right. The options it uses are in
`source\MenuTest.h` and work in any build: `-showmenu <name>`, `-touch`,
`-zoomview`, `-viewprompt`, `-press <button> <ms>`, `-iconsleft`,
`-chat` (the choice menu, with the controls a conversation has), `-keys <list>`
(keys and pictures at set times, see the header), `-checklayout <ms>`, and `-winsize WxH` on Windows
and Linux.
`-showmenu loading` holds the screen a game shows while it loads, `loadinglong` and `loadinglongest` do it with
long DMOD titles.
A new menu gets a name there and in `TestMenus.ps1`.
`-autosavems 900` autosaves that often instead of every 5 minutes, together with `-game <dir> -tour ...` it
stresses saving in a DMOD.
`main -press About 3200` takes its picture while the main menu slides out and
the next one slides in, and fails if the main menu can't be seen beside it.

### DinkC goto regression

`tests/dinkc_goto.cpp` checks label lookup without a game build. From the
RTDink dir: `cl /EHsc /W3 /WX tests\dinkc_goto.cpp` (VS dev prompt) or
`g++ -std=c++11 -Wall -Wextra -Werror tests/dinkc_goto.cpp -o dinkc_goto`,
then run the executable (exit code 0 = pass; build it outside the repo or
delete it afterwards).
Keep the colon in the match for both semicolon-terminated and bare goto
targets; otherwise a command or longer label with the same prefix can win.

In-game DinkC checks: a throwaway DMOD folder holding only `dmod.diz` and
`story/start.c` (base game data fills in the rest) runs with
`-game <abs path> -window -nofocus`, and `debug("...")` lines report
results. Gotcha: on Windows `log.txt` is written through a buffered
`FILE*`, so killing the process loses it, and a clean quit saves state
(`last_saved_path`, continue data). Capture the `OutputDebugString`
copy instead (a DBWIN_BUFFER listener) and kill the process.

### Automated smoke test (`-autotest`, added July 2026)

The game has a self-driving smoke test: `dink -autotest` (implies `-window` and
`-skip`, forces a 1024x768 window) runs one scripted session that screenshots
the main menu, installs a DMOD through the live dinknetwork.com browser
pipeline, installs a DMOD from a URL, starts a new game and screenshots it,
plays a throwaway DinkC test DMOD (below), deletes everything it installed
(saves/continue state are preserved via backup+restore), writes
`autotest/autotest_results.txt` plus `autotest_mainmenu.png` /
`autotest_newgame.png` in the save dir, and quits.
The results file is the authoritative pass/fail channel (`SUMMARY: PASS (14/14)`
on the last line; the process exit code is always 0). Implementation:
`source/AutoTester.cpp` state machine, hooked from `App::Update`/`App::Draw`;
the two test DMODs are constants at the top of that file (browser test looks
up "Cycles of Evil" in the live list; URL test downloads the 24K
`abcdefgh.dmod`, plain http because the Mac build's NetHTTP has no TLS).

DinkC script checks (`DINKC_SCRIPTS`, December 2026; `client_version` since
results version 8 compares `get_client_version` with the version string): the
script lives in
`source/AutoTesterDinkC.h` as a string, so it needs no packaging on any
platform. The autotest writes it out as `dmods/autotest_dinkc/` (`dmod.diz` +
`story/start.c`; the base game supplies the rest), plays it like the DMOD
menu does, and reads its `debug("DINKC_TEST: PASS <check>")` lines through
`g_pDinkCDebugHook` (dink.cpp calls it for every DinkC `debug()` line).
Every name in `AUTOTEST_DINKC_CHECKS` must pass and the script must print
`DINKC_TEST: done`; per-check `DINKC_CHECK:` lines go into the results
file. To cover a new engine fix, add a check there (the header says how).
A stale `autotest_dinkc` folder from a crashed run is removed at startup
only if its `dmod.diz` is the autotest's own. A deliberately broken check
was confirmed to turn the run into `SUMMARY: FAIL`.

`AUDIO_PLAYBACK` (December 2026, results version 9) plays a wav, an ogg and a
midi on the main menu. Each must be playing after 0.8 seconds, and on the FMOD
platforms its level meter must have seen a signal, so silence fails too. The
result line has the FMOD version, the output type and the peaks. On Mac and
Linux (SDL2_mixer) it only checks that the sound is playing, and that asking
about music that was already stopped is safe (it crashed the Mac game when a
window took the focus during the test, fixed in proton December 27, 2026). On the web
FMOD makes no sound until the first click on the page (same with 2.02), so the
check sends the page a click event first.

`BMP_DECODE` (December 2026, issue #12; called `BMP32_DECODE` before
results version 4) builds twelve 2x2 BMPs in memory and loads each through
both of proton's SoftSurface BMP loaders: 32-bit BI_RGB with a zero 4th
byte (MS Paint) or alpha, 32-bit BI_BITFIELDS with a 40-byte header or a
V4 header with RGBA masks, 24-bit, 16-bit BI_RGB (555) and BI_BITFIELDS
(565, and 4444 with alpha), and top-down files at 8, 16, 24 and 32 bits.
Against the older SoftSurface it fails on the MS Paint case (alpha 0, an
invisible image); with the top-down row flip broken it fails on
`rgb32_alpha_topdown`. Add a case to `CheckBMPDecode`'s table for a new
format.

`PACKED_DECODE` (December 2026, results version 5) packs a buffer with
proton's RTPACK code and unpacks it through the size-checked
`DecompressRTPackToMemory`: the good one must round trip, and headers that
don't fit their data (cut short, sizes past the end, impossible sizes) must
come back NULL. Sprites and tiles of a DMOD load through `FileManager::Get`,
which unpacks anything that starts with an RTPACK header, so this path sees
files from strangers. Add a row to `CheckPackedDecode`'s table for a new case.

`IMAGE_FILES`, `SCRIPT_TEXT` and `DIR_FF` (December 2026, results version 6)
hand the loaders files that don't hold what they say: images through
`SoftSurface::LoadFileFromMemory` (both BMP loaders, RTTEX, JPG, PNG), script
text through the `.d` decoder, `separate_string` and `replace`, and index
files through `FFReader`. Each case must load or be turned down as its table
says. `IMAGE_FILES` needs the proton checks from December 2026 (see the
flatpak pin below) and fails against older proton. The DinkC script gained
`long_line`, `long_word`, `long_text`, `bad_numbers` and `ini_numbers` for
the interpreter itself.

`STATE_ROUNDTRIP` (same version) runs in the new game: the pass that tidies
a loaded state file (`SanitizeLoadedState`) must change no byte of the
running game (`CountBytesSanitizeLoadedStateChanges`), and the game must
load a state it just wrote with the player's data unchanged. It is the guard
against a new check in that pass altering good saves. The files themselves
aren't compared: a load renumbers the pictures (`DefragUsedPicIDs`), so a
state saved after a load never matches the one loaded. Then the other way:
`SaveStateWithBadValues` writes a state with numbers and text no game would
write, and loading it must leave nothing for the pass to fix (with the pass
switched off the check fails, that was tried). A field added to
`SanitizeLoadedState` gets a bad value in `SaveStateWithBadValues` too.

`FULLSCREEN` (December 2026, results version 13, Windows only) goes into
fullscreen and back three times in the new game: it must stay the same window,
cover the monitor, come back to the same place, and the game clock must go on.
It fails on the old way of switching, which made a new window each time.

`WASD_KEYS` (December 2026, results version 11) presses the arrow keys and
WASD in the new game (all must press and let go of a direction; on the web WASD
must do nothing) and again in the DinkC test DMOD, which has a
`story/key-83.c`: there WASD must not walk and the script must run.
`STATE_ROUNDTRIP` also cuts a state file off at several places and each must be
refused.

`WARP_ANIMATED` (December 2026, results version 7) also runs in the new
game, after `STATE_ROUNDTRIP`: it puts an editor warp on the screen as a
repeating (brain 6) sprite with timer 0, touches it, and the warp must
finish within 10 seconds (it leads back to the same screen). Warps used to
wait for the warp sprite's seq to be 0 on every frame of the fade, and a
brain 6 sprite is at seq 0 for one frame per loop, so the screen faded
forever and Dink stayed frozen (Quest for Dorinthia's warp machine, screen
156, dinknetwork forum MID=188855). `process_warp_man` now waits for seq 0
only until the fade starts. With the default 33 ms timer the old code only
failed some of the time, hence timer 0. On a failure the check stops the
sprite's animation so the run can go on.

Asserts: the iOS driver tests a Debug build, and an assert there stops the
run. Nothing a file or a script can hold may reach an `assert`; turn the
file down or clamp the number instead. The Debug Windows build ran
`-autotest` clean in December 2026.

### Files of a DMOD are input (December 2026)

Everything in a DMOD folder is written by a stranger: images, `dir.ff`,
scripts, `dink.ini`, `dink.dat`, `map.dat`, `hard.dat`, and also save and
state files (a DMOD can ship `save*.dat`, `autosave.dat` and
`continue_state.dat`, and its own script can load them). Rules the code
follows now, keep to them:

- Script and ini text only goes into a buffer together with the buffer's
  size: `read_next_line`, `get_word`, `separate_string`, `replace`,
  `decipher_string`, `dink_decompress` and `decompress_nocomp` all take one
  and cut what doesn't fit. `strcpy_safe` is NOT bounded (it is a plain
  copy): don't use it for text from a file unless the length is known.
- A number from a script, dink.ini, a map or a save is checked where it
  becomes an array index: `IsBadSpriteIndex`, `IsBadScriptIndex`,
  `SequenceIsValid`, `IsValidPicIndex`, `SafeMapIndex`, `SafeItemIndex`,
  `SafeMagicIndex` (the `Safe...` ones give slot 0, which the game doesn't
  use, for a number out of range). A new DinkC command that takes a sprite,
  sequence, frame, script or screen number needs the same check.
- Loaded data is cleaned once, right after the read: `SanitizePlayerInfo`
  (saves), `SanitizeLoadedState` (state files), `SanitizeSmallMap` (a map
  screen). Add new fields that index something to those.
- `FFReader` checks the index of a `dir.ff` against the file's size.
- `LoadState(path, true)` walks through the whole state file first
  (`StateFileIsComplete`) and refuses one that ends too early: a copy cut short
  used to load halfway and crash. A block added to `SaveState` must be added
  there too.

- Bases (`base_walk` etc.) and a few other sprite numbers are kept as the
  script set them, since scripts read them back, and checked where they are
  used: `SeqIsActive(base+dir)`, the check after `animate:` in `ThinkSprite`,
  `get_distance_and_dir`, `shadow_brain`. Do the same for a new one.
- A script can be gone after any nested `process_line` or `run_script`: a
  procedure that ends continues its caller from inside itself, which may kill
  it. Check `g_scriptInstance[script]` before using it again.
- `ScriptStackIsFull` ends a script when the stack is nearly used up (endless
  recursion, a loop of procedure calls without a wait). It asks the system for
  the real limit; phones have 1 MB, about 200 nested calls.
- Pictures can be missing: `g_pSpriteSurface[pic]` and `g_tileScreens[i]` may
  be NULL also after `check_pic_status` said true.

The audit behind these (December 28, 2026) read all of `process_line` and what
uses the stored numbers. Each hole was tried with a small DMOD in the old and
the new build, then 48 DMODs of the library were toured in both (`-game <dir>
-window -nofocus -tour 60 14`, see `source\MenuTest.h`; give every run its own
copy of the game): no crashes, same screens, and the few differences in logs
and pictures also showed up between two runs of the same build. Do that again after a
change to the script code. The autotest's `sprite_numbers`, `short_anim` and
`endless_scripts` cover the worst ones on every platform.

Kept on purpose, real DMODs depend on it (the DMOD library was measured,
see the limits in `process_line`): script lines up to 511 characters, words
up to 99, script file names up to 15 characters (longer ones are cut, as the
name field always did), choice text longer than its 100 character row (it
runs into the next rows, never past the table), only the first 20 choices of
a menu shown, frame number 100 in `SET_SPRITE_INFO`, and BMPs whose last
rows are missing. Treat a DMOD as a program, not as a document.

DMOD installs go through proton's `TarHandler`. With `limitToSingleSubdir`
(always on here) an archive must put everything in one folder: files in the
base, a second folder, names that leave the folder, GNU long-name entries
and archives with no folder at all are refused as "Error -4 unpacking".
`firstDirCreated` never has a trailing slash.

Player data during a run: `state.dat` and `dink/continue_state.dat` are
parked under `.autotest_bak` names and put back at cleanup; a run that was
killed leaves them parked and the next run restores them first. The test
games can't write continue state anyway (`App::SaveAllData` skips it while
the autotest is active): an unfocused window gets the OS "entering
background" message, whose save used to overwrite the player's continue
state. Downloaded test DMODs from a killed run stay behind, though, and
make the next run's install checks fail ("no new dmod dir found"): remove
`coe` and `abcdefgh` from the DMOD dir by hand.

Per-platform driver scripts (all honor `NO_PAUSE=1`, exit 0/1, copy artifacts
to `script\testruns\<platform>\`, which is gitignored):

- `script\TestWindows.bat` - copies the built game to
  `script\testruns\windows\run` (without saves, like a first start) and runs
  `-autotest -nofocus` there, so the one in `bin` and its Continue file aren't
  touched and can be played meanwhile; build first. A crash under `-nofocus`
  writes `log.txt` and quits with code 3, without the "Dink crashed!" box. `-nofocus` matters: Seth uses this PC while tests
  run, and without it the window pauses as soon as it isn't in front.
  `DMODInstallMenu.cpp` used to force Windows run-in-background OFF after
  every download, which froze `-nofocus` runs at the next focus loss; it now
  restores the previous setting.
- `script\TestMac.bat` - runs the last dev build on studiomac over ssh
  (`OSX/build/Release/Dink Smallwood HD.app`, produced by BuildMac.bat).
  Requires seth logged into the mac's GUI session.
- `script\TestLinux.bat [x86_64|aarch64]` - runs the installed flatpak on
  glados over ssh with `DISPLAY=:0` (glados has a real display).
  BuildFlatpak.bat installs the flatpak; rebuild before testing or you test
  a stale binary. `aarch64` runs the aarch64 flatpak through
  qemu-user-static on glados (installed December 2026, glados has
  passwordless sudo), artifacts in `testruns\linux-aarch64\`. `LINUX_HOST`
  overrides the ssh target, e.g. a real ARM box with the flatpak installed
  (Seth's Patchy notes on BRAIN list a Raspberry Pi 5, `pi@pi5.local`,
  which didn't resolve from MOTHER in December 2026).
- `script\TestAndroid.bat` (+ `.ps1`) - runs `-autotest` through adb on the
  attached device/emulator (`-Serial` to pick), against the build already
  installed (`AndroidGradle\BuildAndInstallDebug.bat`); parms go in as the
  `parms` intent extra. RTDink saves to the app's external files dir, so
  results come from `/sdcard/Android/data/com.rtsoft.rtdink/files/autotest/`
  (run-as fallback, debuggable builds only). First run December 19, 2026:
  the release APK passed on an API 35 x86_64 emulator (Google Play image).
  Start the emulator with `-gpu host` (`-no-window -no-audio` keep it off
  the desktop and speakers): with `swiftshader_indirect`, which `-gpu auto`
  picked headless, Android's own `system_server` aborted on
  `EGL_BAD_CONFIG` and restarted the system under the game ("autotest did
  not finish (exited)"). Only the x86_64 library gets tested that way; the
  arm64 one needs a real device.
- `script\TestHTML5.bat` (+ `TestHTML5.ps1`) - serves `html5\` from a local
  HttpListener on 127.0.0.1 and loads `RTDink.html?parms=-autotest` in
  headless Edge (own profile in `%TEMP%\rtdink_autotest_edge`). The game
  can't write to the host, so `AutoTester.cpp`'s `EndRun()` POSTs the two
  pngs and the results (last, the "done" signal) to `autotest_upload` on
  the serving origin, and the page stays open; the driver closes Edge.
  Build first with `html5\build_release.bat nopause`. The live dinknetwork
  downloads work from the page (no CORS trouble). On web and mobile the
  `-autotest` parm also turns on skip mode in `App::Init`, since only the
  desktop branches did that before.
- `script\TestIOS.bat [local]` - pushes HEAD (or a working-tree snapshot) to
  the mac's `ios-test-build` branch, then `script/TestIOSSim.sh` there builds
  `RTDink.xcodeproj` for the arm64 simulator (Debug, unsigned, into
  `~/rtdink_iossim_build`), uninstalls/reinstalls on "iPad (A16)" with the
  newest iOS that has one (`IOS_SIM_NAME` overrides; a fresh container keeps an
  earlier crashed run's DMODs from failing the install checks), launches
  with `-autotest` and collects from the app's `Documents/autotest/`. The
  untracked `iOSIcons\` and `bin\curl-ca-bundle.crt` are copied over when
  the mac lacks them. It uses the mac's proton checkout, which BuildMac and
  TestIOS update from GitHub, so unpushed proton changes aren't tested.
  December 2026 fixes it needed: `AutoTester.cpp` added to the iOS project,
  the libcurl xcframework paths made absolute (`/Users/Seth/dev/Frameworks`,
  they were relative to a different checkout depth), deployment target
  12.0 -> 15.0 (Xcode 27's minimum), and in proton the iOS delegate moved
  from the removed `UIAccelerometer` to CoreMotion and iOS `LogMsg` stopped
  passing log text to `printf` as a format (the DinkC `%n` check crashed it).
- `BuildMac.bat` and `TestIOS.bat` push to `%MAC_HOST%:<repo>` directly
  (December 2026). They used to push through a saved `studiomac` git remote
  made from the first run's MAC_HOST, so `MAC_HOST=studiomac` (the ssh alias,
  for when `studiomac.local` doesn't resolve) reached ssh but not git.

Screenshots: the autotest reads the framebuffer with its own `glReadPixels`
of `GetPrimaryGLX/Y`. `SoftSurface::BlitFromScreenFixed` places its read
with `GetScreenSizeY()`, which on iOS is smaller than the GL framebuffer, so
its captures came out half black there.

Gotcha: the Cocoa entry path on Mac never passed argv to the app; `App::Init`
now ingests it via `_NSGetArgc/_NSGetArgv` (this also made `-game`/`-window`
etc work on Mac for the first time).

### DMOD deletion compatibility (October 2026)

Proton's recursive deletion API now requires physical absolute paths. The
menu and autotest use `source/DMODCleanup.h` to turn the usual relative
`dmods/` root into an explicit app-base path, resolve POSIX OS cache aliases,
and delete only one immediate DMOD child. Do not pass `GetDMODRootPath() + name`
straight to the engine deletion API. Failures must be reported; disappearance
of `dmod.diz` alone does not prove the entire folder was removed. Startup's
`temp.dmod` cleanup uses `RemoveFile(path, false)` since a cache path can already
be absolute. The download/unpack cleanup uses file-only deletion as before.
Windows `-game name` can intentionally return an empty relative root; the
helper binds that case to the checked app base too, never to an unchecked cwd.

`tests/dmod_cleanup.cpp` exercises the production helper without starting the
game. From the parent Proton repo, compile with `cl /EHsc /W3 /WX /I shared
RTDink/tests/dmod_cleanup.cpp` (or `g++ -std=c++11 -Wall -Wextra -Werror -I shared`)
and pass the executable to Proton's `tests/deletion_safety.py --native <exe>`.
See `../docs/deletion-safety.md` for complete commands and the build matrix.
The helper tests pass on Windows, Linux, macOS and Emscripten. Windows Release
x64, Linux, macOS Release, HTML5 and Android native arm64 builds were checked.
Android CMake now includes `AutoTester.cpp`, which was previously missing and
broke its link.
These are companion changes in this separate repo; committing Proton alone
does not include them.


## No GPL code

Never use, copy or port source from FreeDink (GPL) for this game, and don't open it as a reference either. For how the original behaves use Seth's own source, or run the game.

## Security

- Never commit sensitive data, including credentials, tokens, passwords, private keys, cookies, customer data, personal data, or machine-specific authentication material.
- If an AI assistant needs authentication data or other secrets for local work, use `agents_secret.md` for those notes.
- `agents_secret.md` must stay ignored by git and must not be committed.
- Do not put secrets in commit messages, logs, issue text, pull request descriptions, generated docs, or other tracked files.
- Before committing, review staged changes for accidental secrets.

## Git

- Never add OpenAI/Codex/Claude etc as a co-author on git commits.
- NEVER `git commit` unless explicitly told to commit.
- NEVER `git push` unless explicitly told to push. "Commit" means commit
  locally only; committing is not permission to push.

## Bug fixes must not break existing DMODs

Seth, December 29, 2026: every fix has to be made carefully if it could break an existing DMOD. Reproduce the reported
bug first and fix only that, as small as possible; if it can't be reproduced, say so and don't fix something
else instead. Leave alone what a DMOD can rely on (text and sprite positions, timing, script results), and tell Seth
before making a fix that could still affect one.

## Menus and the shape of the screen (December 2026)

- The virtual screen used to be 1024x768 on every device, stretched to fit, so
  the menus were squished on anything that isn't 4:3. Now
  `SetupFakePrimaryScreenSizeToFit(1024, 768)` (proton, opt-in) gives it the
  shape of the real screen, never smaller than 1024x768: 1365x768 at 16:9,
  1670x768 on an iPhone 17 Pro, 1024x1365 on a tall window. One virtual unit
  is as wide as it is high.
- Place things with `source/GUI/MenuLayout.h`, not with `iPhoneMapX/Y`,
  which grow with the screen and would stretch the spacing again: `MenuSizeX/Y`
  for sizes, `MenuColumnX` for text and buttons (a centered column that gets
  wider only partly, which also keeps them clear of phone cutouts),
  `MenuBottomY` for the bottom row, `MenuExtraX/Y` for how much bigger than
  1024x768 the screen is. At 4:3 they all give the old positions, and the
  pictures at 1024x768 are pixel for pixel the old ones: keep it that way.
- Art is never stretched. `CreateMenuBackground`, `CreateMenuBottomBar` and
  `CreateMenuFire` repeat theirs mirrored to the sides and up (the fire
  picture includes the wall behind it, so the two must stay aligned, and
  nothing may be drawn outside the menu's own screen: menus slide past each
  other, and an overhang hid the one next to it in December 2026), and
  `CreateMenuWideBar` widens only the plain middle of a list bar.
- A menu calls `SetMenuLayout(pBG, func)`; `func` runs when the menu is made
  and again when the window gets another shape. It moves the buttons and fills
  scroll areas again. New menus need one, or they keep the old layout after
  a resize or fullscreen toggle.
- Fullscreen never changes the monitor's resolution. Windows: a borderless
  window, always (December 2026; the option for a real mode is gone), and the
  same window is kept (`g_bKeepWindowForFullscreen`, proton's AGENTS.md
  "Fullscreen on Windows"). Linux: `SDL_WINDOW_FULLSCREEN_DESKTOP`. Mac: the
  system's own fullscreen. The autotest's `FULLSCREEN` check (Windows only,
  results version 13, so 16 tests there and 15 elsewhere) switches six times.
  `-keys "8000f"` switches too.
- The picture of the game itself didn't change: it is 4:3 inside the window
  (`RecomputeAspectRatio`) unless the player picks "Force screen stretching"
  or the zoomed touch view, which fill the screen by design. The touch
  controls hang on the bottom corners. The web page keeps its canvas at 4:3,
  so nothing changes there.

### Camera cutouts and round corners (December 2026)

- Phones draw the game under the camera cutout. No picture the game takes of
  itself shows that: the chat menu's up arrow was hidden on an iPhone 17 Pro
  while every test and picture looked fine, Seth had to find it.
- `MenuSideInset()` (`MenuLayout.h`) is how far buttons and text must stay from
  both sides, `MenuTopInset()` from the top. It comes from proton's
  `GetScreenSafeInsets()`, which iOS and Android fill in. Everything in the
  centered column (`MenuColumnX`) is clear anyway, anything else needs it.
  `UpdateMenuInsets` lays things out again when the numbers change.
- `TestMenus.bat` runs every menu on three such phones too (sizes ending in
  `-island`, `-wide` and `-hole`, the option is `-notch`, in `MenuTest.h`). It
  draws the cutouts and corners in red, on both sides since a phone can be held
  either way, and fails if one hides a part of a button, text or the joypad.
  A new kind of phone: add a row to `g_menuTestNotches` and a size to the script.
- The real thing: `xcrun simctl io <id> screenshot --mask=black` shows a
  simulator's cutout. On an Android 15 emulator `adb shell cmd overlay enable
  com.android.internal.display.cutout.emulation.tall` adds one; the start
  command is `am start -n com.rtsoft.rtdink/com.rtsoft.RTAndroidApp.Main`.
  Android before 15 keeps the game out of the cutout by itself.

### Touch controls (December 2026)

- The joypad: `source/TouchStick.h` has all the math and no engine code
  (`tests/touch_stick.cpp`), `FPSControlComponent` connects it to touches,
  pictures and keys. A thumb on an arrow presses it like a d-pad, a thumb
  anywhere else on that side of the screen gets the pad moved under it. The
  pad follows a thumb that slides off, and directions and the dead zone have
  some slack so nothing flickers. Dink only knows eight directions.
- Size: about 21 mm on a phone (it was 14 mm), going by the shape of the
  screen (`SetupPosition`): phones are 16:9 or longer, anything shorter is a
  tablet and keeps the old size.
- `IsInPadArea` leaves out the top row and every button in "Controls". The pad
  gets touches before the buttons do, so a button that isn't a child of
  "Controls" needs its own exception there.
- The controls are made again all the time (status bar, view, dialogs).
  `g_padHandOver` gives a thumb that is steering to the new pad.
- Phones have round corners: `GetCornerInset` keeps the pause button and the
  rabbit out of them, and `MenuSideInset` everything out of the camera cutout
  (see above). Nothing moves at 4:3.
- Touching the top of the screen asks before it switches the view
  (`ViewPromptCreate`), it was too easy to do by accident.
- Android turns with the phone between the two landscape sides
  (`sensorLandscape`, which also ignores the rotation lock, since most people
  have that on). iOS always did.
- `ApplyAspectRatioGLMatrix` works its matrix out itself: the Android
  emulator's driver returned a wrong one from `glGetFloatv`, which put the
  game's picture left of the middle.
- To try touches on the emulator: `adb shell input motionevent DOWN|MOVE|UP x
  y`, `adb exec-out screencap -p`, and `adb emu sensor set acceleration
  -9.8:0:0` to turn it around. Start the game with `--es parms '-showmenu game
  -skip'`.

### WASD (December 2026)

- `source/WASDKeys.h` holds the rules (`tests/wasd_keys.cpp`), `App::OnRawKeyboard`
  turns the raw W, A, S and D messages into raw arrow key messages, so walking,
  choice menus and the inventory all get them without knowing about it.
- A DMOD's own keys win: if W, A, S or D has a script (`story/key-87`, `65`,
  `83`, `68`, `.c` or `.d`, in the DMOD or the base game), all four are off in
  that game. About 1 in 12 library DMODs has one, mostly S.
- Off while Alt or Command is held, while the on-screen keyboard is up, outside
  a game, and on the web: there Ctrl is attack and Ctrl+W closes the tab, which
  a page can't prevent.
- A key that was pressed is always let go of again, also when the game loses
  the focus. Android has no character for a letter while Ctrl is held; proton's
  `AppOnKey` works the letter out from the keycode for the raw message.
- On Windows the codes of the small letters are other keys (`a` is number pad
  1), so only capitals count there.

### Android loading screen (December 2026)

- `res/drawable-nodpi/launch_screen.png` is a copy of `media/launch_screen.png`,
  the picture iOS shows. Proton's `SharedActivity` shows a drawable of that name
  until the game has drawn a few frames; apps without one don't change.
- Android 12 and later put their own splash before it (the app icon in a
  circle). The themes make that plain black.

### The game clock and popups

- Tips and questions stop the game clock and put it back when they are clicked
  away (`gamePaused`). Leaving a menu without that leaves the clock stopped: no
  controls, nothing moves, screens stay dark. `GameCreate` starts the clock
  itself since December 2026; the autotest clicks tips away like a player.

### Text in the game stays where it is (December 2026)

- Never move, shift or clamp the text of `say` and `say_xy`, in any view: DMODs place it at exact coordinates (Seth,
  December 29, 2026). The original game draws it on all of its 640x480 screen, also over the status bar, and
  doesn't crop it at line 400 (Seth's original source, `text_draw`).
- The loading screen's title is a menu text, that one shrinks to fit and loses its end if it would get too small
  (`FitLoadingTitle`).

## Renderer per platform (December 2026)

- Windows: proton's shader pipeline is the default (Seth confirmed it for 2.09),
  `-fixedpipeline` gives the old renderer. Web: shader only. Mac, Linux, iOS and
  Android: the old fixed-function renderer, their builds don't define
  `RT_SHADER_PIPELINE_AVAILABLE`.
- `bin\log.txt` says `ShaderPipeline: initialized` when it is in use. The game
  falls back by itself only when the driver lacks the GL2 functions. Windows was
  tested on an NVIDIA card only, older Intel and AMD graphics are untested.

## Building (verified July 2026)

A Windows build alone doesn't prove the code compiles: `SendGUI(type, 0, 0)`
built with MSVC and broke Android, Mac and Linux as ambiguous (December 2026, write
`0.0f, 0.0f`). `gradlew assembleRelease` is the quickest check, under a minute
after a small change. A failed build leaves the old APK, DMG or flatpak where it
was, so check the exit code before testing one.

### Windows (Release GL x64)

Requires the Proton SDK sibling layout (this repo lives at `proton/RTDink`, SDK at
`proton/shared`) and VS 2026 (v18) Community. Command-line build that works:

```
"C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" windows_vs2017\iPhoneRTDink.sln /p:Configuration="Release GL" /p:Platform=x64 /m
```

Output: `bin\winRTDink_Release GL.exe`. Zero warnings expected: a cleanup pass
(Aug 2026) got Windows Release/Debug GL, Mac and HTML5 builds warning-free, so
treat any new warning as a regression. Two intentional oddities from that pass:
the DinkC parser's `strchr(temp, '=')` calls used to read `strchr(temp, '<=')`
etc but always truncated to '=' (kept, DMOD script compat depends on it), and
MainMenu's CheckForImportedSavedGames platform check preserves its historical
"return if Windows" behavior rather than the "return unless iOS" it appears to
have wanted.

### Windows packaging (`script\BuildAndPackageWindows.bat`)

- Does NOT compile; it packages an already-built `winRTDink_Release GL.exe` into
  `dink.exe`, builds the NSIS installer (`DinkSmallwoodHDInstaller.exe`), and stages
  a portable tree in `script\builds\win`.
- Needs env vars `RT_PROJECTS` (d:\projects) and `RT_PROTON_UTIL`
  (proton\shared\win\utils), plus NSIS at `d:\projects\util\NSIS`.
- It keeps saves (save*.dat, quicksave, autosave, continue_state.dat) out of
  the package by removing them from its staged copy; the ones in `bin\dink`
  stay (until December 2026 it deleted those). The installer skips them too.
- The installer and uninstaller take `/S` (silent) and the installer
  `/D=<folder>`; `Uninstall.exe /S /DELETEUSERDATA` also removes saves and DMODs.
- Signing (December 2026): the EV token is plugged into another PC (BRAIN), so the
  script signs through `%RT_PROJECTS%\Signing\Sign-OnBrain.ps1`, which copies the
  file there over ssh, runs sign.bat, verifies the timestamped signature and
  copies it back. The Windows PowerShell CLIXML lines it prints are noise.
- History: sign.bat (in `%RT_PROJECTS%\Signing`, outside this repo) requires THREE args:
  file, description, info URL (feeds signtool `/d` and `/du`). Calling it with 2
  args makes `/du` eat the filename and signing fails. Fixed July 2026: the script
  now passes the URL and aborts if signing fails.
- The staged readme comes from `script\win_installer\readme.txt` (same file the
  NSIS installer ships); the repo root has README.md only.

### zlib (upgraded December 2026)

- Proton's bundled zlib went from 1.2.3 to 1.4. The source, the files kept
  and the upgrade steps are in `..\shared\util\zlib\PROTON_README.txt`.
- Windows: `bin\zlibwapi.dll` is the x64 DLL that proton's
  `shared\win\zlib\BuildZlibDlls.bat` builds (the script copies it here; it
  can't while the game is running). The exe imports it by ordinal and the
  ordinals are fixed, so an exe built before the upgrade runs with the new
  DLL. `zlib1.dll` is the 32-bit zlib: the x64 game never loaded it
  (`libcurl-x64.dll` carries its own, zlib-ng since libcurl 8.24), so the package scripts
  and the installer stopped shipping it, and the installer deletes the copy
  an older install left. `bin\zlib1.dll` stays in the repo only for the
  Win32 project configurations.
- HTML5 compiles the bundled source: `html5\build_release.bat` lists
  `gzlib.c gzread.c gzwrite.c gzclose.c` where `gzio.c` was and passes
  `-DZ_HAVE_UNISTD_H`, so it needs a proton checkout that has zlib 1.4.
- The other platforms link the system's zlib, nothing to upgrade there: the
  flatpak runtime (freedesktop 26.08) has zlib-ng (1.3.1), the macOS and iOS 27.2 SDKs
  1.2.12, Android the device's own (the NDK r27 headers say 1.3.0.1).
- `..\shared\util\unzip` (MiniZip 1.01h) only reads the game's own packaged
  data (Android APK assets), never a downloaded DMOD. It was left as it is,
  apart from one type change it needed to compile against the new zlib.

### libcurl on Windows (updated December 2026)

- The Windows game downloads through `libcurl-x64.dll` (`RT_USE_LIBCURL`,
  proton's `Network/NetHTTP_libCURL.cpp`). Since December 18, 2026 that is
  libcurl 8.24.0, the official curl-for-win binary kept in
  `..\shared\win\lib\x64` (was 7.67.0 with OpenSSL 1.1.1b, both from 2019).
  Source, hashes and update steps: `..\shared\win\lib\x64\LIBCURL_README.txt`.
- It is ONE DLL with its TLS library (LibreSSL) linked in. The game ships
  `libcurl-x64.dll`, `curl-ca-bundle.crt` and `LICENSE.libcurl.txt`;
  `libssl-1_1-x64.dll` and `libcrypto-1_1-x64.dll` are gone from `bin`, the
  package scripts and the installer, and the installer deletes the copies an
  older install left. The CA bundle is still needed: the code passes it as
  `CURLOPT_CAINFO`, relative to the working directory.
- `bin\` is gitignored apart from a few files, so these three are copied
  from `..\shared\win\lib\x64` by hand (INSTALL.md step). The linker input
  is still `libcurl.dll.a`, the project file didn't change. After copying a
  new set of headers and import library, set their modified time to now or
  MSBuild won't notice them (the zip's dates are older than the object files).
- `bin\curl-ca-bundle.crt` is also what the Android build copies into its
  assets (`AndroidGradle\PrepareResources.bat`) and what the iOS project
  bundles, so refreshing it for Windows refreshes it for those on their
  next build.
- Not updated, other platforms: iOS links the libcurl 7.74.0 / OpenSSL
  1.1.1i xcframework on the Mac (`/Users/Seth/dev/Frameworks`), Android
  links static libcurl 8.9.1 / OpenSSL 3.4.0 from proton's
  `shared\android\optional_src\libs\libcurl-android`, Linux uses the
  flatpak runtime's libcurl, and the macOS and HTML5 builds don't use
  libcurl at all.

### FMOD (updated December 27, 2026: 2.03.16)

- Windows, web, Android and iOS play audio through FMOD Engine
  (`AudioManagerFMODStudio`); Mac and Linux use SDL2_mixer. Was 2.02.06/07
  from 2022. No code changes were needed. 2.04 was still "Early Access".
- Download from https://fmod.com/download#fmodengine (needs Seth's login; the
  browser may put up a native Save dialog per file, which only he can click).
  Every copy is gitignored and replaced by hand. Unpack, don't install: 7-Zip opens the Windows exe, the
  iOS dmg has to be mounted on the Mac. Copy `api` and `doc` to:
  - Windows: `..\shared\win\fmodstudio`, then `api\core\lib\x64\fmod.dll`
    to `bin\fmod.dll`.
  - Web: `..\shared\html5\fmodstudio`. Since 2.03 the library is in
    `api/studio/lib/w32` (there is no `upstream` folder anymore).
  - Android, TWO folders: `..\shared\android\optional_src\libs\f` (RTDink
    links the .so from here) and `...\libs\fmodstudio` (the headers come from
    here; other apps use its .so too). Keep the tracked placeholder txt. Also
    `api\core\lib\fmod.jar` to `AndroidGradle\app\libs\fmod.jar`.
  - iOS: `/Users/Seth/dev/Frameworks/fmodios` on the Mac.
  Set the files' modified time to now, or MSBuild won't relink.
- Other Proton apps link the same shared folders: after their next build they
  need the new `fmod.dll` in their own `bin` (and Android apps the new
  `fmod.jar`). An exe refuses to start its audio with a DLL older than the
  headers it was built with (`AudioManagerFMOD::Init`).
- The old versions are in `D:\projects\proton\fmod_old` (and
  `bin\fmod_2.02.06.dll`, and `fmodios_20207` on the Mac) until 2.09 is out.
- When comparing FMOD versions with a test program, set the same
  `setDSPBufferSize` in both (the defaults differ) and play MIDIs in real time
  (with the non-realtime output, a MIDI that starts with a rest stays silent).

### Flatpak (`script\BuildFlatpak.bat [x86_64|aarch64] [local]`)

- Builds remotely on the `glados` Linux box over ssh. By default it pushes
  committed HEAD to a `flatpak-build` branch there; uncommitted local changes are
  NOT included.
- Pass `local` (any position) to build the current working tree instead: the
  script makes a throwaway snapshot commit via a temp index (your real index and
  any staged files are untouched) and pushes that. `.gitignore` is respected, and
  saves/`agents_secret.md` are force-stripped from the snapshot as a second layer.
  The CMake install rule also excludes `save*.dat`/`quicksave`/`autosave*`/
  `continue_state` from the flatpak itself, so saves have three layers keeping
  them out.
- The script checks for the freedesktop Platform+Sdk on glados and installs
  them `--user` if missing. The version comes from the manifest
  (`runtime-version`), 26.08 since December 28, 2026: 24.08 went out of
  support and players saw a warning when installing. A runtime lives about two
  years, `flatpak remote-info --user flathub org.freedesktop.Platform//26.08`
  shows an "End-of-life" line when it's time for the next one.
- Its SDL2 is sdl2-compat on top of SDL3. SDL3 only uses Wayland if
  `WAYLAND_DISPLAY` is set, or the session type is, so a game started over ssh
  says "No available video device": set `WAYLAND_DISPLAY=wayland-0`, the test
  scripts do. Its CMake 4 refuses FluidSynth 2.3.4's helper project without
  `CMAKE_POLICY_VERSION_MINIMUM` in the environment (in the manifest).
- `--device=all` in the manifest is for gamepads. With `--device=dri` the game
  saw none, that was so in 2.08. `--device=input` is narrower but Flatpak
  before 1.15.6 doesn't know it (Ubuntu 24.04 has 1.14).
- The bundle is made with `--runtime-repo` (Flathub's address). Without it,
  the README's `flatpak install --user` fails for a player who has only a
  system-wide Flathub, which is what flatpak.org's setup page gives them.
- Linux players get the game two ways: these bundles on rtsoft.com (they never
  update by themselves), and `linux_setup.sh`, which builds GitHub's master, so
  a push to master is a release for them. It isn't on Flathub. On December 28,
  2026 the script built fine in containers of Ubuntu 24.04, Debian 13, Fedora
  and Arch, and the Ubuntu one passed `-autotest` (podman on glados, `xvfb-run`
  and `SDL_AUDIODRIVER=dummy`).
- The manifest builds proton from GitHub at a pinned commit, NOT the local
  checkout. In December 2026 the pin (`16b16b1`) was 176 commits old and
  every build failed on `util/SafeDelete.h` (the October DMODCleanup change
  needs newer proton); it now points at `0dab56a`
  (screen safe insets, which the menus need; before that `fd8a9a4` for the SDL
  audio fix; `1a90d0c` has the screen that fits any shape, which the
  menus need; before that `73c745a`
  for the image loader checks and `74b3c05` for `PACKED_DECODE` and the
  reworked archive reader). The Mac
  and iOS builds take proton from GitHub too (the pinned commit is there
  since December 2026). Bump the pin whenever RTDink
  starts using newer proton, and push that proton commit first. Proton
  fixes that aren't on GitHub yet are not in the flatpak.
- The script shows only the last 5 lines of a failed build. For the real
  error, rerun on glados with `flatpak-builder --user --force-clean
  --build-only <scratch dir> flatpak/com.rtsoft.DinkSmallwoodHD.json` and a
  full log.
- The remote flatpak-builder command runs with `set -o pipefail` so the
  `| tail -5` pipe cannot hide a failed build; the script exits 1 on failure and
  0 on success, and honors `NO_PAUSE=1` to skip the final `pause` for automation.

### macOS (`script/BuildMac.bat [local] [nonotarize] [adhoc]`) (verified July 2026)

- Builds remotely on `seth@studiomac.local` over ssh, same pattern as the
  Flatpak script: pushes committed HEAD (or a `local` working-tree snapshot)
  to a `mac-desktop-build` branch in `~/projects/proton/RTDink` on the Mac,
  runs `script/BuildAndPackageMac.sh` there, and copies the finished
  `DinkSmallwoodHD.dmg` back to `script/`. Honors `NO_PAUSE=1`.
- Layout on the Mac mirrors Windows: RTDink is cloned INSIDE the proton
  checkout (`~/projects/proton/RTDink`). The Xcode project
  (`OSX/RTDink.xcodeproj`) references `../../shared` and `../../RTSimpleApp`,
  so a sibling layout does NOT work.
- Universal binary (arm64 + x86_64), macOS 12+ (was 11+ until December 2026;
  Xcode 27 refuses deployment targets below 12.0). Audio is SDL2_mixer
  (`RT_USE_SDL_AUDIO`, the define is read by proton's AudioManagerSDL.h), no
  FMOD. Gamepads via GamepadProviderGCController (Apple GameController
  framework, in proton since July 2026; replaced GamepadProviderSDL2, which
  Linux still uses).
- SDL2/SDL2_mixer come from `~/Library/Frameworks` (official universal DMG
  releases, see INSTALL.md). Install with `ditto`/`cp -R`, never `cp -r`,
  which flattens the framework symlinks and later breaks codesign with
  "bundle format is ambiguous".
- Dev builds (plain `xcodebuild -configuration Release`) are ad-hoc signed so
  they work over ssh with a locked keychain, and load SDL2 from
  `~/Library/Frameworks`. The package script embeds the frameworks into the
  .app and does the real Developer ID signing (sign framework `Versions/A`,
  not the top-level `.framework` dir).
- Signing identity: `Developer ID Application: Robinson Technologies
  Corporation (7DA5SJEYK8)` (the old team MK4EZB35P7 found in ancient configs
  is dead). Over ssh the login keychain shows up locked; the package script
  unlocks it with the password read from `~/.rtdink_keychain_pass` on the Mac
  (chmod 600, never committed anywhere). Never call `security
  set-keychain-settings` on it: that setting stays, and until December 27, 2026
  the script made the keychain lock itself after 2 hours and on sleep, so macOS
  kept asking for the password ("sharingd wants to use the login keychain").
- Notarization reuses the `patchy-notary` notarytool keychain profile that
  was set up for the Patchy project (the credentials are Apple ID + team, not
  app specific). Override with the NOTARY_PROFILE env var if needed.
- The package script notarizes twice (December 2026): the app first (zipped),
  so its ticket can be stapled into the .app, then the DMG. With only the DMG
  stapled, a player who copies the app out needs Gatekeeper to reach Apple
  on the first launch, and an offline Mac refuses it.
- Gotcha fixed July 2026: on OSX `GetDMODRootPath()` returns the absolute
  save path, so it must not be passed to
  `CreateDirectoryRecursively(GetSavePath(), ...)` the way the relative
  Windows/Linux "dmods/" values are; doing so recreates the save dir inside
  itself.
- The game's save dir and log.txt on the Mac:
  `~/Library/Application Support/Dink Smallwood HD/`.
- History note: `.gitignore` used to ignore the whole `OSX` dir, which is why
  mac files kept going "missing" from the repo (e.g. MainMenu.xib in PR #23).
  Now only `OSX/build`, the generated xcworkspace, and stale local junk are
  ignored.
- The Cocoa window/view layer lives in the PROTON repo
  (`proton/shared/OSX/app`), not in RTDink. BuildMac.bat updates the mac's
  proton checkout with `git pull --ff-only` from GitHub, so proton changes
  must be committed AND pushed to SethRobinson/proton before a normal
  BuildMac.bat picks them up (RTDink changes are pushed directly by the
  script and don't need GitHub).
- Fullscreen gotcha (fixed July 2026, fix lives in proton
  `shared/OSX/app/MainController.mm`): `windowWillResize:` forces the window
  to 4:3, and AppKit also calls it during the native green-button fullscreen
  transition, which made the "fullscreen" window 4:3 (taller than the screen,
  game cropped top+bottom). It now skips the aspect forcing when the window
  is in or transitioning to/from fullscreen. Also `OSXToggleFullscreen()`
  (proton `shared/OSX/OSXUtils.mm`) used `[NSApp mainWindow]`, which is nil
  when the app isn't active (e.g. launched over ssh), so the toggle silently
  did nothing; it now falls back to keyWindow / first window.
- The Mac build accepts `-fullscreen` on the command line (forces fullscreen
  at startup regardless of the saved setting; `-window` still wins). Useful
  for testing fullscreen over ssh, e.g. launch the dev build with
  `-fullscreen -skip`, then verify the window rect equals the screen size
  with a small CGWindowListCopyWindowInfo helper (no TCC permissions needed;
  osascript/System Events and screencapture are both blocked over ssh).

## Releasing ("Build all three releases of the apps and upload them")

When Seth asks for this, build and upload the Windows, Mac, and Linux releases.
Before a real release, bump the version in ALL of these (2.09 is out
since December 28, 2026: downloads, web version, `versions.php` and the
tag `v2.09` on `d277728`; the stores were still to do then):

- `source/App.cpp`: `m_version` and `m_versionString` (the installer reads
  both). The autotest's `client_version` check fails if they disagree.
- `Info.plist`: `CFBundleShortVersionString` (iOS; the export raises the
  build number if it has to).
- `OSX/Info.plist`: `CFBundleShortVersionString`, and `CFBundleVersion` + 1.
- `AndroidGradle/app/build.gradle`: `versionName`, and `versionCode` + 1.
- `flatpak/com.rtsoft.DinkSmallwoodHD.metainfo.xml`: a new `<release>` with
  the release date.
- `script/versions.php`: the `windows`, `osx` and `linux` lines.
- `bin/version_history.txt`: a new entry (Seth edits the wording).
  Only list what a player of the last released version would notice: check
  each BUGFIX against that release's code (`git show v2.08:<file>`) and leave
  out bugs that were made and fixed since, or that only this release would
  have had. For the web version that means what was live on the site.

All three are hosted at `https://www.rtsoft.com/dink/<file>`. README.md's
download table links to these exact filenames, so don't rename anything.

Every upload (`script\Upload*.bat`, `html5\UploadToWebsite.bat`) goes through
`script\UploadRelease.ps1`: the files are staged outside the web root,
hash-checked, the live ones copied to `~/dink_release_backups/<stamp>/` on
rtsoft.com, the new ones renamed into place and downloaded again to compare.
It prints the commands that put the old files back. `.exe` files need a valid
timestamped signature. All honor `NO_PAUSE=1`; `UPLOAD_DRYRUN=1` shows what
would be sent and contacts nothing. Backups are never removed automatically.
To test a change to it, pass `-SshTarget` and a scratch `-RemoteDir` on
another machine, never the live folder. Don't use
`%RT_PROJECTS%\UploadFileToRTsoftSSH.bat` for releases, it writes straight
over the live file.

1. Run the smoke tests first (`script\TestWindows.bat` etc., see Testing
   above) so you don't ship a broken build. After building a package, run
   its `TestInstall` script: the uploads refuse a file that didn't pass.
2. **Windows**: build `Release GL x64` with MSBuild (command below), run
   `script\BuildAndPackageWindows.bat` (packages + signs + NSIS installer),
   then `script\UploadWindowsVersion.bat`
   (ships `DinkSmallwoodHDInstaller.exe`).
3. **Mac**: `script\BuildMac.bat` (no args: full signed + notarized build,
   takes a few extra minutes for Apple's notary service), then
   `script\UploadMacVersion.bat` (ships `DinkSmallwoodHD.dmg`).
4. **Linux**: `script\BuildFlatpak.bat` (no args builds both x86_64 and
   aarch64), then `script\UploadFlatpakVersion.bat` (ships both
   `DinkSmallwoodHD-<arch>.flatpak` bundles).

**Last**, once all the downloads are live: `script\UploadVersionsFile.bat`
publishes `script\versions.php` to `https://www.rtsoft.com/dink/versions.php`.
Desktop games fetch it at startup (`CheckForNewVersion` in
`source/GUI/MainMenu.cpp`) and offer the update when their platform's line has
a higher version, so publishing it early sends players to the old file. The
script refuses unless the installer, DMG and both flatpaks on the server are
the ones in `script\`. The Linux line points at the README's download table,
since one URL can't serve both architectures. Until 2.09 (published
December 28, 2026) the live file said 1.91 for the Mac and had no Linux line. Copy what was deployed over
`D:\website\dink\` afterwards (its own AGENTS.md has the rules).

The store builds go out by hand (nothing here uploads them):

5. **iOS**: after `TestIOS.bat` has put the source on the mac, run
   `ssh studiomac "bash projects/proton/RTDink/script/BuildIOSRelease.sh"`.
   It archives the `AdHoc` configuration (the project's release config),
   exports an App Store Connect IPA to `~/rtdink_ios_release/export/` and
   checks its signature and privacy manifest; upload it with Transporter or
   Xcode's Organizer. The export only raises the build number when that
   version already has one: 2.09 kept the 170 of `Info.plist` although 2.08 was
   build 170 too. Apple allows that on iOS, build numbers only have to be unique
   within one version (TN2420). So `CFBundleVersion` doesn't need bumping by hand.
   `PrivacyInfo.xcprivacy` (repo root, in the iOS project's resources) is
   required: the binary calls `stat`/`fstat`/`lstat` and
   `mach_absolute_time`, which Apple's "required reason" rules cover, and
   App Store Connect refuses uploads that don't declare them. Declare any new
   such API there. Run `TestInstallIOS.bat <UDID>` on a device with the
   newest iOS before uploading: in December 2026 iOS 27 closed the app at
   launch (no scene life cycle, see proton's AGENTS.md "iOS build notes")
   while the simulator test passed on iOS 17. `Info.plist` now has
   `ProtonMainNibFile` in place of `NSMainNibFile`, so an iOS build needs a
   proton that knows it: push proton first, the Mac takes it from GitHub.
6. **Android**: `AndroidGradle\BuildFinalBundles.bat` (the Play bundle,
   `app\build\outputs\bundle\release\app-release.aab`; `gradlew
   assembleRelease` gives an APK to test with `TestAndroid.bat`). Signed with
   the shared RTsoft key from `local.properties`. Google Play's rules as of
   December 2026, check before uploading:
   - Updates must target API 36 since August 31, 2026. The build targets 36
     since December 19, 2026, which brought two Android 16 changes with it:
     large screens ignore `screenOrientation` unless the app is a game
     (`android:appCategory="game"` in the manifest keeps it landscape), and
     Back no longer arrives as `KEYCODE_BACK` but through an
     `OnBackInvokedCallback`, which proton's `SharedActivity` now registers
     (it sends the same `VIRTUAL_KEY_BACK`; Back on the main menu quits).
     Verified on the API 35 emulator both ways: the old key path, and the
     callback path through a throwaway build with
     `android:enableOnBackInvokedCallback="true"`, which makes Android 13-15
     behave like 16. Not run on a real Android 16 device or image. AGP 8.8.2
     warns it was tested only up to compileSdk 35 (AGP 8.12 with Gradle 8.13
     is the first 8.x tested with 36); the build and tests pass regardless.
     A first launch on an emulator shows Android's "Viewing full screen"
     notice, which takes the first Back press; `adb shell settings put
     secure immersive_mode_confirmations confirmed` marks it seen.
   - Native libraries must be 16 KB page aligned for updates from
     February 1, 2027. Both are since December 27, 2026: `libRTAndroidApp.so`
     (`-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON` in `app/build.gradle`, NDK
     r27) and `libfmod.so` (FMOD 2.03.16; the 2022 one wasn't). Check with
     `llvm-readelf -lW` on the libs in the APK: every LOAD align must be
     0x4000.

Checks that caught nothing in December 2026 but are cheap: the Windows
installer can be unpacked with 7-Zip into a scratch folder and run there
with `dink.exe -autotest -nofocus` (tests exactly the files it installs,
without registering an install or the .dmod association), and `dumpbin
/dependents` on the shipped exe and DLLs shows anything missing. On the
Mac, mount the DMG, copy the app out with `ditto` and run its binary with
`-autotest`; `vmmap` on the running process shows SDL2 loading from
`Contents/Frameworks`, not `~/Library/Frameworks`.

The README screenshots (`doc/images/screenshot_*.png`) are copies of
autotest output; refresh them from `script\testruns\windows\` after UI
changes.

### HTML5 / web version (`html5\`, verified October 2026)

- Start the build from PowerShell or cmd, not Git Bash: emsdk sees `SHELL`,
  prints bash commands instead of setting the variables, and the script stops
  with the misleading "You need the environmental EMSCRIPTEN_ROOT set".
- Builds with Emscripten 6.0.3 from `d:\pro\emsdk` (`EMSCRIPTEN_ROOT`, set by
  proton's `base_setup.bat`). Build: `html5\build_release.bat nopause`; then
  `html5\UploadToWebsite.bat` uploads to `rtsoft@rtsoft.com:www/web/dink/`
  (live at https://www.rtsoft.com/web/dink/). `BuildAndUpload.bat` chains both.
- For automation, use `UploadToWebsite.bat nobrowser` or
  `BuildAndUpload.bat nobrowser` (also skips the final pause). The scripts
  anchor paths to their own directory and stop on build/upload failures.
  Build cleanup uses Proton's `SafeRemove.ps1`; upload overwrites only the
  named build/loader files without deleting the live loader directory, then
  publishes the cache-busted HTML after the payloads (through
  `script\UploadRelease.ps1`, see Releasing).
- October 8, 2026: fresh release built with Proton `f073700` and RTDink
  `ff45273`, deployed and hash-verified at the URL above. The Emscripten
  build succeeds with two existing `-Winvalid-pp-token` warnings from the
  JavaScript empty strings in Proton's `BaseApp.cpp` `EM_ASM` block; the
  older blanket warning-free HTML5 claim no longer applies. Local and live
  headless Edge verified the main menu and new game without JavaScript
  errors. Test artifacts belong in the
  ignored `script/testruns/` directory.
- `CustomMain4-3AspectRatioTemplate.html` (local, in `html5\`) is the
  hand-tweaked PWA/mobile page; sed generates `RTDink.html`/`index.html` from
  it, substituting the app name and an `RTBuildStamp` build stamp that
  cache-busts the js/wasm/data URLs. Edit the TEMPLATE, never the generated
  html, and don't switch back to proton's shared templates (the PWA/mobile
  tweaks would be lost). Same pattern as RTDscroll's July 2026 setup.
- `manifest.webmanifest`, the icon pngs, `.htaccess`, and `/web/arcade-mobile.js`
  live on the server only (mirrored in `d:\website\web\dink`); the upload
  script must never delete or overwrite them.
- Loader/file transfer (fixed October 8, 2026): keep the logo above the
  black canvas (no negative z-index) and dismiss the loader only in
  `onRuntimeInitialized`, never on plain download-status strings.
  `html5/DinkFileTransfer.js` restores the legacy loader's FileSaver and
  file-transfer helpers without redefining `Module` or booting the game
  twice. The template owns `#uploader`; imports write `/proton_temp.tmp`
  and send `MESSAGE_TYPE_HTML5_GOT_UPLOAD` (53) with the original filename.
  Preserve the local PWA/layout/cache-busting code. Do not include the
  complete legacy `RTLoader.js` (it also requests obsolete `.js.mem` data).
  `node tests/html5_loader.cjs` tests status transitions, cancelled/failed
  reads, import filenames/bytes, and download bytes/MIME without npm.
  Headless Edge checks cover desktop/mobile layout, an actual quicksave
  export/import round trip, and normal-slot byte transfer in an isolated
  browser profile. Menu clicks need a realistic down/up delay (about 150 ms)
  so the engine can register its file-picker click handler before mouseup.
  For HTML/JS-only releases, regenerate `RTDink.html` and `index.html` from
  the template using the existing binary build stamp, then run
  `UploadToWebsite.bat nobrowser htmlonly`; this uploads the helper and pages
  without recompiling or uploading the unchanged JS/WASM/data payloads.
- Stack size (fixed October 27, 2026): `build_release.bat` sets
  `-s STACK_SIZE=5MB`. Emscripten's default dropped to 64KB, and the DinkC
  interpreter's `run_script`/`process_line` recursion (~2.5KB of buffers per
  level) overflowed it on DMODs with nested procedure calls (Questlog
  Edition's quest log). Release builds don't check the stack, so the overflow
  silently corrupted static data and crashed later with an unrelated
  "RuntimeError: null function" (e.g. inside a `stringstream`). To diagnose
  crashes like that, build with `--profiling-funcs -sSTACK_OVERFLOW_CHECK=2`.
- Emscripten 6 port notes: needs `-s USE_SDL=1` (SDL 1.x shim no longer
  default), `-s INITIAL_MEMORY` (was TOTAL_MEMORY); `PRECISE_F32`,
  `--ignore-dynamic-linking`, `--memory-init-file` are gone.
- December 28, 2026: 2.09 deployed (build stamp 8:58:56). Before that, a game
  saved in the old live version (kept in `d:\website\web\dink\`) was continued in
  the new build on the same local address with the same browser profile, worth
  repeating before a deploy: players' saves live in the browser (IndexedDB).
- After a web deploy, copy the deployed files over `d:\website\web\dink\`
  (the local mirror of rtsoft.com) so the website repo can't clobber the game
  on its next site deploy; see the Feature Index in `d:\website\AGENTS.md`.

### AI-harness shell quirk (Claude Code sandbox on Windows)

The sandboxed shell sets `NoDefaultCurrentDirectoryInExePath=1`, so cmd does not
find `.bat`/`.exe` files in the current directory by bare name. This breaks the
`call setenv.bat` steps inside BuildAndPackageWindows.bat (installer then gets an
empty version string). When an AI session runs REAL builds (Seth wants real
builds, not sandbox-crippled ones), it must clear that variable first and run
without the sandbox, e.g. from PowerShell:

```
Remove-Item env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue
cmd /c ".\BuildAndPackageWindows.bat < nul"
```

Normal interactive shells are unaffected.


