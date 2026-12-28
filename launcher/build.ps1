# Builds the launcher next to the game, using the compiler that comes with Windows.
param([switch]$Test, [string]$Out)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not $Out) { $Out = Join-Path $root 'build\us_pc' }
$net = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
New-Item -ItemType Directory -Force $Out | Out-Null

if ($Test) {
    $exe = Join-Path $Out 'launcher_tests.exe'
    & "$net\csc.exe" /nologo /warn:4 /out:$exe "$PSScriptRoot\RunPlan.cs" "$PSScriptRoot\SaveSlot.cs" "$root\tests\rando\LauncherTests.cs"
    if ($LASTEXITCODE) { exit 1 }
    & $exe "$root\src\rando\rando_settings.c"
    exit $LASTEXITCODE
}

$exe = Join-Path $Out 'SM64 Randomizer.exe'
& "$net\csc.exe" /nologo /warn:4 /optimize /target:winexe /out:$exe `
    /win32manifest:"$PSScriptRoot\app.manifest" /resource:"$PSScriptRoot\Window.xaml,Window.xaml" `
    /lib:"$net\WPF" /r:PresentationCore.dll /r:PresentationFramework.dll /r:WindowsBase.dll /r:System.Xaml.dll `
    "$PSScriptRoot\RunPlan.cs" "$PSScriptRoot\SaveSlot.cs" "$PSScriptRoot\Launcher.cs"
if ($LASTEXITCODE) { exit 1 }
Write-Output "Built $exe"
