"""Render original HITMAKER sample presets from six CC0 WaveEdit banks."""
import argparse
import base64
import json
from io import BytesIO
from pathlib import Path
import subprocess
import wave
from urllib.parse import quote
from zipfile import ZIP_DEFLATED, ZipFile

import numpy as np
from build_recorded_instruments import download

REVISION = "1a8d80f7a062f36eca212f92f24f2ca6329b88ff"
SOURCE = f"https://raw.githubusercontent.com/smpldsnds/wavedit-online/{REVISION}/"
VITAL_SOURCE = (
    "https://raw.githubusercontent.com/atsushieno/open-vital-resources/"
    "8c31ac1940173bb89ea342293236a6a96f8c97d0/"
)
RATE = 32000
FRAME = 256
PROFILES = {
    "Additive Signal Lead": ("ADDITIVE.WAV", (45, 90), (4, 26, 48), 0.025),
    "Asymmetric Circuit Lead": ("ASSYMETR.WAV", (45, 90), (8, 33, 58), 0.012),
    "Analog Horizon Pad": ("ANALOG_W.WAV", (39, 84), (2, 29, 61), 0.6),
    "AM Sine Cloud Pad": ("AM_SINE.WAV", (39, 84), (5, 21, 42), 0.8),
    "Acid Ring Bass": ("ACID_RIN.WAV", (24, 60), (40, 16, 0), 0.008),
    "FM Pulse Bass": ("AKWF_FMS.WAV", (24, 60), (10, 38, 56), 0.015),
}

KIMURA_PROFILES = {
    "Kimura Additive Bell": ("Additive Synth/Add Bell", (45, 90), (5, 25, 55), 0.006),
    "Kimura Pulse Lead": ("AMPWM/AMPWM1", (45, 90), (7, 30, 53), 0.02),
    "Kimura Saw Motion Pad": ("Alpha Juno SawPWM/AJ-PWM Saw1", (39, 84), (4, 35, 62), 0.65),
}


def load_vital_audio(url):
    contents = json.loads(download(url))
    source = contents["groups"][0]["components"][0]
    if source["type"] != "Audio File Source" or source["window_size"] != 2048:
        raise ValueError(f"Unsupported Vital resource: {url}")
    pcm = np.frombuffer(base64.b64decode(source["audio_file"], validate=True), dtype="<i2")
    cycles = pcm[:pcm.size // 2048 * 2048].reshape(-1, 2048).astype(np.float64) / 32768
    if len(cycles) < 16:
        raise ValueError(f"Insufficient wavetable cycles: {url}")
    rows = cycles[np.rint(np.linspace(0, len(cycles)-1, 64)).astype(int)]
    return rows - rows.mean(axis=1, keepdims=True)


def load_bank(filename):
    decoded = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", "pipe:0", "-ac", "1",
         "-f", "f64le", "pipe:1"], input=download(SOURCE + "samples/" + filename),
        capture_output=True, check=True).stdout
    frames = np.frombuffer(decoded, dtype="<f8")
    if frames.size != 64 * FRAME:
        raise ValueError(f"Expected 64 × {FRAME} samples in {filename}, got {frames.size}")
    frames = frames.reshape(64, FRAME)
    return frames - frames.mean(axis=1, keepdims=True)


def render_note(bank, pitch, frames, attack):
    frame = bank.shape[1]
    frequency = 440 * 2 ** ((pitch - 69) / 12)
    spectra = np.fft.rfft(bank[list(frames)], axis=1)
    highest_partial = int(RATE * 0.45 / frequency)
    spectra[:, highest_partial + 1:] = 0
    tables = np.fft.irfft(spectra, n=frame, axis=1)
    time = np.arange(RATE * 4) / RATE
    phase = (time * frequency * frame) % frame
    morph = np.interp(time, [0, 1.4, 3.9], [0, 1, 2])
    first = np.minimum(np.floor(morph).astype(int), 1)
    blend = morph - first
    phase_axis = np.arange(frame + 1)
    cycles = np.array([np.interp(phase, phase_axis, np.r_[table, table[0]]) for table in tables])
    frames_axis = np.arange(time.size)
    signal = cycles[first, frames_axis] * (1 - blend) + cycles[first + 1, frames_axis] * blend
    peak = np.max(np.abs(signal))
    if peak < 1e-5:
        raise ValueError(f"Selected frames produced a silent note at MIDI {pitch}")
    envelope = np.minimum(1, time / attack) * np.minimum(1, (4 - time) / 0.35)
    pcm = (signal * envelope / peak * 26000).astype("<i2")
    target = BytesIO()
    with wave.open(target, "wb") as writer:
        writer.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        writer.writeframes(pcm.tobytes())
    return target.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    args = parser.parse_args()
    readme = download(SOURCE + "README.md")
    if b"CC0 1.0" not in readme:
        raise ValueError("Could not confirm the source wavetable license")
    sources = ["Preset\tWaveEdit bank\tFrames\n"]
    with ZipFile(args.zip, "w", ZIP_DEFLATED) as archive:
        for name, (filename, (low, high), frames, attack) in PROFILES.items():
            bank = load_bank(filename)
            sources.append(f"{name}\t{SOURCE}samples/{filename}\t{frames}\n")
            for pitch in range(low, high + 1, 9):
                archive.writestr(f"Recorded Instruments/{name}/{pitch}.wav",
                                 render_note(bank, pitch, frames, attack))
        vital_readme = download(VITAL_SOURCE + "README.md")
        if b"Kimura Taro Free Wavetables" not in vital_readme or b"CC0 Public Domain dedication" not in vital_readme:
            raise ValueError("Could not verify the Kimura source license")
        for name, (filename, (low, high), frames, attack) in KIMURA_PROFILES.items():
            path = "KimuraTaroFreeWavetables/Wavetables/" + filename + ".vitaltable"
            url = VITAL_SOURCE + quote(path)
            bank = load_vital_audio(url)
            sources.append(f"{name}\t{url}\t{frames}\n")
            for pitch in range(low, high + 1, 9):
                archive.writestr(f"Recorded Instruments/{name}/{pitch}.wav",
                                 render_note(bank, pitch, frames, attack))
        archive.writestr("Recorded Instruments/Open-Vital-Source-README.md", vital_readme)
        archive.writestr("Recorded Instruments/WaveEdit-Sources.tsv", "".join(sources))
        archive.writestr("Recorded Instruments/WaveEdit-Source-README.md", readme)
        archive.writestr("Installation.txt",
            "Extract into the selected HITMAKER Factory Sound Library folder.\n"
            "The updated Synthesizer plays nine rendered CC0 wavetable presets.\n"
            "These samples have recorded morph movement and a four-second source duration.\n")
    print(f"{len(PROFILES) + len(KIMURA_PROFILES)} wavetable-backed presets")


if __name__ == "__main__":
    main()
