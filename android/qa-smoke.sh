#!/usr/bin/env bash
set -euo pipefail
apk="$1"
package=com.bgp.hitmaker.gcloud
adb install "$apk"
adb shell wm size 1080x1920
adb shell wm density 320
adb shell am start -W -n "$package/.MainActivity"
dump() {
  adb shell uiautomator dump /sdcard/hitmaker.xml >/dev/null
  adb shell cat /sdcard/hitmaker.xml
}
await_text() {
  local target="$1"
  for attempt in {1..20}; do
    if dump | grep -F "$target" >/dev/null; then return; fi
    sleep 1
  done
  adb logcat -d -t 250
  return 1
}
adb shell input keyevent KEYCODE_BUTTON_A
await_text 'Playing Drum Machine'
adb shell input keyevent KEYCODE_BUTTON_B
await_text 'Stopped'
for attempt in {1..36}; do
  if adb shell "run-as '$package' test -f 'files/Factory Content/.complete'"; then break; fi
  sleep 3
done
adb shell "run-as '$package' test -d 'files/Factory Content/Sounds'"
adb shell input keyevent KEYCODE_BUTTON_R1
await_text 'Hi Hat Maker'
adb shell input keyevent KEYCODE_BUTTON_A
await_text 'Playing Hi Hat Maker'
wave=$(mktemp)
trap 'rm -f "$wave"' EXIT
adb exec-out run-as "$package" sh -c '"cat cache/hitmaker-preview-*.wav"' > "$wave"
python - "$wave" <<'PY'
import array, sys, wave
with wave.open(sys.argv[1], 'rb') as audio:
    assert audio.getsampwidth() == 2
    samples = array.array('h', audio.readframes(audio.getnframes()))
    assert max(map(abs, samples)) > 100, 'Preview contains no audible PCM'
PY
adb exec-out screencap -p > delivered/HITMAKER-Handheld-Preview.png
adb shell input keyevent KEYCODE_BUTTON_L1
await_text 'Drum Machine'
adb shell input keyevent KEYCODE_BUTTON_L1
await_text 'FX Generator'
await_text 'Drive'
await_text 'Echo'
await_text 'Space'
adb exec-out screencap -p > delivered/HITMAKER-Handheld-FX.png
adb shell input keyevent KEYCODE_BUTTON_L1
await_text 'Chop 1'
await_text 'Chop 8'
adb exec-out screencap -p > delivered/HITMAKER-Handheld-Sampler.png
