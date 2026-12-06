#!/bin/bash
set -euo pipefail
products="$1"
output="$2"
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/Applications" "$root/Library/Audio/Plug-Ins/VST3" "$root/Library/Audio/Plug-Ins/Components"
ditto "$products/Standalone/BGP_Music_Generator_Studio.app" "$root/Applications/BGP_Music_Generator_Studio.app"
ditto "$products/VST3/BGP_Music_Generator_Studio.vst3" "$root/Library/Audio/Plug-Ins/VST3/BGP_Music_Generator_Studio.vst3"
ditto "$products/AU/BGP_Music_Generator_Studio.component" "$root/Library/Audio/Plug-Ins/Components/BGP_Music_Generator_Studio.component"
pedals="$(dirname "$(dirname "$products")")/HitmakerPedalboard_artefacts/Release"
ditto "$pedals/Standalone/HITMAKER Pedalboard.app" "$root/Applications/HITMAKER Pedalboard.app"
ditto "$pedals/VST3/HITMAKER Pedalboard.vst3" "$root/Library/Audio/Plug-Ins/VST3/HITMAKER Pedalboard.vst3"
ditto "$pedals/AU/HITMAKER Pedalboard.component" "$root/Library/Audio/Plug-Ins/Components/HITMAKER Pedalboard.component"
for module in Midi Melody Chords Arp Bass Drums Sampler Synth; do
  bundle="$(dirname "$(dirname "$products")")/Hitmaker${module}_artefacts/Release"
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
content="$(dirname "$(dirname "$products")")/content/HITMAKER Content.zip"
mkdir -p "$root/Library/Application Support/HITMAKER"
ditto "$content" "$root/Library/Application Support/HITMAKER/HITMAKER Content.zip"
pkgbuild --scripts "$(dirname "$0")/macos-scripts" --root "$root" --identifier com.bgp.musicgeneratorstudio --version 1.0.0 --install-location / "$output"
