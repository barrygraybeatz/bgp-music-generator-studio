# Separate factory instrument library

The factory instrument library is a separate installer for playable presets and their audio. The existing built-in preset bank remains available in current builds. The new instrument library has a separate release and verification process from the drum kit ZIP.

## Instrument preset catalog

The 13 sound categories each require 15 unique, playable presets, for a minimum of 195. Each preset has one primary category and searchable tags for mood, timbre, role, genre, or articulation. Use tags such as `warm`, `dark`, `airy`, `stab`, `glide`, `tempo-synced`, and `choir`. The manifest uses a `tags` array on each preset.

| Category | Planned starter patches |
| --- | --- |
| Keys & Pianos | Slate Grand, Early Upright, Room Grand, Soft Felt, Half-Lid Grand, Velvet EP, Reed Suitcase, Bell FM Keys, Copper Clav, Muted Clav, House Drawbar, Sunday Organ, Late-Night Keys, Tape Upright, Gritty Console |
| Synth Leads | Solar Hook, Ribbon Sync, Glass Runner, Pulse Driver, Night Signal, Saw Crest, Arcade Relay, Soft Square, FM Beacon, Copper Solo, Razor Bend, Mono Dial, Bright Tines, Skyline Relay, Silk Ribbon |
| Bass | Pressure Floor, Roundhouse Sub, Third Rail, Glass Reese, Dual Stack, Saw Tension, Acid Wire, FM Punch, Iron Square, Drop Anchor, Rubber Cabinet, Short Fuse, Sub Current, Velvet Bass, Distorted Hull |
| Pads | Distant Harbor, Soft Focus, High Window, Halo Stack, Stadium Air, Sunlit Frost, Slow Orbit, Glass Acre, Midnight Cloud, Vapor Choir, Broken Sun, Rhythmic Veil, Tidal Gate, Frost Halo, Wide Horizon |
| Plucks & Bells | Palm Wire, Paper Lantern, Silk Snap, Amber Tines, Staccato Glass, Carbon Pick, Neon Pizz, Hollow Dot, Salt Crystal, Thorn String, Damped Signal, Bamboo Spark, Marimba Round, Tubular Dawn, Crystal Bell |
| Strings & Brass | Solo Bow, Chamber Rise, Pizz Quartet, Soft Section, Low Cello, Tremolo Hall, Spiccato Row, Warm Quartet, High Violas, Soft Con Sordino, Bass Section, Legato Violins, Short Cello, Wide Ensemble, Bowed Octaves, Muted Brass, Warm Horns, Horn Stabs, Brass Stack, Low Trombone, Flugel Warmth, Synth Horns |
| Guitars & Plucked Strings | Steel Guitar, Nylon Guitar, Baritone Pick, Clean Electric, Drive Cabinet, Palm Mutes, Jazz Hollowbody, Slide Guitar, Studio Twelve-String, Chamber Harp, Koto Pluck, Oud Pick, Kalimba Tines, Dulcimer Harmonics, Sitar Drone |
| Winds & Vocals | Breath Flute, Reed Air, Soft Clarinet, Tenor Edge, Alto Reed, Oboe Solo, Piccolo Air, Breath Sax, Choir Current, Glass Vowel, Low Chamber, Cut Syllable, Velvet Harmony, Far Voices, Choral Tide |
| Drums & Percussion | Short Circuit Kick, Deep Machine Kick, Pocket Snare, Warehouse Clap, Tight Alloy Hat, Open Alloy Hat, Brass Crash, Floor Room Tom, High Room Tom, Hard Rim, Dry Shaker, Copper Tambourine, Palm Conga, Alley Break, Steel Tops |
| Arpeggios & Sequences | Motion Stair, Latch Circuit, Copper Steps, Glass Pendulum, Octave Ladder, Fifth Runner, Late Triplet, Pulse Grid, Offbeat Signals, Broken Ribbon, Skyline Steps, Accent Drive, Half-Speed Trace, Ladder Bloom, Clock Spiral |
| Textures & Atmospheres | Low Sky Drone, Air Vent Choir, Gravel Cloud, Ghost Assembly, Frozen Rooftop, Longwave Dust, Amber Mist, Silver Room Tone, Slow Furnace, Distant Turbine, Glass Haze, Gravity Floor, Tidal Hiss, Midnight Static, Velvet Fog |
| SFX & Risers | Reverse Beacon, Pressure Burst, Rain Sweep, Alloy Hit, Arc Riser, Sub Impact, Whirl Dust, Broken Relay, High Pass Wind, Glass Fall, Crackle Lift, Whitewash Transition, Night Machinery, Copper Shatter, Orbit Wash |
| Splits & Multi-Layers | Piano and Sub Split, Rhodes and Upright Split, Bell Over Strings, Bass and Brass Split, Drawbar and Lead Split, Bowed Pad Stack, Steel and Nylon Layer, Pluck Over Choir, Grand and Felt Layer, Flute and Mallet Layer, Drum and Bass Split, String and Horn Stack, Clean Guitar and Keys Split, Wide Pad and Bell Stack, Solo Lead and Reese Split |

Keep the existing choir production list under Winds & Vocals with the `choir` tag, so it remains easy to find. Planned choir and vocal patches include Alto Air, Choir Current, Glass Vowel, Low Chamber, Breath Stack, Cut Syllable, Velvet Harmony, Close Ensemble, High Chorus, Open Fifths, Pitch Cloth, Soft Mouth Perc, Room Unison, Far Voices, Choral Tide.

Keep organs searchable in Keys & Pianos under the `organ` tag. Planned organ patches include Drawbar Noon, Rotary Velvet, Chapel Pipes, Combo Circuit, Gospel Rise, Slow Rotor, Fast Rotor Crunch, Jazz Drawbar, Reed Chapel, Theatre Stops, Percussive Fifth, Low Pedal Organ, Portable Combo, Cathedral Air, Sunday Swell.

**Init / Template** is a clean utility patch outside the sampled preset and audio minimums. Use file names in the form `category-source-descriptive-name`, with filesystem-safe slugs such as `strings-brass-violin-chamber-rise`.

Each sample zone has a MIDI root note and can specify inclusive `low` and `high` MIDI notes. For **Splits & Multi-Layers**, include at least two distinct audio sources with explicit boundaries. Disjoint ranges split the keyboard and overlapping ranges layer the sounds.

Use audio with recorded or original synthesis provenance. Recordings, modeled instruments, and synthesized vocals must be identified accurately. The final checks are 15 distinct presets in each category, browser tags, usable root-note mappings, and at least 1 GB of unique decoded PCM. This is a content minimum. The compressed download may be smaller.

## Effect preset browsing

Keep FX presets in FX Generator. Use time-based, modulation, distortion and saturation, dynamics, and filters and EQ as browsing groups. An FX chain can fit more than one group.
