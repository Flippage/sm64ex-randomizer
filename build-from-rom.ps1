# Builds the game from your own Super Mario 64 (USA) ROM. Run it with: powershell -ExecutionPolicy Bypass -File build-from-rom.ps1
# Everything stays in this folder, except the free build tools (MSYS2), which it asks about first.
param([string]$Rom, [string]$Msys = 'C:\msys64')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$romHash = '9BEF1128717F958171A4AFAC3ED78EE2BB4E86CE'
$packages = 'git make python3 mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-SDL2 mingw-w64-x86_64-glew'

function Stop-Build([string]$message) {
    Write-Host "`n$message" -ForegroundColor Red
    if (-not $Rom) { Read-Host 'Press Enter to close' | Out-Null }
    exit 1
}

trap { Stop-Build "Something went wrong: $($_.Exception.Message)" }

function Test-Rom([string]$path) {
    (Test-Path -LiteralPath $path -PathType Leaf) -and (Get-FileHash -LiteralPath $path -Algorithm SHA1).Hash -eq $romHash
}

function Invoke-Msys([string]$command) {
    $env:MSYSTEM = 'MINGW64'
    $env:CHERE_INVOKING = '1' # stay in this folder
    & "$Msys\usr\bin\bash.exe" -lc $command
    $script:msysExit = $LASTEXITCODE
}

if ($Rom) { $Rom = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Rom) } # before leaving its folder
Set-Location -LiteralPath $root
if ($root -match '\s') { Stop-Build "This folder's path has a space in it, which the build tools can't handle: $root`nMove it somewhere like C:\sm64-rando-pc." }

$kept = Join-Path $root 'baserom.us.z64'
if ($Rom -or -not (Test-Rom $kept)) {
    $chosen = $Rom
    if (-not $chosen) {
        Add-Type -AssemblyName System.Windows.Forms
        $dialog = New-Object System.Windows.Forms.OpenFileDialog
        $dialog.Title = 'Choose your Super Mario 64 (USA) ROM'
        $dialog.Filter = 'N64 ROM (*.z64)|*.z64|All files|*.*'
        if ($dialog.ShowDialog() -ne 'OK') { exit 1 }
        $chosen = $dialog.FileName
    }
    if (-not (Test-Rom $chosen)) {
        Stop-Build "That isn't the ROM the game is built from. It must be the original USA version in .z64 format, not a randomized one.`nIts SHA-1 should be $romHash."
    }
    if ((Resolve-Path -LiteralPath $chosen).Path -ne $kept) { Copy-Item -LiteralPath $chosen $kept }
}

if (-not (Test-Path "$Msys\usr\bin\bash.exe")) {
    Write-Host 'Building needs MSYS2, a free set of build tools (about 2 GB with its packages, in C:\msys64).'
    if ((Read-Host 'Install it now? (y/n)') -ne 'y') { Stop-Build 'Nothing was installed.' }
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Stop-Build "This PC doesn't have winget, which installs it. Get MSYS2 from https://www.msys2.org, install it in C:\msys64, and run this again."
    }
    winget install --exact --id MSYS2.MSYS2
    if (-not (Test-Path "$Msys\usr\bin\bash.exe")) { Stop-Build "MSYS2 wasn't installed. You can also get it from https://www.msys2.org, install it in C:\msys64, and run this again." }
}
Invoke-Msys "pacman -T $packages > /dev/null"
if ($msysExit) {
    Write-Host "These packages are needed in MSYS2: $packages"
    if ((Read-Host 'Install the missing ones now? (y/n)') -ne 'y') { Stop-Build 'Nothing was installed.' }
    Invoke-Msys "pacman -S --needed --noconfirm $packages"
    if ($msysExit) { Stop-Build "The packages couldn't be installed. Open MSYS2 from the Start menu, run: pacman -Syu`nWhen it's done, run this again." }
}

Write-Host 'Building. The first time takes a few minutes.'
Invoke-Msys 'tools/build.sh > build.log 2>&1'
if ($msysExit) { Stop-Build "The build failed. The end of build.log in this folder says why." }
Invoke-Msys 'tools/package.sh > package.log 2>&1'
if ($msysExit) {
    Stop-Build "The game was built, but it couldn't be put in the dist folder. If the game or its launcher is open, close it and run this again.`nThe end of package.log in this folder says why."
}
Write-Host "Ready to play: $root\dist\SM64 Randomizer"
if (-not $Rom) { Start-Process explorer.exe "`"$root\dist\SM64 Randomizer`"" }
