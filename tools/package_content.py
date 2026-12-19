#!/usr/bin/env python3
"""Assemble the shared HITMAKER content archive used by both installers."""
import argparse
import json
from pathlib import Path, PurePosixPath
from shutil import copyfileobj
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

from install_uploaded_drum_banks import bass_midi_entries, drum_sound_entries, license_entries, sort_key


def add_archive(target, source, prefix, folder, seen, extra_prefixes=(), skip_prefixes=()):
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
            if any(name.startswith(prefix) for prefix in skip_prefixes):
                continue
            if name.casefold() in seen or any(c in name for c in '\\:*?"<>|'):
                raise ValueError(f"Invalid or duplicate content path {name}")
            seen.add(name.casefold())
            with archive.open(entry) as incoming, target.open(name, "w") as outgoing:
                copyfileobj(incoming, outgoing)


def add_entries(target, entries, seen):
    for name, data in entries:
        if name.casefold() in seen or any(c in name for c in '\\:*?"<>|'):
            raise ValueError(f"Invalid or duplicate content path {name}")
        seen.add(name.casefold())
        target.writestr(name, data)


def drum_midi_entries(archives):
    counts = {}
    for source in archives:
        with ZipFile(source) as archive:
            for entry in sorted(archive.infolist(), key=lambda item: sort_key(item.filename)):
                path = PurePosixPath(entry.filename)
                if path.suffix.casefold() != '.mid':
                    continue
                if len(path.parts) == 4 and path.parts[0] in ('Earlier Charts', 'Classic Charts', 'Basic Charts'):
                    genre = path.parts[1]
                elif len(path.parts) == 2 and path.stem.endswith((' - Main', ' - Variation', ' - Fill')):
                    genre = 'Drill'
                else:
                    raise ValueError(f"Unexpected drum MIDI entry {entry.filename}")
                if not genre or not all(ch.isalnum() or ch in ' -&' for ch in genre):
                    raise ValueError(f"Invalid genre in drum MIDI path {entry.filename}")
                data = archive.read(entry)
                if not data.startswith(b'MThd'):
                    raise ValueError(f"Invalid drum MIDI file {entry.filename}")
                counts[genre] = counts.get(genre, 0) + 1
                suffix = next((label for label in ('Main', 'Variation', 'Fill')
                               if path.stem.endswith(' - ' + label)), '')
                label = f'{genre} Groove {counts[genre]:03}'
                if suffix:
                    label += f' - {suffix}'
                yield f'MIDIs/Drum Patterns/{genre}/{label}.mid', data


def add_drum_sounds(output, sounds, packs, seen):
    with ZipFile(sounds) as factory:
        folders = {}
        for entry in factory.infolist():
            path = PurePosixPath(entry.filename)
            if len(path.parts) == 4 and path.parts[:2] == ('Factory Sound Library', '29 Lo-Fi'):
                folders.setdefault(path.parent, []).append(path)
        if not folders:
            raise ValueError("Factory Lo-Fi kit is missing from the installer input")
        fallback = folders[min(folders)]

        def fallback_pad(index):
            matches = [path for path in fallback if path.name.startswith(f'{index:02} ')
                       and path.suffix.casefold() == '.wav']
            if len(matches) != 1:
                raise ValueError(f'Missing factory Lo-Fi pad {index}')
            return factory.read(str(matches[0]))

        add_entries(output, drum_sound_entries(*packs, fallback_pad), seen)
    add_entries(output, license_entries(*packs), seen)


def add_starter_library(output, source, seen):
    root = "HITMAKER Starter Libraries"
    counts = {"kit": 0, "sounds": 0, "midi": 0}
    kit_pads = set()
    with ZipFile(source) as archive:
        for entry in archive.infolist():
            if entry.is_dir():
                continue
            parts = PurePosixPath(entry.filename).parts
            if parts[0] != root or ".." in parts:
                raise ValueError(f"Unexpected starter entry {entry.filename}")
            if parts[1:] == ("START HERE.txt",):
                continue
            if parts[1:3] == ("Beat Shift Kits", "Starter Kit") and len(parts) == 4:
                kind = "kit"
                target = f"Sounds/Starter/Starter Kit/{parts[-1]}"
                kit_pads.add(parts[-1].split(" ", 1)[0])
            elif parts[1] == "Drum Sound Library" and len(parts) == 4:
                kind = "sounds"
                target = str(PurePosixPath("Sounds/Starter One-Shots", *parts[2:]))
            elif parts[1] == "MIDI" and len(parts) >= 4 and parts[2] in ("Chords", "Melody", "Arp"):
                kind = "midi"
                target = str(PurePosixPath("MIDIs/Starter Library", *parts[2:]))
            else:
                raise ValueError(f"Unexpected starter entry {entry.filename}")
            data = archive.read(entry)
            if kind == "midi":
                valid = target.lower().endswith(".mid") and data.startswith(b"MThd")
            else:
                valid = target.lower().endswith(".wav") and data[:4] == b"RIFF" and data[8:12] == b"WAVE"
            if not valid:
                raise ValueError(f"Invalid starter file {entry.filename}")
            add_entries(output, [(target, data)], seen)
            counts[kind] += 1
    if counts != {"kit": 6, "sounds": 120, "midi": 473} or kit_pads != {"01", "02", "04", "05", "06", "09"}:
        raise ValueError(f"Incomplete Starter Library: {counts}")
    print("Added Starter Kit, 120 starter drum sounds and 473 starter MIDI files")


def merged_factory_presets(base, additional):
    if additional is None:
        return base
    entries = json.loads(base)
    names = {entry["name"].casefold() for entry in entries}
    for entry in json.loads(additional.read_bytes()):
        name = entry["name"].casefold()
        if entry["bank"].startswith(("FORGE Spectrum", "FORGE Juno-style")) and name not in names:
            entries.append(entry)
            names.add(name)
    return json.dumps(entries, ensure_ascii=False, separators=(",", ":")).encode("utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("sounds", "instruments", "midis", "uploads", "presets", "output"):
        parser.add_argument(argument, type=Path)
    parser.add_argument("--curated-bank", type=Path)
    parser.add_argument("--starter-library", type=Path)
    parser.add_argument("--forge-presets", type=Path)
    parser.add_argument("--require-starter", action="store_true")
    parser.add_argument("--bass-midi", type=Path)
    parser.add_argument("--drum-patterns", type=Path, nargs="+", default=[])
    parser.add_argument("--drum-sound-packs", type=Path, nargs=3,
                        metavar=("KICKS", "SUB_BASS", "LO_FI"))
    args = parser.parse_args()
    if args.require_starter and args.starter_library is None:
        parser.error("--require-starter needs the Starter Library archive")
    recording_folders = set()
    if args.curated_bank:
        with ZipFile(args.curated_bank) as archive:
            for entry in archive.namelist():
                path = PurePosixPath(entry)
                if path.parts[:2] == ("Sounds", "Recorded Instruments") and len(path.parts) == 4:
                    recording_folders.add(str(path.parent) + "/")
    with TemporaryDirectory(prefix=".hitmaker-content-", dir=args.output.parent) as temporary:
        staged_output = Path(temporary) / args.output.name
        seen = set()
        with ZipFile(staged_output, "w", ZIP_DEFLATED, compresslevel=6) as output:
            add_archive(output, args.sounds, "Factory Sound Library", "Sounds", seen,
                        skip_prefixes=recording_folders)
            add_archive(output, args.instruments, "Sampler", "Sounds/Instrument Library", seen,
                        extra_prefixes=("Documentation", "START HERE.txt"))
            add_archive(output, args.midis, "HITMAKER Beat Starters", "MIDIs/Beat Starters", seen)
            add_archive(output, args.uploads, "HITMAKER Uploaded MIDI", "MIDIs/Uploaded MIDI", seen)
            if args.bass_midi:
                add_entries(output, bass_midi_entries(args.bass_midi), seen)
                add_entries(output, license_entries(args.bass_midi, bank="808 MIDI"), seen)
            add_entries(output, drum_midi_entries(args.drum_patterns), seen)
            if args.drum_sound_packs:
                add_drum_sounds(output, args.sounds, args.drum_sound_packs, seen)
            if args.starter_library:
                add_starter_library(output, args.starter_library, seen)
            if args.curated_bank:
                with ZipFile(args.curated_bank) as archive:
                    for entry in archive.infolist():
                        path = PurePosixPath(entry.filename)
                        if entry.filename == "Presets/Factory Synthesis.json":
                            data = merged_factory_presets(archive.read(entry), args.forge_presets)
                            add_entries(output, [(entry.filename, data)], seen)
                            continue
                        if str(path.parent) + "/" in recording_folders and path.suffix == ".wav":
                            name = entry.filename
                        elif len(path.parts) == 2 and path.parts[0] == "Source credits" and path.suffix == ".txt":
                            name = f"Sounds/Recorded Instruments/Source credits/{path.name}"
                        else:
                            continue
                        if ".." in path.parts or name.casefold() in seen:
                            raise ValueError(f"Invalid or duplicate curated content path {name}")
                        seen.add(name.casefold())
                        with archive.open(entry) as incoming, output.open(name, "w") as outgoing:
                            copyfileobj(incoming, outgoing)
                if "presets/factory synthesis.json" not in seen or len(recording_folders) != 10:
                    raise ValueError("The curated factory bank is incomplete")
            else:
                data = merged_factory_presets(args.presets.read_bytes(), args.forge_presets)
                add_entries(output, [("Presets/Factory Synthesis.json", data)], seen)
            font_licenses = Path(__file__).resolve().parents[1] / "assets" / "title-fonts"
            add_entries(output, (
                (f"Presets/Licenses/Title Fonts/{license_file.name}", license_file.read_bytes())
                for license_file in sorted(font_licenses.glob("*-OFL.txt"))
            ), seen)
            print(f"{len(output.infolist())} files, {sum(f.file_size for f in output.infolist()):,} bytes unpacked")
        staged_output.replace(args.output)
    print(f"{args.output.stat().st_size:,} bytes compressed")


if __name__ == "__main__":
    main()
