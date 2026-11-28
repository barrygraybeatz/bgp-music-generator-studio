# Linux development build

On Debian 13 x86-64, run the standalone executable from a graphical session. Use the JUCE standalone options to select the system audio device and any external MIDI device. For VST3, copy the complete bundle to your Linux VST3 directory and rescan from a compatible host.

Select a mode, genre, key, scale, length and tempo, then select **Generate MIDI**. **Play** starts the internal sequence. **Loop** repeats it. To edit the roll, click an empty cell to add a melody note, drag an existing note to move it, Shift-drag to change its length, or right-click an existing note to remove it. **Undo** and **Redo** cover generation and basic note editing.

**Save** and **Load** work with local BGP project files. **MIDI** writes a type-1 file containing the six roles on separate tracks. **WAV** renders the built-in instruments to a 44.1 kHz, 16-bit stereo PCM file. The six mixer strips provide per-track gain, pan, mute and solo for live playback and WAV export.

This development build contains synthesized tones and percussion only. See Milestones.md for the remaining release requirements.
