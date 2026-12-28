# Checks build-from-rom.ps1 when things go wrong, with stand-ins for the build tools, and what share.ps1 packs.
# Usage: powershell -File tests/rando/setup.ps1 <folder for files>. Needs baserom.us.z64 in the source folder. Installs nothing.
param([Parameter(Mandatory)][string]$Out)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot); $script:bad = 0
$place = Join-Path $Out 'setup'
if (Test-Path $place) { Remove-Item $place -Recurse -Force }
New-Item -ItemType Directory -Force "$place\src", "$place\msys\usr\bin", "$place\roms" | Out-Null
Copy-Item "$root\build-from-rom.ps1" "$place\src"
New-Item -ItemType HardLink "$place\roms\my rom.z64" -Target "$root\baserom.us.z64" | Out-Null
function Is($ok, $what, $said) { if ($ok) { "ok   $what" } else { $script:bad++; "FAIL $what. It said:`n$said" } }
function Try-Build($folder, $arguments, $answers, $path = $env:PATH) {
    $before = $env:PATH; $env:PATH = $path; Push-Location $folder
    try { $said = $answers | & "$env:WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -Command "& '$place\src\build-from-rom.ps1' $arguments; exit `$LASTEXITCODE" *>&1 | Out-String; $script:code = $LASTEXITCODE }
    finally { Pop-Location; $env:PATH = $before }
    $said }
# A bash that fails at what $env:FAIL names and does nothing else
Add-Type -OutputType ConsoleApplication -OutputAssembly "$place\msys\usr\bin\bash.exe" -TypeDefinition @'
class Bash { static int Main(string[] a) { string fail = System.Environment.GetEnvironmentVariable("FAIL");
  return fail != "" && fail != null && string.Join(" ", a).Contains(fail) ? 1 : 0; } }
'@
$rom = "-Rom 'my rom.z64'"; $msys = "-Msys '$place\msys'"
$plain = "$env:WINDIR\System32;$env:WINDIR"
$said = Try-Build "$place\roms" "$rom -Msys '$place\none'" 'y' $plain
Is ($said -match 'winget' -and $said -match 'msys2\.org' -and $code -eq 1) 'without winget it says how to get MSYS2' $said
Is (Test-Path "$place\src\baserom.us.z64") 'a ROM named from the current folder is found' $said
$env:FAIL = 'pacman'; $said = Try-Build "$place\roms" "$rom $msys" 'y'
Is ($said -match 'pacman -Syu' -and $code -eq 1) 'packages that fail say to update MSYS2' $said
$env:FAIL = 'build.sh'; $said = Try-Build "$place\roms" "$rom $msys" ''
Is ($said -match 'build\.log' -and $said -match 'build failed' -and $code -eq 1) 'a failed build names its log' $said
$env:FAIL = 'package.sh'; $said = Try-Build "$place\roms" "$rom $msys" ''
Is ($said -match 'built, but' -and $said -match 'package\.log' -and $code -eq 1) 'failed packing names its own log' $said
$env:FAIL = ''
Remove-Item "$place\src\baserom.us.z64" -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory "$place\src\baserom.us.z64" | Out-Null
New-Item -ItemType Directory "$place\src\baserom.us.z64\my rom.z64" | Out-Null
$said = Try-Build "$place\roms" "$rom $msys" ''
Is ($said -match 'went wrong' -and $code -eq 1) 'anything unexpected is explained' $said

$zip = Join-Path $place 'share.zip'
$said = & "$env:WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "$root\share.ps1" -Out $zip *>&1 | Out-String
if (Test-Path $zip) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = [IO.Compression.ZipFile]::OpenRead($zip)
    $names = $z.Entries | ForEach-Object { $_.FullName -replace '^sm64-rando-pc/' }
    $assets = Get-Content "$root\.assets-local.txt" | Select-Object -Skip 1 | ForEach-Object { ($_ -split ' ')[0] }
    $leaked = @($names | Where-Object { $_ -in $assets -or $_ -match '\.(z64|exe|dmp|aiff|m64)$|^(build|dist|\.superpowers|\.git)/' })
    Is ($leaked.Count -eq 0) 'nothing from the ROM is shared' ($leaked | Select-Object -First 5)
    Is ('build-from-rom.ps1' -in $names -and 'Makefile' -in $names -and 'src/rando/rando_place.c' -in $names) 'the source is' ''
    $personal = foreach ($e in $z.Entries | Where-Object { $_.FullName -match '\.(md|c|h|cs|ps1|sh|py)$|Makefile$' }) {
        $r = New-Object IO.StreamReader $e.Open(); $t = $r.ReadToEnd(); $r.Dispose()
        if ($t -match [regex]::Escape("Users\$env:USERNAME")) { "$($e.FullName) has your Windows name" }
        if ($e.FullName -match '\.sh$|Makefile$' -and $t.Contains("`r")) { "$($e.FullName) has Windows line endings" } }
    Is (-not $personal) 'no names or broken line endings in it' ($personal -join "`n")
    $z.Dispose()
} else { Is $false 'share.ps1 makes a zip' $said }
if ($bad) { "FAIL setup: $bad"; exit 1 } else { 'PASS setup' }
