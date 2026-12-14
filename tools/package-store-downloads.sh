set -euo pipefail
r=barrygraybeatz/bgp-music-generator-studio
gh release download hitmaker-complete-6e69f6c -R "$r" -p HITMAKER-Plugin-Suite-1.0.zip -p HITMAKER-Plugin-Suite-1.0.sha256
shasum -a 256 -c HITMAKER-Plugin-Suite-1.0.sha256
mkdir -p windows macos packages
unzip -oq HITMAKER-Plugin-Suite-1.0.zip 'HITMAKER-Plugin-Suite-1.0-Windows.zip' 'HITMAKER-Plugin-Suite-1.0-macOS.zip'
unzip -oq HITMAKER-Plugin-Suite-1.0-Windows.zip -d windows
unzip -oq HITMAKER-Plugin-Suite-1.0-macOS.zip -d macos
pkgutil --expand-full macos/BGP_Music_Generator_Studio_v1.0_Mac_Installer.pkg mac-pkg
python3 - <<'PY'
from pathlib import Path
import shutil, subprocess
items={'beat-shift':'Drum Machine','chop-deck':'Sampler','hookline':'Melody Generator','undertone':'Bassline 808','arp-relay':'Arp','chord-anchor':'Chords','live-link':'MIDI Generator','forge':'Synthesizer','stomplink':'Pedalboard'}
for slug, name in items.items():
    base='HITMAKER '+name
    root=Path('staging')/slug
    for label,folder,ext in [('Windows VST3','windows','vst3'),('macOS VST3','macos','vst3'),('macOS Audio Unit','macos','component')]:
        matches=[path for path in Path(folder).rglob(base+'.'+ext) if path.is_dir()]
        if not matches and slug=='stomplink' and folder=='macos':
            matches=[path for path in Path('mac-pkg').rglob(base+'.'+ext) if path.is_dir()]
        assert len(matches)==1, (label,matches)
        shutil.copytree(matches[0], root/label/matches[0].name, symlinks=True)
    (root/'START-HERE.txt').write_text(f'''HITMAKER 1.0 — {slug}
Extract the ZIP before installing.
Windows x64: copy the .vst3 folder in Windows VST3 to C:\\Program Files\\Common Files\\VST3.
macOS Intel or Apple Silicon: copy the .vst3 bundle to /Library/Audio/Plug-Ins/VST3,
or copy the .component bundle to /Library/Audio/Plug-Ins/Components for Audio Unit hosts.
Rescan plug-ins in your DAW. These are the unsigned 1.0 plugins.
To add factory samples, presets, and MIDI, download the shared factory content below.
Extract the content and point Library > Locate or FORGE > Content Location to it as applicable.
https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-complete-6e69f6c/BGP_Factory_Sound_Library_v1.0.zip
The plug-in filename shown in your DAW is {base}.
''')
    archive=(Path('packages')/f'HITMAKER-{slug}-1.0.zip').resolve()
    subprocess.run(['zip','-q','-r','-y',str(archive),'.'],cwd=root,check=True)
    subprocess.run(['unzip','-tq',str(archive)],check=True)
    assert archive.stat().st_size<250_000_000
PY
