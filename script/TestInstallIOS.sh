#!/bin/bash
#
# Installs the iOS version on a real iPhone or iPad, checks the game runs and can install a DMOD,
# updates it, uninstalls it and checks what is left. Runs ON the Mac, normally driven by
# script/TestInstallIOS.bat.
#
# Usage: TestInstallIOS.sh <device UDID> <expected version> [build]
#   (the .bat passes the version in source/App.cpp)
#   Tests the app inside ~/rtdink_ios_release/RTDink.xcarchive, the one BuildIOSRelease.sh exports the
#   App Store IPA from. With "build" it compiles the mac's checkout for devices first and tests that.
#
#   1. install under its own bundle id, com.rtsoft.RTDink.installtest ("Dink Test")
#   2. start it with -autotest -keepdmod (the whole smoke test, one downloaded DMOD stays installed)
#   3. start it again with -playdmod: the DMOD is still there, plays, and saves
#      then leave it for the Settings app and come back
#   4. install it once more on top, like an App Store update: the game continues from that save
#   5. uninstall: the app is gone
#
# A Dink HD that is already on the device, and its saves, are never touched: installing under the real
# bundle id would replace it, and uninstalling would delete its saves. So the app is copied, gets the
# other id and is signed again with the team's wildcard development profile, which must list the
# device (nothing is created or changed in the Apple developer account). Everything else in it is what
# the App Store gets.
#
# The device has to be paired with this Mac, reachable, in developer mode and UNLOCKED, and stay so
# for about 3 minutes (the game keeps the screen on while it runs).

set -uo pipefail

UDID="${1:?usage: TestInstallIOS.sh <device UDID> <version> [build]}"
WANT_VERSION="${2:?usage: TestInstallIOS.sh <device UDID> <version> [build]}"
: "${HOME:?}"
[[ "$UDID" =~ ^[0-9A-Fa-f-]+$ ]] || { echo "ERROR: \"$UDID\" is not a UDID"; exit 1; }

TEST_ID=com.rtsoft.RTDink.installtest   # only this id is ever installed, started or removed
TEAM=7DA5SJEYK8
REPO="${RTDINK_REPO:-$HOME/projects/proton/RTDink}" # what "build" compiles
SOURCE_APP="$HOME/rtdink_ios_release/RTDink.xcarchive/Products/Applications/RTDink.app"
ROOT="$HOME/rtdink_installtest"
WORK="$ROOT/ios-$UDID"
APP="$WORK/RTDink.app"
OUT="$ROOT/out-ios-$UDID"
RESULTS="$OUT/install_results.txt"
PASSED=0; FAILED=0; SKIPPED=0
START=$SECONDS

say() { echo "$1"; echo "$1" >> "$RESULTS"; }
# check NAME CONDITION_STATUS DETAIL
check() {
    local verdict=PASS
    if [ "$2" -eq 0 ]; then PASSED=$((PASSED+1)); else FAILED=$((FAILED+1)); verdict=FAIL; fi
    say "RESULT: $1 $verdict${3:+ ($3)}"
}
one_line() { tr '\n' ' ' | sed 's/  */ /g; s/ $//' | cut -c1-400; }
ctl() { xcrun devicectl "$@"; }
# every app with Dink's id in it: "id version build", one per line
dink_apps() {
    ctl device info apps --device "$UDID" --timeout 60 --json-output "$WORK/apps.json" >/dev/null 2>&1 || return 1
    python3 - "$WORK/apps.json" <<'PY'
import json, sys
for app in json.load(open(sys.argv[1]))["result"]["apps"]:
    if "rtdink" in app["bundleIdentifier"].lower():
        print(app["bundleIdentifier"], app.get("version"), app.get("bundleVersion"))
PY
}
installed() { dink_apps | grep -q "^$TEST_ID "; }
uninstall() { ctl device uninstall app --device "$UDID" --timeout 60 "$TEST_ID" > "$OUT/uninstall.log" 2>&1; }
install_app() { ctl device install app --device "$UDID" --timeout 300 "$APP" > "$OUT/install.log" 2>&1; }
finish() {
    say "SECONDS: $((SECONDS-START))"
    local verdict=PASS
    [ "$FAILED" -eq 0 ] || verdict=FAIL
    say "SUMMARY: $verdict ($PASSED/$((PASSED+FAILED)), $SKIPPED skipped)"
    [ "$FAILED" -eq 0 ]; exit $?
}
give_up() { check TEST_COMPLETED 1 "$1"; installed && uninstall; finish; }
locked() { ctl device info lockState --device "$UDID" --timeout 40 2>/dev/null | grep -q "passcodeRequired: true"; }

# an answer that can't be read counts as running, the wireless link drops now and then
running() {
    ctl device info processes --device "$UDID" --timeout 30 --json-output "$WORK/processes.json" >/dev/null 2>&1 || return 0
    grep -q 'RTDink.app.*RTDink' "$WORK/processes.json"
}
# copies the newest crash report of the test app and prints where it crashed
crash_report() {
    local list newest
    list="$(ctl device info files --device "$UDID" --timeout 60 --domain-type systemCrashLogs 2>/dev/null | grep -o 'RTDink-[0-9-]*[0-9.]*ips' | sort)"
    newest="$(echo "$list" | tail -1)"
    [ -n "$newest" ] || return
    ctl device copy from --device "$UDID" --timeout 60 --domain-type systemCrashLogs --source "$newest" --destination "$OUT/$1/crash.ips" >/dev/null 2>&1 || return
    grep -q "\"$TEST_ID\"" "$OUT/$1/crash.ips" || { rm -f "$OUT/$1/crash.ips"; return; }
    python3 - "$OUT/$1/crash.ips" <<'PY' | while read -r line; do say "  crash: $line"; done
import json, sys
body = json.loads(open(sys.argv[1]).read().split("\n", 1)[1])
print(body.get("procLaunch"), body.get("exception", {}).get("type"))
for thread in body["threads"]:
    if thread.get("triggered"):
        for frame in thread["frames"][:6]:
            print(body["usedImages"][frame["imageIndex"]].get("name"), frame.get("symbol"))
PY
}

# run_game NAME PARMS... : starts the app and waits for its results
run_game() {
    local name="$1" waited=0 gone=0 fetched="$OUT/$1/autotest_results.txt"; shift
    mkdir -p "$OUT/$name"
    if ! ctl device process launch --device "$UDID" --timeout 60 --terminate-existing "$TEST_ID" -- "$@" > "$OUT/$name/launch.log" 2>&1; then
        # devicectl sometimes loses the new process while it closes the running copy (error 10004), once more then
        grep -q 'error 10004' "$OUT/$name/launch.log" || return 1
        say "  $name: devicectl lost the launched game (error 10004), launching it once more"
        crash_report "$name"
        sleep 5
        ctl device process launch --device "$UDID" --timeout 60 --terminate-existing "$TEST_ID" -- "$@" >> "$OUT/$name/launch.log" 2>&1 || return 1
    fi
    sleep 8 # the game deletes the results of the run before it when it starts
    while [ "$waited" -lt 420 ]; do
        rm -f "$fetched"
        fetch autotest/autotest_results.txt "$fetched"
        grep -q '^SUMMARY:' "$fetched" 2>/dev/null && break
        # the game stays open when it's done, so gone twice in a row means it crashed or was closed
        if running; then gone=0; else gone=$((gone+1)); fi
        if [ "$gone" -ge 2 ]; then echo "the app is no longer running" >> "$OUT/$name/launch.log"; crash_report "$name"; break; fi
        sleep 4; waited=$((waited+4))
    done
    local shot
    for shot in autotest_mainmenu.png autotest_newgame.png autotest_dmod.png; do fetch "autotest/$shot" "$OUT/$name/$shot"; done
    fetch log.txt "$OUT/$name/log.txt"
    # don't take screenshots of the device itself: they'd show whatever else its owner has on it
    [ -f "$fetched" ] || return 1
    grep '^RESULT: .* FAIL' "$fetched" | while read -r line; do say "  game: $line"; done
    grep -q '^SUMMARY: PASS' "$fetched"
}
fetch() {
    ctl device copy from --device "$UDID" --timeout 60 --domain-type appDataContainer --domain-identifier "$TEST_ID" \
        --source "Documents/$1" --destination "$2" >/dev/null 2>&1
}
summary_of() { grep '^SUMMARY:' "$OUT/$1/autotest_results.txt" 2>/dev/null || echo "no finished results: $(tail -2 "$OUT/$1/launch.log" 2>/dev/null | one_line)"; }

[ -L "$ROOT" ] && { echo "ERROR: $ROOT is a link"; exit 1; }
rm -rf "$HOME/rtdink_installtest/ios-${UDID:?}" "$HOME/rtdink_installtest/out-ios-${UDID:?}"
mkdir -p "$WORK" "$OUT"

# ---------- the device ----------
BEFORE="$(dink_apps)" || { echo "ERROR: device $UDID doesn't answer. Unlock it, and plug it in if it's not on the same network."; exit 1; }
if locked; then echo "ERROR: device $UDID is locked. Unlock it and run this again."; exit 1; fi
if echo "$BEFORE" | grep -q "^$TEST_ID "; then
    echo "Removing the Dink Test app an earlier run left on the device..."
    uninstall
    BEFORE="$(dink_apps)"
fi

# ---------- the app ----------
LOGIN_KEYCHAIN="$HOME/Library/Keychains/login.keychain-db"
if ! security show-keychain-info "$LOGIN_KEYCHAIN" >/dev/null 2>&1 && [ -f "$HOME/.rtdink_keychain_pass" ]; then
    security unlock-keychain -p "$(cat "$HOME/.rtdink_keychain_pass")" "$LOGIN_KEYCHAIN"
fi
if [ "${3:-}" = "build" ]; then
    SOURCE_APP="$HOME/rtdink_iosdevice_build/AdHoc-iphoneos/RTDink.app"
    echo "Building for devices (log: ~/rtdink_iosdevice_build.log)..."
    if ! (cd "$REPO" && xcodebuild -project RTDink.xcodeproj -target RTDink -sdk iphoneos -configuration AdHoc CODE_SIGNING_ALLOWED=NO \
        SYMROOT="$HOME/rtdink_iosdevice_build" build) > "$HOME/rtdink_iosdevice_build.log" 2>&1; then
        grep -E "error:|Undefined symbols" -A2 "$HOME/rtdink_iosdevice_build.log" | head -30
        echo "ERROR: the build failed"; exit 1
    fi
fi
[ -d "$SOURCE_APP" ] || { echo "ERROR: $SOURCE_APP not found, run BuildIOSRelease.sh first (or pass build)"; exit 1; }

say "INSTALL_TEST: ios $(date +%Y-%m-%dT%H:%M:%S) device $UDID"
say "PACKAGE: $SOURCE_APP"
say "PACKAGE_EXE_UUID: $(dwarfdump --uuid "$SOURCE_APP/RTDink" | awk '{print $2}' | one_line)"
[ -n "$BEFORE" ] && say "ALREADY_THERE: $(echo "$BEFORE" | one_line)"

ditto "$SOURCE_APP" "$APP"
PLIST_VERSION="$(plutil -extract CFBundleShortVersionString raw "$APP/Info.plist")"
plutil -lint "$APP/PrivacyInfo.xcprivacy" >/dev/null; check PRIVACY_MANIFEST $? ""
STRAY="$(cd "$APP" && find . \( -name 'save*.dat' -o -name 'autosave*' -o -name 'quicksave.dat' -o -name 'continue_state*' -o -name 'state.dat' -o -name log.txt \) -print | one_line)"
[ -z "$STRAY" ]; check NO_STRAY_SAVES $? "$STRAY"

# the team's wildcard development profile, if it knows this device
PROFILE=
for FILE in "$HOME/Library/Developer/Xcode/UserData/Provisioning Profiles/"*.mobileprovision; do
    security cms -D -i "$FILE" > "$WORK/profile.plist" 2>/dev/null || continue
    [ "$(plutil -extract Entitlements.application-identifier raw "$WORK/profile.plist" 2>/dev/null)" = "$TEAM.*" ] || continue
    [ "$(plutil -extract Entitlements.get-task-allow raw "$WORK/profile.plist" 2>/dev/null)" = "true" ] || continue
    grep -q "<string>$UDID</string>" "$WORK/profile.plist" || continue
    # and one of its certificates must be in the keychain
    for INDEX in 0 1 2 3 4 5; do
        IDENTITY="$(plutil -extract "DeveloperCertificates.$INDEX" raw "$WORK/profile.plist" 2>/dev/null | base64 -D 2>/dev/null | shasum | cut -d' ' -f1 | tr a-f A-F)"
        if security find-identity -v -p codesigning | grep -q "$IDENTITY"; then PROFILE="$FILE"; break 2; fi
    done
done
[ -n "$PROFILE" ] || give_up "no wildcard development profile for this device in Xcode"

plutil -replace CFBundleIdentifier -string "$TEST_ID" "$APP/Info.plist"
plutil -replace CFBundleDisplayName -string "Dink Test" "$APP/Info.plist"
cp "$PROFILE" "$APP/embedded.mobileprovision"
cat > "$WORK/entitlements.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>application-identifier</key><string>$TEAM.$TEST_ID</string>
<key>com.apple.developer.team-identifier</key><string>$TEAM</string>
<key>get-task-allow</key><true/>
</dict></plist>
PLIST
SIGNED=0
if [ -d "$APP/Frameworks" ]; then
    for FRAMEWORK in "$APP/Frameworks/"*; do codesign --force -s "$IDENTITY" "$FRAMEWORK" >> "$OUT/sign.log" 2>&1 || SIGNED=1; done
fi
codesign --force -s "$IDENTITY" --entitlements "$WORK/entitlements.plist" "$APP" >> "$OUT/sign.log" 2>&1 || SIGNED=1
[ $SIGNED -eq 0 ] && codesign --verify --strict "$APP" >> "$OUT/sign.log" 2>&1 || give_up "signing failed: $(tail -2 "$OUT/sign.log" | one_line)"

# ---------- 1 install ----------
install_app; check INSTALL $? "$(grep -i error "$OUT/install.log" | head -2 | one_line)"
installed || give_up "the app is not on the device"

# ---------- 2 the smoke test ----------
echo "Running the game on the device (about 2 minutes, keep it unlocked)..."
run_game run1 -autotest -keepdmod; check GAME_RUNS $? "$(summary_of run1)"
[ -f "$OUT/run1/autotest_results.txt" ] || give_up "the game wrote no results"
VERSION="$(sed -n 's/^APP_VERSION: *//p' "$OUT/run1/autotest_results.txt" | tr -d '\r')"
[ "$VERSION" = "$WANT_VERSION" ] && [ "V$PLIST_VERSION" = "$WANT_VERSION" ]; check VERSION $? "game $VERSION, Info.plist $PLIST_VERSION, source $WANT_VERSION"
DMOD="$(sed -n 's/^KEPT_DMOD: *//p' "$OUT/run1/autotest_results.txt" | tr -d '\r')"
[[ "$DMOD" =~ ^[A-Za-z0-9_-]+$ ]]; check DMOD_INSTALLED $? "$DMOD"
[ -n "$DMOD" ] || give_up "no DMOD was left installed"

# ---------- 3 a restart: the DMOD is still there, plays and saves ----------
run_game run2 -autotest -playdmod "$DMOD"; check DMOD_PLAYS $? "$(summary_of run2)"
grep -q 'DMOD_SAVE PASS (saved to ' "$OUT/run2/autotest_results.txt" 2>/dev/null; check DMOD_SAVED $? ""

# leave the game for the Settings app and come back: it must still be the same process
game_pid() {
    ctl device info processes --device "$UDID" --timeout 30 --json-output "$WORK/processes.json" >/dev/null 2>&1 || return
    python3 - "$WORK/processes.json" <<'PY'
import json, sys
for process in json.load(open(sys.argv[1]))["result"]["runningProcesses"]:
    if process.get("executable", "").endswith("/RTDink.app/RTDink"):
        print(process["processIdentifier"])
PY
}
PID_BEFORE="$(game_pid)"
ctl device process launch --device "$UDID" --timeout 60 com.apple.Preferences > "$OUT/background.log" 2>&1; sleep 6
ctl device process launch --device "$UDID" --timeout 60 "$TEST_ID" >> "$OUT/background.log" 2>&1; sleep 5
PID_AFTER="$(game_pid)"
[ -n "$PID_BEFORE" ] && [ "$PID_BEFORE" = "$PID_AFTER" ]; check BACKGROUND_AND_BACK $? "process $PID_BEFORE, then ${PID_AFTER:-gone}"

# ---------- 4 an update keeps the player's files ----------
install_app; check UPDATE $? "$(grep -i error "$OUT/install.log" | head -2 | one_line)"
run_game run3 -autotest -playdmod "$DMOD"; check UPDATED_GAME_RUNS $? "$(summary_of run3)"
grep -q 'DMOD_SAVE PASS (continued from the earlier save)' "$OUT/run3/autotest_results.txt" 2>/dev/null
check SAVE_SURVIVED $? "$(sed -n 's/^RESULT: DMOD_SAVE //p' "$OUT/run3/autotest_results.txt" 2>/dev/null)"

# ---------- 5 uninstall ----------
uninstall; check UNINSTALL $? "$(grep -i error "$OUT/uninstall.log" | head -2 | one_line)"
AFTER="$(dink_apps)"; STATUS=$?
[ $STATUS -eq 0 ] && ! echo "$AFTER" | grep -q "^$TEST_ID "; check UNINSTALL_ALL $? ""
[ "$BEFORE" = "$AFTER" ]; check REAL_INSTALL_UNTOUCHED $? "$(echo "${AFTER:-no other Dink HD on it}" | one_line)"
finish
