#!/bin/bash
#
# Build the iOS App Store release of Dink Smallwood HD: archive the "AdHoc" configuration
# (the project's release config) for devices and export an App Store Connect IPA.
# Runs ON the Mac, in its RTDink checkout (BuildMac.bat or TestIOS.bat put the source there):
#   ssh studiomac "bash projects/proton/RTDink/script/BuildIOSRelease.sh"
# Nothing is uploaded: send ~/rtdink_ios_release/export/RTDink.ipa with Transporter or
# Xcode's Organizer (the .xcarchive is there too).
#
# Signing is automatic (team 7DA5SJEYK8, -allowProvisioningUpdates); over ssh the login
# keychain is unlocked with ~/.rtdink_keychain_pass, as in BuildAndPackageMac.sh.

set -u
OUT="$HOME/rtdink_ios_release"
TEAM=7DA5SJEYK8
cd "$(dirname "$0")/.." || exit 1

LOGIN_KEYCHAIN="$HOME/Library/Keychains/login.keychain-db"
if ! security show-keychain-info "$LOGIN_KEYCHAIN" >/dev/null 2>&1 && [ -f "$HOME/.rtdink_keychain_pass" ]; then
    security unlock-keychain -p "$(cat "$HOME/.rtdink_keychain_pass")" "$LOGIN_KEYCHAIN"
fi

mkdir -p "$OUT"
rm -rf "$OUT/RTDink.xcarchive" "$OUT/export"
echo "Source: $(git log --oneline -1)"

echo "[1/3] Archiving (log: $OUT/archive.log)..."
if ! xcodebuild -project RTDink.xcodeproj -scheme RTDink -configuration AdHoc -destination generic/platform=iOS \
    -archivePath "$OUT/RTDink.xcarchive" -allowProvisioningUpdates archive > "$OUT/archive.log" 2>&1; then
    grep -E "error:|Undefined symbols|provisioning|No profiles" -A2 "$OUT/archive.log" | head -40
    echo "ERROR: archive failed"; exit 1
fi

echo "[2/3] Exporting the App Store IPA (log: $OUT/export.log)..."
cat > "$OUT/ExportOptions.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>method</key><string>app-store-connect</string>
<key>destination</key><string>export</string>
<key>teamID</key><string>$TEAM</string>
<key>signingStyle</key><string>automatic</string>
<key>uploadSymbols</key><true/>
</dict></plist>
EOF
if ! xcodebuild -exportArchive -archivePath "$OUT/RTDink.xcarchive" -exportPath "$OUT/export" \
    -exportOptionsPlist "$OUT/ExportOptions.plist" -allowProvisioningUpdates > "$OUT/export.log" 2>&1; then
    tail -30 "$OUT/export.log"; echo "ERROR: export failed"; exit 1
fi

echo "[3/3] Checking the IPA..."
CHECK="$(mktemp -d)"
trap 'rm -rf "$CHECK"' EXIT
unzip -q "$OUT/export/RTDink.ipa" -d "$CHECK" || { echo "ERROR: can't unzip the IPA"; exit 1; }
APP="$CHECK/Payload/RTDink.app"
FAIL=
codesign --verify --strict "$APP" || FAIL=1
codesign -dvv "$APP" 2>&1 | grep -q "Authority=Apple Distribution" || { echo "ERROR: not signed for distribution"; FAIL=1; }
# App Store Connect refuses an upload whose binary uses a "required reason" API without one
plutil -lint "$APP/PrivacyInfo.xcprivacy" || { echo "ERROR: PrivacyInfo.xcprivacy missing or broken"; FAIL=1; }
plutil -p "$APP/Info.plist" | grep -E '"CFBundle(ShortVersionString|Version)"|MinimumOSVersion'
[ -n "$FAIL" ] && exit 1
echo "DONE: $OUT/export/RTDink.ipa ($(du -h "$OUT/export/RTDink.ipa" | cut -f1 | tr -d ' '))"
