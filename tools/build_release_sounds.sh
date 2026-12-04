#!/usr/bin/env bash
set -euo pipefail
base=$1
output=$2
workspace=$(mktemp -d)
trap 'rm -rf "$workspace"' EXIT
python tools/build_recorded_instruments.py "$workspace/recorded.zip"
python tools/build_unitra_bank.py "$workspace/unitra.zip"
python tools/build_waveedit_bank.py "$workspace/wavetable.zip"
python tools/build_606_kits.py "$workspace/analog.zip"
python tools/build_pearl_studio_kit.py "$workspace/pearl.zip"
python tools/merge_factory_expansions.py "$base" "$output" "$workspace/"{recorded,unitra,wavetable,analog,pearl}.zip
