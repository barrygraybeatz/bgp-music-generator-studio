# HITMAKER FORGE

## Factory preset refresh

Close matches were revoiced across the built-in instruments and installed synthesis, Spectrum, and Juno-style presets. Offline Sound Prompt combines instrument types and modifiers. Try “airy flute,” “warm lo-fi electric piano,” or “gritty 808.”

## Select effects for Generate

FORGE opens with its effect switches off in a fresh instance. Turn on any combination of Distortion, Chorus, Phaser, Flanger, Delay, Reverb, EQ, Compressor, Granular, and Atmosphere. Generate designs a fresh instrument sound and varies the settings of effects that are on. Use **All FX** to enable the full set and use it again to turn the set off. The FX Rack still provides amount, mix, and order controls. The **Library** browser opens your folder of one-shots.

[See the suite update guide](Feature-Update.md).


## Latest Windows test build

FORGE opens on Synth with Beat Starters inactive. The on-screen keyboard shows incoming notes and has octave buttons. Skin Maker offers six layouts, custom background pictures, and Apply. Beat Starters supports 4- and 8-bar phrases, transposition, MIDI drop, and variations that stay on the grid. FORGE also includes six sound layers, a four-frame wavetable editor, and Sound Prompt.

In Beat Starters, choose **Generate MIDI** to create a grid-aligned variation. Right-click the piano-roll header to select or lock bars. Choose **Skin Maker → Apply** to preview a layout or background. Use **Save Skin** to recall it later.

This older Windows test build is retained for existing installations. The 1.0 bundle is the earlier release. [Build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/49453457213)

## FORGE Spectrum and Juno-style presets

The combined bank contains 1,600 factory patches and 54 Spectrum and Juno-style patches. The main **FORGE Spectrum** bank has 19 contrasting sounds, and **FORGE Juno-style** has six. The **Alternates** categories hold the other variations. [Hear the curated banks](https://hitmaker-forge-smart-presets.singlekey7.chatgpt.site/#spectrum-audition)

In FORGE, choose **Content Location → Install a synth preset bank**, or **Install Bank**, and import the combined JSON. Back up any custom imported bank before replacing it. [Download the combined preset bank](https://raw.githubusercontent.com/barrygraybeatz/bgp-music-generator-studio/c860f08400241bb4b5954b95ebb934c08e519b41/assets/synth/HITMAKER-FORGE-Spectrum-and-Factory.json)

## Earlier desktop layout

Open **Synth** to browse presets, shape oscillators and modulation, use Smart Presets, or open Granular or Sound Prompt. Press the orange Generate bell to create a patch and use **Save New Unique Preset** to save it.

Open **MIDI / Song Starters** to search the starter bank. Select a phrase and press Play, or hold a keyboard note for one-key triggering. The piano roll exposes Draw, Select, Erase, Snap and Quantize. Use **Import MIDI** for your own phrase, or hold and drag **Drag MIDI** into your DAW. The editable pattern keeps its tempo when triggered from another pitch.

![FORGE MIDI / Song Starters](images/workstation/HITMAKER-FORGE-MIDI-Song-Starters.jpg)

[See all plugin windows](Full-Plugin-Gallery.md) · [Installation and feature guide](QA-START-HERE.txt)

## Detailed synthesis controls


## Start here

1. Run the Windows or macOS suite installer. In your DAW, rescan plugins and open **HITMAKER FORGE** on an instrument track. You can also open the standalone Synthesizer.
2. In Synthesizer, click **Install Content** and choose a writable folder or an external drive. The suite remembers the folder. In Studio or Drum Machine, **Library → Locate / Change** reconnects the suite to an existing **HITMAKER Content** folder.
3. Browse categories or type a sound name in the left sidebar. Select a preset and click **Preview Preset**, or play your keyboard.

| Folder | Contents |
| --- | --- |
| **Sounds** | Factory drum kits, recorded instrument samples, and the 2,434-WAV Instrument Library for Sampler |
| **Presets** | Factory Synthesis bank |
| **MIDIs** | Beat Starters and uploaded MIDI references |
| **User** | **Presets** for your saved synth and FX patches, and **MIDIs** for your exported patterns |

## Browse and create sounds

- The **Sampled** badge identifies a preset with recorded instrument zones loaded from **Sounds**. The **Synth** badge identifies a preset played by the synth engine. The Factory Synthesis expansion patches use the synth engine. The waveform panel shows the selected sample or the synthesized signal before effects.
- **Sound Prompt** builds a playable sound from the instruments and qualities you enter. Try “hip-hop flute” or “warm electric piano.” Play the result from your MIDI keyboard or preview it in the plugin.
- **Regenerate Sound** changes the current sound. **Synth Designer** lets you build a patch with three oscillators, modulation and an amplitude envelope. Choose among analog waveforms, FM and wavetable sources. Enable the custom patch to hear the designer settings.
- **Poly Random** sets how much variation the synth applies independently to each voice. **Portamento** controls pitch glide. The pitch-motion controls set the range and timing of independent per-note modulation, up to 100 cents.
- Open **FX Rack** to shape the patch with effects. **Save New Unique Preset** saves a patch to **User/Presets**, including its chord settings and learned voicing. Use **Load Preset** to recall it.

## Play chords with one key

1. In One-Key Chords, choose **C Major** or **C Minor**. The selected scale stays in C while the chord moves with the key you play. Accidentals outside the scale snap down to the nearest scale note. In C major, pressing C gives C–E–G and pressing D gives D–F–A. In C minor, pressing C gives C–E♭–G and pressing D gives D–F–A♭.
2. Choose **Block** to play all chord notes at once, **Strum** to stagger them upward, or **Arp** to play a repeating sixteenth-note pattern. Hold the trigger key to keep the pattern going. Arp follows the DAW BPM when Host Sync is active.
3. To use your voicing, click **Learn Chord**, play up to eight notes together or one at a time, then click **Lock Chord**. The lowest learned pitch becomes the trigger root, and the other notes move by scale degrees. **Triad** restores the default voicing. **Chords Off** returns to the keyboard or selected riff bank.

## Play and edit riffs and Beat Starters

- With Chords Off, select a riff genre bank and hold one key. Retrigger to cycle variations. Press another key to transpose while keeping the riff tempo. Some takes include swing or strum.
- Pick **Beat Starters** to access the included starter phrases. **Edit Riff** or **Edit Starter** opens the piano roll. Use **Import MIDI** to bring in your own clip. The editor supports phrases up to 16 bars.
- To use the library in **MIDI Generator**, click **Browse or drop audio / MIDI**, choose a file under **MIDIs**, and generate a pattern from the loaded reference. The House and Trap folders contain the standalone reference clips available for this release, including 468 playable House files. Drum Machine also lists the installed House grooves directly in its House MIDI menu. Eight original House uploads contained headers only and are in Incomplete Uploads. You can also drop your own MIDI file here.
- Route the MIDI Generator's MIDI output to Synthesizer in your DAW. Save your generated MIDI from the generator and save sound presets from Synthesizer.

## Check your setup

If preset sources show **Synth** when you expected **Sampled**, verify that the shared library is connected and that its **Sounds/Recorded Instruments** folder exists. Reload the plugin after reconnecting the content location. If your DAW and standalone app have different tempos, check Host Sync and the standalone tempo separately.

SYNTHESIZER FRONT PANEL
The orange Synthesizer puts the three oscillators, cutoff, amp envelope and
all three LFOs on the Designer panel. Each LFO has an independent shape,
rate, depth and destination. Enable the custom patch to hear these changes
on new notes. Saved projects and presets with no LFO shape use Sine.

GENERATE A NEW PATCH
In Designer, click Generate to change all 24 synthesis values from the
previous patch. The new values still use the chosen genre and sound type.
This includes oscillator shapes, blend, detune, cutoff, ADSR, and the shape,
rate, depth and destination of each LFO. Save the result with Save New
Unique Preset. Chord, riff, and performance settings keep their values.

GRANULAR SYNTHESIZER
Open Granular to hear the selected factory preset through the grain engine.
Choose another factory preset or click Use Current Preset to refresh the
source. You can also load a WAV or AIFF. Shape the grains with the layer
controls or click Generate, then play the result from the keyboard.
Designer Generate alternates brighter and mellower patch voicings.

PLUGIN VIEWS
Individual plugins open directly in their full editors. Studio offers
Rack View for the combined workspace and Full Controls for detailed editing.
Designer Generate alternates rounded and harmonically richer oscillator
voicings for the selected sound type.