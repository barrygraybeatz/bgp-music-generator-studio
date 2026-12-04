"""Render HITMAKER kit WAVs from the MIT-licensed 606-inspired DSP."""
import argparse
from io import BytesIO
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import wave
from zipfile import ZIP_DEFLATED, ZipFile

import numpy as np
from build_recorded_instruments import download

SOURCE = (
    "https://raw.githubusercontent.com/analogcode/606-Inspired-Synth-Drums/"
    "79e51940e5ea6731684e5992cc9b2bddf67c0f2d/"
)
HEADERS = ("BassDrum", "Clap", "HiHats", "Snare", "SynthDrumCommon", "T06HiHats", "Toms")
KITS = ("Deep Analog 606", "Classic Analog 606", "Bright Analog 606")
PADS = ("Kick", "Snare", "Clap", "Closed Hat", "Open Hat", "Metal Wash",
        "Low Tom", "High Tom", "Tight Shell", "Noisy Clap", "Tonal Low Perc",
        "Tonal High Perc", "Short Wire", "Dark Clap", "Short Metal", "Deep Kick")
LEVELS = (.93, .8, .72, .47, .52, .38, .74, .69, .54, .45, .58, .54, .48, .52, .37, .83)


def wav(signal, level):
    peak = np.max(np.abs(signal))
    if not np.isfinite(signal).all() or peak < 1e-6:
        raise ValueError("Invalid or silent synthesized drum")
    end = min(signal.size, np.flatnonzero(np.abs(signal) > peak * 0.001)[-1] + 442)
    signal = signal[:end].copy()
    fade = min(220, end)
    signal[-fade:] *= np.linspace(1, 0, fade)
    pcm = (signal * (level * 32767 / peak)).astype("<i2")
    buffer = BytesIO()
    with wave.open(buffer, "wb") as target:
        target.setparams((1, 2, 44100, 0, "NONE", "not compressed"))
        target.writeframes(pcm.tobytes())
    return buffer.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as temp:
        root = Path(temp)
        for name in HEADERS:
            (root / f"{name}.hpp").write_bytes(download(SOURCE + f"Source/{name}.hpp"))
        exe = root / "render"
        subprocess.run(["c++", "-std=c++17", "-O2", "-I", str(root),
                        str(Path(__file__).with_name("render_606_drums.cpp")),
                        "-o", str(exe)], check=True)
        samples = np.frombuffer(subprocess.check_output([str(exe)]), dtype=np.float32)
    samples = samples.reshape(len(KITS), len(PADS), 44100)
    with ZipFile(args.zip, "w", ZIP_DEFLATED) as archive:
        for kit, voices in zip(KITS, samples):
            for i, (name, level, voice) in enumerate(zip(PADS, LEVELS, voices), 1):
                archive.writestr(f"Analog Drum Machines/{kit}/{i:02} {name}.wav", wav(voice, level))
        archive.writestr("606-MIT-LICENSE.txt", download(SOURCE + "LICENSE"))
        archive.writestr("606-Provenance.txt",
            f"Original HITMAKER kit voicings rendered from the MIT-licensed DSP at {SOURCE}\n"
            "No hardware recordings or linked audio demos were used.\n"
            "Extract into the chosen Factory Sound Library root, then rescan the\n"
            "library and select a kit under Analog Drum Machines.\n")
    print(f"{len(KITS)} kits, {len(KITS)*len(PADS)} one-shots")


if __name__ == "__main__":
    main()
