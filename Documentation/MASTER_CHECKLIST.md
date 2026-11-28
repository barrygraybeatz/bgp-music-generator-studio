# Master release checklist

| Milestone | Current implementation | Remaining release gates |
|---|---|---|
| 1. Core, GUI, themes | JUCE desktop instrument, procedural synth and playback, existing matte desktop design | Approved image, complete layout, synthesis, theme engine and production QA |
| 2. Generation and editor | Basic chords/melody/hybrid and roll editing, MIDI export | Full generator controls, Flex, full piano roll, MIDI import |
| 3. Drums, bass and percussion | Procedural percussion and bass, 200-kit WAV pack, kit browser/decoder, 16 audition pads, basic external sample import | Full sampler, sequencer, per-pad processing, generator controls, factory installers |
| 4. Type Beat and arrangement | 40 basic profiles and six generated roles | 400 profiles, deeper genre/patch behavior, full arrangement controls |
| 5. DSP, mixer, storage | Gain/pan/mute/solo, automatable master volume, project and kit references, stereo mix render, movable library root | All 27 effects, stems, metering, multi-out, portable projects and complete library tools |
| 6. Appearance | Existing dark theme, separate Library and Drum Machine views | Remaining workspaces and complete Settings theme tools |
| 7. Windows | Host sync, MIDI drag control, Windows CI with installer and pluginval checks | Run native CI, sign the installer, and verify FL Studio |
| 8. Android | Portable C++ core | Android app, workflow, SDK/NDK runner, signing, ARM64 G Cloud device |
| 9. macOS | Universal workflow and unsigned pkg recipe | Run native builds, sign and notarize, validate AU/VST3 and standalone |
| 10. VST2 and AAX | Build options remain disabled | Authorized SDKs, applicable signing/Pro Tools validation |
| 11. Final package | Linux development archives and independent one-shot archive | Installers on all supported platforms, final library content and complete release QA |

The GUI attachment directory contained no approved reference image. The project conversation retains the full original master-specification wording.
