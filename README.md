# HITMAKER MIDI Generator Studio

## Editor preview

![HITMAKER editor with the reference layout and the sample drop strip](Documentation/images/approved-layout-preview.png)

### Generate from a sample

Drop a WAV or AIFF on the bottom strip, or click the strip and browse. Choose a genre, verify or edit the estimated BPM, then choose Melody, Bassline, or Drum pattern and click **Generate from sample**. A detected pitch can set the key for melody and bass. A sample without a clear pulse uses the current BPM until you set a different value. For playing a custom drum sample directly, drop it on an individual pad in **Drum Machine**.

## Downloads

| Download | Contents |
|---|---|
| [Windows x64](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Music_Generator_Studio_Windows_Development.zip) | Unsigned Windows installer, VST3 instrument and standalone app |
| [macOS universal](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Music_Generator_Studio_macOS_Development.zip) | Unsigned macOS installer, Audio Unit, VST3 and standalone app for Intel and Apple Silicon |
| [Windows standalone](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Music_Generator_Studio_Windows_Standalone.zip) | Standalone Windows x64 app for use without a DAW |
| [macOS standalone](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Music_Generator_Studio_macOS_Standalone.zip) | Standalone macOS app for Intel and Apple Silicon |
| [Factory Sound Library](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Factory_Sound_Library_v1.0.zip) | 200 drum kits, 3,200 synthesized WAV one-shots and provenance |
| [SHA-256 checksums](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_SHA256SUMS.txt) | Desktop installer and sound archive integrity checks |
| [Standalone checksums](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/hitmaker-v1.0-smooth-desktop/BGP_Standalone_SHA256SUMS.txt) | Standalone archive integrity checks |
| [Project source](https://github.com/barrygraybeatz/bgp-music-generator-studio/archive/refs/heads/main.zip) | C++ project, CMake build, and documentation |

For standalone use, extract the standalone ZIP and open the app. For DAW use, extract the desktop installer ZIP, run the installer, and rescan the DAW's plugins. Use VST3 in FL Studio and Audio Unit in Logic Pro. Download and extract the factory sound ZIP separately. In HITMAKER, open **Sound Library → Locate / Change** and select the extracted **Factory Sound Library** folder. Select a kit and click **Load Kit**. The WAV samples also work as individual files in a compatible DAW or sampler.

These are development builds. The Windows VST3 passed pluginval at strictness level 5. Native FL Studio testing and the remaining commercial-release features are pending. Android and AAX downloads are pending.

The [desktop build run](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/46191172841) contains the original artifacts and Windows validation logs.
