#!/bin/bash
set -euo pipefail
build="$1"
output="$2"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
root="$work/required"
apps="$work/standalone"
mkdir -p "$apps/Applications" "$root/Library/Audio/Plug-Ins/VST3" "$root/Library/Audio/Plug-Ins/Components"
pedals="$build/HitmakerPedalboard_artefacts/Release"
ditto "$pedals/Standalone/HITMAKER Pedalboard.app" "$apps/Applications/HITMAKER Pedalboard.app"
ditto "$pedals/VST3/HITMAKER Pedalboard.vst3" "$root/Library/Audio/Plug-Ins/VST3/HITMAKER Pedalboard.vst3"
ditto "$pedals/AU/HITMAKER Pedalboard.component" "$root/Library/Audio/Plug-Ins/Components/HITMAKER Pedalboard.component"
for module in Midi Melody Chords Arp Bass Drums Sampler Synth; do
  bundle="$build/Hitmaker${module}_artefacts/Release"
  for app in "$bundle/Standalone/"*.app; do
    ditto "$app" "$apps/Applications/${app##*/}"
  done
  for plugin in "$bundle/VST3/"*.vst3; do
    ditto "$plugin" "$root/Library/Audio/Plug-Ins/VST3/${plugin##*/}"
  done
  for plugin in "$bundle/AU/"*.component; do
    ditto "$plugin" "$root/Library/Audio/Plug-Ins/Components/${plugin##*/}"
  done
done
content="$build/content/HITMAKER Content.zip"
mkdir -p "$root/Library/Application Support/HITMAKER"
ditto -x -k "$content" "$root/Library/Application Support/HITMAKER/Factory Content"
pkgbuild --root "$root" --identifier com.bgp.musicgeneratorstudio --version 1.5.0 \
  --install-location / "$work/HITMAKER-Plugins.pkg"
pkgbuild --scripts "$(dirname "$0")/macos-scripts" --root "$apps" \
  --identifier com.bgp.hitmaker.standalone --version 1.5.0 --install-location / "$work/HITMAKER-Standalone.pkg"

pkgutil --payload-files "$work/HITMAKER-Plugins.pkg" > "$work/required.txt"
pkgutil --payload-files "$work/HITMAKER-Standalone.pkg" > "$work/standalone.txt"
for folder in Sounds MIDIs Presets; do
  grep -F "Library/Application Support/HITMAKER/Factory Content/$folder/" "$work/required.txt" >/dev/null
done
for app in "$apps/Applications/"*.app; do
  icon=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIconFile' "$app/Contents/Info.plist")
  case "$icon" in *.icns) ;; *) icon="$icon.icns" ;; esac
  test -s "$app/Contents/Resources/$icon"
  grep -F "Applications/${app##*/}" "$work/standalone.txt" >/dev/null
done
for plugin in "$root/Library/Audio/Plug-Ins/VST3/"*.vst3 "$root/Library/Audio/Plug-Ins/Components/"*.component; do
  grep -F "${plugin#"$root"/}" "$work/required.txt" >/dev/null
done
if grep -q 'Applications/' "$work/required.txt" || grep -q 'Library/Audio/Plug-Ins/' "$work/standalone.txt" ||
   grep -Eq 'BGP_Music_Generator_Studio\.(app|vst3|component)' "$work/required.txt" "$work/standalone.txt"; then
  echo "Unexpected component payload" >&2
  exit 1
fi
productbuild --distribution "$(dirname "$0")/macos-distribution.xml" --package-path "$work" "$output"
