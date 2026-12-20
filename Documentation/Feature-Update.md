# HITMAKER Music Suite development update

These features are in the development branch. Use the build status to check Windows and macOS availability before downloading for a session.

## Cloud MIDI and drums

Generate, Regen MIDI, and Variation work immediately with the built-in generator. With a configured Cloud AI connection, the dedicated MIDI plugins request a new phrase from OpenAI. The prompt includes the selected genre, timing grid, editable bars, scale pitch classes, and available chord context. The plugin checks the response before applying it and preserves locked bars. Load and play existing MIDI without a cloud connection.

Beat Shift's drum sequencer Generate can request a groove, a kit, or both. The model writes the hit timing, pad assignments, and velocity. For a kit, it supplies drum synthesis settings and the plugin renders and saves the WAVs locally. The Hi-Hat Maker and Layer Kit remain separate tools.

Use an existing OPENAI_API_KEY environment setting or right-click Generate to open optional MIDI connection settings. A key entered in the dialog stays in that editor session. Generating sends musical settings and relevant MIDI note information to OpenAI. It does not send audio files.

## FORGE

The top FX row controls both what you hear and what Generate varies. A fresh instance starts dry. Enable one or more effects, or use **All FX** to switch the whole set on or off. Granular and Atmosphere each have their own switch. Factory preset selection keeps the current FX selection.

## Personal Library

Use **Library** and choose your local folder. Search matches file and folder names. Chord Anchor, Hookline and Arp Relay remember their own MIDI folders. Extract the HITMAKER Starter Libraries folder into Documents to browse its Chords, Melody and Arp folders automatically. This pack supplies chord MIDI, including the progressions under From The Bass Loops. Beat Shift loads audio to the selected pad or the Hi-Hat Maker. FORGE loads one-shots. Chop Deck loads samples. Use Preview for audio files and Load to bring the selection into the editor.

## Beat Shift

When the installer includes the Starter Library, fresh Beat Shift instances load Starter Kit from factory content. Its 120 source one-shots are under Sounds/Starter One-Shots and its 473 chord MIDIs are under MIDIs/Starter Library/Chords. You can also extract HITMAKER Starter Libraries into Documents. If you keep the library elsewhere, load the Beat Shift Kits/Starter Kit folder once. Existing projects recall their saved kits.

In Beat Shift, open **Layer Kit** and select a folder of named drum one-shots. Choose one to seven layers, set supporting-layer strength, and optionally keep the current hit as the lead. Select a pad before using its lock option. Generate layered hits to replace unlocked pads with same-type layers. The resulting 24-bit WAV files are saved under Layered Kits, and the menu can open that folder.

## Chop Deck, Loop Flip, and Beat Head

- **Chop Deck** slices audio onto performance pads.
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

## Installer content assembly

Pass the prepared ZIP with `tools/package_content.py --starter-library` when assembling the shared Windows and macOS content payload. Desktop CI can use a build-accessible HTTPS source through the `HITMAKER_STARTER_LIBRARY_URL` repository secret and `HITMAKER_STARTER_LIBRARY_SHA256` repository variable.
