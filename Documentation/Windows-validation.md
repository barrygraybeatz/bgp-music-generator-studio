# Windows x64 plugin validation

The desktop CI workflow builds the JUCE VST3 and standalone with Visual Studio on a native Windows x64 runner and creates an unsigned Inno Setup installer. It installs the package silently on the runner, compares the installed files with the build outputs, and runs pluginval 1.0.4 at strictness level 5 against the installed VST3 bundle. It publishes the development archive, checksum and validation logs after successful validation.

Native FL Studio verification is a separate release gate. On Windows 10 and 11, install the package and rescan with FL Studio's Plugin Manager. Verify that the instrument opens, sounds on MIDI input, generates and plays a pattern, follows host tempo and transport, supports master volume automation, saves and restores a project, and exports MIDI both as a file and by dragging into the piano roll. Check audible output, repeat after reopening FL Studio, and record the FL Studio and Windows versions and the observed results.

The workflow and installer remain a development build until the product's feature, compatibility, and signing requirements are met.

## Genre sounds, reference generation and export

Local verification passed the generation, processor and pedal CTest suites
with the new factory archive and extracted library supplied to the processor
tests. The factory generator checked for duplicate sample content across all
200 kits. All nine VST3 bundles also passed local pluginval strictness level 5.

The Windows and macOS Actions build packages the verified desktop builds with
the factory library, instruction sheet and silent walkthrough. Native DAW
drag-and-drop interoperability and commercial signing require separate validation.
