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


def members(archive, extension, by_folder=False):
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
        digest = (path.parent.name if by_folder else "", hashlib.sha256(data).digest())
        if digest not in fingerprints:
            entries.append((path, data))
            fingerprints.add(digest)
    if not entries:
        raise ValueError(f'No {extension} files in {archive.filename}')
    return entries


def write(file, data):
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_bytes(data)


LOFI_KIT = 'Sounds/29 Lo-Fi/Kit 0 - Dusty Lo-Fi'
ONE_SHOTS = 'Sounds/Instrument Library/Drum One-Shots'
BASS_MIDI = 'MIDIs/Uploaded MIDI/808 Bass'
PAD_TYPES = ('Kick', 'Snare', 'Clap', 'Closed Hat', 'Open Hat', 'Cymbal',
             'Low Tom', 'High Tom', 'Rim', 'Shaker', 'Conga', 'Bongo',
             'Cowbell', 'Clave', 'Woodblock', 'Sub Kick')
PAD_CATEGORIES = {0: 'Kicks', 1: 'Snares', 2: 'Claps', 3: 'Hi Hats',
                  4: 'Open Hats', 9: 'Shakers'}
SOURCE_CHOICES = {'Kicks': 'Kick - Luxury', 'Snares': 'Snare - Egg',
                  'Claps': 'Clap - Jokes', 'Hi Hats': 'Hi Hat - Broken'}


def bass_midi_entries(path):
    with ZipFile(path) as archive:
        for index, (_, data) in enumerate(members(archive, '.mid'), 1):
            yield f'{BASS_MIDI}/808 Pattern {index:03}.mid', data


def drum_sound_entries(kicks_zip, subs_zip, lofi_zip, fallback_pad):
    for path, folder, kind in ((kicks_zip, 'Punchy Kicks', 'Kick'),
                               (subs_zip, '808 Sub Bass', '808 Sub Bass')):
        with ZipFile(path) as archive:
            for index, (_, data) in enumerate(members(archive, '.wav'), 1):
                yield f'{ONE_SHOTS}/{folder}/{kind} {index:03}.wav', data
    categories = {}
    with ZipFile(lofi_zip) as archive:
        for name, data in members(archive, '.wav', by_folder=True):
            categories.setdefault(name.parent.name, []).append((name, data))
    counts = {}
    for group, samples in sorted(categories.items()):
        label = next((PAD_TYPES[pad] for pad, category in PAD_CATEGORIES.items() if category == group),
                     {'Percs': 'Percussion', 'Percussion': 'Percussion', 'Toms': 'Tom',
                      'Cymbals': 'Cymbal', 'Rims': 'Rim'}.get(group, 'Drum Hit'))
        for _, data in samples:
            counts[label] = counts.get(label, 0) + 1
            yield f'{ONE_SHOTS}/Dusty Lo-Fi/{label} {counts[label]:03}.wav', data
    for pad, label in enumerate(PAD_TYPES):
        category = PAD_CATEGORIES.get(pad)
        options = categories.get(category, [])
        if category and not options:
            raise ValueError(f'Missing Lo-Fi pad category: {category}')
        if options:
            cue = SOURCE_CHOICES.get(category)
            data = next((data for name, data in options if cue and name.stem.startswith(cue)),
                        options[0][1])
        else:
            data = fallback_pad(pad + 1)
        yield f'{LOFI_KIT}/{pad + 1:02} {label}.wav', data


def license_entries(*archives, bank="Drum Sounds"):
    for index, path in enumerate(archives, 1):
        with ZipFile(path) as archive:
            documents = [entry for entry in archive.infolist() if not entry.is_dir()
                         and PurePosixPath(entry.filename).suffix.casefold() in ('.txt', '.pdf', '.md', '.rtf')
                         and any(word in PurePosixPath(entry.filename).stem.casefold()
                                 for word in ('license', 'licence', 'credit', 'read me', 'readme', 'terms'))]
            for number, entry in enumerate(documents, 1):
                extension = PurePosixPath(entry.filename).suffix.casefold()
                yield f'Sounds/Instrument Library/Documentation/Source Credits/{bank} {index:02}-{number:02}{extension}', archive.read(entry)


def install(root, knock, platinum, beryl, bass_midi):
    parent = root / 'Sounds' / '29 Lo-Fi'
    old_kits = sorted(p for p in parent.iterdir() if p.is_dir()
                      and not p.name.startswith('Kit 0 - ')) if parent.is_dir() else []
    if not old_kits:
        raise ValueError('The installed Lo-Fi factory bank is needed for the additional kit pads.')

    def fallback_pad(index):
        files = sorted(old_kits[0].glob(f'{index:02} *.wav'))
        if len(files) != 1:
            raise ValueError(f'Missing factory Lo-Fi pad {index}')
        return files[0].read_bytes()

    stage_paths = (LOFI_KIT, BASS_MIDI, *(f'{ONE_SHOTS}/{name}' for name in
                   ('Punchy Kicks', '808 Sub Bass', 'Dusty Lo-Fi')))
    with TemporaryDirectory(prefix='.drum-bank-', dir=root) as temp:
        stage = Path(temp)
        for name, data in drum_sound_entries(knock, platinum, beryl, fallback_pad):
            write(stage / name, data)
        for name, data in bass_midi_entries(bass_midi):
            write(stage / name, data)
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
    for name, data in license_entries(knock, platinum, beryl, bass_midi):
        write(root / name, data)
    print('Installed drum one-shots, a Lo-Fi kit, and 808 MIDI patterns.')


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
