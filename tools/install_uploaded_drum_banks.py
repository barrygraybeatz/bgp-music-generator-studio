#!/usr/bin/env python3
"""Install the four uploaded source ZIPs into a local HITMAKER content library."""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import re
import shutil
from tempfile import TemporaryDirectory
from zipfile import ZipFile


def sort_key(name):
    return [int(part) if part.isdigit() else part.casefold() for part in re.split(r'(\d+)', name)]


def members(archive, extension):
    entries = []
    fingerprints = set()
    for member in sorted(archive.namelist(), key=sort_key):
        path = PurePosixPath(member)
        if '__MACOSX' in path.parts or path.suffix.lower() != extension:
            continue
        data = archive.read(member)
        if extension == '.mid' and not data.startswith(b'MThd'):
            raise ValueError(f'Invalid MIDI file: {path.name}')
        if extension == '.wav' and (data[:4] not in (b'RIFF', b'RF64') or data[8:12] != b'WAVE'):
            raise ValueError(f'Invalid WAV file: {path.name}')
        digest = hashlib.sha256(data).digest()
        if digest not in fingerprints:
            entries.append((path, data))
            fingerprints.add(digest)
    if not entries:
        raise ValueError(f'No {extension} files in {archive.filename}')
    return entries


def write(file, data):
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_bytes(data)


def install(root, knock, platinum, beryl, bass_midi):
    if not (root / 'Sounds').is_dir():
        raise ValueError('Select the installed HITMAKER content root containing Sounds.')
    with ZipFile(knock) as archive:
        kicks = members(archive, '.wav')
    with ZipFile(platinum) as archive:
        subs = members(archive, '.wav')
    with ZipFile(beryl) as archive:
        lofi = members(archive, '.wav')
    with ZipFile(bass_midi) as archive:
        patterns = members(archive, '.mid')
    categories = {}
    for name, data in lofi:
        categories.setdefault(name.parent.name, []).append((name, data))
    mapping = ['Kicks', 'Snares', 'Claps', 'Hi Hats', 'Open Hats', None, None, None,
               None, 'Shakers', None, None, None, None, None, None]
    showcase_pads = {
        'Kicks': 'Kick - Luxury',
        'Snares': 'Snare - Egg',
        'Claps': 'Clap - Jokes',
        'Hi Hats': 'Hi Hat - Broken',
    }
    # Sparse kit slots without a matching Beryl source remain unassigned in the
    # one-shot library. For the playable 16-pad kit use the existing slot sounds.
    parent = root / 'Sounds' / '29 Lo-Fi'
    old_kits = sorted(p for p in parent.iterdir() if p.is_dir() and not p.name.startswith('Kit 0 - Beryl')) if parent.is_dir() else []
    if not old_kits:
        raise ValueError('The installed Lo-Fi factory bank is needed for Beryl’s unfilled pads.')
    stage_paths = ['Sounds/29 Lo-Fi/Kit 0 - Beryl',
                   'User/Sounds/Uploaded Drums',
                   'MIDIs/Uploaded MIDI/808 Bass']
    with TemporaryDirectory(prefix='.drum-bank-', dir=root) as temp:
        stage = Path(temp)
        for label, sounds in [('Knock Kicks', kicks), ('Unique Platinum 808s', subs), ('Beryl Lo-Fi', lofi)]:
            for index, (name, data) in enumerate(sounds, 1):
                category = name.parent.name if label == 'Beryl Lo-Fi' and len(name.parts)>2 else ''
                write(stage / stage_paths[1] / label / category / f'{index:03} {name.stem}.wav',data)
        for name, data in patterns:
            write(stage / stage_paths[2] / name.name,data)
        for index, category in enumerate(mapping,1):
            if category:
                entries = categories.get(category)
                if not entries:
                    raise ValueError(f'Missing Beryl pad category: {category}')
                match = showcase_pads.get(category)
                name,data = next((entry for entry in entries if match and entry[0].stem.startswith(match)), entries[0])
            else:
                fallback = sorted(old_kits[0].glob(f'{index:02d} *.wav'))
                if len(fallback)!=1:
                    raise ValueError(f'Missing existing Lo-Fi pad {index}')
                name=fallback[0]
                data=name.read_bytes()
            write(stage / stage_paths[0] / f'{index:02d} {name.stem}.wav',data)
        backup=stage/'previous'
        completed=[]
        try:
            for key in stage_paths:
                destination=root/key
                previous=backup/key
                destination.parent.mkdir(parents=True,exist_ok=True)
                if destination.exists():
                    previous.parent.mkdir(parents=True,exist_ok=True)
                    destination.rename(previous)
                completed.append((destination,previous))
                (stage/key).rename(destination)
        except OSError:
            for destination,previous in reversed(completed):
                if destination.is_dir():
                    shutil.rmtree(destination)
                if previous.exists():
                    previous.rename(destination)
            raise
    print(f'Installed {len(kicks)} kicks, {len(subs)} 808 sounds, {len(lofi)} Beryl WAVs, and {len(patterns)} bass MIDI patterns.')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('content_root', type=Path)
    for pack in ('knock', 'platinum', 'beryl', 'bass-midi'):
        cli.add_argument('--'+pack, required=True, type=Path)
    args=cli.parse_args()
    try:
        install(args.content_root.resolve(),args.knock,args.platinum,args.beryl,args.bass_midi)
    except (OSError, ValueError) as e:
        cli.exit(1,f'{e}\n')


if __name__=='__main__':
    main()
