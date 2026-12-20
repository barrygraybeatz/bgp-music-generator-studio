# HITMAKER quick start

## Current development update

In Chop Deck, click **Isolate 4 Stems**, audition the selected stems, then use **Export Active Stems** for stereo WAVs. **Generate Chop Flip** and **Export Chop MIDI** build and export a four-bar pad pattern. In Tone Vault, open **FX Chain** for offline text prompts and category presets. [Desktop build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/50627140606).

The current development update adds selective FX generation in FORGE, personal libraries, Beat Head in Chop Deck, and new processing tabs and vocal reverb in the FX plugin. [Read the feature guide](Feature-Update.md).


## Update plugins only

Close the DAW and any HITMAKER standalone apps. Download the [verified Windows test build](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/49453457213/artifacts/16839377967) and extract both ZIP layers. Copy the eight bundles in `SuiteVST3` and the separate `HITMAKER Pedalboard.vst3` from the ZIP. Replace the matching HITMAKER bundles in `C:\Program Files\Common Files\VST3`. Reopen the DAW and rescan its VST3 plugins. Leave your existing factory content and user folders in place. You can use this method without running Setup.

When the matching macOS build is verified, its `SuiteVST3` and `SuiteAU` folders can be copied to `/Library/Audio/Plug-Ins/VST3` and `/Library/Audio/Plug-Ins/Components`, respectively. [Desktop build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/49453457213)

- **FORGE** — FORGE opens on Synth with Beat Starters inactive. The on-screen keyboard shows incoming notes and has octave buttons. Skin Maker offers six layouts, custom background pictures, and Apply. Beat Starters supports 4- and 8-bar phrases, transposition, MIDI drop, and variations that stay on the grid. FORGE also includes six sound layers, a four-frame wavetable editor, and Sound Prompt.
- **MIDI generators** — Generate or import a progression in Chord Anchor, then open Hookline, Arp Relay, UnderTone, or Live Link to follow it automatically. Generate tighter rhythms on the grid. Drag velocity bars and resize notes with the mouse. Right-click a piano roll to transpose notes, set a bar’s key or scale, lock bars, or regenerate only selected bars.
- **Beat Shift and HatRoll** — Switch between Drums and Hi Hat Maker in Beat Shift. Expand a kit folder and click a named kit to load its sounds. HatRoll shares the active kit sounds and adds octave and spacing controls for hat, cymbal, and tom lanes. Generate varies snares, claps, hats, and fills, including occasional triplets. R&B and reggaeton keep their sound palettes while adding change-ups. Local prompts such as “drill at 140 BPM” need no key. Research Online needs a configured OpenAI connection and is still awaiting live verification.
- **Chop Deck** — Chop Deck starts empty. Load or drop a WAV, AIFF, MP3, FLAC, or OGG to chop and preview. Use Audio Variation to change the playback order, then export WAV. Controller notes can trigger pads. Loop Flip shows each chop’s waveform and has separate effects that start off.
- **StompLink** — Choose a color in StompLink and click Apply to see it immediately. The Vocals tab includes nine editable vocal chains, with compression, de-essing, gate, low cut, and swappable pedals.
- **Suite colors** — Choose Colors and click Apply. In FORGE, use Skin Maker.

INSTALL THE SUITE
Open the Windows or macOS ZIP and extract its files before running the installer.

Windows x64: run the Setup EXE. Install the VST3 suite, and select the
optional standalone apps if you want to use HITMAKER outside a DAW.
Choose a content folder during setup and allow the library copy to finish.
Rescan VST3 plugins in your DAW.

macOS Intel or Apple Silicon: run the universal installer PKG. The installer
provides the VST3 and Audio Unit versions. In Customize, choose whether
to install standalone apps. Rescan VST3 in your DAW or Audio Units in Logic.
These test installers are unsigned. On macOS, allow the installer in
System Settings > Privacy & Security if macOS blocks it.

## Shared sounds, presets and MIDI
Open FORGE and use Content Location to choose the installed HITMAKER Content
folder or copy it to another drive. The library uses Sounds, Presets, MIDIs
and User. User/Presets and User/MIDIs hold your own work.
Use Library > Locate to reconnect the content after moving it.
Factory kits, sampled instruments, presets, and MIDI are included.

## Chord auto-link
Open Chord Anchor first. Generate a progression or drop in a chord MIDI.
Open Hookline, Arp Relay, UnderTone or Live Link in the same DAW session.
These plugins follow the chord context automatically. DAW MIDI routing is
separate. Route a MIDI generator's output to an instrument to hear it.

## Plugin workflows
FORGE: Browse presets and inspect the source waveform. Use Generate to
create a patch. Smart Presets changes the sound character, Granular uses
the selected preset as a source, and the Designer exposes oscillators,
filter, envelopes and LFOs. Save new sounds to User Presets.
Open MIDI / Song Starters to search and audition the built-in starters.
Edit notes in the piano roll. Use Import MIDI or Drag MIDI to move a phrase
between FORGE and your DAW. Use One-Key Chords for Block, Strum or Arp,
or select Learn Chord and play your own voicing.

Live Link: Drop in an audio or MIDI reference, review key and tempo, then
generate a melody, chords, an arpeggio or a bassline. Drag MIDI to the DAW.
Hookline: Choose Melody, Hybrid, Flex or Type Beat, then generate and edit.
Chord Anchor: Generate or import the progression you want the suite to follow.
Arp Relay: Set the direction, rate and rhythm, then generate from the chords.
UnderTone: Drop in an audio or MIDI reference and choose Root Notes, Genre
Pattern or Sustained Sub. Audition the 808 and drag MIDI or WAV out.
Beat Shift: Select a genre, generate a groove, and load a kit onto 16 pads.
Drop a WAV or AIFF onto a pad to replace its sound. Open HatRoll to generate
and edit a single pitched hi-hat track, load a one-shot, and drag MIDI or WAV.
Chop Deck: Drop in audio, chop it to pads, or open Loop Flip. Align to tempo,
shuffle or reverse slices, lock slices, and set effects and mix separately.
Keep variations for the current editor session and save or drag out a WAV.
StompLink: Insert on an audio track. Select a preset, toggle pedals or drag
from the tray onto the chain. Loop Tools can load a loop, shuffle up to
eight active pedals, chop, transpose, reverse the tail, and export WAV.

The full plugin gallery is available in Documentation/Full-Plugin-Gallery.md
on GitHub. The release page includes SHA-256 checksums.
