"""Render the original HITMAKER drum library and optionally package an installable ZIP."""
import argparse
import hashlib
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


def build(root):
    source = Path(__file__).resolve().parents[1] / "src" / "Engine.cpp"
    names = source.read_text().split("genreNames{",1)[1].split("};",1)[0]
    genres=re.findall(r'"([^"]+)"',names)
    if len(genres)!=len(PROFILES):
        raise ValueError("Every genre must have a factory profile")
    hashes=set()
    for genre,name in enumerate(genres):
        for variant in range(5):
            label,_=profile(genre,variant)
            kit=root/f"{genre+1:02d} {name}"/f"Kit {variant+1} - {label}"
            kit.mkdir(parents=True,exist_ok=True)
            for pad,(pad_name,_,_) in enumerate(PADS):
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
        "All source audio is original synthesis, with no artist recordings or third-party samples.\n\n"
        "44.1 kHz mono 16-bit PCM. In HITMAKER choose Library > Install Factory Sounds "
        "or extract the archive and choose Locate / Change. Select a kit and choose Load Kit.\n",encoding="utf-8")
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
