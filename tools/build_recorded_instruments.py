"""Build HITMAKER's separately installed CC0 acoustic instrument bank."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import quote
from urllib.request import urlopen
from zipfile import ZIP_DEFLATED, ZipFile

COMMUNITY = "sgossner/VCSL"
ORCHESTRA = "sgossner/VSCO-2-CE"
REVISIONS = {
    COMMUNITY: "c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e",
    ORCHESTRA: "440300901dfe9275fd84e0b7763af1f8443ae62e",
}
INSTRUMENTS = {
    "Studio Grand": (COMMUNITY, "Chordophones/Zithers/Grand Piano, Kawai/Sustains"),
    "Felt Upright": (COMMUNITY, "Chordophones/Zithers/Upright Piano, Knight/Sustains"),
    "Chamber Violins": (ORCHESTRA, "Strings/Violin Section/susVib"),
    "Tremolo Strings": (ORCHESTRA, "Strings/Violin Section/Trem"),
    "Viola Section": (ORCHESTRA, "Strings/Viola Section/susvib"),
    "Low Ensemble": (ORCHESTRA, "Strings/Cello Section/susvib"),
    "Soft Trumpet": (ORCHESTRA, "Brass/Trumpet/sus"),
    "Muted Trumpet": (ORCHESTRA, "Brass/Trumpet/straightM-sus"),
    "Stab Brass": (ORCHESTRA, "Brass/Trumpet/stac"),
    "Low Trombone": (ORCHESTRA, "Brass/Tenor Trombone/sus"),
    "Big Horns": (ORCHESTRA, "Brass/F Horn/sus"),
    "Recorded Tuba": (ORCHESTRA, "Brass/Tuba/sus"),
    "Concert Flute": (ORCHESTRA, "Woodwinds/Flute/susNV"),
    "Piccolo": (ORCHESTRA, "Woodwinds/Piccolo/Sus"),
    "Soft Clarinet": (ORCHESTRA, "Woodwinds/Clarinet/susLong"),
    "Warm Oboe": (ORCHESTRA, "Woodwinds/Oboe/Sus"),
    "Reed Sax": (COMMUNITY, "Aerophones/Reed Aerophones/Tenor Saxophone/Non-Vibrato"),
}


def download(url):
    with urlopen(url, timeout=35) as response:
        return response.read()


def note_number(path):
    match = re.search(r"(?:^|_)([A-G])([#b]?)(-?\d)(?=_|$)", Path(path).stem)
    if not match:
        return None
    note, accidental, octave = match.groups()
    semitone = dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)[note]
    # These source libraries label MIDI 60 as C3.
    return 12 * (int(octave) + 2) + semitone + {"": 0, "#": 1, "b": -1}[accidental]


def select_zones(paths, folder):
    by_pitch = {}
    for path in sorted(paths):
        if not path.startswith(folder + "/") or not path.lower().endswith(".wav"):
            continue
        pitch = note_number(path)
        if pitch is None or not 0 <= pitch <= 127:
            continue
        by_pitch.setdefault(pitch, []).append(path)
    zones = []
    for pitch in sorted(by_pitch):
        if zones and pitch - zones[-1][0] < 4 and pitch != max(by_pitch):
            continue
        options = by_pitch[pitch]
        sample = min(options, key=lambda path: ("rr1" not in path.lower(),
            re.search(r"_v(?:l)?[23](?:_|\.)", path.lower()) is None, path))
        zones.append((pitch, sample))
    if len(zones) < 3:
        raise ValueError(f"Insufficient recorded zones in {folder}")
    return zones


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as temp:
        staging = Path(temp)
        bank = staging / "Recorded Instruments"
        bank.mkdir()
        trees = {}
        for repo, revision in REVISIONS.items():
            tree = json.loads(download(f"https://api.github.com/repos/{repo}/git/trees/{revision}?recursive=1"))
            trees[repo] = tree["sha"], [entry["path"] for entry in tree["tree"] if entry["type"] == "blob"]
            license_url = f"https://raw.githubusercontent.com/{repo}/{tree['sha']}/LICENSE"
            content = download(license_url)
            if b"CC0" not in content:
                raise ValueError(f"CC0 license could not be confirmed for {repo}")
            (bank / (repo.split("/")[-1] + "-LICENSE.txt")).write_bytes(content)
        jobs = []
        for name, (repo, folder) in INSTRUMENTS.items():
            sha, paths = trees[repo]
            (bank / name).mkdir()
            for pitch, source in select_zones(paths, folder):
                url = f"https://raw.githubusercontent.com/{repo}/{sha}/{quote(source)}"
                jobs.append((name, pitch, url))

        def convert(job):
            name, pitch, url = job
            target = bank / name / f"{pitch}.wav"
            subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", "pipe:0",
                "-t", "9.95", "-ac", "1", "-ar", "32000", "-c:a", "pcm_s16le", str(target)],
                input=download(url), check=True)
            return f"{name}/{pitch}.wav\t{url}"

        with ThreadPoolExecutor(max_workers=6) as executor:
            sources = list(executor.map(convert, jobs))
        (bank / "Sources.tsv").write_text("Installed file\tOriginal CC0 recording\n" +
            "\n".join(sources) + "\n", encoding="utf-8")
        with ZipFile(args.output, "w", ZIP_DEFLATED, compresslevel=3) as archive:
            for file in sorted(bank.rglob("*")):
                if file.is_file():
                    archive.write(file, file.relative_to(staging))
        print(f"{len(jobs)} zones across {len(INSTRUMENTS)} instruments")


if __name__ == "__main__":
    main()
