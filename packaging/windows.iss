[Setup]
AppId=BGP.MusicGeneratorStudio
AppName=HITMAKER MIDI Generator Studio
AppVersion=1.0.0
AppPublisher=B-G-P
DefaultDirName={autopf}\B-G-P Music Generator Studio
DefaultGroupName=HITMAKER MIDI Generator Studio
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

[Icons]
Name: "{group}\HITMAKER MIDI Generator Studio"; Filename: "{app}\BGP_Music_Generator_Studio.exe"
Name: "{group}\HITMAKER Pedalboard"; Filename: "{app}\HITMAKER Pedalboard.exe"
