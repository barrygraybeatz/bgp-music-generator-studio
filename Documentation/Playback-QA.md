# Playback and release QA

## Latest desktop checks

The latest Windows test build passed installer and plugin checks. The macOS job is queued. The published 1.0 bundle is an earlier build. [Build status](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/49453457213)

Generate tighter rhythms on the grid. Drag velocity bars and resize notes with the mouse. Right-click a piano roll to transpose notes, set a bar’s key or scale, lock bars, or regenerate only selected bars.

The older Studio workflow below is retained for earlier builds.

[Download the illustrated instruction sheet](HITMAKER-Instruction-Sheet.pdf).

## Sounds for testers

The **Sound** menu includes Warm Keys, Dark Keys, Vintage Organ, and Wide Pad. The **Synth** workspace includes 115 starting presets, with ten per category for Pianos, Keys, Strings, Brass, Guitars, Basses, 808s, Woodwinds and Flutes, and Synth Leads. Choose a pad, atmosphere, arpeggio, sequence or Init Sine in the Synth preset menu. Use Generate Synth to put an arpeggio or sequence into the piano roll. Genre Preset selects a starting sound matched to the current genre. Drum Machine also has built-in sounds. Those sounds work immediately without a download.

For the optional 200-kit library, [download the Factory Sound Library ZIP](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Factory_Sound_Library_v1.0.zip). New builds also link to it from **Library → Download Factory Kits**. To install in the plugin, open **Library → Install Factory Sounds**, select the downloaded ZIP, and choose a destination folder. The installer checks all 200 kits and leaves an existing library in place. For manual setup, extract the ZIP, open **Library → Locate / Change**, select the extracted **Factory Sound Library** folder, choose a kit, and click **Load Kit**. Use **Preview Pad** to check the sound.

## Independent playback

| Workspace | Play |
|---|---|
| Home, Chords, Melody, Hybrid, Bass/808, MIDI / Piano Roll | Generated MIDI instruments, including chords, melody, and bass as present |
| Drum Machine and Drum Gen | Drums only |
| Percussion | Percussion only |
| Synth and Effects | Synth only |
| Light Beat or the Play All button | Combined MIDI, drums, percussion, and synth |

Changing workspaces stops the previous audition and turns off Host Sync. Start playback or explicitly enable Host Sync in the selected workspace. Drum pad and incoming MIDI auditions are triggered directly. MIDI/WAV export follows the selected workspace. For exporting all parts, use Light Beat.

**Regen MIDI** rotates existing MIDI material by one bar through the pattern. It preserves note pitches, lengths, velocities, key, and scale. **Regenerate Sound** makes another timbre variation of the selected synth preset without changing the arrangement. Effects has separate Drive and Tone controls for synth and drums. Each bus is bypassed until its own toggle is enabled. Use Audition Drums to compare wet and dry drums directly in Effects. Percussion and MIDI stay dry.

## Light Beat workflow

Open **Light Beat** and select **Generate Full Beat** to make a starting arrangement. **Regen Full Beat** replaces the arrangement with a new generation across all tracks. Use the four **Edit** shortcuts above the arrangement to open the corresponding section of the same project. The section's Play control auditions only that part. **Regen MIDI** rearranges MIDI, **Regen Drums** and **Regen Percussion** replace their own parts, and **Generate Synth** replaces the synth notes. Each part has its own piano roll. When another part already exists, generation in a section keeps the arrangement's existing bar count and tempo. Return to Light Beat or use **Play All** to hear the revised arrangement.

An arrangement can contain up to 2,048 notes. If a generated part would exceed that limit, it is not applied; shorten the arrangement or remove other parts before trying again. House MIDI grooves can contain up to 32 bars and 4,096 hits; files exceeding those limits are not imported.

## Before sharing with testers

The automated processor suite checks these routes against expected audio samples. It also checks that a tab switch remains silent until Play, each effects bus is opt-in and leaves unrelated parts dry, and the regeneration actions modify only the intended data. Windows installer verification and pluginval run in desktop CI.

Native DAW testing is still required for the complete workflow. In FL Studio on Windows, verify plug-in scan, resizing, host transport, section audition, editor mouse interactions, MIDI drag into the piano roll, audio hardware output, full project recall and reopening, and file dialogs for sample import and both exports. Repeat the compatible workflow in an AU host on macOS. Flex now selects which tracks to replace. Type Beat applies a blend of two style profiles to the chosen genre. Scale & Theory shows scale tones and scale-degree triads, with clickable note audition. These workflows have automated checks. The advanced workspace features in the master specification still need implementation and native host verification. Drive and Tone on the two separate buses are the implemented effects. Other effects named in the master specification remain pending.

The public release remains separate from this QA build.

## Pedalboard

The **Pedalboard** tab opens a full effects view and keeps the Studio source playing. Three stompboxes are shown at a time. Drag a title to another pedal or to a position in the chain strip. Chain slots run left to right. Click a slot or use **Previous 3** and **Next 3** to browse. Five effect presets set the chain order, engagement, amount, and mix. Pedal parameters can be automated and the chain is saved with the project.

**HITMAKER Pedalboard** is also a separate mono/stereo audio insert with its own plugin identifier. Use it on a DAW audio track, instrument return, or mixer bus. The Studio tab processes the live stereo output. Studio's built-in WAV exporter currently omits the pedal chain. Use the DAW's bounce or render for the processed result.

The references for the hardware-style controls and modular signal chain were [Guitar Rig 7 Pro](https://www.native-instruments.com/en/products/komplete/guitar/guitar-rig-7-pro/) and [Blue Cat Axiom](https://www.bluecataudio.com/Products/Product_Axiom/). The reverse, loop, granular, and half-speed pedals use short live buffers. Their timing controls are free-running.
