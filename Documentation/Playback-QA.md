# Playback and release QA

## Independent playback

| Workspace | Play |
|---|---|
| Home, Chords, Melody, Hybrid, Bass/808, MIDI / Piano Roll | Generated MIDI instruments, including chords, melody, and bass as present |
| Drum Machine and Drum Gen | Drums only |
| Percussion | Percussion only |
| Synth and Effects | Synth only |
| Full Beat or the Play All button | Combined MIDI, drums, percussion, and synth |

Changing workspaces stops the previous audition and turns off Host Sync. Start playback or explicitly enable Host Sync in the selected workspace. Drum pad and incoming MIDI auditions are triggered directly. MIDI/WAV export follows the selected workspace. For exporting all parts, use Full Beat.

**Regen MIDI** rotates existing MIDI material by one bar through the pattern. It preserves note pitches, lengths, velocities, key, and scale. **Regenerate Sound** cycles the synth through its four timbres without changing the arrangement. Effects has separate Drive and Tone controls for synth and drums. Each bus is bypassed until its own toggle is enabled. Use Audition Drums to compare wet and dry drums directly in Effects. Percussion and MIDI stay dry.

## Before sharing with testers

The automated processor suite checks these routes against expected audio samples. It also checks that a tab switch remains silent until Play, each effects bus is opt-in and leaves unrelated parts dry, and the regeneration actions modify only the intended data. Windows installer verification and pluginval run in desktop CI.

Native DAW testing is still required for the complete workflow. In FL Studio on Windows, verify plug-in scan, resizing, host transport, section audition, editor mouse interactions, MIDI drag into the piano roll, audio hardware output, full project recall and reopening, and file dialogs for sample import and both exports. Repeat the compatible workflow in an AU host on macOS. Check Flex, Type Beat, and Scale & Theory once implemented. Those workspaces are currently disabled. Drive and Tone on the two separate buses are the implemented effects. Other effects named in the master specification remain pending.

The public release remains separate from this QA build.
