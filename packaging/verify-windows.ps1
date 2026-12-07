$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$product = 'BGP_Music_Generator_Studio'
$installer = (Resolve-Path "${product}_v1.0_Windows_Setup.exe").Path
$report = (New-Item -ItemType Directory -Force 'build/windows-validation').FullName
$installDir = Join-Path $env:RUNNER_TEMP 'BGP-Studio-install-test'
$installerLog = Join-Path $report 'installer.log'
$pluginvalZip = Join-Path $env:RUNNER_TEMP 'pluginval-1.0.4-windows.zip'
$pluginvalDir = Join-Path $env:RUNNER_TEMP 'pluginval-1.0.4-windows'

function Assert-SameFile([string] $source, [string] $installed) {
    $expected = Get-FileHash -LiteralPath $source -Algorithm SHA256
    $actual = Get-FileHash -LiteralPath $installed -Algorithm SHA256
    if ($expected.Hash -ne $actual.Hash) { throw "Installed file differs: $installed" }
}

$pluginOnly = Start-Process -PassThru -Wait -FilePath $installer -ArgumentList @(
    '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/DIR=`"$installDir`"", '/MERGETASKS="!standalone"'
)
if ($pluginOnly.ExitCode -ne 0) { throw "Plug-in-only installer failed: $($pluginOnly.ExitCode)" }
if (Test-Path -LiteralPath "$installDir/HITMAKER MIDI Generator.exe") { throw 'Standalone task was unexpectedly installed' }
if (!(Test-Path -LiteralPath (Join-Path $env:CommonProgramFiles 'VST3/HITMAKER MIDI Generator.vst3'))) {
    throw 'Plug-in was missing when standalone was unchecked'
}

$setup = Start-Process -PassThru -Wait -FilePath $installer -ArgumentList @(
    '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/DIR=`"$installDir`"", "/LOG=`"$installerLog`"", '/TASKS="standalone"'
)
if ($setup.ExitCode -ne 0) { throw "Installer failed with exit code $($setup.ExitCode)" }

$locationFile = Join-Path $env:ProgramData 'HITMAKER/factory-location.txt'
$content = (Get-Content -Raw -Encoding UTF8 -LiteralPath $locationFile).Trim()
foreach ($folder in @('Sounds','MIDIs','Presets')) {
    if (!(Test-Path -LiteralPath (Join-Path $content $folder) -PathType Container)) { throw "Missing factory content: $folder" }
}
Assert-SameFile 'build/InstalledFactory/Presets/Factory Synthesis.json' (Join-Path $content 'Presets/Factory Synthesis.json')
if (Test-Path -LiteralPath "$installDir/$product.exe") { throw 'Studio was unexpectedly installed' }

Invoke-WebRequest -Uri 'https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_Windows.zip' -OutFile $pluginvalZip
Expand-Archive -LiteralPath $pluginvalZip -DestinationPath $pluginvalDir -Force
$validator = Get-ChildItem -LiteralPath $pluginvalDir -Filter pluginval.exe -File -Recurse | Select-Object -First 1
if (!$validator) { throw 'pluginval.exe is missing from the downloaded archive' }

$pedals = 'HITMAKER Pedalboard'
$pedalProducts = (Resolve-Path 'build/HitmakerPedalboard_artefacts/Release/VST3').Path
$pedalBundle = Join-Path $env:CommonProgramFiles "VST3/$pedals.vst3"
Assert-SameFile "$pedalProducts/$pedals.vst3/Contents/x86_64-win/$pedals.vst3" "$pedalBundle/Contents/x86_64-win/$pedals.vst3"
$pedalLog = Join-Path $report 'pedalboard-pluginval.log'
& $validator.FullName --strictness-level 5 --validate-in-process --validate $pedalBundle 2>&1 | Tee-Object -FilePath $pedalLog
$exitCode = $LASTEXITCODE
if ($exitCode -ne 0 -or !(Select-String -LiteralPath $pedalLog -Pattern '^SUCCESS\s*$' -Quiet)) {
    throw "Pedalboard pluginval did not report success (exit code $exitCode)"
}

Assert-SameFile 'build/HitmakerPedalboard_artefacts/Release/Standalone/HITMAKER Pedalboard.exe' "$installDir/HITMAKER Pedalboard.exe"
$modules = @{
    Midi = 'MIDI Generator'
    Melody = 'Melody Generator'
    Chords = 'Chords'
    Arp = 'Arp'
    Bass = 'Bassline 808'
    Drums = 'Drum Machine'
    Sampler = 'Sampler'
    Synth = 'Synthesizer'
}
$desktop = [Environment]::GetFolderPath('CommonDesktopDirectory')
$shell = New-Object -ComObject WScript.Shell
function Assert-DesktopShortcut([string] $label, [string] $target) {
    $link = Join-Path $desktop "$label.lnk"
    if (!(Test-Path -LiteralPath $link)) { throw "Missing desktop shortcut: $link" }
    if ($shell.CreateShortcut($link).TargetPath -ne $target) { throw "Wrong shortcut target: $link" }
}
Assert-DesktopShortcut 'HITMAKER FX Generator' ("$installDir/$pedals.exe".Replace('/', '\'))
foreach ($module in $modules.GetEnumerator()) {
    $app = "HITMAKER $($module.Value).exe"
    Assert-SameFile "build/Hitmaker$($module.Key)_artefacts/Release/Standalone/$app" "$installDir/$app"
    Assert-DesktopShortcut "HITMAKER $($module.Value)" ("$installDir/$app".Replace('/', '\'))
    $file = "HITMAKER $($module.Value).vst3"
    $source = "build/Hitmaker$($module.Key)_artefacts/Release/VST3/$file"
    $installed = Join-Path $env:CommonProgramFiles "VST3/$file"
    Assert-SameFile "$source/Contents/x86_64-win/$file" "$installed/Contents/x86_64-win/$file"
    Assert-SameFile "$source/Contents/Resources/moduleinfo.json" "$installed/Contents/Resources/moduleinfo.json"
    $log = Join-Path $report "suite-$($module.Key)-pluginval.log"
    & $validator.FullName --strictness-level 5 --validate-in-process --validate $installed 2>&1 | Tee-Object -FilePath $log
    if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $log -Pattern '^SUCCESS\s*$' -Quiet)) {
        throw "pluginval failed for $file"
    }
}
