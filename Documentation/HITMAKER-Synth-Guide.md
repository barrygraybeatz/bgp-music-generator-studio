# HITMAKER Synthesizer guide

## Start here

1. Run the Windows or macOS suite installer. In your DAW, rescan plugins and open **HITMAKER Synthesizer** on an instrument track. You can also open the standalone Synthesizer.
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
- In the dedicated Synthesizer, choose a genre and sound type, then click **Re-Gen Sound** for a new editable patch. Successive patches contrast brighter and mellower voicings while keeping the selected sound type. **Undo** restores the previous sound and **Redo** brings the new one back. The separate Studio workspace retains its **Regenerate Sound** variation control.
- **Synth Designer** lets you edit three oscillator layers, modulation and an amplitude envelope. Choose among analog-style waveforms, FM and an original morphing wavetable. Re-Gen enables the custom patch; edits apply to new notes.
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
In Designer, select a genre and sound type and click Re-Gen Sound. It creates
a new patch using bounded recipes, contrasting oscillator families and
envelopes rather than requiring every control to change. Save the result with
Save New Unique Preset. Chord, riff, effects, and performance settings keep
their values. A short preview plays when transport and Host Sync are off;
otherwise play the keyboard or use Preview Preset when safe. Undo/Redo works
while the editor is open; save a preset for persistent recall.

The three Designer layers are synthesized oscillators, not imported one-shot
sample layers. Granular can load WAV or AIFF as a separate source. The existing
one-key riff banks transpose and cycle prebuilt phrases; they are not a
scale-aware melody generator, and live riff performance is not exported as
MIDI. These workflows are original HITMAKER features, not exact reproductions
of another instrument.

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
