#!/usr/bin/env python3
"""Check a staged HITMAKER instrument library before packaging it."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import wave

CATEGORIES = (
    "Keys & Pianos", "Synth Leads", "Bass", "Pads", "Plucks & Bells",
    "Strings & Brass", "Guitars & Plucked Strings", "Winds & Vocals",
    "Drums & Percussion", "Arpeggios & Sequences", "Textures & Atmospheres",
    "SFX & Risers", "Splits & Multi-Layers",
)


def key_range(zone, name):
    root = zone["root"]
    low, high = zone.get("low", 0), zone.get("high", 127)
    if (any(type(note) is not int for note in (root, low, high))
            or not 0 <= low <= root <= high <= 127):
        raise ValueError(f"Invalid key range: {name}")
    return low, root, high


def verify(root):
    catalog = json.loads((root / "presets.json").read_text(encoding="utf-8"))
    counts = Counter()
    names, signatures = set(), set()
    audio = {}
    for preset in catalog:
        name, category, zones = preset["name"], preset["category"], preset["zones"]
        key = name.strip().casefold()
        if not key or key in names or category not in CATEGORIES or not zones:
            raise ValueError(f"Invalid, empty or duplicate patch: {name!r}")
        tags = preset.get("tags")
        if (not isinstance(tags, list) or not tags or
                any(not isinstance(tag, str) or not tag.strip() for tag in tags)):
            raise ValueError(f"Missing or invalid browser tags: {name}")
        names.add(key)
        patch = set()
        if category == "Splits & Multi-Layers" and len(zones) < 2:
            raise ValueError(f"Expected multiple zones: {name}")
        for zone in zones:
            path = (root / zone["file"]).resolve()
            if not path.is_relative_to(root) or path.suffix.lower() != ".wav":
                raise ValueError(f"Invalid audio path: {zone['file']}")
            low, note, high = key_range(zone, name)
            if category == "Splits & Multi-Layers" and ("low" not in zone or "high" not in zone):
                raise ValueError(f"Expected explicit zone boundaries: {name}")
            if path not in audio:
                with wave.open(str(path), "rb") as reader:
                    if reader.getnchannels() not in (1, 2) or reader.getsampwidth() not in (2, 3, 4):
                        raise ValueError(f"Unsupported PCM format: {path}")
                    frames = reader.getnframes()
                    width = reader.getnchannels() * reader.getsampwidth()
                    digest = hashlib.sha256()
                    total = 0
                    audible = False
                    while data := reader.readframes(65536):
                        digest.update(data)
                        total += len(data)
                        audible |= any(data)
                    if not audible or frames * width != total:
                        raise ValueError(f"Silent or truncated audio: {path}")
                    audio[path] = (digest.digest(), total)
            mapping = (audio[path][0], low, note, high)
            if mapping in patch:
                raise ValueError(f"Duplicate zone: {name}")
            patch.add(mapping)
        if category == "Splits & Multi-Layers" and len({zone[0] for zone in patch}) < 2:
            raise ValueError(f"Expected distinct sources for split/layer: {name}")
        signature = frozenset(patch)
        if signature in signatures:
            raise ValueError(f"Duplicate mapped audio: {name}")
        signatures.add(signature)
        counts[category] += 1
    unique_waveforms = dict(audio.values())
    audio_bytes = sum(unique_waveforms.values())
    for category in CATEGORIES:
        print(f"{category}: {counts[category]}")
    print(f"Unique PCM audio: {audio_bytes:,} bytes")
    if any(counts[category] < 15 for category in CATEGORIES) or audio_bytes < 1_000_000_000:
        raise ValueError("Need 15 presets per category and at least 1 GB of unique PCM audio")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    try:
        verify(args.library.resolve())
    except (OSError, ValueError, TypeError, KeyError, wave.Error, EOFError) as error:
        parser.exit(1, f"{error}\n")
