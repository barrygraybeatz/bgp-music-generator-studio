"""Merge the redistributable synth and drum expansion archives into the factory library."""
import argparse
from collections import Counter
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = "Factory Sound Library/"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("expansions", type=Path, nargs="+")
    args = parser.parse_args()
    names = set()
    with ZipFile(args.output, "w", ZIP_DEFLATED, compresslevel=3) as output:
        for archive_path in [args.base, *args.expansions]:
            with ZipFile(archive_path) as source:
                for entry in source.infolist():
                    if entry.is_dir() or entry.filename == "Installation.txt":
                        continue
                    name = entry.filename if archive_path == args.base else ROOT + entry.filename
                    if not name.startswith(ROOT) or name in names:
                        raise ValueError(f"Invalid or duplicate factory path: {name}")
                    output.writestr(name, source.read(entry))
                    names.add(name)
    wave_folders = Counter(name.rsplit("/", 1)[0] for name in names if name.endswith(".wav"))
    drums = [count for name, count in wave_folders.items() if not name.startswith(ROOT+"Recorded Instruments/")]
    recorded = [count for name, count in wave_folders.items() if name.startswith(ROOT+"Recorded Instruments/")]
    if len(drums)!=211 or any(count!=16 for count in drums) or len(recorded)!=29 or min(recorded)<3:
        raise ValueError("Factory ZIP is missing expected drum pads or instrument zones")
    with ZipFile(args.output) as output:
        if output.testzip() is not None:
            raise ValueError("Factory output failed CRC verification")


if __name__ == "__main__":
    main()
