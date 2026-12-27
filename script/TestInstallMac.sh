#!/bin/bash
#
# Installs the Mac DMG the way a player does, checks the game runs and can install a DMOD, deletes
# it and checks what is left. Runs ON the Mac, normally driven by script/TestInstallMac.bat.
#
# Usage: TestInstallMac.sh <dmg> <expected version> [nonotarize]
#   nonotarize  for BuildMac.bat nonotarize builds: the notarization checks are skipped, and such a
#               run never counts for an upload
#
#   1. the DMG: signature, notarization ticket, contents
#   2. copy the app out of it, check the app's own signature and ticket
#   3. open it with -autotest -keepdmod (the whole smoke test, one downloaded DMOD stays installed)
#   4. open it again with -playdmod: the DMOD is still there, plays, and saves
#   5. delete the app: the saves and the DMOD are untouched
#   6. copy the app in again: the game continues from that save
#   7. delete the app and its data folder: nothing of the game is left
#
# Everything happens in ~/rtdink_installtest: the app goes to Applications/ in there, not to the
# real /Applications, and the game gets home/ in there as its home folder (CFFIXED_USER_HOME), so an
# installed Dink HD and its saves are never touched. That is checked too.
# Needs the user to be logged into the Mac's GUI session.

set -uo pipefail

DMG="${1:?usage: TestInstallMac.sh <dmg> <version> [nonotarize]}"
WANT_VERSION="${2:?usage: TestInstallMac.sh <dmg> <version> [nonotarize]}"
NO_NOTARIZE=
[ "${3:-}" = "nonotarize" ] && NO_NOTARIZE=1

: "${HOME:?}"
APP_NAME="Dink Smallwood HD"
BUNDLE_ID="com.rtsoft.rtdink"
ROOT="$HOME/rtdink_installtest"
FAKE_HOME="$ROOT/home"
APP="$ROOT/Applications/$APP_NAME.app"
MOUNT="$ROOT/mount"
OUT="$ROOT/out"
RESULTS="$OUT/install_results.txt"
DATA="$FAKE_HOME/Library/Application Support/$APP_NAME"
REAL_DATA="$HOME/Library/Application Support/$APP_NAME"
LSREGISTER=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
PASSED=0; FAILED=0; SKIPPED=0
START=$SECONDS

say() { echo "$1"; echo "$1" >> "$RESULTS"; }
# check NAME CONDITION_STATUS DETAIL
check() {
    local verdict=PASS
    if [ "$2" -eq 0 ]; then PASSED=$((PASSED+1)); else FAILED=$((FAILED+1)); verdict=FAIL; fi
    say "RESULT: $1 $verdict${3:+ ($3)}"
}
skip() { SKIPPED=$((SKIPPED+1)); say "RESULT: $1 SKIP ($2)"; }
one_line() { tr '\n' ' ' | sed 's/  */ /g; s/ $//' | cut -c1-400; }

detach() { mount | grep -qF " on $MOUNT " && hdiutil detach "$MOUNT" -quiet -force; return 0; }
remove_app() {
    [ -d "$HOME/rtdink_installtest/Applications/$APP_NAME.app" ] || return 0
    "$LSREGISTER" -u "$APP" >/dev/null 2>&1
    rm -rf "$HOME/rtdink_installtest/Applications/$APP_NAME.app"
}
finish() {
    say "SECONDS: $((SECONDS-START))"
    local verdict=PASS
    [ "$FAILED" -eq 0 ] || verdict=FAIL
    say "SUMMARY: $verdict ($PASSED/$((PASSED+FAILED)), $SKIPPED skipped)"
    [ "$FAILED" -eq 0 ]; exit $?
}
give_up() { check TEST_COMPLETED 1 "$1"; detach; remove_app; finish; }

install_app() {
    mkdir -p "$ROOT/Applications" "$MOUNT"
    hdiutil attach "$DMG" -nobrowse -readonly -noautoopen -mountpoint "$MOUNT" -quiet || return 1
    ditto "$MOUNT/$APP_NAME.app" "$APP"
    local status=$?
    detach
    return $status
}
# run_game NAME PARMS... : opens the app like the Finder does and waits for it to quit
run_game() {
    local name="$1"; shift
    local bin="$APP/Contents/MacOS/$APP_NAME" waited=0 pid
    mkdir -p "$OUT/$name"
    rm -f "$DATA/autotest/autotest_results.txt"
    LIBS=""
    open -n -W --env "CFFIXED_USER_HOME=$FAKE_HOME" "$APP" --args "$@" &
    local opener=$!
    while kill -0 "$opener" 2>/dev/null; do
        sleep 1; waited=$((waited+1))
        if [ -z "$LIBS" ] && [ "$waited" -ge 5 ]; then
            pid="$(pgrep -f "$bin" | head -1)"
            [ -n "$pid" ] && LIBS="$(vmmap -w "$pid" 2>/dev/null | grep -o '/.*SDL2[^ ]*\.framework/Versions/[^ ]*' | sort -u)"
        fi
        if [ "$waited" -ge 720 ]; then
            # only this test's copy matches the full path
            pkill -f "$bin"; wait "$opener"; return 1
        fi
    done
    [ -f "$DATA/autotest/autotest_results.txt" ] || return 1
    cp -R "$DATA/autotest/." "$OUT/$name/"
    cp "$DATA/log.txt" "$OUT/$name/" 2>/dev/null
    grep '^RESULT: .* FAIL' "$OUT/$name/autotest_results.txt" | while read -r line; do say "  game: $line"; done
    grep -q '^SUMMARY: PASS' "$OUT/$name/autotest_results.txt"
}
summary_of() { grep '^SUMMARY:' "$OUT/$1/autotest_results.txt" 2>/dev/null || echo "the game wrote no results"; }
# a fingerprint of the player's own data on this Mac, if any: it may not change
real_state() { { ls -ld "/Applications/$APP_NAME.app"; ls -laR "$REAL_DATA"; } 2>/dev/null | shasum; }
hash_tree() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 shasum) 2>/dev/null; }

# ---------- fresh start: only what earlier runs of this test left in its own folder ----------
[ -L "$ROOT" ] && { echo "ERROR: $ROOT is a link"; exit 1; }
[ -f "$DMG" ] || { echo "ERROR: $DMG not found"; exit 1; }
detach
remove_app
rm -rf "$HOME/rtdink_installtest/home" "$HOME/rtdink_installtest/out"
mkdir -p "$OUT" "$FAKE_HOME/Library/Application Support"
REAL_BEFORE="$(real_state)"

say "INSTALL_TEST: mac $(date +%Y-%m-%dT%H:%M:%S) macOS $(sw_vers -productVersion) $(uname -m)"
say "PACKAGE: $(basename "$DMG")"
say "PACKAGE_SHA256: $(shasum -a 256 "$DMG" | cut -d' ' -f1)"

# ---------- 1 the DMG ----------
hdiutil verify "$DMG" -quiet; check DMG_VERIFY $? ""
if [ -n "$NO_NOTARIZE" ]; then
    skip DMG_NOTARIZED "test build that wasn't sent to Apple"
else
    INFO="$(xcrun stapler validate "$DMG" 2>&1 && spctl --assess --type open --context context:primary-signature -vv "$DMG" 2>&1)"
    check DMG_NOTARIZED $? "$(echo "$INFO" | tail -3 | one_line)"
fi

# ---------- 2 install ----------
install_app; check INSTALL $? "$APP"
[ -d "$APP" ] || give_up "nothing was installed"
INFO="$(codesign --verify --deep --strict "$APP" 2>&1 && codesign -dvv "$APP" 2>&1 | grep '^Authority=Developer ID Application')"
check APP_SIGNED $? "$(echo "$INFO" | one_line)"
if [ -n "$NO_NOTARIZE" ]; then
    skip APP_NOTARIZED "test build that wasn't sent to Apple"
else
    # what Gatekeeper decides on a player's Mac, and the ticket that lets it do so offline
    INFO="$(xcrun stapler validate "$APP" 2>&1 && spctl --assess --type execute -vv "$APP" 2>&1)"
    check APP_NOTARIZED $? "$(echo "$INFO" | tail -3 | one_line)"
fi
ARCHS="$(lipo -archs "$APP/Contents/MacOS/$APP_NAME")"
[[ "$ARCHS" == *arm64* && "$ARCHS" == *x86_64* ]]; check UNIVERSAL $? "$ARCHS"
STRAY="$(cd "$APP" && find . \( -name 'save*.dat' -o -name 'autosave*' -o -name 'quicksave.dat' -o -name 'continue_state*' -o -name 'state.dat' -o -name log.txt \) -print | one_line)"
[ -z "$STRAY" ]; check NO_STRAY_SAVES $? "$STRAY"

# ---------- 3 the smoke test from the installed copy ----------
echo "Running the installed game (about 1-2 minutes)..."
run_game run1 -autotest -keepdmod; check GAME_RUNS $? "$(summary_of run1)"
[ -f "$OUT/run1/autotest_results.txt" ] || give_up "the game wrote no results in $DATA, is $USER logged into the Mac's screen?"
OUTSIDE="$(echo "$LIBS" | grep -vF "$APP/" | one_line)"
[ -n "$LIBS" ] && [ -z "$OUTSIDE" ]; check OWN_FRAMEWORKS $? "${OUTSIDE:-$(echo "$LIBS" | grep -c .) loaded from inside the app}"
VERSION="$(sed -n 's/^APP_VERSION: *//p' "$OUT/run1/autotest_results.txt" | tr -d '\r')"
PLIST_VERSION="$(defaults read "$APP/Contents/Info" CFBundleShortVersionString)"
[ "$VERSION" = "$WANT_VERSION" ] && [ "V$PLIST_VERSION" = "$WANT_VERSION" ]; check VERSION $? "game $VERSION, Info.plist $PLIST_VERSION, source $WANT_VERSION"

DMOD="$(sed -n 's/^KEPT_DMOD: *//p' "$OUT/run1/autotest_results.txt" | tr -d '\r')"
[[ "$DMOD" =~ ^[A-Za-z0-9_-]+$ ]] || give_up "no DMOD was left installed"
[ -f "$DATA/$DMOD/dmod.diz" ]; check DMOD_INSTALLED $? "$DMOD"

# ---------- 4 a restart: the DMOD is still there, plays and saves ----------
run_game run2 -autotest -playdmod "$DMOD"; check DMOD_PLAYS $? "$(summary_of run2)"
[ -s "$DATA/$DMOD/save1.dat" ]; check DMOD_SAVED $? "$DMOD/save1.dat"
rm -rf "$HOME/rtdink_installtest/home/Library/Application Support/$APP_NAME/autotest"

# ---------- 5 delete the app, the player's files stay ----------
codesign --verify --deep --strict "$APP" 2>/dev/null; check APP_NOT_MODIFIED $? "the game writes nothing into its own app"
BEFORE="$(hash_tree "$DATA")"
remove_app
[ ! -e "$APP" ]; check UNINSTALL $? ""
[ -n "$BEFORE" ] && [ "$BEFORE" = "$(hash_tree "$DATA")" ]; check UNINSTALL_KEEPS_SAVES $? "$(echo "$BEFORE" | grep -c .) files"

# ---------- 6 install again, the save is still good ----------
install_app; check REINSTALL $? ""
run_game run3 -autotest -playdmod "$DMOD"; check REINSTALLED_GAME_RUNS $? "$(summary_of run3)"
grep -q 'DMOD_SAVE PASS (continued from the earlier save)' "$OUT/run3/autotest_results.txt" 2>/dev/null
check SAVE_SURVIVED $? "$(sed -n 's/^RESULT: DMOD_SAVE //p' "$OUT/run3/autotest_results.txt" 2>/dev/null)"

# ---------- 7 delete everything ----------
remove_app
rm -rf "$HOME/rtdink_installtest/home/Library/Application Support/$APP_NAME"
# macOS itself keeps small files per app (window state, caches): those carry the bundle id
LEFT="$(cd "$FAKE_HOME" && find . -type f ! -path "*$BUNDLE_ID*" | one_line)"
[ ! -e "$APP" ] && [ -z "$LEFT" ]; check UNINSTALL_ALL $? "$LEFT"
[ "$REAL_BEFORE" = "$(real_state)" ]; check REAL_INSTALL_UNTOUCHED $? ""
finish
