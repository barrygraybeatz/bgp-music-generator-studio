"""Prepare optional local HITMAKER kits from the linked drum machine index."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import quote
from zipfile import ZIP_DEFLATED, ZipFile

from build_recorded_instruments import download

INDEX = "https://smpldsnds.github.io/drum-machines/"
PADS = ("Kick", "Snare", "Clap", "Closed Hat", "Open Hat", "Cymbal", "Low Tom",
        "High Tom", "Rim", "Shaker", "Conga", "Low Conga", "Cowbell", "Clave",
        "High Percussion", "Low Kick")
# Pad order matches HITMAKER's drum note map. A dash selects the shared pad below.
RECIPES = {
    "Yamaha-MR10": "kick snare - chihat ohihat crash lowtom hitom - shaker - - - - brush kick1",
    "Roland-CR-8000": "kick snare clap hihat-closed hihat-open cymball tom-low tom-high rimshot - conga-high conga-low cowbell clave - -",
    "Casio-SK1": "kick snare - hithat hihat-open - tom-low tom-hi - - - - - - - -",
    "808-mini": "kick snare-1 - hhclosed-1 hhopen-1 crash tom-low tom-high snare-3 - - - - - ride -",
    "TR-808": "kick/bd0000 snare/sd0000 clap/cp - hihat-open/oh00 cymbal/cy2500 tom-low/lt00 tom-hi/ht00 - - conga-hi/hc00 conga-low/lc00 cowbell/cb clave/cl mid-tom/mt00 kick/bd7500",
    "MFB-512": "kick snare clap hihat-closed hihat-open cymbal tom-low tom-hi - - - - - - tom-mid -",
    "LM-2": "kick snare-m clap hhclosed hhopen crash tom-l tom-h stick-m cabasa conga-h conga-l cowbell - tambourine kick-alt",
    "Micro-Rhythmer-12": "- univox-sd - univox-ch univox-oh - - - - - - - - - - -",
    "Casio-RZ1": "kick snare clap hihat-closed hihat-open crash tom-3 tom-1 - - - - cowbell clave ride -",
    "Sequential-Circuits-Drumtraks": "DT_Kick DT_Snare DT_Clap DT_Closedhat DT_Openhat DT_Crash DT_Tom02 DT_Tom01 DT_Rimshot DT_Cabasa - - DT_Cowbell - DT_Tamborine -",
}
SHARED = ("LM-2/kick", "LM-2/snare-l", "LM-2/clap", "LM-2/hhclosed-short",
          "LM-2/hhopen", "LM-2/crash", "LM-2/tom-ll", "LM-2/tom-hh",
          "LM-2/stick-m", "LM-2/cabasa", "LM-2/conga-h", "LM-2/conga-ll",
          "LM-2/cowbell", "Roland-CR-8000/clave", "LM-2/tambourine", "LM-2/kick-alt")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    args = parser.parse_args()
    args.zip.parent.mkdir(parents=True, exist_ok=True)
    plan = {}
    for kit, recipe in RECIPES.items():
        voices = recipe.split()
        if len(voices) != len(PADS):
            raise ValueError(f"Expected 16 pads for {kit}")
        for number, (name, voice, shared) in enumerate(zip(PADS, voices, SHARED), 1):
            path = shared if voice == "-" else f"{kit}/{voice}"
            plan[f"Indexed Drum Machines/{kit}/{number:02d} {name}.wav"] = INDEX + quote(path) + ".ogg"
    with TemporaryDirectory() as temp:
        root = Path(temp)
        def convert(entry):
            number, url = entry
            target = root / f"{number}.wav"
            subprocess.run(["ffmpeg", "-v", "error", "-i", "pipe:0",
                            "-ar", "44100", "-ac", "1", "-c:a", "pcm_s16le", str(target)],
                           input=download(url), check=True)
            return url, target
        urls = sorted(set(plan.values()))
        with ThreadPoolExecutor(max_workers=6) as workers:
            converted = dict(workers.map(convert, enumerate(urls)))
        with ZipFile(args.zip, "w", ZIP_DEFLATED) as archive:
            for member, url in plan.items():
                archive.write(converted[url], member)
            archive.writestr("Indexed-Drum-Machines-Sources.tsv",
                "Installed pad\tSource recording\n" +
                "".join(f"{path}\t{url}\n" for path, url in plan.items()))
            archive.writestr("Indexed-Drum-Machines-Installation.txt",
                "Extract into your HITMAKER Factory Sound Library and rescan.\n"
                "Select a kit under Indexed Drum Machines. Missing original pads use\n"
                "hits from other kits in the index, individually listed in Sources.tsv.\n"
                "Source index: https://smpldsnds.github.io/drum-machines/\n"
                "The index labels the collection public domain; individual recording\n"
                "provenance was not independently verified. Prepared for local import.\n")
    print(f"{len(RECIPES)} kits, {len(plan)} mapped pads, {len(urls)} source clips")


if __name__ == "__main__":
    main()
