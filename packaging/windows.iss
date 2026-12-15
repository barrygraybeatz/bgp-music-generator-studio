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
UsePreviousTasks=no
Compression=lzma2
SolidCompression=yes

[Tasks]
Name: "standalone"; Description: "Install standalone HITMAKER apps"; GroupDescription: "Included in a full install:"

[Files]
Source: "..\build\InstalledFactory\*"; DestDir: "{code:FactoryDestination}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerPedalboard_artefacts\Release\Standalone\HITMAKER Pedalboard.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerPedalboard_artefacts\Release\VST3\HITMAKER Pedalboard.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Pedalboard.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

Source: "..\build\HitmakerMidi_artefacts\Release\VST3\HITMAKER MIDI Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER MIDI Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerMelody_artefacts\Release\VST3\HITMAKER Melody Generator.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Melody Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerChords_artefacts\Release\VST3\HITMAKER Chords.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Chords.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerArp_artefacts\Release\VST3\HITMAKER Arp.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Arp.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerBass_artefacts\Release\VST3\HITMAKER Bassline 808.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Bassline 808.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerDrums_artefacts\Release\VST3\HITMAKER Drum Machine.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Drum Machine.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerSampler_artefacts\Release\VST3\HITMAKER Sampler.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Sampler.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\HitmakerSynth_artefacts\Release\VST3\HITMAKER Synthesizer.vst3\*"; DestDir: "{commoncf64}\VST3\HITMAKER Synthesizer.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

Source: "..\build\HitmakerMidi_artefacts\Release\Standalone\HITMAKER MIDI Generator.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerMelody_artefacts\Release\Standalone\HITMAKER Melody Generator.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerChords_artefacts\Release\Standalone\HITMAKER Chords.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerArp_artefacts\Release\Standalone\HITMAKER Arp.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerBass_artefacts\Release\Standalone\HITMAKER Bassline 808.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerDrums_artefacts\Release\Standalone\HITMAKER Drum Machine.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerSampler_artefacts\Release\Standalone\HITMAKER Sampler.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone
Source: "..\build\HitmakerSynth_artefacts\Release\Standalone\HITMAKER Synthesizer.exe"; DestDir: "{app}"; Flags: ignoreversion; Tasks: standalone

[Icons]
Name: "{group}\HITMAKER FX Generator"; Filename: "{app}\HITMAKER Pedalboard.exe"; IconFilename: "{app}\HITMAKER Pedalboard.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER FX Generator"; Filename: "{app}\HITMAKER Pedalboard.exe"; IconFilename: "{app}\HITMAKER Pedalboard.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER MIDI Generator"; Filename: "{app}\HITMAKER MIDI Generator.exe"; IconFilename: "{app}\HITMAKER MIDI Generator.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER MIDI Generator"; Filename: "{app}\HITMAKER MIDI Generator.exe"; IconFilename: "{app}\HITMAKER MIDI Generator.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Melody Generator"; Filename: "{app}\HITMAKER Melody Generator.exe"; IconFilename: "{app}\HITMAKER Melody Generator.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Melody Generator"; Filename: "{app}\HITMAKER Melody Generator.exe"; IconFilename: "{app}\HITMAKER Melody Generator.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Chords"; Filename: "{app}\HITMAKER Chords.exe"; IconFilename: "{app}\HITMAKER Chords.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Chords"; Filename: "{app}\HITMAKER Chords.exe"; IconFilename: "{app}\HITMAKER Chords.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Arp"; Filename: "{app}\HITMAKER Arp.exe"; IconFilename: "{app}\HITMAKER Arp.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Arp"; Filename: "{app}\HITMAKER Arp.exe"; IconFilename: "{app}\HITMAKER Arp.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Bassline 808"; Filename: "{app}\HITMAKER Bassline 808.exe"; IconFilename: "{app}\HITMAKER Bassline 808.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Bassline 808"; Filename: "{app}\HITMAKER Bassline 808.exe"; IconFilename: "{app}\HITMAKER Bassline 808.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Drum Machine"; Filename: "{app}\HITMAKER Drum Machine.exe"; IconFilename: "{app}\HITMAKER Drum Machine.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Drum Machine"; Filename: "{app}\HITMAKER Drum Machine.exe"; IconFilename: "{app}\HITMAKER Drum Machine.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Sampler"; Filename: "{app}\HITMAKER Sampler.exe"; IconFilename: "{app}\HITMAKER Sampler.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Sampler"; Filename: "{app}\HITMAKER Sampler.exe"; IconFilename: "{app}\HITMAKER Sampler.exe"; IconIndex: 0; Tasks: standalone
Name: "{group}\HITMAKER Synthesizer"; Filename: "{app}\HITMAKER Synthesizer.exe"; IconFilename: "{app}\HITMAKER Synthesizer.exe"; IconIndex: 0; Tasks: standalone
Name: "{commondesktop}\HITMAKER Synthesizer"; Filename: "{app}\HITMAKER Synthesizer.exe"; IconFilename: "{app}\HITMAKER Synthesizer.exe"; IconIndex: 0; Tasks: standalone

[Code]
var
  FactoryPage: TInputDirWizardPage;

procedure InitializeWizard;
begin
  FactoryPage := CreateInputDirPage(wpSelectDir, 'Factory sounds and presets',
    'Choose where to install HITMAKER content.',
    'Choose a drive and folder for the sounds, presets and MIDI library.', False, '');
  FactoryPage.Add('');
  FactoryPage.Values[0] := ExpandConstant('{commonappdata}\HITMAKER\Factory Content');
end;

function FactoryDestination(Param: String): String;
begin
  Result := FactoryPage.Values[0];
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Shared: String;
begin
  if CurStep = ssPostInstall then begin
    Shared := ExpandConstant('{commonappdata}\HITMAKER');
    if not ForceDirectories(Shared) or
       not SaveStringToFile(Shared + '\factory-location.txt', UTF8Encode(FactoryDestination('')), False) then
      RaiseException('Could not register the factory content folder.');
  end;
end;
