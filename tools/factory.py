"""Render the original HITMAKER drum library and optionally package an installable ZIP."""
import argparse
import hashlib
import io
from pathlib import Path
import re
import wave
import zipfile

import numpy as np

RATE = 44100
PADS = (
    ("Kick", .32, 54), ("Snare", .24, 185), ("Clap", .24, 690),
    ("Closed Hat", .10, 6200), ("Open Hat", .32, 5700), ("Cymbal", .59, 4400),
    ("Low Tom", .37, 94), ("High Tom", .25, 157), ("Rim", .11, 824),
    ("Shaker", .16, 7700), ("Congas", .27, 210), ("Bongo", .18, 332),
    ("Cowbell", .25, 553), ("Clave", .095, 1920), ("Woodblock", .15, 1010),
    ("808", .80, 48),
)
# Tuning, brightness, tail, drive and transient character. These are designed
# kit voicings, so stylistic differences survive changes in the noise seed.
PROFILES = (
    (0,.58,.95,.26,.71), (-4,.86,1.27,.45,.85), (1,.35,.83,.36,.54), (-5,.71,1.2,.59,.87),
    (-1,.35,1.02,.13,.45), (2,.33,.98,.12,.44), (1,.5,.97,.19,.56), (3,.59,1.11,.23,.72),
    (3,.76,1.07,.15,.83), (-2,.51,1.23,.22,.79), (-2,.62,1.18,.32,.70), (1,.70,.94,.28,.77),
    (-4,.35,1.13,.22,.42), (3,.76,.82,.42,.94), (3,.64,1.01,.10,.64), (4,.73,1.1,.15,.77),
    (4,.55,.83,.09,.69), (0,.82,.98,.25,.75), (2,.93,1.07,.28,.79), (-2,.94,1.2,.52,.97),
    (-1,.68,1.16,.42,.76), (-4,.45,1.12,.33,.57), (0,.80,.76,.48,.91), (-3,.72,1.27,.72,.89),
    (-2,.85,1.35,.40,.76), (-6,.88,1.16,.91,.98), (2,.91,.76,.55,.94), (1,.70,.79,.58,.84),
    (-1,.24,.86,.49,.31), (4,.40,1.23,.08,.46), (2,.51,1.06,.12,.52), (1,.74,.85,.19,.88),
    (0,.77,1.07,.29,.72), (3,.62,1.14,.27,.72), (4,.71,.88,.61,1.00), (5,.65,.81,.48,.91),
    (2,.50,.96,.11,.58), (1,.41,.92,.07,.39), (-1,.55,1.42,.04,.45), (-7,.57,1.4,.25,.73),
)
STYLE_KITS = {
    0: (
        ("Pocket", PROFILES[0]),
        ("West Coast", (-3,.66,1.04,.26,.72)),
        ("East Coast", (2,.39,.81,.46,.60)),
        ("Down South", (-6,.70,1.29,.55,.83)),
        ("Underground", (-1,.29,.88,.57,.52)),
    ),
    3: (
        ("Brooklyn Night", PROFILES[3]),
        ("Concrete Snap", (-4,.84,.82,.61,.95)),
        ("Cold Room", (-7,.51,1.13,.47,.72)),
        ("Subway Pressure", (-8,.83,1.35,.88,.89)),
        ("Midnight Pocket", (-6,.63,.98,.63,.81)),
    ),
    1: (
        ("Deep Trap", PROFILES[1]),
        ("Urban Trap", (-3,.74,1.1,.56,.91)),
        ("Trap Dubstep", (-7,.96,1.18,.96,.99)),
        ("Cloud Trap", (-4,.51,1.29,.27,.53)),
        ("Hard Trap", (-5,.91,.93,.78,1.00)),
    ),
}
VARIANTS = ("Signature", "Dry Attack", "Warm Tape", "Bright Snap", "Deep Room")


def profile(genre, variant):
    if genre in STYLE_KITS:
        return STYLE_KITS[genre][variant]
    tune, bright, tail, drive, attack = PROFILES[genre]
    shifts = ((0, 0, 1, 0, 0), (1,.04,.72,.04,.14), (-1,-.16,.94,.20,-.12),
              (2,.13,.82,.08,.17), (-2,-.06,1.23,-.05,-.12))
    pitch, color, length, saturation, snap = shifts[variant]
    return VARIANTS[variant], (tune+pitch, bright+color, tail*length, drive+saturation, attack+snap)


def render(genre, variant, pad):
    _, duration, frequency = PADS[pad]
    _, (tune, bright, tail, drive, snap) = profile(genre, variant)
    bright = np.clip(bright, .12, 1)
    drive = np.clip(drive, 0, 1)
    snap = np.clip(snap, .1, 1)
    rng = np.random.default_rng([genre, variant, pad, 20261202])
    duration = min(1.55, duration*tail*rng.uniform(.92, 1.08))
    frequency *= 2 ** ((tune+rng.uniform(-.43,.43))/12)
    t = np.arange(int(RATE*duration)) / RATE
    noise = rng.normal(0,1,len(t))
    hz = np.fft.rfftfreq(len(t),1/RATE)
    center = (5200 + 6800*bright) if pad in (3,4,5,9) else (1150+5600*bright)
    weight = (hz / (hz + (800 if pad in (3,4,5,9) else 110))) / (1+(hz/center)**4)
    noise = np.fft.irfft(np.fft.rfft(noise)*weight,n=len(t))
    noise /= max(.001,np.sqrt(np.mean(noise**2)))
    phase = 2*np.pi*frequency*t
    env = np.exp(-t*(4.5 + .6*rng.random())/duration)
    beat_bank = genre in (0, 1, 2, 3, 4, 5)
    if pad == 0:
        sweep = (1.1+2*snap)*(1-np.exp(-t*(77+44*snap)))
        body = np.sin(phase+2*np.pi*sweep)
        signal = body*env + .20*drive*np.sin(2*phase+1.4*sweep)*np.exp(-t*25)
        signal += noise*(.025+.14*snap)*np.exp(-t*(130+95*snap))
        if beat_bank:
            # Reinforce the short body separately from the tuning sweep.
            punch = np.sin(2*np.pi*max(92,frequency*2.1)*t) * np.exp(-t*(50+35*snap))
            signal = .91*signal + (.13+.11*snap)*punch
            signal *= .65+.35*np.exp(-t*12)
    elif pad == 15:
        phase += (1.08+3.1*snap)*(1-np.exp(-t*(34+22*snap)))
        signal = np.tanh((.90+2.4*drive)*np.sin(phase))*env
        signal += .055*bright*np.sin(3*phase)*np.exp(-t*17)
        if beat_bank:
            # A short harmonic bite and a cleaner sustained fundamental.
            body = np.sin(phase)
            grit = np.tanh((2.2+2*drive)*body)
            bite = (.23+.16*snap)*np.exp(-t*(22+18*snap))
            signal = env*((1-bite)*body+bite*grit)
    elif pad == 1:
        body = (.53*np.sin(phase)+.17*np.sin(phase*1.68))*np.exp(-t*(40+21*snap))
        signal = body + noise*(.21+.27*bright)*env
        signal += .10*snap*noise*np.exp(-t*210)
        if beat_bank:
            wire = np.sin(phase*9.7)+.44*np.sin(phase*13.2)
            signal += (.04+.09*bright)*wire*np.exp(-t*(35+24*snap))
    elif pad == 2:
        gap=.008+.008*(1-snap)
        bursts=sum(np.where(t>=offset,np.exp(-105*np.maximum(0,t-offset)),0)
                   for offset in (0,gap,gap*2.13,gap*3.37))
        signal=noise*bursts*(.38+.19*snap)*env
    elif pad in (3,4,5):
        metal = sum(np.sin(phase*ratio)*weight for ratio,weight in ((.71,.34),(1.03,.20),(1.38,.18),(1.67,.13),(2.09,.09)))
        signal=(noise*(.37+.20*bright)+metal*(.18+.32*(1-bright)))*env
        if pad==5:
            signal*=.72+.28*np.cos(2*np.pi*(13+genre%8)*t)
    elif pad == 9:
        grains=.45+.32*np.sin(2*np.pi*(35+snap*24)*t)+.10*np.sin(2*np.pi*121*t)
        signal=noise*grains*env
    else:
        modes={6:(1,1.57,2.12),7:(1,1.65,2.78),8:(1,2.16,3.28),10:(1,1.52,2.14),
               11:(1,1.83,2.50),12:(1,1.51,2.37),13:(1,2.35,3.86),14:(1,2.73,4.2)}
        weights=(.78,.28+.12*bright,.09+.12*snap)
        signal=sum(level*np.sin(phase*ratio)*env**(1+index*.36)
                   for index,(ratio,level) in enumerate(zip(modes[pad],weights)))
        if pad in (6,7,10,11):
            signal=.91*signal+.09*np.sin(phase+1.9*(1-np.exp(-t*60)))*env
        signal+=noise*(.038+.08*snap)*np.exp(-t*(94+60*snap))
    signal = np.tanh(signal*(1+.9*drive))
    signal *= np.minimum(1,t*2400)*np.minimum(1,(duration-t)*470)
    peak = (.83 if pad in (0,15) else .70 if pad in (1,2,6,7) else .61)
    signal *= peak / max(.001,np.max(np.abs(signal)))
    return np.round(signal*32767).astype("<i2").tobytes()


SOURCE_FOLDERS = {
    "Trap": "Short Machine", "Drill": "Deep Machine",
    "R&B": "Close Ensemble", "Neo Soul": "Seventies Pocket",
    "Jazz": "02 Jazz - Live Room", "Blues": "02 Jazz - Live Room",
    "Funk": "02 Jazz - Live Room", "Soul": "02 Jazz - Live Room",
    "Boom Bap": "Big Room", "Lo-Fi": "02 Jazz - Live Room",
    "Latin": "03 Latin - Hand Percussion", "Salsa": "03 Latin - Hand Percussion",
    "Bachata": "03 Latin - Hand Percussion", "Afrobeats": "03 Latin - Hand Percussion",
    "Amapiano": "03 Latin - Hand Percussion", "Afro House": "03 Latin - Hand Percussion",
}
HIP_HOP_SOURCES = ("Close Ensemble", "Classic 808", "Big Room", "Deep Machine", "Seventies Pocket")
RECORDED_PADS = {
    "Hip-Hop": {0,1,3,4,5,8},
    "R&B": {0,1,3,4,5,8}, "Neo Soul": {0,1,3,4,5,6,7,8,9},
    "Boom Bap": {0,1,3,4,5,6,7,8}, "Drill": {0,1,2,3,4,8},
    "Latin": {1,6,7,8,9,10,11,12,13,14}, "Salsa": {1,6,7,8,9,10,11,12,13,14},
    "Bachata": {8,9,11,12,13,14}, "Afrobeats": {6,7,8,9,10,11,12,14},
    "Amapiano": {8,9,11,12,14}, "Afro House": {8,9,10,11,12,13,14},
}
RECORDED_COLORS = {
    "Hip-Hop": (7800, 1.27, .83),
    "Trap": (11200, 1.45, .90), "Drill": (8200, 1.95, .74),
    "R&B": (10400, 1.05, .70), "Neo Soul": (11800, 1.08, .84),
    "Boom Bap": (5900, 1.35, .82), "Lo-Fi": (3300, 2.1, .7),
    "Soul": (7400, 1.12, 1.0), "Funk": (9600, 1.08, .83),
    "Jazz": (15000, 1.0, 1.0), "Blues": (10700, 1.08, .95),
    "Latin": (12000, 1.05, .9), "Salsa": (14200, 1.05, 1.0), "Bachata": (9500, 1.0, .85),
    "Afrobeats": (10500, 1.15, .8), "Amapiano": (7700, 1.1, .84),
    "Afro House": (9200, 1.2, 1.0),
}


def source_bank():
    media = Path(__file__).resolve().parents[1] / "media"
    archives = (
        media / "auditions/HITMAKER-Genre-Audition-Kits.zip",
        media / "libraries/HITMAKER-Electronic-Drums.zip",
        media / "libraries/HITMAKER-Live-Drums.zip",
    )
    samples, credits = {}, {}
    for archive in archives:
        with zipfile.ZipFile(archive) as source:
            for member in source.namelist():
                path = Path(member)
                if path.suffix.lower() == ".wav":
                    with wave.open(io.BytesIO(source.read(member))) as wav:
                        if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) != (RATE, 1, 2):
                            raise ValueError(f"Unexpected source WAV format: {member}")
                        data = np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2").astype(float) / 32768
                        folder = path.parent.name
                        if archive != archives[0]:
                            folder = folder.split(" ", 1)[1]
                        samples[folder, int(path.name[:2])-1] = (data, member)
                elif path.suffix in (".txt", ".tsv") and path.name != "START-HERE.txt":
                    credits[f"{archive.stem}/{path.name}"] = source.read(member)
    return samples, credits


def sourced_hit(source, genre, variant, pad):
    cutoff, drive, length = RECORDED_COLORS[genre]
    speed = (0.99, 1.06, .94, 1.025, .97)[variant]
    time = np.arange(round(len(source)/speed))
    signal = np.interp(time*speed, np.arange(len(source)), source)
    hz = np.fft.rfftfreq(len(time), 1/RATE)
    color = cutoff * (1, .90, .79, 1.13, .96)[variant]
    signal = np.fft.irfft(np.fft.rfft(signal)/(1+(hz/color)**4), n=len(signal))
    max_tail = 1.55
    if genre == "Drill":
        # Leave room around the sub. A short kick and snappy hats stay defined on rolls.
        max_tail = {0: .115, 1: .18, 3: .065, 4: .22, 8: .075}.get(pad, max_tail)
        if pad == 1:
            body = np.sin(2*np.pi*(178 + 9*variant)*time/RATE)*np.exp(-time/(RATE*.023))
            signal += .16*body
    elif genre == "Boom Bap":
        # Retain acoustic snare wire and ride body, with less top from the room mics.
        max_tail = .37 if pad == 1 else max_tail
    elif genre == "R&B":
        max_tail = {0: .18, 1: .24, 3: .098, 8: .09}.get(pad, max_tail)
    end = max(1, min(int(RATE*max_tail), len(signal), round(len(signal)*length*(1, .8, .92, .89, 1)[variant])))
    signal = signal[:end]
    signal = np.tanh(signal*drive)
    signal *= np.minimum(1,(end-1-np.arange(end))/max(1,min(220,end//8)))
    return np.round(signal*(.76*32767/max(.001,np.max(np.abs(signal))))).astype("<i2").tobytes()


def log_drum(variant):
    time = np.arange(int(RATE*.64))/RATE
    pitch = (54, 58, 48, 65, 51)[variant]
    phase = 2*np.pi*pitch*time
    bend = 1.8*(1-np.exp(-time*68))
    body = np.sin(phase+bend+1.1*np.exp(-time*22)*np.sin(2.3*phase))
    strike = .18*np.sin(6.7*phase)*np.exp(-time*59)
    sound = (.62*body*np.exp(-time*(5+variant*.55))+strike)*np.minimum(1,time*850)
    sound *= np.minimum(1,(.64-time)*100)
    return np.round(sound*32767).astype("<i2").tobytes()

def build(root):
    source = Path(__file__).resolve().parents[1] / "src" / "Engine.cpp"
    names = source.read_text().split("genreNames{",1)[1].split("};",1)[0]
    genres=re.findall(r'"([^"]+)"',names)
    if len(genres)!=len(PROFILES):
        raise ValueError("Every genre must have a factory profile")
    hashes=set()
    samples,credits=source_bank()
    source_uses=[]
    source_ids={}
    for genre,name in enumerate(genres):
        for variant in range(5):
            label,_=profile(genre,variant)
            kit=root/f"{genre+1:02d} {name}"/f"Kit {variant+1} - {label}"
            kit.mkdir(parents=True,exist_ok=True)
            for pad,(pad_name,_,_) in enumerate(PADS):
                folder=HIP_HOP_SOURCES[variant] if name=="Hip-Hop" else SOURCE_FOLDERS.get(name)
                recorded=samples.get((folder,pad)) if pad in RECORDED_PADS.get(name,range(15)) else None
                if recorded is not None:
                    signal, member = recorded
                    pcm=sourced_hit(signal,name,variant,pad)
                    source_id=source_ids.setdefault(member,len(source_ids)+1)
                    source_uses.append(f"{kit.relative_to(root)}/{pad+1:02d} {name}.wav\t{source_id}")
                elif name=="Amapiano" and pad==15:
                    pcm=log_drum(variant)
                else:
                    pcm=render(genre,variant,pad)
                digest=hashlib.sha256(pcm).digest()
                if digest in hashes:
                    raise ValueError(f"Duplicate PCM for {kit}/{pad_name}")
                hashes.add(digest)
                with wave.open(str(kit/f"{pad+1:02d} {name}.wav"),"wb") as output:
                    output.setparams((1,2,RATE,0,"NONE","not compressed"))
                    output.writeframes(pcm)
    (root/"Provenance.txt").write_text(
        "HITMAKER factory drum and percussion one-shots\n\n"
        "200 kits across 40 playable genre banks. Hip-Hop includes West Coast, East Coast, "
        "and Down South. Trap includes Urban Trap and Trap Dubstep. Beat-focused kits use "
        "layered kick punch, snare-wire transients, and 808s with a clean sustained tail. "
        "Each bank has its own "
        "synthesis voicing. Acoustic labels describe what a sound is designed to do. "
        "Selected kits also use CC0 Michael Fischer TR-808 recordings and CC0 Virtuosity Drums "
        "from Versilian Studios and the Audizer conversions. See source notices below. "
        "Commercial reference packs were used for style reference only.\n\n"
        "44.1 kHz mono 16-bit PCM. In HITMAKER choose Library > Install Factory Sounds "
        "or extract the archive and choose Locate / Change. Select a kit to load it.\n",encoding="utf-8")
    with (root/"Provenance.txt").open("ab") as provenance:
        notices={}
        for name,content in credits.items():
            notices.setdefault(content,[]).append(name)
        for content,names in notices.items():
            provenance.write(("\n--- "+", ".join(names)+" ---\n").encode())
            provenance.write(content)
        source_catalog="\n".join(f"{index}\t{member}" for member,index in source_ids.items())
        provenance.write(("\nSource ID\tSource archive member\n"+source_catalog+
            "\n\nFactory WAV\tSource ID\n"+"\n".join(source_uses)+"\n").encode())
    print(f"{len(source_uses)} factory WAVs use documented CC0 recordings")
    print(f"Rendered {len(hashes)} unique PCM one-shots in {len(genres)*5} kits")


if __name__ == "__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("destination",type=Path)
    parser.add_argument("--zip",type=Path)
    args=parser.parse_args()
    build(args.destination)
    if args.zip:
        with zipfile.ZipFile(args.zip,"w",zipfile.ZIP_DEFLATED,compresslevel=5) as archive:
            for file in sorted(args.destination.rglob("*")):
                if file.is_file():
                    archive.write(file,file.relative_to(args.destination.parent).as_posix())
