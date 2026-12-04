"""Map three recorded Unitra B-11 voices into a separate HITMAKER add-on."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path
import re
import subprocess
import wave
from zipfile import ZIP_DEFLATED, ZipFile

from build_recorded_instruments import download

SOURCE = (
    "https://raw.githubusercontent.com/sfzinstruments/"
    "karoryfer.caveman-cosmonaut/9de9bcfcbc6d2b20bea5c1116cd07a310febc339/"
)
VOICES = {
    "Unitra Full Organ": "all",
    "Unitra Tremolo Organ": "tremolo",
    "Unitra Bass Organ": "bass_16_1",
}


def build_voice(name, voice):
    mapping = download(SOURCE + f"Programs/mappings/unitra_{voice}.sfz").decode()
    roots = {}
    for region in mapping.split("<region>")[1:]:
        sample = re.search(r"^sample=.*?([^\\/\r\n]+\.wav)\s*$", region, re.M)
        root = re.search(r"^pitch_keycenter=(\d+)\s*$", region, re.M)
        if sample and root:
            roots[int(root[1])] = sample[1]
    if len(roots) < 4:
        raise ValueError(f"Too few sample roots for {name}")

    # Use a zone about every four semitones and keep both endpoints.
    chosen = []
    for pitch in sorted(roots):
        if not chosen or pitch - chosen[-1] >= 4 or pitch == max(roots):
            chosen.append(pitch)
    for pitch in chosen:
        url = SOURCE + "Samples/" + roots[pitch]
        audio = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", "pipe:0", "-t", "9.95",
             "-ac", "1", "-ar", "32000", "-c:a", "pcm_s16le", "-f", "wav", "pipe:1"],
            input=download(url), capture_output=True, check=True).stdout
        # Rewrite the streaming WAV header with the final sample count.
        with wave.open(BytesIO(audio)) as reader:
            frames = reader.readframes(reader.getnframes())
        if len(frames) < 3200:
            raise ValueError(f"Short or empty recording: {url}")
        target = BytesIO()
        with wave.open(target, "wb") as writer:
            writer.setparams((1, 2, 32000, 0, "NONE", "not compressed"))
            writer.writeframes(frames)
        yield f"{name}/{pitch}.wav", url, target.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    args = parser.parse_args()
    license_text = download(SOURCE + "LICENSE")
    if b"CC0" not in license_text:
        raise ValueError("Could not verify the source CC0 license")
    with ThreadPoolExecutor(max_workers=3) as workers:
        banks = list(workers.map(lambda entry: list(build_voice(*entry)), VOICES.items()))
    with ZipFile(args.zip, "w", ZIP_DEFLATED) as archive:
        provenance = ["Installed file\tKaroryfer Samples recording\n"]
        for bank in banks:
            for name, url, audio in bank:
                archive.writestr(f"Recorded Instruments/{name}", audio)
                provenance.append(f"{name}\t{url}\n")
        archive.writestr("Recorded Instruments/Unitra-LICENSE.txt", license_text)
        archive.writestr("Recorded Instruments/Unitra-Sources.tsv", "".join(provenance))
        archive.writestr("Installation.txt",
            "Extract into the selected HITMAKER Factory Sound Library folder.\n"
            "Use the updated Synthesizer and choose Locate Factory Sound Library.\n"
            "Browse Organs, Bells and Plucks for the three Unitra presets.\n"
            "These are sampled Unitra voices. The player uses fixed note zones.\n")
    print(f"{sum(map(len, banks))} recorded zones across {len(banks)} presets")


if __name__ == "__main__":
    main()
