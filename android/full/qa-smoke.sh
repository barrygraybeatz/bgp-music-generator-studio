#!/usr/bin/env bash
set -euo pipefail
package=com.bgp.hitmaker.gcloud.full
adb install "$1"
adb shell wm size 1080x1920
adb shell wm density 320
adb logcat -c
adb shell am start -W -n "$package/com.rmsl.juce.JuceActivity"
await_log() {
  local message=$1
  for attempt in {1..40}; do
    if adb logcat -d -s HITMAKER:I | grep -F "$message" >/dev/null; then return; fi
    sleep 2
  done
  adb logcat -d -t 400
  return 1
}
await_log 'Opened desktop editor: Synthesizer'
adb shell "run-as '$package' test -d 'files/Factory Content/Sounds'"
adb exec-out screencap -p > delivered/HITMAKER-G-Cloud-Synthesizer.png
# Select the editors using the 10 equal-width tabs along the top of the 1920px landscape display.
for pair in '1:Drums' '2:Hi-Hats' '3:MIDI' '4:Melody' '5:Chords' '6:Arp' '7:808' '8:Sampler' '9:Pedalboard'; do
  adb shell input tap "$((192 * ${pair%%:*} + 96))" 50
  await_log "Opened desktop editor: ${pair#*:}"
  case "${pair#*:}" in
    Sampler|Pedalboard) adb exec-out screencap -p > "delivered/HITMAKER-G-Cloud-${pair#*:}.png" ;;
  esac
done
adb shell input tap 110 130
await_log 'Nonzero audio output from Pedalboard'
