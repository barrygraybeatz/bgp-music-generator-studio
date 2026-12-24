# HITMAKR DRUMZ PRO — standalone instrument and collection integration

Status: Phase 1 foundation (planning scaffold only; no playable instrument or installers yet).

## Product scope
- Independent JUCE-based instrument with distinct plugin ID and standalone/VST3/AU targets (AU on macOS).
- Shared HITMAKER visual language, brand assets, and optional preset interoperability.
- Do not modify existing HITMAKER targets while introducing the new instrument.

## Planned engine modules
1. Sample engine: 16 configurable drum lanes, sample import, velocity and choke groups.
2. Sequencer: 16/32/64/128-step grid, per-step velocity, probability, microtiming, swing, humanization.
3. Pattern generator: genre templates with deterministic seed, regenerate, fills, and variations.
4. 808 module: pitch/tuning, glide, envelopes, distortion, and key tracking.
5. Export: MIDI patterns, rendered WAV mix and stems.
6. Analysis: optional user-supplied melody/loop tempo and onset analysis; matching patterns (later phase).
7. UI: separate Generator, Sequencer, Kit, 808, Mixer/FX, Export, and Settings tabs; shared theme settings.

## Implementation gates
- Add a dedicated `juce_add_plugin(HitmakrDrumzPro ... IS_SYNTH TRUE ...)` target, using unique manufacturer/plugin codes.
- Build a minimal sound-producing processor with stable state serialization before adding generation.
- Add automated tests for deterministic step scheduling, MIDI export timing, sample loading and preset round trips.
- Keep all work on this feature branch until verified. Do not replace existing HITMAKER builds.
- Prepare separate Windows/macOS installer artifacts only after successful CI compilation and tests.

## Current repository observation
The root CMake configuration currently defines a HITMAKER pedalboard FX target. DRUMZ PRO requires a separate instrument target and sources; this document does not assert existing drum functionality.
