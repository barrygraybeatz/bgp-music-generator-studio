#!/usr/bin/env python3
"""Render deterministic settings for the HITMAKER factory synthesis expansion."""
import argparse
import json
import os
import subprocess
import tempfile
import zlib
from pathlib import Path

# Each family defines ten oscillator pairings. Variations change the actual
# envelope, blend, brightness, detune and modulation, rather than just names.
BANKS = [
    ("Bass", "Sub,Round,Reese,Wire,Acid,Drive,Pulse,Rubber,Low,Knock", "02 20 14 31 36 51 30 65 04 50", (3, 310, 83, 100, 34, 12)),
    ("Leads", "Relay,Hook,Beacon,Blade,Sync,Ribbon,Edge,Glint,Spire,Arc", "14 31 51 36 43 60 15 52 41 64", (16, 300, 81, 170, 69, 22)),
    ("Synth", "Veil,Drift,Wash,Halo,Cloud,Glass,Orbit,Tide,Blanket,Grove", "42 62 60 46 24 56 20 64 25 40", (360, 750, 86, 880, 53, 18)),
    ("Bells", "Pilaster,Tines,Chime,Clink,Mallet,Shards,Crystal,Pin,Bloom,Marimba", "50 52 56 65 20 61 05 31 26 25", (1, 216, 0, 680, 68, 7)),
    ("Keys", "Tine Keys,Reed Keys,FM EP,Morph Keys,Clav Model,Felt Model,Soft EP,Drawbar Model,Hammer Model,Glass Keys", "52 25 50 65 31 26 05 20 12 56", (24, 490, 45, 165, 57, 5)),
    ("Brass", "Bow Model,Horn Model,Upper Bow,Low Bow,Brass Stab,Saw Ensemble,Soft Horn,Section Model,Muted Horn,Bowed Swell", "42 13 46 24 31 14 23 41 35 64", (45, 430, 76, 150, 60, 13)),
    ("Synth Plucks", "Nylon Model,Steel Model,Muted Pick,Harp Model,Plucked Wire,Bright Pick,Soft Fret,Driven String,Hybrid Pick,Short Strum", "25 15 31 20 56 16 62 41 63 52", (3, 255, 6, 120, 53, 10)),
    ("Winds", "Flute Model,Reed Model,Air Voice,Vowel Stack,Pipe Model,Soft Reed,Choir Model,Breath Morph,Round Pipe,Vowel Lead", "02 32 60 65 20 26 62 64 05 61", (90, 540, 77, 310, 42, 22)),
    ("Arpeggios & Sequences", "Pulse Motion,Stepped Glow,Cycle Line,Gate Signal,Rhythm Relay,Motion Glass,Switched Arc,Spiral Gate,Repeating Edge,Clock Tone", "31 54 65 43 12 50 36 60 14 25", (20, 500, 76, 190, 58, 70)),
    ("Textures & Atmospheres", "Turbine,Hiss,Airbed,Undertow,Scoria,Glacier,Ash,Mirage,Drawn Sky,Diffuse", "65 46 64 56 52 62 45 54 26 60", (395, 870, 80, 965, 45, 46)),
    ("SFX & Risers", "Pressure,Alarm,Drop,Surge,Scatter,Static,Flash,Shiver,Beam,Escape", "56 64 50 43 51 62 35 63 65 61", (130, 730, 36, 630, 68, 64)),
    ("808", "Kick Tail,Low Drop,Soft Thud,Clipped Sub,Long Knock,Deep Floor,Round Tail,Short Hit,Heavy Decay,Bass Drum", "00 02 20 03 01 30 04 05 06 10", (1, 345, 8, 220, 21, 4)),
    ("Piano", "Hammer Felt,Close Upright,Open Lid,Low Grand,Practice Room,Tack Hammer,Muted Grand,Hard Hammer,Soft Mallets,Bright Upright", "25 20 52 05 21 31 02 51 26 56", (3, 480, 14, 145, 51, 4)),
    ("Strings", "Chamber Bow,Soft Cello,Viola Layer,High Violin,Low Rosin,Section Rise,Muted Bow,Chamber Octaves,Spiccato Model,Pizzicato Model", "24 40 42 64 13 46 20 41 31 52", (122, 680, 78, 290, 47, 10)),
    ("Chords", "Warm Stack,House Chord,Soft Voicing,Hollow Stab,Wide Comp,Gospel Stack,Glass Harmony,Modal Comp,Brass Chord,Analog Voicing", "24 31 02 36 46 25 65 60 13 42", (36, 440, 63, 235, 56, 12)),
    ("Choir", "Open Ah,Low Oh,Air Ooh,Soft Ee,Chamber Oo,High Vowel,Hollow Chorus,Breath Choir,Cloud Voices,Low Unison", "62 60 26 52 64 56 20 05 42 24", (200, 680, 85, 440, 42, 17)),
]
# Name, attack %, decay %, release %, brightness offset, blend, third level,
# modulation rate and depth, and destination (0 = volume, 1 = brightness).
VARIATIONS = (
    ("Velvet", 145, 107, 120, -24, 22, 12, 2, 5, 1),
    ("Chrome", 68, 83, 73, 25, 39, 40, 38, 19, 1),
    ("Midnight", 105, 154, 97, -15, 77, 31, 9, 32, 1),
    ("Amber", 85, 61, 47, 3, 17, 47, 12, 8, 0),
    ("Frost", 120, 93, 150, 36, 58, 23, 27, 23, 1),
    ("Copper", 76, 113, 85, 14, 68, 14, 5, 43, 1),
    ("Dusk", 168, 78, 77, -8, 44, 51, 19, 24, 0),
    ("Halo", 135, 136, 166, 9, 83, 29, 31, 10, 0),
    ("Obsidian", 57, 70, 65, -31, 31, 54, 14, 51, 1),
    ("Signal", 47, 48, 55, 18, 53, 34, 54, 58, 0),
)


def patches():
    for category, names, waves, envelope in BANKS:
        attack, decay, sustain, release, cutoff, depth = envelope
        for model, (name, pair) in enumerate(zip(names.split(","), waves.split(), strict=True)):
            for variant, profile in enumerate(VARIATIONS):
                color, rise, fall, tail, tone, blend, third, rate, motion, target = profile
                wave_a, wave_b = map(int, pair)
                brightness = min(100, max(5, cutoff + tone + (model % 5 - 2) * 4))
                sustain_shift = (0, -12, 8, -28, -4, 11, -18, 15, 4, -24)[variant]
                third_shape = (2, 5, 3, 0, 6, 1, 4, 2, 5, 3)[variant]
                values = [
                    wave_a, wave_b, blend + (model % 5 - 2) * 3,
                    (-3, 17, -9, 4, 26, -17, 37, -24, 8, -36)[variant],
                    brightness, min(500, max(1, attack * rise // 100 + (model % 4))),
                    min(1000, decay * fall // 100 + model * 11),
                    min(100, max(0, sustain + sustain_shift)) if sustain else 0,
                    min(1000, release * tail // 100 + model * 9),
                    min(200, rate + model * (variant % 3 + 1)),
                    min(100, motion + depth // 3),
                    target, third_shape, third + (model % 4) * 3,
                    (model - 4) * (variant % 4 + 1),
                    4 + (variant * 7 + model) % 39, (model + variant * 3) % 29, 1,
                    11 + model * 5, (variant + model * 3) % 19, 0,
                ]
                tags = []
                if category == "808":
                    # Keep the sine fundamental dominant, with separately voiced upper layers.
                    values[0] = 0
                    values[2] = 3 + model * 2 + variant // 3
                    values[5] = 1 + variant % 2
                    values[6] = 85 + model * 62 + variant * 10
                    values[7] = 0
                    values[9:12] = [11 + variant * 3, 0, 0]
                    values[13] = 2 + model * 2
                    values[16] = 0
                if category == "Strings" and name in ("Spiccato Model", "Pizzicato Model"):
                    values[5:9] = [4 + variant * 2, 125 + variant * 18, 0, 110 + variant * 9]
                if category == "Chords":
                    tags.append("Polyphonic Comping")
                if category == "Choir":
                    tags.append("Synthesized Vowels")
                if "Stab" in name:
                    tags.append("Stab")
                    values[5:9] = [8 + variant, 125 + variant * 12, 0, 95 + variant * 4]
                if "Bow" in name or "Ensemble" in name:
                    tags.append("String/Orchestra")
                    values[5] = min(500, values[5] + 130)
                    values[8] += 160
                if category == "Arpeggios & Sequences":
                    tags.append("Rhythmic Motion")
                yield {"name": f"{color} {name}", "bank": category, "tags": tags, "values": values}


def apply_poly_randomizer(bank):
    """Apply the plugin's own voicing randomizer with repeatable preset seeds."""
    source = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as scratch:
        executable = Path(scratch) / ("randomize_synth_bank.exe" if os.name == "nt" else "randomize_synth_bank")
        subprocess.run(
            [os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-I", str(source.parent / "src"),
             str(source / "randomize_synth_bank.cpp"), "-o", str(executable)],
            check=True,
        )
        inputs = [
            " ".join(map(str, [zlib.crc32(patch["name"].encode("utf-8")), *patch["values"]]))
            for patch in bank
        ]
        result = subprocess.run([str(executable)], input="\n".join(inputs),
                                check=True, capture_output=True, text=True)
    for patch, line in zip(bank, result.stdout.splitlines(), strict=True):
        patch["values"] = list(map(int, line.split()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    bank = list(patches())
    overrides_path = Path(__file__).with_name("synth_factory_voicing_overrides.json")
    overrides = json.loads(overrides_path.read_text(encoding="utf-8"))
    assert overrides.keys() <= {patch["name"] for patch in bank}
    for patch in bank:
        if patch["name"] in overrides:
            patch["values"] = overrides[patch["name"]]
    apply_poly_randomizer(bank)
    final_path = Path(__file__).with_name("synth_factory_similarity_overrides.json")
    final_overrides = json.loads(final_path.read_text(encoding="utf-8"))
    assert final_overrides.keys() <= {patch["name"] for patch in bank}
    for patch in bank:
        patch["values"] = final_overrides.get(patch["name"], patch["values"])
    assert len(bank) == len({p["name"] for p in bank}) == len({tuple(p["values"]) for p in bank}) == 1600
    args.destination.write_text(json.dumps(bank, separators=(",", ":")) + "\n", encoding="utf-8")
