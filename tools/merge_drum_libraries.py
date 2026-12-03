import sys, zipfile
from pathlib import Path
from collections import defaultdict
factory, electronic, live, output = map(Path,sys.argv[1:])
root='Factory Sound Library/'
credits=[]
pads=defaultdict(set)
with zipfile.ZipFile(output,'w',zipfile.ZIP_DEFLATED,compresslevel=3) as result:
    for archive in (factory,electronic,live):
        with zipfile.ZipFile(archive) as source:
            for entry in source.infolist():
                if entry.is_dir(): continue
                parts=entry.filename.split('/')
                data=source.read(entry)
                if len(parts)==2:
                    credits.append(data.decode('utf-8-sig'))
                    continue
                assert len(parts)==4 and parts[-1].lower().endswith('.wav'), entry.filename
                genre,kit,name=parts[1:]
                if archive!=factory: genre=('41 Electronic Hardware' if archive==electronic else '42 Live '+genre)
                folder=f'{genre}/{kit}'
                pad=int(name.split()[0])
                assert pad not in pads[folder] and len(data)<=300000
                pads[folder].add(pad)
                result.writestr(root+folder+'/'+name,data)
    provenance='\n\n'.join(dict.fromkeys(credits)).encode('utf-8')
    assert len(provenance)<=150000, 'Provenance exceeds the existing library installer limit'
    result.writestr(root+'Provenance.txt',provenance)
assert len(pads)==207 and all(p==set(range(1,17)) for p in pads.values())
with zipfile.ZipFile(output) as z:
    assert z.testzip() is None and len(z.namelist())==3313
