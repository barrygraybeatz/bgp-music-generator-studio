# B-G-P Music Generator Studio development checklist

| Milestone | Implemented in this build | Remaining |
|---|---|---|
| 1. Core | JUCE desktop editor, C++ generator, procedural voices, local playback and external note input | Full instrument collection, modulation and commercial interface |
| 2. MIDI workspaces | Chords, Melody, Hybrid and Full Beat modes, 28 scales and all 12 keys, 4–32 bars, basic editor, bounded undo/redo, type-1 MIDI output | Dedicated workspaces, advanced chord and melody controls, Flex and full piano roll features |
| 3. Drums and bass | Procedural kick, snare, hat and percussion voices, rhythm and bass generation | Pad sampler, kit management, sound library, advanced drum, percussion and 808 controls |
| 4. Profiles | Forty named rhythm and generation profiles, four pitched synth timbres, six generation roles | Independent full-beat track controls, 400 artist-inspired presets, deeper genre rules |
| 5. Audio and state | Stereo PCM export, six-channel gain/pan/mute/solo, project persistence | Mixer meters, effects, routing, stems, rendering and state extensions |
| 6. Windows | GitHub Actions workflow definition for Windows x64 | Native runner execution, FL Studio validation, installer and release signing |
| 7. Android | Portable C++ generation core | Android app and build workflow, APK signing, ARM64 and G Cloud device testing |
| 8. macOS | GitHub Actions workflow definition targeting a universal standalone, VST3 and AU | Native runner execution, host testing, package, signing and notarization |
| 9. Proprietary SDK formats | VST2 and AAX excluded from the development build | Authorized SDK access and applicable signing and host validation |
| 10. Delivery | Development documentation and source backup | Commercial platform and sound-library installers and complete release validation |

Host tempo/transport synchronization, automation, MIDI drag-and-drop, multi-output routing and MIDI output require implementation. The portable core does not use third-party samples. Shipping a proprietary binary based on JUCE requires applicable JUCE license coverage. Review the VST3 notices included with the pinned JUCE checkout before redistribution.
