# Builds the launcher next to the game, using the compiler that comes with Windows.
param([switch]$Test, [switch]$Pack, [string]$Out, [string]$Version) # -Version is for trying out updates
$ErrorActionPreference = 'Stop'
if ($env:PATHEXT -notmatch '\.EXE') { $env:PATHEXT = '.COM;.EXE;.BAT;.CMD' } # MSYS2 drops it, and then PowerShell doesn't wait for programs
$root = Split-Path $PSScriptRoot
if (-not $Out) { $Out = Join-Path $root 'build\us_pc' }
$net = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
New-Item -ItemType Directory -Force $Out | Out-Null

if ($Test) {
    $exe = Join-Path $Out 'launcher_tests.exe'
    & "$net\csc.exe" /nologo /warn:4 /out:$exe /lib:"$net\WPF" /r:PresentationCore.dll /r:PresentationFramework.dll /r:WindowsBase.dll /r:System.Xaml.dll /r:System.Web.Extensions.dll /r:System.IO.Compression.dll "$PSScriptRoot\Updater.cs" "$PSScriptRoot\Preview.cs" "$PSScriptRoot\SeedColors.cs" "$PSScriptRoot\RomModel.cs" "$PSScriptRoot\Characters.cs" "$PSScriptRoot\CharacterModel.cs" "$PSScriptRoot\RunPlan.cs" "$PSScriptRoot\SaveSlot.cs" "$PSScriptRoot\GameData.cs" "$PSScriptRoot\GameFiles.cs" "$root\tests\rando\LauncherTests.cs"
    if ($LASTEXITCODE) { exit 1 }
    & $exe "$root\src\rando\rando_settings.c" "$root\baserom.us.z64"
    exit $LASTEXITCODE
}

if ($Pack) { # the tool that makes game.dat
    $exe = Join-Path $Out 'pack.exe'
    & "$net\csc.exe" /nologo /warn:4 /optimize /platform:x64 /out:$exe "$PSScriptRoot\GameData.cs" "$PSScriptRoot\Pack.cs"
    exit $LASTEXITCODE
}

# The launcher compares this with GitHub's newest release, so a release's tag is v and this number.
if (-not $Version) { $Version = (Get-Content "$PSScriptRoot\version.txt" -Raw).Trim() }
$numbered = Join-Path $Out 'version.cs'
Set-Content $numbered "[assembly: System.Reflection.AssemblyVersion(`"$Version`")]"
$exe = Join-Path $Out 'SM64 Randomizer.exe'
& "$net\csc.exe" /nologo /warn:4 /optimize /target:winexe /out:$exe `
    /win32manifest:"$PSScriptRoot\app.manifest" /resource:"$PSScriptRoot\Window.xaml,Window.xaml" `
    /lib:"$net\WPF" /r:PresentationCore.dll /r:PresentationFramework.dll /r:WindowsBase.dll /r:System.Xaml.dll /r:System.Web.Extensions.dll /r:System.IO.Compression.dll `
    "$PSScriptRoot\Characters.cs" "$PSScriptRoot\CharacterModel.cs" "$PSScriptRoot\RunPlan.cs" "$PSScriptRoot\SaveSlot.cs" "$PSScriptRoot\GameData.cs" "$PSScriptRoot\GameFiles.cs" `
    "$PSScriptRoot\SeedColors.cs" "$PSScriptRoot\RomModel.cs" "$PSScriptRoot\Preview.cs" "$PSScriptRoot\Updater.cs" "$PSScriptRoot\Launcher.cs" $numbered
$failed = $LASTEXITCODE
Remove-Item $numbered
if ($failed) { exit 1 }
Write-Output "Built $exe"
