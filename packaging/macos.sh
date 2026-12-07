#!/bin/bash
set -euo pipefail
build="$1"
output="$2"
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/Applications" "$root/Library/Audio/Plug-Ins/VST3" "$root/Library/Audio/Plug-Ins/Components"
pedals="$build/HitmakerPedalboard_artefacts/Release"
ditto "$pedals/Standalone/HITMAKER Pedalboard.app" "$root/Applications/HITMAKER Pedalboard.app"
ditto "$pedals/VST3/HITMAKER Pedalboard.vst3" "$root/Library/Audio/Plug-Ins/VST3/HITMAKER Pedalboard.vst3"
ditto "$pedals/AU/HITMAKER Pedalboard.component" "$root/Library/Audio/Plug-Ins/Components/HITMAKER Pedalboard.component"
for module in Midi Melody Chords Arp Bass Drums Sampler Synth; do
  bundle="$build/Hitmaker${module}_artefacts/Release"
  for app in "$bundle/Standalone/"*.app; do
    ditto "$app" "$root/Applications/${app##*/}"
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
pkgbuild --scripts "$(dirname "$0")/macos-scripts" --root "$root" --identifier com.bgp.musicgeneratorstudio --version 1.0.0 --install-location / "$output"
