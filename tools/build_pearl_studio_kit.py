"""Build a 16-pad recorded acoustic kit from licensed original WAV sources."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import quote
from zipfile import ZIP_DEFLATED, ZipFile

from build_recorded_instruments import download

PEARL = ("https://raw.githubusercontent.com/oramics/sampled/"
         "84d3405e107ad52986e7ca99af6a4ed3efe205de/DRUMS/pearl-master-studio/")
VCSL = "https://raw.githubusercontent.com/sgossner/VCSL/c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e/"
IDIO = "Idiophones/Struck Idiophones/"
MEMBRANE = "Membranophones/Struck Membranophones/"
PADS = (
    ("Pearl Kick", PEARL, "samples/kick-01.wav"),
    ("Pearl Snare", PEARL, "samples/snare-01.wav"),
    ("Hand Clap", VCSL, IDIO + "Claps/Clap_rr1.wav"),
    ("Closed Hat", PEARL, "samples/hihat-closed.wav"),
    ("Open Hat", PEARL, "samples/hihat-open.wav"),
    ("Crash", PEARL, "samples/crash-01.wav"),
    ("Low Tom", PEARL, "samples/tom-03.wav"),
    ("High Tom", PEARL, "samples/tom-01.wav"),
    ("Pearl Alternate Snare", PEARL, "samples/snare-03.wav"),
    ("Shaker", VCSL, IDIO + "Shaker, Large/LShaker_Hit_rr1_Mid.wav"),
    ("Conga", VCSL, MEMBRANE + "Conga/Conga_HitFM_v2_rr1_Sum.wav"),
    ("Bongo", VCSL, MEMBRANE + "Bongos/BongoH_Hit1_v2_rr1_Mid.wav"),
    ("Cowbell", VCSL, IDIO + "Cowbells/Cowbell1_Hit_v3_rr1_Mid.wav"),
    ("Clave", VCSL, IDIO + "Claves/Claves1_Hit_v2_rr1_Mid.wav"),
    ("Woodblock", VCSL, IDIO + "Woodblock/wood_click_f_rr1.wav"),
    ("Orchestral Bass Drum", VCSL, MEMBRANE + "Bass Drum 2/bassdrum_hit_f.wav"),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    args = parser.parse_args()
    attribution = download(PEARL + "README.md").decode()
    if "Creative Commons Attribution 3.0" not in attribution:
        raise ValueError("Unexpected Pearl recording license")
    cc0 = download(VCSL + "LICENSE")
    if b"CC0" not in cc0:
        raise ValueError("Unexpected VCSL recording license")
    with TemporaryDirectory() as destination:
        root = Path(destination)
        def prepare(entry):
            index, (name, source, path) = entry
            url = source + quote(path)
            wav = root / f"{index:02d} {name}.wav"
            subprocess.run(["ffmpeg", "-v", "error", "-i", "pipe:0", "-t", "9.95",
                "-ar", "44100", "-ac", "1", "-c:a", "pcm_s16le", str(wav)],
                input=download(url), check=True)
            return wav, url
        with ThreadPoolExecutor(max_workers=4) as executor:
            samples = list(executor.map(prepare, enumerate(PADS, 1)))
        with ZipFile(args.zip, "w", ZIP_DEFLATED) as archive:
            for wav, _ in samples:
                archive.write(wav, f"Live Acoustic/Pearl Studio and Percussion/{wav.name}")
            archive.writestr("Pearl-Studio-Credits.txt",
                "Pearl Master Studio Pack 1 by enoe (Freesound), CC BY 3.0.\n"
                "https://freesound.org/people/enoe/\n"
                "https://creativecommons.org/licenses/by/3.0/\n"
                "Source mirror: https://oramics.github.io/sampled/DRUMS/pearl-master-studio/\n"
                "Additional percussion: Versilian Community Sample Library, CC0.\n"
                "Changes: downmixed, resampled, and assigned to HITMAKER pads.\n\n"
                + "\n".join(f"{wav.name}\t{url}" for wav, url in samples) + "\n")
            archive.writestr("Pearl-Studio-VCSL-CC0.txt", cc0)
            archive.writestr("Pearl-Studio-Installation.txt",
                "Extract into your Factory Sound Library folder. Rescan the library.\n"
                "Select Live Acoustic / Pearl Studio and Percussion.\n"
                "Pad 9 is an alternate snare. Pad 16 is a recorded orchestral bass drum.\n")
    print(f"{len(samples)} recorded drum and percussion pads")


if __name__ == "__main__":
    main()
