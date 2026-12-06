$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$product = 'BGP_Music_Generator_Studio'
$installer = (Resolve-Path "${product}_v1.0_Windows_Setup.exe").Path
$products = (Resolve-Path 'build/BGPStudio_artefacts/Release').Path
$report = (New-Item -ItemType Directory -Force 'build/windows-validation').FullName
$installDir = Join-Path $env:RUNNER_TEMP 'BGP-Studio-install-test'
$bundle = Join-Path $env:CommonProgramFiles "VST3/$product.vst3"
$installerLog = Join-Path $report 'installer.log'
$validationLog = Join-Path $report 'pluginval.log'
$pluginvalZip = Join-Path $env:RUNNER_TEMP 'pluginval-1.0.4-windows.zip'
$pluginvalDir = Join-Path $env:RUNNER_TEMP 'pluginval-1.0.4-windows'

function Assert-SameFile([string] $source, [string] $installed) {
    $expected = Get-FileHash -LiteralPath $source -Algorithm SHA256
    $actual = Get-FileHash -LiteralPath $installed -Algorithm SHA256
    if ($expected.Hash -ne $actual.Hash) { throw "Installed file differs: $installed" }
}

$setup = Start-Process -PassThru -Wait -FilePath $installer -ArgumentList @(
    '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/DIR=`"$installDir`"", "/LOG=`"$installerLog`""
)
if ($setup.ExitCode -ne 0) { throw "Installer failed with exit code $($setup.ExitCode)" }

Assert-SameFile "build/content/HITMAKER Content.zip" (Join-Path $env:ProgramData "HITMAKER/HITMAKER Content.zip")
Assert-SameFile "$products/Standalone/$product.exe" "$installDir/$product.exe"
Assert-SameFile "$products/VST3/$product.vst3/Contents/x86_64-win/$product.vst3" "$bundle/Contents/x86_64-win/$product.vst3"
Assert-SameFile "$products/VST3/$product.vst3/Contents/Resources/moduleinfo.json" "$bundle/Contents/Resources/moduleinfo.json"

Invoke-WebRequest -Uri 'https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_Windows.zip' -OutFile $pluginvalZip
Expand-Archive -LiteralPath $pluginvalZip -DestinationPath $pluginvalDir -Force
$validator = Get-ChildItem -LiteralPath $pluginvalDir -Filter pluginval.exe -File -Recurse | Select-Object -First 1
if (!$validator) { throw 'pluginval.exe is missing from the downloaded archive' }

& $validator.FullName --strictness-level 5 --validate-in-process --validate $bundle 2>&1 | Tee-Object -FilePath $validationLog
$exitCode = $LASTEXITCODE
if ($exitCode -ne 0 -or !(Select-String -LiteralPath $validationLog -Pattern '^SUCCESS\s*$' -Quiet)) {
    throw "pluginval did not report success (exit code $exitCode)"
}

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
Assert-DesktopShortcut 'HITMAKER Studio' ("$installDir/$product.exe".Replace('/', '\'))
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
