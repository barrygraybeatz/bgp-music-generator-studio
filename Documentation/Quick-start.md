# Linux development build

On Debian 13 x86-64, run the standalone executable from a graphical session. Use the JUCE standalone options to select the system audio device and any external MIDI device. For VST3, copy the complete bundle to your Linux VST3 directory and rescan from a compatible host.

Select a mode, genre, key, scale, length and tempo, then select **Generate MIDI**. **Play** starts the internal sequence. **Loop** repeats it. To edit the roll, click an empty cell to add a melody note, drag an existing note to move it, Shift-drag to change its length, or right-click an existing note to remove it. **Undo** and **Redo** cover generation and basic note editing.

**Save** and **Load** work with local BGP project files. **MIDI** writes a type-1 file containing the six roles on separate tracks. **WAV** renders the built-in instruments to a 44.1 kHz, 16-bit stereo PCM file. The six mixer strips provide per-track gain, pan, mute and solo for live playback and WAV export.

This development build contains synthesized tones and percussion only. See Milestones.md for the remaining release requirements.

## Sample Chops

1. Open **Sample Chops** and drop a WAV or AIFF onto the workspace, or click **Drop / Browse Sample**. The sampler accepts mono and stereo files up to 10 seconds and mixes stereo files to mono.
2. Choose **Even slices** to divide the file evenly, or **Transient slices** to look for attacks near each division. For tempo-based chops, set the sample's BPM and choose a quarter-note, eighth-note, sixteenth-note, or eighth-note triplet grid.
3. Choose 4, 8, 12, 16, or 32 pads (the bank selector switches between pads 1–16 and 17–32) and click **Generate Chops** beneath the gloves or **Auto Chop**. A short sample may fill fewer pads on a tempo grid.
4. Click a pad or play MIDI notes 36–51 to audition the slices. Drag the red waveform markers to adjust cuts. Click a pad and enable **Reverse Pad** to reverse that slice.
5. Chops play one at a time and are separate from the drum kit. Keep the original sample handy. Slice edits are held in the open editor and do not save with projects.

## Synth Designer

Open **Synth** to play the current instrument using the on-screen keyboard or an external MIDI controller. The standalone app provides the same workspace. Choose a factory patch from the preset menu, or enable **Use custom patch** to play your own sound and use it for generated chords, melody, counter melody, bass, and synth notes.

Choose waveforms for oscillators A, B, and C. Set the A/B blend, B detune, C blend and detune, and the shared cutoff. Adjust the attack, decay, sustain, and release to set how a note starts and fades. Each of the three LFOs has its own rate, depth, and target. Choose **Amplitude** for tremolo or **Cutoff** for a moving tone. Set the depth to zero to turn off an LFO. The custom patch is saved in the project. Choosing a factory synth preset switches playback back to the factory sound.

**Generate Synth** creates notes on the synth track. **Regenerate Sound** varies the sound without rearranging the notes. Use **Piano Roll** to switch to note editing.

## Granular

Open **Granular** and click **Ambient Cloud**, **Phase Motion**, or **Frame Maker** to generate and audition an eight-second texture. Start with the built-in source or drop in a WAV or AIFF file up to ten seconds long. Click or drag on the waveform to choose a frame. Frame Maker stays near that point in the sample. Use grain size, scatter, and pitch to shape the next take, then click **Generate Texture** for a new variation. **Export Texture WAV** saves the texture as a stereo 24-bit WAV. Use it as an audio clip or load it back into HITMAKER. The source and controls are kept in the open editor session.

The Granular workspace has three layers: **Phrase**, **Melody**, and **Texture**. Select a layer to load its source and edit its settings. **Lock Reroll** keeps that layer when you generate another variation, and **Mute Layer** removes it from the mix. **Export Layer WAV** writes the selected layer separately.

Use the **Granular** on-screen keyboard or send MIDI notes to play the current layers as a pitched instrument. MIDI note 60 plays the source pitch. Play up to eight notes together, with a short fade after releasing a key. **Generate Texture** still auditions the complete eight-second texture.

In **Synth**, open **FX Rack** to shape the synth track with distortion, chorus, phaser, flanger, delay, reverb, EQ, and compression. Select an effect to adjust Amount and Wet / Dry. A mix of 0% bypasses the effect. Use Move Earlier or Move Later to change processing order. The rack saves with the project and processes the synth track during WAV export.

## Route pads to DAW mixer tracks

Select a pad in **Drum Machine**, **Drum Gen**, or **Sample Chops**. Choose **Main** or **Pad Out 1–16** from the pad output menu. Enable the matching HITMAKER stereo output in your DAW and route that output to the mixer track you want. Assign multiple pads to the same output to group them. Assign separate outputs to process each pad independently. If an output is unavailable or disabled, its pads play through Main. Routing assignments save with the project.

Use **Light Beat** or **Type Beat** to generate an arrangement. Their Play buttons preview the melodic MIDI parts. To hear all arranged tracks together, open **All Together** and press **Play All**. Use the section shortcuts to jump back to an editor.

The **Pedal Rack** on the right shows the nine pedals outside the three large slots. Drag a miniature pedal onto a large pedal to swap their positions in the chain. The displaced pedal goes back to the rack. Pedal settings travel with each pedal.

**Roll FX Chain** engages three pedals and gives them new settings. Use **Compare Dry** to hear the signal before the pedalboard, then switch back to hear the processed chain. The comparison leaves the pedal settings and chain order in place.

## Sound Prompt

Open **Synth**, select **Sound Prompt**, enter a description such as **trap flute sound with bells**, and press **Generate Sound** or Enter. HITMAKER interprets supported instrument names and tone words locally, then blends up to two built-in sounds. Play the keyboard or use the Synth track to hear the patch in your arrangement. The patch settings save with the project.

## Mixer and MIDI arps

The **Mixer** opens with 16 strips (seven instrument tracks and nine Pad Out channels) plus a fixed Master strip. Click **Add Channel** to reveal more Pad Out strips, up to Pad Out 16. Use the horizontal scrollbar when more strips are visible. Pad Out faders set level and balance before the signal goes to the DAW output or falls back to Main. Each Pad Out solo applies within the Pad Out bank. Channel settings and the channel count are saved in the project.

In **MIDI / Piano Roll**, choose **From Chords** to arpeggiate the existing progression or **From Scratch** to create a new one in the selected key and scale. Set the direction and timing, then click **Generate Arp**. It replaces the Melody lane with editable arp notes while keeping the other lanes.
