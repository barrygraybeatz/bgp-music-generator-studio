# HITMAKER MUSIC SUITE 1.0

The current HITMAKR development update adds revoiced FORGE presets and offline sound prompts, rule-based genre generation, 32-pad Chop Deck slicing and DSP stem isolation, and offline six-module FX chains in Tone Vault. [Feature guide](Documentation/Feature-Update.md) · [Windows and macOS build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/pull/14/checks).


The full-window editors keep the familiar HITMAKER controls and add engraved glass Generate bells, graphite panels, and a distinct accent color for each plugin.

HITMAKER includes **FORGE**, **Live Link**, **Hookline**, **Chord Anchor**, **Arp Relay**, **UnderTone**, **Beat Shift**, **Chop Deck**, and **StompLink**. **HatRoll** is the hi-hat editor in Beat Shift.

[See the published 1.0 plugin windows](Documentation/Full-Plugin-Gallery.md) · [Read the installation and feature guide](Documentation/QA-START-HERE.txt) · [Read the FORGE guide](Documentation/HITMAKER-Synth-Guide.md)

![The HITMAKER FORGE, Live Link, Hookline and Chord Anchor editors](Documentation/images/workstation/HITMAKER-Renamed-Plugins-1.jpg)

The linked workflow uses Chord Anchor as the automatic chord leader, with Hookline, Arp Relay, UnderTone and Live Link following it. FORGE has a dedicated Song Starters editor. Chop Deck adds Loop Flip and per-slice effects. StompLink adds swappable pedals and Loop Tools.


[Watch the silent HITMAKER suite promo](https://raw.githubusercontent.com/barrygraybeatz/bgp-music-generator-studio/main/media/HITMAKER-Live-Promo-Impact-Silent.mp4)


## Development updates

- **FORGE** — FORGE opens on Synth with Beat Starters inactive. The on-screen keyboard shows incoming notes and has octave buttons. Skin Maker offers six layouts, custom background pictures, and Apply. Beat Starters supports 4- and 8-bar phrases, transposition, MIDI drop, and variations that stay on the grid. FORGE also includes six sound layers, a four-frame wavetable editor, and Sound Prompt.
- **MIDI generators** — Generate or import a progression in Chord Anchor, then open Hookline, Arp Relay, UnderTone, or Live Link to follow it automatically. Generate tighter rhythms on the grid. Drag velocity bars and resize notes with the mouse. Right-click a piano roll to transpose notes, set a bar’s key or scale, lock bars, or regenerate only selected bars.
- **Beat Shift and HatRoll** — Switch between Drums and Hi Hat Maker in Beat Shift. Expand a kit folder and click a named kit to load its sounds. HatRoll shares the active kit sounds and adds octave and spacing controls for hat, cymbal, and tom lanes. Generate varies snares, claps, hats, and fills, including occasional triplets. R&B and reggaeton keep their sound palettes while adding change-ups. Local prompts such as “drill at 140 BPM” need no key. Research Online needs a configured OpenAI connection and is still awaiting live verification.
- **Chop Deck** — Chop Deck starts empty. Load or drop a WAV, AIFF, MP3, FLAC, or OGG to chop and preview. Use Audio Variation to change the playback order, then export WAV. Controller notes can trigger pads. Loop Flip shows each chop’s waveform and has separate effects that start off.
- **StompLink** — Choose a color in StompLink and click Apply to see it immediately. The Vocals tab includes nine editable vocal chains, with compression, de-essing, gate, low cut, and swappable pedals.
- **Suite colors** — Choose Colors and click Apply. In FORGE, use Skin Maker.

The current development installers are undergoing verification. The verified download below is the earlier 1.0 release. [Current build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/pull/14/checks)

## Download the latest verified HITMAKR 1.0 build

Sign in to GitHub to download these build artifacts. If the download contains a second ZIP, extract that ZIP before opening the installer.

- [All-in-One installer for Windows and macOS](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/50675069752/artifacts/17386109411)
- [Windows installer package](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/50675069752/artifacts/17386179046)
- [macOS installer package](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/50675069752/artifacts/17386517113)

## Update plugins only

[Windows plugins-only ZIP](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/50675069752/artifacts/17386900450) · [macOS plugins-only ZIP](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/50675069752/artifacts/17386367227)

Close your DAW and any HITMAKER standalone apps. Extract the ZIP, then copy the nine bundles in `SuiteVST3` over the matching HITMAKER bundles in `C:\Program Files\Common Files\VST3`. Reopen your DAW and rescan VST3. This ZIP contains plugin binaries only. Your installed sounds, presets, MIDI, and standalone apps remain in place.

The macOS plugins-only update will include VST3 and Audio Unit bundles. macOS verification is in progress. [Desktop build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/pull/14)

## Earlier 1.0 release archive

### Windows and macOS

[Download HITMAKER for Windows and macOS](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-complete-6e69f6c/HITMAKER-Plugin-Suite-1.0.zip) · [Release and SHA-256](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/tag/hitmaker-complete-6e69f6c)

The bundle contains unsigned Windows x64 and macOS universal installers, VST3, macOS Audio Unit, factory sounds, presets, and MIDI. Standalone apps are selected by default and can be unchecked during setup. Windows Setup lets you choose the content drive and folder. On macOS, content installs automatically and can be copied or relocated in **Synthesizer → Content Location**.

- **Sounds** holds the factory drum kits, recordings, and 2,434 Sampler WAVs.
- **Presets** holds the factory synthesis bank.
- **MIDIs** holds Beat Starters and uploaded MIDI references.
- **User** holds saved presets and MIDI exports.

[Watch the previous-layout Synthesizer walkthrough](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-complete-6e69f6c/HITMAKER-Synthesizer-Guide.mp4) · [Read the Synthesizer guide](Documentation/HITMAKER-Synth-Guide.md) · [See all plugin editors](Documentation/Plugin-Gallery.md)

[Download the standalone factory library](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-complete-6e69f6c/BGP_Factory_Sound_Library_v1.0.zip) · [Download the standalone Beat Starters MIDI archive](https://hitmaker-sound-previews.singlekey7.chatgpt.site/HITMAKER-Beat-Starters.zip)

## One-Key Chords and source waveforms

Choose **C Major** or **C Minor** in the Synthesizer. Play one key to trigger an in-scale chord. Use **Learn Chord** and **Lock Chord** to play your own voicing. Choose **Block**, **Strum**, or **Arp**. The preset browser shows the source waveform for the selected sound.

## FX Generator

The Pedalboard uses slim, near-black 3D enclosures with tinted liquid-chrome faces. Choose a factory preset on the left, swap pedals in the center, or use **Generate Unique Effect** to create a new chain setting. [See the FX Generator screenshot](Documentation/images/suite/fx.jpg).

## MIDI suggestions from a sample

Drop a WAV, AIFF, or MIDI file into MIDI Generator. Review the estimated Major or Minor key and BPM, and adjust the key, scale, or Sample BPM as needed. Choose **Melody**, **Bassline**, **Chords**, or **Arpeggio** under **Sample Output**, then click **Generate from sample**. The suggestions follow accents in the source rhythm. Create chords before bass to keep the bass on the suggested chord roots. Use **Drag MIDI** to move the suggestion into your DAW. [See the MIDI Generator with an analyzed sample](Documentation/images/suite/midi-sample-suggestions.jpg).

## Chop Deck sampling

The current development branch adds 32 MIDI pads, zero-crossing edits, micro-fades, choke and polyphonic playback, and four-bar genre flips. Use **Isolate 4 Stems** for Vocals, Drums, Bass and Other. Use **Export Active Stems** for stereo WAVs and **Export Chop MIDI** for the flip's pad triggers. [Chop Deck workflow](Documentation/Feature-Update.md#chop-deck-loop-flip-and-beat-head).

## Standalone MIDI controllers

Enable your device under **Options → Audio/MIDI Settings → Active MIDI Inputs**. Then choose a preset in **Controller Profiles** for Komplete Kontrol, Maschine, MPC, MPD/MPK, Launchpad/Launchkey, or Push. For chromatic pad profiles, **Learn first pad** maps a custom pad bank. **MIDI IN** shows the incoming note or CC and channel.

## Beat Shift and HatRoll

Switch between Drums and Hi Hat Maker in Beat Shift. Expand a kit folder and click a named kit to load its sounds. HatRoll shares the active kit sounds and adds octave and spacing controls for hat, cymbal, and tom lanes. Generate varies snares, claps, hats, and fills, including occasional triplets. R&B and reggaeton keep their sound palettes while adding change-ups. Local prompts such as “drill at 140 BPM” need no key. Research Online needs a configured OpenAI connection and is still awaiting live verification.

## Drum and synth menus

The drum browser groups Deep House and Tech House under House, Jungle under Drum & Bass, Salsa and Bachata under Latin, and Metal and Punk under Rock / Metal. Reggaeton keeps its own entry. Folk, Classical, and Cinematic are available outside the main drum browser. Drum swing uses timing offsets within the grid, and Bachata plays its hand percussion in drum-only mode. The synth preset browser groups the existing banks under Keys & Pianos, Bass & 808s, Acoustic Instruments, Synth & Motion, Specialty Banks, and Factory Preset Banks.

## One-key riffs and Beat Starters

Choose **One-key riff bank** in the Synthesizer. Each of the 40 genre banks has 15 riffs. Riffs 5 and 8 swing, riffs 10 and 13 strum, and riff 15 combines both. Play or hold a key to trigger a phrase, and release and retrigger to advance through the bank. Triggering a different key transposes the notes while retaining the tempo and timing.

Choose a riff number and **Edit Riff** to open the piano roll, or drag in a MIDI file. Imported pitched MIDI can contain chords and supports up to 16 bars. The synth follows the host BPM when available. Standalone playback uses the phrase BPM.

Choose **Beat Starters** for 20 Melody + Bass pairs. **Edit Starter** opens the piano roll. The shared installer supplies the additional MIDI library. Browse the Major, Minor, or Trap folders from the Beat Starters menu. Custom riffs and starters are saved separately with the project.

## Arp and Create Sound

The Arp Generator offers five note orders, six rates, and Straight, Syncopated, and Stutter rhythms. Regenerate changes the phrase in its current key and scale.

In Synthesizer, **Sound Prompt** accepts instrument descriptions such as `hip hop flute`. When the recorded factory library is installed, the prompt uses the recorded flute. In **Designer**, **Regen Sound** varies oscillator shapes, mix, tuning, envelope, filter, and LFO controls.

## Separate sound library update

[Download the sound-type inventory](https://hitmaker-sound-previews.singlekey7.chatgpt.site/sound-list.csv). It lists 9,560 preset, sample, and drum-pad entries by sound type.

[Browse the HITMAKER sound and drum kit catalog](https://hitmaker-zanderjaz-drum-kits.singlekey7.chatgpt.site/catalog.html). See instrument categories, all 211 factory kit names, 26 additional Hip-Hop kits, and 110 optional Zanderjaz source kits. The catalog includes a downloadable CSV.

[Download the categorized Factory Instrument Sounds](https://hitmaker-instrument-sounds.singlekey7.chatgpt.site). It includes 2,434 rendered WAVs organized by instrument for HITMAKER Sampler.

[Browse 110 Zanderjaz kits by genre](https://hitmaker-zanderjaz-drum-kits.singlekey7.chatgpt.site). Download the original ZIPs from Zanderjaz and use their WAV files in the Drum Machine or Sampler. Check the source usage terms before using the sounds in a release.

[Download the updated HITMAKER sound library](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-sounds-aeb5beb/HITMAKER-Sound-Library.zip) to get the 207-kit drum archive, the 1,600-preset synth bank, six extra presets, and recorded trumpet source WAVs. [Installation instructions and checksums](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/tag/hitmaker-sounds-aeb5beb).


## Install and get started

1. Extract the complete bundle and then extract the desktop ZIP for your operating system.
2. On **Windows 10 or 11**, run the Windows Setup EXE. In FL Studio, select **Options → Manage plugins → Find installed plugins**.
3. On **macOS**, run the Mac Installer PKG. Rescan VST3 in your DAW or Audio Units in Logic Pro.
4. To choose or copy the factory library to another folder after installing, use **Synthesizer → Content Location**.
5. For DAW-free use, open any of the installed standalone apps and select an audio device. For Pedalboard, select an input and output, then unmute the input when your monitoring setup is ready.

[Full installation and quick-start guide](Documentation/QA-START-HERE.txt) · [Download the PDF guide](Documentation/HITMAKER-Instruction-Sheet.pdf) · [Watch the silent workflow guide](media/HITMAKER-Genre-Workflow-Guide.mp4)

### Genre sounds and reference workflow

[Factory library installation instructions](Documentation/Recorded-Drum-Libraries.md)

Choose from 211 kits in the current factory library, with 16 sounds per kit. Bassline 808 and Synthesizer share 80 genre-specific low-end presets. In MIDI Generator, drop a WAV, AIFF or MIDI reference at the bottom to generate a melody, bassline, drum pattern or percussion part. The bottom **Drag MIDI** and **Drag Audio** bars export the available formats for each workspace.

## Sound banks

[Try the sourced drum audition kits and see the genre references](Documentation/Sound-Sourcing.md).


- [Factory Drum Kits](Documentation/Drum-Kits.md) lists 211 factory kits by genre. Both suite installers carry the factory sounds.
- [Synth Preset Banks](Documentation/Synth-Presets.md) lists 225 built-in presets across 16 banks. Open the Synthesizer preset browser to use them.

## Beatmaker Essentials

Six new synth presets cover soulful electric keys, soft pads, bells, plucks and sub bass. Updated factory kits for Hip-Hop, Trap, Boom Bap, Drill, R&B and Neo Soul use shorter kick punch, sharper snare transients and 808s with a clean sustained tail. · [Browse drum kits](Documentation/Drum-Kits.md)

## Tape and Grain synth presets

Open HITMAKER Synthesizer and search for **Tape and Grain**. The bank contains eight original sounds, including Dust Felt Keys, Oxide Chord Pad, Violet Cassette, Silver Grain Keys, and Half-Speed Haze. Play a sustained chord and release it to hear the pitched, grain-like repeats. Each patch uses its own pitch drift, wear, saturation, and echo settings.

## Chord strumming

Choose **Strum Low to High** or **Strum High to Low**, set the spacing in milliseconds, then generate chords. Note timing is carried through to MIDI export. In Synthesizer, the same control spreads simultaneous incoming MIDI notes. The Synthesizer is polyphonic. Choose **Strum Off** to play chords and overlapping notes together from your DAW or MIDI keyboard. Each held pitch has its own envelope and release.

## Dedicated MIDI generators

The updated source adds four independent DAW plugins with their own entries and project state. They send MIDI to a routed instrument such as HITMAKER Synthesizer, and support MIDI export. The verified Windows and macOS installers are linked above.

| Plugin | What it generates |
|---|---|

Chords and Arp already have separate entries. The original MIDI Generator remains available for existing projects.

## Meet the suite

| Plugin | What it does |
|---|---|
| [MIDI Generator](Documentation/images/suite/midi.jpg) | Generates editable melodies and patterns. Route its MIDI output to an instrument to hear it. |
| [Melody Generator](Documentation/images/suite/melody-mode-melody.jpg) | Separate MIDI plugin for generating melodies in the selected key and scale, editing notes, and exporting MIDI. |
| [Chords](Documentation/images/suite/chords-current.jpg) | Generates chord progressions and sends MIDI. Share chords with Arp and Bassline 808. |
| [Arp](Documentation/images/suite/arp.jpg) | Generates arpeggios from existing chords or from scratch, with built-in sound. |
| [Bassline 808](Documentation/images/suite/bass.jpg) | Separate Bassline and [808](Documentation/images/suite/808.jpg) tabs, shared genre presets, and automatic Drill slides. |
| [Drum Machine](Documentation/images/suite/drums.jpg) | Plays 16 pads, imports samples, and generates drum grooves and triplet hi-hats. |
| [Sampler](Documentation/images/suite/sampler.jpg) | Auto-chops mono or stereo WAV or AIFF into playable slices on up to 32 pads (two banks of 16), with key/BPM detection, Randomize, per-pad pitch/level, Tape and Lo-Fi, and drag-out. |
| [Synthesizer](Documentation/images/suite/synth-current.jpg) | Plays built-in patches and creates new timbres with the synth controls and Sound Prompt. |
| [Pedalboard](Documentation/images/suite/fx.jpg) | Processes external audio and creates effect chains with per-effect wet/dry and strength. |

## Plugin screenshots

[Open the current gallery for all nine plugins](Documentation/Plugin-Gallery.md).

### Melody Generator

Open the separate Melody Generator plugin and click **Generate Melody**. The editor picks one of four accent palettes when it opens.

[![HITMAKER Melody Generator plugin with its piano roll](Documentation/images/suite/melody-mode-melody.jpg)](Documentation/images/suite/melody-mode-melody.jpg)

[![All 9 HITMAKER plugins](Documentation/images/suite/suite-overview-9.jpg)](Documentation/Plugin-Gallery.md)

[Open the full-size screenshot gallery](Documentation/Plugin-Gallery.md)

### Generate and link

In the current source, **Generate** picks a different key and scale for new melodic material when the respective **Lock Key** and **Lock Scale** controls are off. Turn on the locks to keep your selections. **Variation** keeps the current key and scale and reworks existing selected MIDI parts, retaining their timing and, for in-scale chords, their pitch classes. The Arp and hi-hat makers use their own variation workflows. **Regen MIDI** keeps the current key and scale. Repeating a sound prompt produces a new timbre variation for the requested instruments.

To share BPM, key, scale and chords, choose the same **Link** letter in both plugins. Click **Send context** on the source and **Receive context** on the destination. For live MIDI in FL Studio, use the same MIDI output port on the generator and MIDI input port on the Synthesizer.

[Watch the suite walkthrough](media/HITMAKER-Suite-Black-Gold-Dust-Reel.mp4) · [See the Generate button animation](media/HITMAKER-Generate-Button-Impact.jpg)

## Synthesizer pitch motion

Open **Synthesizer → Designer** and turn on **Portamento**. Play a note, then play another pitch to hear it glide from the previous note. Each note draws its own stepped random values during the glide at the **S&H Rate**. **Attack**, **Sustain**, and **Release** shape that modulation. After the glide, a second envelope sweeps toward a new random target for that note and returns to its played pitch. **S&H Range** sets the random pitch depth during the glide from 0 to 100 cents. At 100 cents, each note can shift up or down by one semitone around its glide. **Env Range** separately sets the second envelope’s depth in semitones. New notes use the current settings.

## FX Generator presets

Open the HITMAKER Pedalboard plugin. **Generate Unique Effect** creates a new chain. Choose **Save Preset** to name it and save a reusable `.hmfx` file, then **Load Preset** to recall its pedal order, levels and settings. The **Factory presets** menu offers 30 named chains, and **Random Factory** selects one for you.

## Standalone apps and desktop shortcuts

The installer offers standalone apps for all nine suite plugins as an optional selection. On Windows, launch them from the desktop or Start menu. On macOS, use Applications or the desktop shortcuts created for the signed-in user when the Desktop folder is available. Standalone MIDI generators can audition their patterns through built-in sounds and export MIDI.

In **Synthesizer**, choose a preset bank in the left browser, search within it, and use **Preview Preset** to hear the current sound without a MIDI controller. Switch to **Designer** or **FX Rack** to edit it.

### Factory Synthesis preset bank

<a id="factory-synthesis-expansion"></a>

[Download the 1,600-patch Factory Synthesis bank](https://raw.githubusercontent.com/barrygraybeatz/bgp-music-generator-studio/main/assets/synth/HITMAKER-Factory-Synthesis.json). The shared content installer copies the bank into **Presets**. To import the JSON separately, use **Synthesizer → Install Bank**. Choose a factory preset category in the left browser and use **Preview Preset** to audition sounds. Search terms include **Stab** and **String/Orchestra**.

The bank contains original three-oscillator patches. Keys, brass and plucked instrument tones are synthesized. The motion bank uses per-note LFOs, and HITMAKER's separate Arp generator produces arpeggiated MIDI. This patch bank is separate from the sampled instrument library.

The factory preset bank includes **Brass, Bells, Bass, 808, Winds, Synth, Piano, Keys, Strings, Leads, Chords, and Choir**, with 100 patches per bank. The Chords bank contains sounds voiced for playing chords. Piano, Strings, and Choir patches use synthesis.

**Poly Randomizer** in Synthesizer Designer sets how much newly played notes vary independently. With Designer or the Factory Synthesis preset bank, it varies oscillator blend, brightness, envelope timing, and modulation. It also adds subtle level and fine-tuning variations. Use **Regenerate Sound** to create an editable new voicing from a Designer or factory patch. The factory bank uses the same voicing randomizer with fixed preset seeds, so the downloaded presets load repeatably.

**Hybrid, Flex, and Type Beat** are modes inside the Melody Generator plugin and its standalone app. Choose a mode at the top of Melody Generator. The default is Generate Melody.
