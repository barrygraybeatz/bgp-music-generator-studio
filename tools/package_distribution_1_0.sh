set -euo pipefail
r=barrygraybeatz/bgp-music-generator-studio
tag=hitmaker-complete-6e69f6c
cd "$RUNNER_TEMP"
gh release download "$tag" -R "$r" -p 'HITMAKER-Complete-Download.zip' -p 'HITMAKER-Complete-Download.sha256'
sha256sum -c HITMAKER-Complete-Download.sha256
python - <<'PY'
from pathlib import Path
from zipfile import ZipFile,ZIP_STORED
from reportlab.pdfgen import canvas
from reportlab.lib.pagesizes import letter
import hashlib,io,os,shutil,tempfile
source=Path('HITMAKER-Complete-Download.zip')
title='HITMAKER Plugin Suite 1.0'
dest='HITMAKER-Plugin-Suite-1.0.zip'
rename={'BGP-macOS-development.zip':'HITMAKER-Plugin-Suite-1.0-macOS.zip','BGP_Music_Generator_Studio_Windows_Development.zip':'HITMAKER-Plugin-Suite-1.0-Windows.zip'}
def brand(text):
 return (text.replace('HITMAKER MUSIC GENERATOR SUITE\nDesktop Workstation Edition',title)
  .replace('These test installers are unsigned.', 'The Windows and macOS 1.0 installers are unsigned. The macOS installer has not been notarized.'))
def copy(src,dst):
 h=hashlib.sha256()
 while data:=src.read(8<<20):
  dst.write(data);h.update(data)
 return h.hexdigest()
with ZipFile(source) as old, ZipFile(dest,'w',ZIP_STORED,allowZip64=True) as new:
 guide=brand(old.read('START-HERE.txt').decode())
 guide=guide.replace('Open the Windows or macOS ZIP and extract its files before running the installer.','Extract the ZIP named for your operating system and run the installer inside.')
 new.writestr('START-HERE.txt',guide)
 buf=io.BytesIO()
 pdf=canvas.Canvas(buf,pagesize=letter)
 pdf.setTitle(title+' — Installation and Quick Start')
 def page():
  pdf.setFillColorRGB(.12,.12,.14)
  pdf.setFont('Helvetica-Bold',18)
  pdf.drawString(54,738,title)
  pdf.setFont('Helvetica',10)
  return 703
 y=page()
 import textwrap
 for paragraph in guide.splitlines()[1:]:
  bold=paragraph.strip().isupper() and paragraph.strip()
  for line in textwrap.wrap(paragraph,width=95) or ['']:
   if y<55:
    pdf.showPage();y=page()
   pdf.setFont('Helvetica-Bold' if bold else 'Helvetica',10)
   pdf.drawString(54,y,line);y-=13
 pdf.save()
 new.writestr('HITMAKER-Instruction-Sheet.pdf',buf.getvalue())
 hashes=[]
 for item in old.infolist():
  if item.filename in ('START-HERE.txt','HITMAKER-Instruction-Sheet.pdf','SHA256SUMS.txt'):continue
  name=rename.get(item.filename,item.filename)
  if item.filename not in rename:
   with old.open(item) as f,new.open(name,'w',force_zip64=True) as o:
    hashes.append((copy(f,o),name))
   continue
  with old.open(item) as f,tempfile.TemporaryFile(dir=os.environ['RUNNER_TEMP']) as nested:
   shutil.copyfileobj(f,nested,8<<20)
   nested.seek(0)
   with ZipFile(nested) as platform:
    print(name,[(n.filename,n.file_size) for n in platform.infolist() if n.filename.lower().endswith(('.exe','.pkg','.txt','.pdf'))],flush=True)
   nested.seek(0)
   with new.open(name,'w',force_zip64=True) as o: hashes.append((copy(nested,o),name))
 for name,data in [('START-HERE.txt',guide.encode()),('HITMAKER-Instruction-Sheet.pdf',buf.getvalue())]:
  hashes.append((hashlib.sha256(data).hexdigest(),name))
 new.writestr('SHA256SUMS.txt',''.join(f'{h}  {n}\n' for h,n in hashes))
with ZipFile(dest) as final:
 assert final.testzip() is None
 assert set(rename.values())<=set(final.namelist())
 assert b'test installers' not in final.read('START-HERE.txt')
 for h,n in hashes:
  digest=hashlib.sha256()
  with final.open(n) as f:
   while data:=f.read(8<<20):digest.update(data)
  assert digest.hexdigest()==h,n
PY
sha256sum HITMAKER-Plugin-Suite-1.0.zip >HITMAKER-Plugin-Suite-1.0.sha256
gh release upload "$tag" -R "$r" HITMAKER-Plugin-Suite-1.0.zip HITMAKER-Plugin-Suite-1.0.sha256
gh release view "$tag" -R "$r" --json assets --jq '.assets[]|select(.name|startswith("HITMAKER-Plugin-Suite-1.0"))|[.name,.size,.url]'
