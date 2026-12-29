# Makes a zip of the source to share with friends, who build the game from their own ROM. It has no ROM, and no pictures or sounds from it.
# Run it with: powershell -ExecutionPolicy Bypass -File share.ps1. Changes that aren't committed are left out.
param([string]$Out)
$ErrorActionPreference = 'Stop'
$ask = -not $Out
function Stop-Share([string]$message) {
    Write-Host "`n$message" -ForegroundColor Red
    if ($ask) { Read-Host 'Press Enter to close' | Out-Null }
    exit 1
}
trap { Stop-Share "Something went wrong: $($_.Exception.Message)" }

if (-not $Out) { $Out = Join-Path (Split-Path $PSScriptRoot) 'sm64-rando-pc.zip' }
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Stop-Share 'This needs Git, from https://git-scm.com.' }
if (-not (Test-Path -LiteralPath (Join-Path $PSScriptRoot '.git'))) {
    Stop-Share "This folder isn't a Git copy, so it can't tell the game's own files apart from yours. Share the zip you got instead."
}
# Only what's in Git: the build puts pictures, sounds and levels from the ROM in between the source files.
git -C $PSScriptRoot -c core.autocrlf=false -c core.eol=lf archive --format=zip --prefix=sm64-rando-pc/ "--output=$Out" HEAD
if ($LASTEXITCODE) { Stop-Share "The zip couldn't be made." }
Write-Host "Ready to share: $Out"
if ($ask) { Start-Process explorer.exe "/select,`"$Out`"" }
