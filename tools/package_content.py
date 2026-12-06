#!/usr/bin/env python3
"""Assemble the shared HITMAKER content archive used by both installers."""
import argparse
from pathlib import Path, PurePosixPath
from shutil import copyfileobj
from zipfile import ZIP_DEFLATED, ZipFile


def add_archive(target, source, prefix, folder, seen, extra_prefixes=()):
    with ZipFile(source) as archive:
        for entry in archive.infolist():
            if entry.is_dir():
                continue
            path = PurePosixPath(entry.filename)
            if path.parts[0] in extra_prefixes:
                relative = path.parts
            elif path.parts[0] == prefix and len(path.parts) >= 2:
                relative = path.parts[1:]
            else:
                raise ValueError(f"Unexpected source entry {entry.filename}")
            if ".." in path.parts:
                raise ValueError(f"Unexpected source entry {entry.filename}")
            name = str(PurePosixPath(folder, *relative))
            if name.casefold() in seen or any(c in name for c in '\\:*?"<>|'):
                raise ValueError(f"Invalid or duplicate content path {name}")
            seen.add(name.casefold())
            with archive.open(entry) as incoming, target.open(name, "w") as outgoing:
                copyfileobj(incoming, outgoing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("sounds", "instruments", "midis", "uploads", "presets", "output"):
        parser.add_argument(argument, type=Path)
    args = parser.parse_args()
    seen = set()
    with ZipFile(args.output, "w", ZIP_DEFLATED, compresslevel=6) as output:
        add_archive(output, args.sounds, "Factory Sound Library", "Sounds", seen)
        add_archive(output, args.instruments, "Sampler", "Sounds/Instrument Library", seen,
                    extra_prefixes=("Documentation", "START HERE.txt"))
        add_archive(output, args.midis, "HITMAKER Beat Starters", "MIDIs/Beat Starters", seen)
        add_archive(output, args.uploads, "HITMAKER Uploaded MIDI", "MIDIs/Uploaded MIDI", seen)
        output.write(args.presets, "Presets/Factory Synthesis.json")
        print(f"{len(output.infolist())} files, {sum(f.file_size for f in output.infolist()):,} bytes unpacked")
    print(f"{args.output.stat().st_size:,} bytes compressed")


if __name__ == "__main__":
    main()
