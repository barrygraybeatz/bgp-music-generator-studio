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

Source: "..\build\HitmakerMidi_artefacts\Release\Standalone\HITMAKER MIDI Generator.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerMelody_artefacts\Release\Standalone\HITMAKER Melody Generator.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerHybrid_artefacts\Release\Standalone\HITMAKER Hybrid Generator.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerFlex_artefacts\Release\Standalone\HITMAKER Flex Generator.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerTypeBeat_artefacts\Release\Standalone\HITMAKER Type Beat Generator.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerChords_artefacts\Release\Standalone\HITMAKER Chords.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerArp_artefacts\Release\Standalone\HITMAKER Arp.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerBass_artefacts\Release\Standalone\HITMAKER Bassline 808.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerDrums_artefacts\Release\Standalone\HITMAKER Drum Machine.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerSampler_artefacts\Release\Standalone\HITMAKER Sampler.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\HitmakerSynth_artefacts\Release\Standalone\HITMAKER Synthesizer.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\HITMAKER Studio"; Filename: "{app}\BGP_Music_Generator_Studio.exe"
Name: "{commondesktop}\HITMAKER Studio"; Filename: "{app}\BGP_Music_Generator_Studio.exe"
Name: "{group}\HITMAKER FX Generator"; Filename: "{app}\HITMAKER Pedalboard.exe"
Name: "{commondesktop}\HITMAKER FX Generator"; Filename: "{app}\HITMAKER Pedalboard.exe"
Name: "{group}\HITMAKER MIDI Generator"; Filename: "{app}\HITMAKER MIDI Generator.exe"
Name: "{commondesktop}\HITMAKER MIDI Generator"; Filename: "{app}\HITMAKER MIDI Generator.exe"
Name: "{group}\HITMAKER Melody Generator"; Filename: "{app}\HITMAKER Melody Generator.exe"
Name: "{commondesktop}\HITMAKER Melody Generator"; Filename: "{app}\HITMAKER Melody Generator.exe"
Name: "{group}\HITMAKER Hybrid Generator"; Filename: "{app}\HITMAKER Hybrid Generator.exe"
Name: "{commondesktop}\HITMAKER Hybrid Generator"; Filename: "{app}\HITMAKER Hybrid Generator.exe"
Name: "{group}\HITMAKER Flex Generator"; Filename: "{app}\HITMAKER Flex Generator.exe"
Name: "{commondesktop}\HITMAKER Flex Generator"; Filename: "{app}\HITMAKER Flex Generator.exe"
Name: "{group}\HITMAKER Type Beat Generator"; Filename: "{app}\HITMAKER Type Beat Generator.exe"
Name: "{commondesktop}\HITMAKER Type Beat Generator"; Filename: "{app}\HITMAKER Type Beat Generator.exe"
Name: "{group}\HITMAKER Chords"; Filename: "{app}\HITMAKER Chords.exe"
Name: "{commondesktop}\HITMAKER Chords"; Filename: "{app}\HITMAKER Chords.exe"
Name: "{group}\HITMAKER Arp"; Filename: "{app}\HITMAKER Arp.exe"
Name: "{commondesktop}\HITMAKER Arp"; Filename: "{app}\HITMAKER Arp.exe"
Name: "{group}\HITMAKER Bassline 808"; Filename: "{app}\HITMAKER Bassline 808.exe"
Name: "{commondesktop}\HITMAKER Bassline 808"; Filename: "{app}\HITMAKER Bassline 808.exe"
Name: "{group}\HITMAKER Drum Machine"; Filename: "{app}\HITMAKER Drum Machine.exe"
Name: "{commondesktop}\HITMAKER Drum Machine"; Filename: "{app}\HITMAKER Drum Machine.exe"
Name: "{group}\HITMAKER Sampler"; Filename: "{app}\HITMAKER Sampler.exe"
Name: "{commondesktop}\HITMAKER Sampler"; Filename: "{app}\HITMAKER Sampler.exe"
Name: "{group}\HITMAKER Synthesizer"; Filename: "{app}\HITMAKER Synthesizer.exe"
Name: "{commondesktop}\HITMAKER Synthesizer"; Filename: "{app}\HITMAKER Synthesizer.exe"
