"""Render each factory bank with its own tempo, groove and pad selection."""
import argparse
from pathlib import Path
import re
import subprocess
import wave

import numpy as np

# Each index selects a sixteenth-note in a bar. Four beats in the demo meter.
# Columns are BPM, kick, snare, closed hat and character-pad steps.
GROOVES = (
    (94, "0 6 10 14", "4 12", "0 2 4 6 8 10 12 14", "3 11", 8),  # Hip-Hop
    (145, "0 3 7 10 15", "8", "0 2 4 6 8 10 11 12 13 14 15", "6 14", 15),
    (88, "0 3 7 10", "4 12", "0 2 5 6 9 10 13 15", "7 15", 8),
    (142, "0 4 7 10 13", "6 14", "0 3 6 7 8 11 14 15", "3 10 14", 15),
    (76, "0 7 11", "4 12", "0 3 6 8 11 14", "5 13", 2),
    (82, "0 6 9 15", "4 12", "1 3 5 7 9 11 13 15", "3 10 14", 8),
    (104, "0 6 8 11", "4 12", "0 2 4 6 8 10 12 14", "4 12", 2),
    (112, "0 5 8 10 15", "4 12", "0 2 5 6 8 10 13 14", "7 14", 10),
    (106, "0 6 10 13", "4 11", "2 6 8 12 14", "3 7 10 15", 10),
    (113, "0 4 8 12", "4 12", "0 2 4 6 8 10 12 14", "3 7 9 14", 6),
    (122, "0 4 8 12", "4 12", "2 6 10 14", "1 3 7 10 13 15", 10),
    (101, "0 5 8 13", "3 7 11 15", "2 6 10 14", "4 12", 8),
    (78, "8", "8", "2 6 10 14", "4 12", 8),
    (96, "0 4 8 12", "3 7 11 15", "2 6 10 14", "7 15", 2),
    (108, "0 6 8 14", "4 12", "2 6 10 14", "0 6 8 10 12", 13),
    (114, "0 8", "4 12", "2 6 10 14", "0 6 12", 13),
    (126, "0 8", "4 12", "0 2 4 6 8 10 12 14", "2 3 7 10 11 15", 11),
    (110, "0 6 8 10", "4 12", "0 2 4 6 8 10 12 14", "4 12", 2),
    (120, "0 3 8 11", "4 12", "0 2 3 6 8 10 11 14", "4 12 15", 2),
    (128, "0 4 8 12", "4 12", "2 6 10 14", "2 6 10 14", 4),
    (124, "0 4 8 12", "4 12", "0 2 4 6 8 10 12 14", "2 6 10 14", 4),
    (118, "0 4 8 12", "4 12", "2 6 10 14", "1 7 9 15", 9),
    (127, "0 4 8 12", "4 12", "2 6 10 14 15", "3 6 11 14", 8),
    (136, "0 4 8 12", "4 12", "0 2 4 6 8 10 12 14", "2 10 14", 4),
    (138, "0 4 8 12", "4 12", "2 6 10 14", "2 6 10 14 15", 5),
    (140, "0 6 11", "8", "0 2 4 7 10 14", "3 11", 15),
    (174, "0 10", "4 12", "0 2 4 6 8 10 12 14", "6 14", 4),
    (166, "0 3 7 10 14", "4 7 12 15", "0 2 4 6 8 10 12 14", "3 11", 8),
    (73, "0 7 10", "4 12", "0 3 6 8 11 14", "5 15", 9),
    (132, "0 8", "4 12", "0 3 4 7 8 11 12 15", "0 4 7 8 12 15", 5),
    (91, "0 8 11", "4 12", "0 3 4 7 8 11 12 15", "7 15", 8),
    (105, "0 3 7 8 10 15", "4 12", "0 1 2 3 4 6 7 8 10 11 12 14 15", "3 11", 8),
    (116, "0 4 8 12", "4 12", "0 2 4 6 8 10 12 14", "2 6 10 14", 5),
    (115, "0 6 8 14", "4 12", "0 2 4 6 8 10 12 14", "0 8", 5),
    (155, "0 1 2 3 6 8 9 10 11 14", "4 12", "0 2 4 6 8 10 12 14", "0 8", 5),
    (179, "0 2 6 8 10 14", "4 12", "0 2 4 6 8 10 12 14", "0 8 15", 5),
    (100, "0 8 10", "4 12", "0 2 4 6 8 10 12 14", "2 6 10 14", 9),
    (84, "0 8", "12", "2 6 10 14", "0 3 8 11", 14),
    (94, "0 8", "", "", "0 7 12 15", 6),
    (96, "0 10", "12", "", "0 6 10 15", 6),
)
SWING_BANKS = {0, 2, 4, 5, 13, 28, 29, 30, 31}

def render(kits, output):
    output.mkdir(parents=True, exist_ok=True)
    genres = sorted(p for p in kits.iterdir() if p.is_dir())
    assert len(genres) == len(GROOVES)
    signatures = set()
    for index, (genre, groove) in enumerate(zip(genres, GROOVES)):
        bpm, kick, snare, hat, extra, pad = groove
        name = genre.name.split(" ", 1)[1]
        slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
        first_kit = sorted(p for p in genre.iterdir() if p.is_dir())[0]
        layers = [(0, kick, .91), (1, snare, .81), (3, hat, .33), (pad, extra, .62)]
        assert groove not in signatures
        signatures.add(groove)
        samples = []
        for file in sorted(first_kit.glob("*.wav")):
            with wave.open(str(file)) as sample:
                assert (sample.getnchannels(), sample.getsampwidth(), sample.getframerate()) == (1, 2, 44100)
                samples.append(np.frombuffer(sample.readframes(sample.getnframes()), dtype="<i2") / 32768)
        assert len(samples) == 16
        rate = 44100
        beat = 60 / bpm
        mix = np.zeros(round(rate * (8 * beat + .8)))
        for bar in range(2):
            for voice, pattern, level in layers:
                for step in map(int, pattern.split()):
                    swung = .24 if index in SWING_BANKS and step % 2 else 0
                    at = round(rate * beat * (4 * bar + (step + swung) / 4))
                    data = samples[voice][:len(mix) - at]
                    mix[at:at+len(data)] += level * (.72 if step % 2 else 1) * data
            if bar == 1 and index in {1, 3, 19, 23, 26, 27, 34, 39}:
                for offset, voice in ((.25, 6), (.5, 7), (.75, 3)):
                    at = round(rate * beat * (7 + offset))
                    data = samples[voice][:len(mix) - at]
                    mix[at:at+len(data)] += .45 * data
        peak = np.max(np.abs(mix))
        assert peak > .01
        pcm = np.round(mix * (24575 / peak)).astype("<i2")
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "s16le", "-ar", str(rate),
                        "-ac", "1", "-i", "-", "-c:a", "libmp3lame", "-b:a", "96k",
                        str(output / (slug + ".mp3"))], input=pcm.tobytes(), check=True)
        print(f"{name}\t{bpm}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("factory_library", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    render(args.factory_library, args.output)
