#!/usr/bin/env python3
"""Render deterministic settings for the HITMAKER factory synthesis expansion."""
import argparse
import json
from pathlib import Path

# Each family defines ten oscillator pairings. Variations change the actual
# envelope, blend, brightness, detune and modulation, rather than just names.
BANKS = [
    ("Synth Bass", "Sub,Round,Reese,Wire,Acid,Drive,Pulse,Rubber,Low,Knock", "02 20 14 31 36 51 30 65 04 50", (3, 310, 83, 100, 34, 12)),
    ("Synth Leads", "Relay,Hook,Beacon,Blade,Sync,Ribbon,Edge,Glint,Spire,Arc", "14 31 51 36 43 60 15 52 41 64", (16, 300, 81, 170, 69, 22)),
    ("Synth Pads", "Veil,Drift,Wash,Halo,Cloud,Glass,Orbit,Tide,Blanket,Grove", "42 62 60 46 24 56 20 64 25 40", (360, 750, 86, 880, 53, 18)),
    ("Synth Bells", "Pilaster,Tines,Chime,Clink,Mallet,Shards,Crystal,Pin,Bloom,Marimba", "50 52 56 65 20 61 05 31 26 25", (1, 216, 0, 680, 68, 7)),
    ("Synth Keys", "Tine Keys,Reed Keys,FM EP,Morph Keys,Clav Model,Felt Model,Soft EP,Drawbar Model,Hammer Model,Glass Keys", "52 25 50 65 31 26 05 20 12 56", (24, 490, 45, 165, 57, 5)),
    ("Synth Brass", "Bow Model,Horn Model,Upper Bow,Low Bow,Brass Stab,Saw Ensemble,Soft Horn,Section Model,Muted Horn,Bowed Swell", "42 13 46 24 31 14 23 41 35 64", (45, 430, 76, 150, 60, 13)),
    ("Synth Plucks", "Nylon Model,Steel Model,Muted Pick,Harp Model,Plucked Wire,Bright Pick,Soft Fret,Driven String,Hybrid Pick,Short Strum", "25 15 31 20 56 16 62 41 63 52", (3, 255, 6, 120, 53, 10)),
    ("Winds & Vocals", "Flute Model,Reed Model,Air Voice,Vowel Stack,Pipe Model,Soft Reed,Choir Model,Breath Morph,Round Pipe,Vowel Lead", "02 32 60 65 20 26 62 64 05 61", (90, 540, 77, 310, 42, 22)),
    ("Arpeggios & Sequences", "Pulse Motion,Stepped Glow,Cycle Line,Gate Signal,Rhythm Relay,Motion Glass,Switched Arc,Spiral Gate,Repeating Edge,Clock Tone", "31 54 65 43 12 50 36 60 14 25", (20, 500, 76, 190, 58, 70)),
    ("Textures & Atmospheres", "Turbine,Hiss,Airbed,Undertow,Scoria,Glacier,Ash,Mirage,Drawn Sky,Diffuse", "65 46 64 56 52 62 45 54 26 60", (395, 870, 80, 965, 45, 46)),
    ("SFX & Risers", "Pressure,Alarm,Drop,Surge,Scatter,Static,Flash,Shiver,Beam,Escape", "56 64 50 43 51 62 35 63 65 61", (130, 730, 36, 630, 68, 64)),
]
VARIATIONS = ("Velvet", "Chrome", "Midnight", "Amber", "Frost", "Copper", "Dusk", "Halo", "Obsidian", "Signal")


def patches():
    for category, names, waves, envelope in BANKS:
        attack, decay, sustain, release, cutoff, depth = envelope
        for model, (name, pair) in enumerate(zip(names.split(","), waves.split(), strict=True)):
            for variant, color in enumerate(VARIATIONS):
                wave_a, wave_b = map(int, pair)
                brightness = min(100, max(5, cutoff + 5 * (variant - 4) + (model % 5 - 2) * 3))
                values = [
                    wave_a, wave_b, 13 + (variant * 7 + model * 3) % 76,
                    (variant - 4) * (2 + model % 4), brightness,
                    min(500, max(1, attack * (7 + (variant * 3 + model) % 8) // 10)),
                    min(1000, decay * (7 + (variant + model * 2) % 8) // 10),
                    min(100, max(0, sustain + (variant % 5 - 2) * min(7, sustain))),
                    min(1000, release * (8 + (variant * 2 + model) % 7) // 10),
                    3 + (model * 11 + variant * 4) % 131,
                    min(100, depth + variant * 2),
                    1 if category in ("Arpeggios & Sequences", "Pads") else variant % 2,
                    (wave_a + wave_b + model) % 7,
                    8 + (model * 5 + variant * 3) % 38,
                    (model - 4) * (variant % 4 + 1),
                    4 + (variant * 7 + model) % 39, variant * 3, 1,
                    11 + model * 5, (variant + model) % 11, 0,
                ]
                tags = []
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    bank = list(patches())
    assert len(bank) == len({p["name"] for p in bank}) == len({tuple(p["values"]) for p in bank}) == 1100
    args.destination.write_text(json.dumps(bank, separators=(",", ":")) + "\n", encoding="utf-8")
