set -euo pipefail
r=barrygraybeatz/bgp-music-generator-studio
gh release download hitmaker-complete-6e69f6c -R "$r" -p HITMAKER-Plugin-Suite-1.0.zip -p HITMAKER-Plugin-Suite-1.0.sha256
sha256sum -c HITMAKER-Plugin-Suite-1.0.sha256
mkdir -p windows macos packages
unzip -oq HITMAKER-Plugin-Suite-1.0.zip 'HITMAKER-Plugin-Suite-1.0-Windows.zip' 'HITMAKER-Plugin-Suite-1.0-macOS.zip'
unzip -oq HITMAKER-Plugin-Suite-1.0-Windows.zip -d windows
unzip -oq HITMAKER-Plugin-Suite-1.0-macOS.zip -d macos
command -v cpio >/dev/null || { sudo apt-get update -qq && sudo apt-get install -y cpio; }
python3 - <<'PAYLOAD'
import gzip, io, shutil, struct, subprocess, tempfile, xml.etree.ElementTree as ET, zlib
from pathlib import Path
pkg=Path('macos/BGP_Music_Generator_Studio_v1.0_Mac_Installer.pkg')
with pkg.open('rb') as f:
    _, header, _, compressed, _, _=struct.unpack('>4sHHQQI',f.read(28))
    f.seek(header)
    toc=ET.fromstring(zlib.decompress(f.read(compressed)))
    payloads=[node.find('data') for node in toc.findall('.//file') if node.findtext('name')=='Payload']
    assert payloads
    for index, payload in enumerate(payloads):
        f.seek(header+compressed+int(payload.findtext('offset')))
        length=int(payload.findtext('length'))
        with tempfile.TemporaryFile() as packed:
            while length:
                block=f.read(min(length,8<<20))
                assert block
                length-=len(block)
                packed.write(block)
            packed.seek(0)
            dest=Path('mac-pkg')/str(index)
            dest.mkdir(parents=True)
            with gzip.GzipFile(fileobj=packed) as source:
                tool=subprocess.Popen(['cpio','-id','--quiet','--no-absolute-filenames'],cwd=dest,stdin=subprocess.PIPE)
                shutil.copyfileobj(source,tool.stdin,8<<20)
                tool.stdin.close()
                assert tool.wait()==0
PAYLOAD
python3 - <<'PY'
from pathlib import Path
import shutil, subprocess
items={'stomplink':'Pedalboard'}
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
