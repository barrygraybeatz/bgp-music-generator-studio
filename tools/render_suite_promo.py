"""Render the HITMAKER promo from captures of running plugin editors."""
import math
import os
from pathlib import Path
import subprocess
import sys

from imageio_ffmpeg import get_ffmpeg_exe
from PIL import Image, ImageDraw, ImageFont, ImageOps

W, H, FPS = 1280, 720, 24
INK = (11, 13, 16)
CREAM = (250, 238, 218)
FADED = (176, 182, 191)
WIN_FONTS = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
CAPTURES = Path(sys.argv[1])
OUT = Path(sys.argv[2])

def font(size, bold=False):
    for path in (WIN_FONTS / ("bahnschrift.ttf" if bold else "segoeui.ttf"),
                 Path("/usr/share/fonts/truetype/dejavu") /
                 ("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf")):
        if path.is_file():
            return ImageFont.truetype(str(path), size)
    return ImageFont.load_default(size=size)

TITLE = font(44, True)
HERO = font(88, True)
LABEL = font(19, True)
BODY = font(25)
SMALL = font(15)
RESAMPLE = Image.Resampling.LANCZOS
SCENES = [
    ("chords", "Chord Anchor", "Generate a progression", "The chord source for the other MIDI players", (190, 129, 255), 3, (.64, .66)),
    ("link", "Live Link", "Follow Chord Anchor automatically", "Generate variations inside the editable MIDI roll", (58, 218, 203), 3, (.63, .63)),
    ("melody", "Hookline", "Generate a new melodic phrase", "Switch between 4- and 8-bar loops", (86, 173, 252), 3, (.61, .62)),
    ("arp", "Arp Relay", "Turn the progression into an arp", "Audition a new pattern against the shared harmony", (95, 230, 206), 3, (.60, .57)),
    ("bass", "UnderTone", "Generate bass and 808 phrases", "Change phrasing while following the progression", (248, 114, 117), 3, (.61, .57)),
    ("beat", "Beat Shift", "Generate a kit-backed beat", "Automatic kit selection checks the actual drum samples", (255, 183, 83), 3, (.62, .59)),
    ("hats", "HatRoll in Beat Shift", "Flip the hat rhythm", "Trap Mix varies fills, gaps, accents and pitch", (98, 206, 251), 2, (.59, .63)),
    ("chop", "Chop Deck", "Chop a sample and open Loop Flip", "See the waveform on each chop and assign its own effect", (158, 232, 105), 3, (.63, .60)),
    ("forge", "FORGE", "Generate a new synth patch", "Change the oscillators, envelope, LFOs and granular mix", (255, 139, 63), 2, (.68, .42)),
    ("layers", "FORGE Sound Layers", "Build a sound from six layers", "Shape and morph wavetable frames", (244, 127, 222), 2, (.58, .57)),
    ("starters", "FORGE Beat Starters", "Generate a MIDI variation", "Edit, transpose, or switch between 4 and 8 bars", (255, 153, 78), 2, (.60, .60)),
    ("fx", "StompLink", "Open the Vocals tab", "Load vocal chains and shape compression, de-ess and gate", (170, 138, 255), 3, (.51, .46)),
]
SCENE_SECONDS = 6.75
INTRO_SECONDS = 5
END_SECONDS = 5
duration = INTRO_SECONDS + SCENE_SECONDS * len(SCENES) + END_SECONDS

def glow(color):
    grid = Image.new("RGB", (80, 45))
    px = grid.load()
    for y in range(45):
        for x in range(80):
            q = max(0.0, 1-math.hypot((x-64)/46, (y-13)/38)) ** 2 * .16
            px[x, y] = tuple(int(a+(b-a)*q) for a, b in zip(INK,color))
    return grid.resize((W,H), Image.Resampling.BICUBIC)

def get_image(key, index):
    with Image.open(CAPTURES / f"{key}-{index}.png") as src:
        src.load()
        return src.convert("RGB")

def crop_for_focus(src, at, focus):
    fraction = .999 - .20 * (.5-.5*math.cos(math.pi*max(0, min(1, (at-2.0)/2.8))))
    ww, hh = src.size
    cw, ch = max(1, round(ww*fraction)), max(1, round(hh*fraction))
    point_x, point_y = focus
    x = round(max(0, min(ww-cw, point_x*ww-cw/2)))
    y = round(max(0, min(hh-ch, point_y*hh-ch/2)))
    return src.crop((x,y,x+cw,y+ch))

def intro(frame, closing):
    color = (255, 161, 75)
    pic = glow(color)
    draw = ImageDraw.Draw(pic)
    t = frame/FPS
    x = 110 + round(17*math.exp(-6*t))
    draw.rectangle((x, 158, x+56, 162), fill=color)
    draw.text((x, 184), "HITMAKER", font=LABEL, fill=color)
    draw.text((x, 232), "Plugin Suite 1.0", font=HERO, fill=CREAM)
    caption = "Write it. Shape it. Play it." if closing else "New features across nine plugins"
    draw.text((x, 348), caption, font=BODY, fill=FADED)
    draw.text((x, 442), "FORGE  /  LIVE LINK  /  HOOKLINE  /  CHORD ANCHOR  /  ARP RELAY", font=SMALL, fill=FADED)
    draw.text((x, 472), "UNDERTONE  /  BEAT SHIFT  /  CHOP DECK  /  STOMPLINK", font=SMALL, fill=FADED)
    if closing:
        draw.text((x, 542), "Windows and macOS  •  DAW plug-ins and standalone apps", font=BODY, fill=CREAM)
    return pic

def scene_frame(scene, images, background, index, frame):
    key,title,action,detail,color,takes,focus=scene
    at=frame/FPS
    pic=background.copy()
    draw=ImageDraw.Draw(pic)
    draw.text((43, 27), title, font=TITLE, fill=CREAM)
    draw.text((1219, 52), f"{index+1:02d} / {len(SCENES):02d}", font=SMALL, fill=color, anchor="ra")
    cut=min(takes-1, int(at/(SCENE_SECONDS/takes)))
    src=crop_for_focus(images[cut], at, focus)
    view=ImageOps.contain(src, (1184,501), RESAMPLE)
    x=(W-view.width)//2
    y=91+(501-view.height)//2
    draw.rounded_rectangle((x-3,y-3,x+view.width+2,y+view.height+2), radius=6, fill=color)
    pic.paste(view,(x,y))
    draw.text((48, 614), action, font=BODY, fill=CREAM)
    draw.text((48, 649), detail, font=LABEL, fill=FADED)
    draw.rectangle((48,690,1232,693), fill=(47,51,58))
    draw.rectangle((48,690,48+round(1184*((index+at/SCENE_SECONDS)/len(SCENES))),693), fill=color)
    return pic

def main():
    ffmpeg=get_ffmpeg_exe()
    command=[ffmpeg,"-hide_banner","-loglevel","error","-y","-f","rawvideo","-pix_fmt","rgb24",
             "-video_size",f"{W}x{H}","-framerate",str(FPS),"-i","-","-an",
             "-c:v","libx264","-preset","fast","-crf","19","-pix_fmt","yuv420p","-movflags","+faststart",str(OUT)]
    with subprocess.Popen(command,stdin=subprocess.PIPE) as proc:
        try:
            for frame in range(INTRO_SECONDS*FPS):
                proc.stdin.write(intro(frame,False).tobytes())
            for i, scene in enumerate(SCENES):
                print("Rendering",scene[1],flush=True)
                images=[get_image(scene[0],n) for n in range(scene[5])]
                bg=glow(scene[4])
                for frame in range(round(SCENE_SECONDS*FPS)):
                    proc.stdin.write(scene_frame(scene,images,bg,i,frame).tobytes())
            for frame in range(END_SECONDS*FPS):
                proc.stdin.write(intro(frame,True).tobytes())
        finally:
            proc.stdin.close()
        if proc.wait():
            raise SystemExit("FFmpeg encoding failed")
    subprocess.run([ffmpeg,"-hide_banner","-v","error","-xerror","-i",str(OUT),"-f","null","-"],check=True)
    print(f"Decoded the complete {duration:g}-second promo: {OUT}",flush=True)

if __name__=="__main__":
    main()
