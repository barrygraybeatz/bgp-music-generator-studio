# HITMAKER Music Suite development update

These features are in the development branch. Use the build status to check Windows and macOS availability before downloading for a session.

## MIDI and drum generation

- **Chord Anchor** maps genre progression templates to the selected root and scale, with inversion-based voice leading, optional extensions, and strum timing.
- **Arp Relay** plays the active chord one note at a time with selectable note order and clock division.
- **Hookline** uses scale motion, chord tones and rests for top-line phrases. **UnderTone** follows chord roots, with kick-aware phrasing, density and glide controls.
- **Beat Shift** uses genre profiles with binary and triplet grids, General MIDI output, velocity accents, swing, hi-hat choke, and four-bar fills. Use Density for off-beat detail and Linear Mode for alternating hits. Load a kit or use procedural drum voices.

## FORGE

The top FX row controls both what you hear and what Generate varies. A fresh instance starts dry. Enable one or more effects, or use **All FX** to switch the whole set on or off. Granular and Atmosphere each have their own switch. Factory preset selection keeps the current FX selection.

Factory preset changes focus on audible differences. Close matches were revoiced in the built-in instrument sounds, the factory synthesis bank, and the Spectrum and Juno-style collection. The offline Text-to-Instrument workflow combines an instrument type with modifiers such as airy, warm, plucky, or gritty.

## Personal Library

Use **Library** and choose your local folder. Search matches file and folder names. Chord Anchor, Hookline and Arp Relay remember their own MIDI folders. Extract the HITMAKER Starter Libraries folder into Documents to browse its Chords, Melody and Arp folders automatically. This pack supplies chord MIDI, including the progressions under From The Bass Loops. Beat Shift loads audio to the selected pad or the Hi-Hat Maker. FORGE loads one-shots. Chop Deck loads samples. Use Preview for audio files and Load to bring the selection into the editor.

## Beat Shift

When the installer includes the Starter Library, fresh Beat Shift instances load Starter Kit from factory content. Its 120 source one-shots are under Sounds/Starter One-Shots and its 473 chord MIDIs are under MIDIs/Starter Library/Chords. You can also extract HITMAKER Starter Libraries into Documents. If you keep the library elsewhere, load the Beat Shift Kits/Starter Kit folder once. Existing projects recall their saved kits.

In Beat Shift, open **Layer Kit** and select a folder of named drum one-shots. Choose one to seven layers, set supporting-layer strength, and optionally keep the current hit as the lead. Select a pad before using its lock option. Generate layered hits to replace unlocked pads with same-type layers. The resulting 24-bit WAV files are saved under Layered Kits, and the menu can open that folder.

## Chop Deck, Loop Flip, and Beat Head

- **Chop Deck** maps up to 32 slices to MIDI notes 36–67. Choose grid, transients, weighted offsets, or manual points. Markers snap near zero crossings and slices fade at both edges. Per-pad pitch, reverse, cutoff, gain, and pan are editable. Mono mode chokes the previous pad over 5 ms. Polyphonic mode lets tails overlap.
- **Generate Chop Flip** builds four-bar Boom Bap/Jazz, Trap/Drill, R&B/Soul, or House patterns. Click **Export Chop MIDI** to save or drag it into a DAW. MIDI carries pad notes and timing. The audio preview also applies genre-specific pitch, reverse, and filter moves.
- **Isolate 4 Stems** analyzes the loaded window in the background and creates separate Vocals, Drums, Bass, and Other WAVs. Solo, mute, or adjust gains before running Transient Slices and Auto Chop again. DSP isolation can leave bleed. Drag **Export Active Stems** or click it to save the selected WAVs.
- **Loop Flip** rearranges a loop and provides individual slice edits.
- **Beat Head** takes the audio before a drop. Set the source BPM and choose one, two, or four bars. Stack Reverse, Chop, Stutter, Pitch Down, Tape Stop, Drum Accents and a reverb, or hit Roll. Drum Accents uses transients in low, mid and high frequency ranges. Press Play to audition and use Drag WAV or Save WAV to export a mono file at the selected bar length and session tempo.

## Tone Vault

Tone Vault puts the violet Generate bell above the right-hand swap drawer. Search presets on the left and follow the signal route above the three square pedals. The footer shows the stereo sample peaks and output level. Use the top tabs for the other processing pages. The Generate bell appears on Pedals, Vocals, and Vintage.


| Tab | Factory presets | Controls |
| --- | ---: | --- |
| Factory Pedals | 30 | Swappable pedal effects |
| Vocals | 26 | Tracking, compression, de-essing, gate, low cut, tone, saturation, air, and vocal reverb |
| Vintage | 20 | Era, wear, wobble, noise, tone and drive |
| Master Mix | 20 | Bus tone, compression, saturation, width and clip |
| EQ | 20 | Editable three-band EQ, Learn, multiband saturation, Silk and Atmosphere |
| Limit/Clip | 20 | Clip characters, low-end protection, sample-peak ceiling, gain reduction and delta |
| Basshead | 20 | Weight, Bite, Punch, Presence, Glue and Clip |

The Vocals reverb offers Room, Plate and Hall, plus Clean, Vintage and Lush colors. Turn up Reverb Mix to hear it. Ducking keeps the tail lower while the vocal is active. Tempo Sync follows the host BPM for pre-delay and decay timing. Every processing tab has a live graph. The EQ tab also has draggable EQ bands.

Open **FX Chain** from the preset browser for the filter, saturation, dynamics, modulation, delay and reverb modules. Each has bypass and dry/wet controls. Choose an FX category and generate a chain, or enter an offline prompt such as “wide stadium vocal.” Delay sync follows host tempo.

## Installer content assembly

Pass the prepared ZIP with `tools/package_content.py --starter-library` when assembling the shared Windows and macOS content payload. Desktop CI can use a build-accessible HTTPS source through the `HITMAKER_STARTER_LIBRARY_URL` repository secret and `HITMAKER_STARTER_LIBRARY_SHA256` repository variable.
