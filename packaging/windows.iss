[Setup]
AppId=BGP.MusicGeneratorStudio
AppName=HITMAKER Music Generator Suite
AppVersion=1.0.0
AppPublisher=B-G-P
DefaultDirName={autopf}\B-G-P Music Generator Studio
DefaultGroupName=HITMAKER Music Generator Suite
OutputDir=..
OutputBaseFilename=BGP_Music_Generator_Studio_v1.0_Windows_Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
UninstallDisplayIcon={app}\BGP_Music_Generator_Studio.exe

[Files]
Source: "..\build\BGPStudio_artefacts\Release\Standalone\BGP_Music_Generator_Studio.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\BGPStudio_artefacts\Release\VST3\BGP_Music_Generator_Studio.vst3\*"; DestDir: "{commoncf64}\VST3\BGP_Music_Generator_Studio.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerPedalboard_artefacts\Release\Standalone\HITMAKER Pedalboard.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerPedalboard_artefacts\Release\VST3\HITMAKER Pedalboard.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Pedalboard.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

Source: "..\build\HitmakerMidi_artefacts\Release\VST3\HITMAKER MIDI Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER MIDI Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerMelody_artefacts\Release\VST3\HITMAKER Melody Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Melody Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerHybrid_artefacts\Release\VST3\HITMAKER Hybrid Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Hybrid Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerFlex_artefacts\Release\VST3\HITMAKER Flex Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Flex Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerTypeBeat_artefacts\Release\VST3\HITMAKER Type Beat Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Type Beat Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerChords_artefacts\Release\VST3\HITMAKER Chords.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Chords.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerArp_artefacts\Release\VST3\HITMAKER Arp.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Arp.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerBass_artefacts\Release\VST3\HITMAKER Bassline 808.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Bassline 808.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerDrums_artefacts\Release\VST3\HITMAKER Drum Machine.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Drum Machine.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerSampler_artefacts\Release\VST3\HITMAKER Sampler.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Sampler.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerSynth_artefacts\Release\VST3\HITMAKER Synthesizer.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Synthesizer.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\HITMAKER MIDI Generator Studio"; Filename: "{app}\BGP_Music_Generator_Studio.exe"
Name: "{group}\HITMAKER Pedalboard"; Filename: "{app}\HITMAKER Pedalboard.exe"
