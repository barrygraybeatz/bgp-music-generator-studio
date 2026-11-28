# B-G-P Music Generator Studio

## Downloads

| Download | Contents |
|---|---|
| [Windows x64](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/desktop-development-downloads/BGP_Music_Generator_Studio_Windows_Development.zip) | Unsigned Windows installer, VST3 instrument and standalone app |
| [macOS universal](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/desktop-development-downloads/BGP_Music_Generator_Studio_macOS_Development.zip) | Unsigned macOS installer, Audio Unit, VST3 and standalone app for Intel and Apple Silicon |
| [Factory Sound Library](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/desktop-development-downloads/BGP_Factory_Sound_Library_v1.0.zip) | 200 drum kits, 3,200 synthesized WAV one-shots and provenance |
| [SHA-256 checksums](https://github.com/barrygraybeatz/bgp-music-generator-studio/releases/download/desktop-development-downloads/BGP_SHA256SUMS.txt) | Archive integrity checks |
| [Project source](https://github.com/barrygraybeatz/bgp-music-generator-studio/archive/refs/heads/main.zip) | C++ project, CMake build, and documentation |

Extract the appropriate desktop ZIP, run the installer, and rescan the DAW's plugins. Use VST3 in FL Studio and Audio Unit in Logic Pro. Download and extract the factory sound ZIP separately. In B-G-P, open **Sound Library → Locate / Change** and select the extracted **Factory Sound Library** folder. Select a kit and click **Load Kit**. The WAV samples also work as individual files in a compatible DAW or sampler.

These are development builds. The Windows VST3 passed pluginval at strictness level 5. Native FL Studio testing and the remaining commercial-release features are pending. Android and AAX downloads are pending.

The [desktop build run](https://github.com/barrygraybeatz/bgp-music-generator-studio/actions/runs/46096670423) contains the original artifacts and Windows validation logs.
