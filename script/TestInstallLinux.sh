#!/bin/bash
#
# Installs the flatpak bundle the way a player does, checks the game runs and can install a DMOD,
# uninstalls it and checks what is left. Runs ON the Linux box, normally driven by
# script/TestInstallLinux.bat.
#
# Usage: TestInstallLinux.sh <bundle.flatpak> <expected version> <x86_64|aarch64>
#
#   1. install the bundle: app, menu entry, icon
#   2. start it through its menu entry with -autotest -keepdmod (the whole smoke test, one
#      downloaded DMOD stays installed)
#   3. start it again with -playdmod: the DMOD is still there, plays, and saves
#   4. uninstall: the program and menu entry are gone, the saves and the DMOD are untouched
#   5. install again: the game continues from that save
#   6. uninstall with --delete-data: nothing is left
#
# Everything happens with ~/rtdink_installtest/home as the home folder, so it is a user who never
# used flatpak before: the copy BuildFlatpak.bat installs for TestLinux.bat, and its saves, are
# never touched. The runtime the bundle needs comes from Flathub like it does for a player; that
# download is kept there between runs (the first run takes some minutes longer).

set -uo pipefail

USAGE="usage: TestInstallLinux.sh <bundle.flatpak> <version> <x86_64|aarch64>"
BUNDLE="${1:?$USAGE}"
WANT_VERSION="${2:?$USAGE}"
ARCH="${3:?$USAGE}"

: "${HOME:?}"
ID=com.rtsoft.DinkSmallwoodHD
REAL_HOME="$HOME"
ROOT="$REAL_HOME/rtdink_installtest"
OUT="$ROOT/out-$ARCH"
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

[ -L "$ROOT" ] && { echo "ERROR: $ROOT is a link"; exit 1; }
[ -f "$BUNDLE" ] || { echo "ERROR: $BUNDLE not found"; exit 1; }
BUNDLE="$(realpath "$BUNDLE")"
mkdir -p "$ROOT/home"
rm -rf "$REAL_HOME/rtdink_installtest/out-${ARCH:?}"
mkdir -p "$OUT"

# from here on flatpak and the game only know the test's home folder
export HOME="$ROOT/home"
unset XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME FLATPAK_USER_DIR
export DISPLAY="${DISPLAY:-:0}" XDG_RUNTIME_DIR="/run/user/$(id -u)"
export DBUS_SESSION_BUS_ADDRESS="${DBUS_SESSION_BUS_ADDRESS:-unix:path=$XDG_RUNTIME_DIR/bus}"
FLATPAK_DIR="$HOME/.local/share/flatpak"
export XDG_DATA_DIRS="$FLATPAK_DIR/exports/share:/usr/local/share:/usr/share"
DESKTOP="$FLATPAK_DIR/exports/share/applications/$ID.desktop"
APP_DATA="$HOME/.var/app/$ID"
DATA="$APP_DATA/data/dink-smallwood-hd"

real_state() { { flatpak_real info "$ID" 2>/dev/null; ls -laR "$REAL_HOME/.var/app/$ID/data"; } 2>/dev/null | sha256sum; }
flatpak_real() { HOME="$REAL_HOME" flatpak "$@"; }
installed() { flatpak info --user --arch="$ARCH" "$ID" >/dev/null 2>&1; }
finish() {
    say "SECONDS: $((SECONDS-START))"
    local verdict=PASS
    [ "$FAILED" -eq 0 ] || verdict=FAIL
    say "SUMMARY: $verdict ($PASSED/$((PASSED+FAILED)), $SKIPPED skipped)"
    [ "$FAILED" -eq 0 ]; exit $?
}
uninstall() { flatpak uninstall --user -y --noninteractive --arch="$ARCH" "$@" "$ID" > "$OUT/uninstall.log" 2>&1; }
give_up() { check TEST_COMPLETED 1 "$1"; installed && uninstall --delete-data; finish; }

# run_game NAME PARMS... : the command line of the menu entry, plus the test parms
run_game() {
    local name="$1"; shift
    local -a cmd
    mkdir -p "$OUT/$name"
    rm -f "$DATA/autotest/autotest_results.txt"
    read -r -a cmd <<< "$(sed -n 's/^Exec=//p' "$DESKTOP" | head -1)"
    [ "${#cmd[@]}" -gt 1 ] || return 1
    # a hung game is stopped, aarch64 through qemu is slow
    timeout 1800 "${cmd[@]}" "$@" > "$OUT/$name/console.txt" 2>&1
    [ -f "$DATA/autotest/autotest_results.txt" ] || return 1
    cp -r "$DATA/autotest/." "$OUT/$name/"
    cp "$DATA/log.txt" "$OUT/$name/" 2>/dev/null
    grep '^RESULT: .* FAIL' "$OUT/$name/autotest_results.txt" | while read -r line; do say "  game: $line"; done
    grep -q '^SUMMARY: PASS' "$OUT/$name/autotest_results.txt"
}
summary_of() { grep '^SUMMARY:' "$OUT/$1/autotest_results.txt" 2>/dev/null || echo "the game wrote no results"; }
hash_tree() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 sha256sum) 2>/dev/null; }

REAL_BEFORE="$(real_state)"
# in a subshell: os-release sets ID too
say "INSTALL_TEST: linux-$ARCH $(date +%Y-%m-%dT%H:%M:%S) $(. /etc/os-release; echo "$PRETTY_NAME") $(flatpak --version)"
say "PACKAGE: $(basename "$BUNDLE")"
say "PACKAGE_SHA256: $(sha256sum "$BUNDLE" | cut -d' ' -f1)"

# ---------- fresh start: only what earlier runs of this test left in its own home ----------
installed && uninstall --delete-data
rm -rf "$REAL_HOME/rtdink_installtest/home/.var/app/com.rtsoft.DinkSmallwoodHD"
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo || give_up "couldn't add Flathub"

# ---------- 1 install ----------
install_app() { flatpak install --user -y --noninteractive --arch="$ARCH" --bundle "$BUNDLE" > "$OUT/install.log" 2>&1; }
echo "Installing (the first time this also downloads the runtime from Flathub)..."
install_app; STATUS=$?
check INSTALL $STATUS "$([ $STATUS -eq 0 ] || tail -3 "$OUT/install.log" | one_line)"
installed || give_up "nothing was installed"
APP_DIR="$(flatpak info --user --arch="$ARCH" --show-location "$ID")/files"
[ -f "$DESKTOP" ] && find "$FLATPAK_DIR/exports/share/icons/" -name "$ID.png" | grep -q .
check MENU_ENTRY $? "$(sed -n 's/^Exec=//p' "$DESKTOP" 2>/dev/null)"
STRAY="$(cd "$APP_DIR" && find . \( -name 'save*.dat' -o -name 'autosave*' -o -name 'quicksave.dat' -o -name 'continue_state*' -o -name 'state.dat' -o -name log.txt \) -print | one_line)"
[ -z "$STRAY" ]; check NO_STRAY_SAVES $? "$STRAY"

# ---------- 2 the smoke test from the installed copy ----------
echo "Running the installed game (about 1-2 minutes, much longer for aarch64 on a PC)..."
run_game run1 -autotest -keepdmod; check GAME_RUNS $? "$(summary_of run1)"
[ -f "$OUT/run1/autotest_results.txt" ] || give_up "the game wrote no results, is the display $DISPLAY reachable? $(tail -3 "$OUT/run1/console.txt" | one_line)"
VERSION="$(sed -n 's/^APP_VERSION: *//p' "$OUT/run1/autotest_results.txt" | tr -d '\r')"
META_VERSION="$(flatpak info --user --arch="$ARCH" "$ID" | sed -n 's/^ *Version: *//p')"
[ "$VERSION" = "$WANT_VERSION" ] && [ "V$META_VERSION" = "$WANT_VERSION" ]; check VERSION $? "game $VERSION, metainfo $META_VERSION, source $WANT_VERSION"

DMOD="$(sed -n 's/^KEPT_DMOD: *//p' "$OUT/run1/autotest_results.txt" | tr -d '\r')"
[[ "$DMOD" =~ ^[A-Za-z0-9_-]+$ ]] || give_up "no DMOD was left installed"
[ -f "$DATA/dmods/$DMOD/dmod.diz" ]; check DMOD_INSTALLED $? "dmods/$DMOD"

# ---------- 3 a restart: the DMOD is still there, plays and saves ----------
run_game run2 -autotest -playdmod "$DMOD"; check DMOD_PLAYS $? "$(summary_of run2)"
[ -s "$DATA/dmods/$DMOD/save1.dat" ]; check DMOD_SAVED $? "dmods/$DMOD/save1.dat"

# ---------- 4 uninstall, the player's files stay ----------
BEFORE="$(hash_tree "$DATA/dmods")"
uninstall; check UNINSTALL $? ""
installed; [ $? -ne 0 ] && [ ! -e "$DESKTOP" ] && [ ! -e "$FLATPAK_DIR/app/$ID/$ARCH" ]; check UNINSTALL_REMOVES_PROGRAM $? ""
[ -n "$BEFORE" ] && [ "$BEFORE" = "$(hash_tree "$DATA/dmods")" ]; check UNINSTALL_KEEPS_SAVES $? "$(echo "$BEFORE" | grep -c .) files"

# ---------- 5 install again, the save is still good ----------
install_app; check REINSTALL $? ""
run_game run3 -autotest -playdmod "$DMOD"; check REINSTALLED_GAME_RUNS $? "$(summary_of run3)"
grep -q 'DMOD_SAVE PASS (continued from the earlier save)' "$OUT/run3/autotest_results.txt" 2>/dev/null
check SAVE_SURVIVED $? "$(sed -n 's/^RESULT: DMOD_SAVE //p' "$OUT/run3/autotest_results.txt" 2>/dev/null)"

# ---------- 6 uninstall everything ----------
uninstall --delete-data; check UNINSTALL_WITH_DATA $? ""
# the repo's own object store is the runtime's; a name with dink in it anywhere else is ours
LEFT="$(find "$HOME" -path "$FLATPAK_DIR/repo" -prune -o -path "$FLATPAK_DIR/runtime" -prune -o -iname '*dink*' -print | one_line)"
[ ! -e "$APP_DATA" ] && [ -z "$LEFT" ]; check UNINSTALL_ALL $? "$LEFT"
[ "$REAL_BEFORE" = "$(real_state)" ]; check REAL_INSTALL_UNTOUCHED $? ""
finish
