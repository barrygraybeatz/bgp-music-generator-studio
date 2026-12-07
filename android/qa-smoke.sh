#!/usr/bin/env bash
set -euo pipefail
apk="$1"
package=com.bgp.hitmaker.gcloud
adb install "$apk"
adb shell am start -W -n "$package/.MainActivity"
ready=''
for attempt in {1..36}; do
  if adb shell "run-as '$package' test -f 'files/Factory Content/.complete'"; then
    ready=yes
    break
  fi
  sleep 3
done
test "$ready" = yes
adb shell "run-as '$package' test -d 'files/Factory Content/Sounds'"
adb shell input keyevent KEYCODE_BUTTON_A
sleep 1
adb shell uiautomator dump /sdcard/hitmaker.xml
adb shell cat /sdcard/hitmaker.xml | grep -E 'text="[0-9]+ notes · [0-9]+ BPM"'
adb shell input keyevent KEYCODE_BUTTON_R1
sleep 1
adb shell input keyevent KEYCODE_BUTTON_A
sleep 1
adb shell uiautomator dump /sdcard/hitmaker.xml
adb shell cat /sdcard/hitmaker.xml | grep -F 'Hi Hat Maker'
adb shell input keyevent KEYCODE_BUTTON_X
for attempt in {1..20}; do
  sleep 1
  adb shell uiautomator dump /sdcard/hitmaker.xml >/dev/null
  if adb shell cat /sdcard/hitmaker.xml | grep -q 'Playing Hi Hat Maker'; then exit 0; fi
done
adb logcat -d -t 250
exit 1
