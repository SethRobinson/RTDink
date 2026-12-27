#!/bin/bash
# Runs on the mac (TestIOS.bat pushes the source and calls this over ssh).
# Builds RTDink for the iOS simulator, installs it fresh on one simulator,
# runs -autotest and leaves the artifacts in ~/rtdink_iostest_out/.
# Exit 0 = SUMMARY: PASS, 1 = anything else.
#
# IOS_SIM_NAME picks the simulator (default "iPad (A16)", 4:3 like the game). When
# several iOS versions have it, the newest is used: iOS 27 refuses things older
# versions let pass (it closed the app at launch in December 2026 while this test
# ran on iOS 17 and passed). A simulator this script boots is shut down again at the end; one
# that was already running is left alone.

set -u
SIM_NAME="${IOS_SIM_NAME:-iPad (A16)}"
BUILD_DIR="$HOME/rtdink_iossim_build"
OUT_DIR="$HOME/rtdink_iostest_out"
BUNDLE_ID=RTDink
TIMEOUT_SEC=600

cd "$(dirname "$0")/.." || exit 1

echo "[1/3] Building for the iOS simulator (log: ~/rtdink_iossim_build.log)..."
# arm64 only: the prebuilt FMOD/curl simulator libs and the M-series mac don't need x86_64
if ! xcodebuild -project RTDink.xcodeproj -target RTDink -sdk iphonesimulator -configuration Debug \
	ARCHS=arm64 ONLY_ACTIVE_ARCH=YES CODE_SIGNING_ALLOWED=NO SYMROOT="$BUILD_DIR" build \
	> "$HOME/rtdink_iossim_build.log" 2>&1; then
	grep -E "error:|Undefined symbols" -A2 "$HOME/rtdink_iossim_build.log" | head -30
	echo "ERROR: iOS simulator build failed"
	exit 1
fi
APP="$BUILD_DIR/Debug-iphonesimulator/RTDink.app"

UDID=$(xcrun simctl list devices available | grep -F "    $SIM_NAME (" | tail -1 | sed -E 's/.*\(([0-9A-F-]{36})\).*/\1/')
if [ -z "$UDID" ]; then
	echo "ERROR: no available simulator named \"$SIM_NAME\" (set IOS_SIM_NAME)"
	exit 1
fi
WE_BOOTED=
if ! xcrun simctl list devices | grep -F "($UDID)" | grep -q Booted; then
	xcrun simctl boot "$UDID" || exit 1
	WE_BOOTED=1
fi
xcrun simctl bootstatus "$UDID" -b > /dev/null 2>&1

echo "[2/3] Installing fresh on $SIM_NAME ($UDID) and running -autotest..."
# uninstalling wipes the app's data container, so leftovers of an earlier crashed
# run (installed test DMODs) can't make the install checks fail
xcrun simctl terminate "$UDID" "$BUNDLE_ID" > /dev/null 2>&1
xcrun simctl uninstall "$UDID" "$BUNDLE_ID" > /dev/null 2>&1
xcrun simctl install "$UDID" "$APP" || exit 1
DATA=$(xcrun simctl get_app_container "$UDID" "$BUNDLE_ID" data) || exit 1
RESULTS="$DATA/Documents/autotest/autotest_results.txt"
xcrun simctl launch "$UDID" "$BUNDLE_ID" -autotest > /dev/null || exit 1

waited=0
state=timeout
while [ $waited -lt $TIMEOUT_SEC ]; do
	sleep 5
	waited=$((waited + 5))
	if grep -q "^SUMMARY:" "$RESULTS" 2>/dev/null; then state=done; break; fi
	if ! xcrun simctl spawn "$UDID" launchctl list 2>/dev/null | grep -q "UIKitApplication:$BUNDLE_ID\["; then
		sleep 2
		grep -q "^SUMMARY:" "$RESULTS" 2>/dev/null && state=done || state=exited
		break
	fi
done
echo "Waited ${waited}s ($state)"
xcrun simctl terminate "$UDID" "$BUNDLE_ID" > /dev/null 2>&1

echo "[3/3] Collecting artifacts..."
mkdir -p "$OUT_DIR"
rm -f "$OUT_DIR/autotest_results.txt" "$OUT_DIR/autotest_mainmenu.png" "$OUT_DIR/autotest_newgame.png" "$OUT_DIR/log.txt"
for f in autotest_results.txt autotest_mainmenu.png autotest_newgame.png; do
	[ -f "$DATA/Documents/autotest/$f" ] && cp "$DATA/Documents/autotest/$f" "$OUT_DIR/"
done
[ -f "$DATA/Documents/log.txt" ] && cp "$DATA/Documents/log.txt" "$OUT_DIR/"
if [ "$state" = exited ]; then
	CRASH=$(ls -t "$HOME/Library/Logs/DiagnosticReports/"RTDink-*.ips 2>/dev/null | head -1)
	echo "ERROR: the app exited before writing a summary. Newest crash report: ${CRASH:-none}"
	[ -n "$CRASH" ] && grep -o '"symbol":"[^"]*","symbolLocation":[0-9]*,"imageIndex":0' "$CRASH" | head -8
fi

[ -n "$WE_BOOTED" ] && xcrun simctl shutdown "$UDID" > /dev/null 2>&1

[ -f "$OUT_DIR/autotest_results.txt" ] || { echo "ERROR: no results file"; exit 1; }
grep -q "^SUMMARY: PASS" "$OUT_DIR/autotest_results.txt"
