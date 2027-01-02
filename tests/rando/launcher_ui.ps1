# Works the real launcher from the release's zip, and starts the real game from it. Saves only in its own folder.
# Run tools/package.sh first. Needs baserom.us.z64 in the source folder.
# Usage: powershell -File tests/rando/launcher_ui.ps1 <folder for pictures and saves> [-Part rom|trouble|characters|options|update]
param([Parameter(Mandatory)][string]$Out, [ValidateSet('rom', 'trouble', 'characters', 'options', 'update', 'all')][string]$Part = 'all')
$ErrorActionPreference = 'Stop'
if (-not $env:RANDO_UNSEEN -and -not $env:RANDO_SHOW) { # out of sight, unless you want to watch
  $failed = 0
  foreach ($one in $(if ($Part -eq 'all') { 'rom', 'trouble', 'characters', 'options', 'update' } else { $Part })) {
    $as = @(if ($one -in 'characters', 'options') { '--own-clipboard' }) + 'powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath, $Out, '-Part', $one
    python "$PSScriptRoot\unseen.py" @as; if ($LASTEXITCODE) { $failed = 1 } }
  exit $failed
}
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing, System.Windows.Forms
Add-Type -ReferencedAssemblies UIAutomationClient, UIAutomationTypes, WindowsBase @'
using System; using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [StructLayout(LayoutKind.Sequential)] public struct P { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref P p);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  delegate bool Each(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(Each f, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h, Each f, IntPtr l);
  [DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr h, out int p);
  [DllImport("user32.dll")] static extern int GetDlgCtrlID(IntPtr h);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, string l);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int n);
  static IntPtr Find(int process, Func<IntPtr, string, bool> which) { IntPtr found = IntPtr.Zero; // graphics drivers can add windows of their own
    EnumWindows((h, l) => { int p; var s = new System.Text.StringBuilder(99); GetWindowThreadProcessId(h, out p); GetWindowText(h, s, 99);
      if (p == process && which(h, s.ToString())) found = h; return found == IntPtr.Zero; }, IntPtr.Zero); return found; }
  public static IntPtr Launcher(int process) { return Find(process, (h, title) => title == "SM64 Randomizer PC"); }
  public static IntPtr Game(int process) { return Find(process, (h, title) => Class(h) == "SDL_app" && title.StartsWith("Super Mario 64")); }
  public static void Close(IntPtr h) { PostMessage(h, 0x10, IntPtr.Zero, IntPtr.Zero); }
  static string Class(IntPtr h) { var s = new System.Text.StringBuilder(99); GetClassName(h, s, 99); return s.ToString(); }
  public static IntPtr FileWindow(int process) { IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { int p; GetWindowThreadProcessId(h, out p); if (p == process && Class(h) == "#32770" && NameBox(h) != IntPtr.Zero) found = h; return found == IntPtr.Zero; }, IntPtr.Zero); return found; }
  static IntPtr NameBox(IntPtr box) { IntPtr found = IntPtr.Zero;
    EnumChildWindows(box, (h, l) => { if (GetDlgCtrlID(h) == 1148 && Class(h) == "Edit") found = h; return found == IntPtr.Zero; }, IntPtr.Zero); return found; }
  public static void OpenFile(IntPtr box, string path) { SendMessage(NameBox(box), 0xC, IntPtr.Zero, path); PostMessage(box, 0x111, (IntPtr)1, IntPtr.Zero); }
}
public static class Spoken { // what a screen reader is told without asking
  public static string All = "";
  public static void Listen(System.Windows.Automation.AutomationElement window) {
    System.Windows.Automation.Automation.AddAutomationEventHandler(System.Windows.Automation.AutomationElementIdentifiers.LiveRegionChangedEvent, window,
      System.Windows.Automation.TreeScope.Subtree, (s, e) => { lock (All) All += "|" + ((System.Windows.Automation.AutomationElement)s).Current.Name; });
  }
}
'@
[void][Win]::SetProcessDPIAware()
$A = [System.Windows.Automation.AutomationElement]; $T = [System.Windows.Automation.TreeScope]
$root = Split-Path (Split-Path $PSScriptRoot); $app = Join-Path $Out "launcher $Part"; $exe = Join-Path $app 'SM64 Randomizer.exe'; $game = Join-Path $app 'SM64 Randomizer Game.exe'
$save = Join-Path $Out "launcher s$([char]0xE4)ves"
foreach ($old in $save, $app) { if (Test-Path $old) { Remove-Item $old -Recurse -Force } }
Expand-Archive (Join-Path $root 'dist\SM64-Randomizer-PC.zip') $app
New-Item -ItemType Directory -Force $save | Out-Null
$env:RANDO_PICTURE = [IO.Path]::GetFullPath((Join-Path $Out "picture $Part"))
$env:RANDO_UPDATES = 'off' # never GitHub itself
$script:bad = 0
function Is($got, $want, $what) { if ("$got" -ceq "$want") { "ok   $what" } else { $script:bad++; "FAIL $what`: got <$got>, not <$want>" } }
function Open-Launcher { $script:p = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru
  for ($i = 0; $i -lt 100; $i++) { Start-Sleep -Milliseconds 100; if ([Win]::Launcher($p.Id) -ne [IntPtr]::Zero) { break } }
  # The window can be there before what's in it
  $seed = New-Object System.Windows.Automation.PropertyCondition($A::AutomationIdProperty, 'Seed')
  for ($i = 0; $i -lt 50; $i++) { $script:h = [Win]::Launcher($p.Id); $script:w = $A::FromHandle($h)
    if ($w.FindFirst($T::Descendants, $seed)) { Start-Sleep -Milliseconds 500; return }; Start-Sleep -Milliseconds 100 }
  throw 'The launcher stayed empty.' }
function Get-Item2($name, $type) { $c = New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $name)
  if ($type) { $c = New-Object System.Windows.Automation.AndCondition($c, (New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::$type))) }
  $w.FindFirst($T::Descendants, $c) }
function Get-Pattern($e, $name) { $e.GetCurrentPattern([type]"System.Windows.Automation.${name}Pattern"::Pattern) }
function Push-Button($name) { (Get-Item2 $name Button).GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke(); Start-Sleep -Milliseconds 250 }
function Flip($name) { (Get-Item2 $name CheckBox).GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Toggle(); Start-Sleep -Milliseconds 250 }
function State($name) { (Get-Item2 $name CheckBox).GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Current.ToggleState }
function Pick-File($n) { $all = $w.FindAll($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::RadioButton)))
  $all[$n - 1].GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select(); Start-Sleep -Milliseconds 250 }
function File-Name($n) { $w.FindAll($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::RadioButton)))[$n - 1].Current.Name }
function Get-Text($id) { $e = $w.FindFirst($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::AutomationIdProperty, $id))); if (-not $e) { return '' }
  if ($id -eq 'Seed') { $e.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value } else { $e.Current.Name -replace '^Share code ' } }
function Set-Seed($v) { (Get-Item2 'Seed' Edit).GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($v); Start-Sleep -Milliseconds 250 }
function List-Value($name) { (Get-Item2 $name ComboBox).GetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()[0].Current.Name }
function Pick-Item($name, $item) { $list = Get-Item2 $name ComboBox; $open = $list.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern); $open.Expand(); Start-Sleep -Milliseconds 400
  $c = New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $item); $all = $list.FindFirst($T::Descendants, $c)
  $all.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select(); $open.Collapse(); Start-Sleep -Milliseconds 300 }
# The smallest character: one part that draws nothing
$shape = [Convert]::FromBase64String('RFlOT1NCSU44AAAAAAAAAHjaY2FKyWFkAIP7IIKVOT01nw3I4AZiFiAWBcoG+IUEAdWB5YEYpB4AqQcFQQ==')
# One with something to see: a red triangle
$triangle = [Convert]::FromBase64String('RFlOT1NCSU7AAAAAAAAAAHjaY2TMSeHiYgDhEyIiYKyhocEAAsyMZcxA6sZ/BiRQ/1+DAZXPwDANhc/CmMIGZHCxcdwJ8AsJYsxhBPE4YTyQIjYDBkYwrwzEY2FiYIXqfg6l74MIVsZ0kEHcICVALAo0B6wpBSwJxCCDAcVDFwo=')
function Get-Code { $w.FindAll($T::Descendants, [System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.GetCurrentPropertyValue($A::ItemStatusProperty) + '|' + $_.Current.Name } }
function Chosen { (Get-Code | Where-Object { $_ -like 'Selected|*' }) -replace '.*\|' }
# The launcher draws only its inside, so the picture gets the size of the whole window
function Shot($name) { Start-Sleep -Milliseconds 1300; $r = New-Object Win+R; [void][Win]::GetWindowRect($h, [ref]$r); $in = New-Object Win+P; [void][Win]::ClientToScreen($h, [ref]$in)
  Remove-Item "$env:RANDO_PICTURE.png" -ErrorAction SilentlyContinue; [IO.File]::WriteAllText($env:RANDO_PICTURE, '')
  Wait-For "the picture $name" { -not (Test-Path $env:RANDO_PICTURE) }
  $b = New-Object Drawing.Bitmap ($r.Rt - $r.L), ($r.B - $r.T); $g = [Drawing.Graphics]::FromImage($b); $inside = New-Object Drawing.Bitmap "$env:RANDO_PICTURE.png"
  $g.DrawImage($inside, $in.X - $r.L, $in.Y - $r.T, $inside.Width, $inside.Height); $inside.Dispose(); $g.Dispose(); $b.Save((Join-Path $Out "$name.png")); $b.Dispose() }
function Corner { $b = New-Object Drawing.Bitmap (Join-Path $Out "$($args[0]).png"); $c = $b.GetPixel(30, $b.Height - 30); $b.Dispose(); if ($c.GetBrightness() -lt 0.3) { 'dark' } else { 'light' } }
# How bright the brightest dot of File 1's title is, in tenths
function Title-Light { $b = New-Object Drawing.Bitmap (Join-Path $Out "$($args[0]).png"); $most = 0
  foreach ($x in 48..84) { foreach ($y in 62..76) { $most = [Math]::Max($most, $b.GetPixel($x, $y).GetBrightness()) } }; $b.Dispose(); [int][Math]::Floor($most * 10) }
function Wait-Game($running) { for ($i = 0; $i -lt 150; $i++) { $g = Get-Process 'SM64 Randomizer Game' -ErrorAction SilentlyContinue; if ([bool]$g -eq $running) { return $g }; Start-Sleep -Milliseconds 100 } throw "game running is not $running" }
# The red button is the one that Enter presses
function Red($name) { Shot 'red'; $b = New-Object Drawing.Bitmap (Join-Path $Out 'red.png'); $r = New-Object Win+R; [void][Win]::GetWindowRect($h, [ref]$r)
  $at = (Get-Item2 $name Button).Current.BoundingRectangle; $c = $b.GetPixel([int]($at.Left + 24 - $r.L), [int]($at.Top + $at.Height / 2 - $r.T)); $b.Dispose()
  $c.R -gt 150 -and $c.G -lt 90 }
function Press($key) { [void][Win]::PostMessage($h, 0x100, [IntPtr]$key, [IntPtr]::Zero); Start-Sleep -Milliseconds 500 }
function Game-Line { (Get-CimInstance Win32_Process -Filter "Name='SM64 Randomizer Game.exe'").CommandLine }
function Read-Run($n) { (Get-Content (Join-Path $save "slot$n.run")) -join ';' }

if (Get-Process 'SM64 Randomizer Game' -ErrorAction SilentlyContinue) { throw 'Close the game first.' }
[IO.File]::WriteAllText((Join-Path $save 'slot2.run'), "layout=1`nseed=40277`nsettings=78758`nextras=127`nlooks=1,0,1,0,1`nvisits=`n")
[IO.File]::WriteAllText((Join-Path $save 'slot4.run'), "nonsense")
function Wait-For($what, [scriptblock]$ready) { for ($i = 0; $i -lt 150; $i++) { if (& $ready) { return }; Start-Sleep -Milliseconds 100 }; throw "$what never came" }
function Close-Launcher { [Win]::Close([Win]::Launcher($p.Id)); [void]$p.WaitForExit(5000) }
# Presses a button that opens Windows' own file window, and gives it a path
function Choose-Rom($path, $right) {
  Press-Id 'RomPick'
  Wait-For 'the file window' { [Win]::FileWindow($p.Id) -ne [IntPtr]::Zero }
  Start-Sleep -Milliseconds 500; [Win]::OpenFile([Win]::FileWindow($p.Id), $path)
  Wait-For 'the end of the file window' { [Win]::FileWindow($p.Id) -eq [IntPtr]::Zero }
  if ($right) { Wait-For 'the game' { (Get-Item2 'Start new run' Button).Current.IsEnabled } }
  else { Wait-For 'the reason' { (Asking) -and (Get-Text 'RomProblem') } } }
function By-Id($id) { $w.FindFirst($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::AutomationIdProperty, $id))) }
function Press-Id($id) { (By-Id $id).GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke(); Start-Sleep -Milliseconds 300 }
function Asking { [bool](By-Id 'RomPick') }
function Test-Rom {
  $rom = Join-Path $root 'baserom.us.z64'; $bytes = [IO.File]::ReadAllBytes($rom)
  $wrong = Join-Path $save 'wrong.z64'; $turned = Join-Path $save 'turned.n64'
  $bytes[7000000] = $bytes[7000000] -bxor 1; [IO.File]::WriteAllBytes($wrong, $bytes); $bytes[7000000] = $bytes[7000000] -bxor 1
  for ($i = 0; $i -lt $bytes.Length; $i += 4) { [Array]::Reverse($bytes, $i, 4) }; [IO.File]::WriteAllBytes($turned, $bytes)
  Open-Launcher; Wait-For 'the question' { Asking }
  Is (Get-Text 'RomTitle') 'Choose your Super Mario 64 ROM' 'the first time it asks for a ROM'
  Is "$([bool](Get-Item2 'Cancel' Button)) $((Get-Item2 'Start new run' Button).Current.IsEnabled)" 'False False' 'and nothing else works before that'
  Is (By-Id 'RomPick').Current.HasKeyboardFocus 'True' 'with its button chosen'
  Is "$(Get-Text 'RomName') <$(Get-Text 'Note')>" 'None yet <>' 'and nothing about a missing game'
  Is ([bool](By-Id 'CoinView')) 'False' 'there is no Mario without a ROM'
  Shot 'rom-1-first'
  Choose-Rom $wrong $false
  Is "$(Asking) $((Get-Text 'RomProblem') -like "That isn't the right ROM.*")" 'True True' 'a wrong ROM is refused, with the reason'
  Is (Test-Path $game) 'False' 'and makes no game'
  Shot 'rom-2-wrong'
  Switch-Away
  Is "$(Asking) $((Get-Text 'RomProblem') -like "That isn't the right ROM.*")" 'True True' 'and the reason is still there after using another window'
  Choose-Rom $rom $true
  Is "$(Asking) $(Test-Path $game)" 'False True' 'the right one makes the game'
  Is "$(Get-Text 'RomName') $((Get-Item2 'Start new run' Button).Current.IsEnabled)" 'baserom.us.z64 True' 'and the launcher shows which ROM it is'
  Wait-For 'Mario' { By-Id 'CoinView' }
  Is ([bool](By-Id 'RedCoinView')) 'True' 'Mario and the coins come from it'
  Shot 'rom-3-ready'
  $made = (Get-Item $game).LastWriteTime
  Close-Launcher; Open-Launcher; Start-Sleep 1
  Is "$(Asking) $(Get-Text 'RomName') $((Get-Item $game).LastWriteTime -eq $made)" 'False baserom.us.z64 True' 'the next time it goes on without asking'
  Press-Id 'ChangeRom'
  Is "$(Asking) $([bool](Get-Item2 'Cancel' Button))" 'True True' 'another ROM can be chosen, or not'
  Shot 'rom-4-another'
  Choose-Rom $wrong $false
  Is "$(Asking) $((Get-Text 'RomProblem') -like "That isn't the right ROM.*")" 'True True' 'a wrong one is refused there too'
  Push-Button 'Cancel'
  Is "$(Asking) $(Get-Text 'RomName') $((Get-Item2 'Start new run' Button).Current.IsEnabled)" 'False baserom.us.z64 True' 'and the one from before still works'
  Press-Id 'ChangeRom'; Choose-Rom $turned $true
  Is "$(Asking) $(Get-Text 'RomName')" 'False turned.n64' 'an .n64 file works as well'
  Close-Launcher; Remove-Item $game; Open-Launcher; Wait-For 'the game' { (Test-Path $game) -and -not (Asking) }
  Is (Get-Text 'RomName') 'turned.n64' 'a missing game is made again with that ROM, without asking'
  Close-Launcher; [IO.File]::WriteAllText($game, 'an older version'); Open-Launcher; Start-Sleep 3
  Is "$(Asking) $((Get-Item $game).Length -gt 1mb)" 'False True' 'and so is the game after an update'
  Close-Launcher; Remove-Item $game, $turned; Open-Launcher; Wait-For 'the question' { Asking }
  Is (Get-Text 'RomTitle') 'Choose your Super Mario 64 ROM' 'when that ROM is gone too, it asks again'
  Choose-Rom $rom $true
  Push-Button 'Start new run'; $g = Wait-Game $true; Start-Sleep 5
  Is ([Win]::Game($g.Id) -ne [IntPtr]::Zero) 'True' 'the game that was made runs'
  Is ((By-Id 'ChangeRom').Current.IsEnabled -eq $true) 'False' 'and its ROM stays while it does'
  [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 2
  Close-Launcher; Remove-Item $save -Recurse -Force; New-Item -ItemType Directory $save | Out-Null
}
# A pretend GitHub on this computer has a newer launcher
function Test-Update {
  New-Item -ItemType HardLink (Join-Path $app 'my rom.z64') -Target (Join-Path $root 'baserom.us.z64') | Out-Null
  New-Item -ItemType Directory -Force (Join-Path $app 'characters') | Out-Null; [IO.File]::WriteAllBytes((Join-Path $app 'characters\Tri_geo.bin'), $triangle)
  $web = Join-Path $Out 'pretend github'; if (Test-Path $web) { Remove-Item $web -Recurse -Force }
  New-Item -ItemType Directory $web, "$web\new" | Out-Null
  & "$root\launcher\build.ps1" -Out "$web\new" -Version 9.8.7 | Out-Null
  Copy-Item "$app\game.dat" "$web\new"; [IO.File]::WriteAllText("$web\new\README.txt", 'the new readme')
  Compress-Archive "$web\new\*" "$web\SM64-Randomizer-PC.zip"
  $port = Get-Random -Minimum 20000 -Maximum 60000; $home9 = "http://127.0.0.1:$port/"
  $long = "`r`n" + ((1..9 | ForEach-Object { '- ' + 'A long line about something new. ' * 6 }) -join "`r`n")
  function Tell-Latest($digest, $number = '9.8.7', $more = '') { $file = Get-Item "$web\SM64-Randomizer-PC.zip"
    @{ tag_name = "v$number"; body = "**What's new in 9.8.7**`r`n`r`n- The launcher **updates itself**.`r`n- Play as other characters: put them in the ``characters`` folder, and pick one under Looks.$more`r`n`r`n**Updating:** no"
       assets = @(@{ name = $file.Name; size = $file.Length; digest = "sha256:$digest"; browser_download_url = $home9 + $file.Name }) } | ConvertTo-Json -Depth 5 | ForEach-Object { [IO.File]::WriteAllText("$web\latest", $_) } }
  $right = (Get-FileHash "$web\SM64-Randomizer-PC.zip").Hash
  $server = Start-Process python -ArgumentList '-m', 'http.server', $port, '--bind', '127.0.0.1', '--directory', "`"$web`"" -PassThru -WindowStyle Hidden
  try {
    $mineNow = (Get-Content (Join-Path $root 'launcher\version.txt') -Raw).Trim()
    $env:RANDO_UPDATES = $home9 + 'latest'; Tell-Latest $right $mineNow
    Open-Launcher; Wait-For 'the game' { (Test-Path $game) -and -not (Asking) }; Start-Sleep 2
    Is "$([bool](By-Id 'AskText'))" 'False' 'nothing is asked when there is no newer version'
    $was = Get-Text 'Version'; Shot 'update-0-version'; Close-Launcher
    Tell-Latest ('0' * 64)
    $mine = { (Get-ChildItem $app -Recurse -File | Where-Object Name -notlike 'SM64 Randomizer Game.exe' | Sort-Object FullName | ForEach-Object { $_.Name + (Get-FileHash $_.FullName).Hash }) -join ' ' }; $before = & $mine
    Open-Launcher; Wait-For 'the question' { By-Id 'AskYes' }
    Is (Get-Text 'AskTitle') 'Version 9.8.7 is out' 'a newer version is offered on opening'
    Is ((Get-Text 'AskText') -like "You have $($was -replace 'Version ').*updates itself.*") 'True' 'with what is new'
    Is "$((By-Id 'AskNo').Current.HasKeyboardFocus)" 'True' 'and Enter leaves it for later'
    Shot 'update-1-light'; Push-Button 'Later'
    Is "$([bool](By-Id 'AskText')) $((Get-Item2 'Start new run' Button).Current.IsEnabled)" 'False True' 'Later goes on as always'
    Flip 'Dark mode'; Close-Launcher
    Open-Launcher; Wait-For 'the question' { By-Id 'AskYes' }; Shot 'update-2-dark'
    Press-Id 'AskYes'; Wait-For 'the reason' { (Get-Text 'AskTitle') -eq "The update didn't work" }
    Is ((Get-Text 'AskText') -like "The download didn't arrive whole.*") 'True' 'a damaged download is explained'
    Shot 'update-3-failed'; Push-Button 'Keep playing'
    Is "$((& $mine) -ceq $before) $((Get-Item2 'Start new run' Button).Current.IsEnabled)" 'True True' 'changes nothing, and you can keep playing'
    Close-Launcher
    # The most news there can be, in a small window
    Tell-Latest ('0' * 64) '9.8.7' $long; Open-Launcher; Wait-For 'the question' { By-Id 'AskYes' }
    $w.GetCurrentPattern([System.Windows.Automation.TransformPattern]::Pattern).Resize(960, 540); Start-Sleep -Milliseconds 500; Shot 'update-5-small'
    $r = New-Object Win+R; [void][Win]::GetWindowRect($h, [ref]$r)
    Is ((By-Id 'AskYes').Current.BoundingRectangle.Bottom -lt $r.B - 20 -and (By-Id 'AskTitle').Current.BoundingRectangle.Top -gt $r.T + 30) 'True' 'the buttons stay in view with a lot of news'
    Close-Launcher
    # A release whose game can't be made has to be able to get the next one
    $data = Join-Path $app 'game.dat'; $whole = [IO.File]::ReadAllBytes($data); $kept = [IO.File]::ReadAllBytes($game); $time = (Get-Item $game).LastWriteTime
    [IO.File]::WriteAllText($data, 'broken'); Remove-Item $game
    Open-Launcher; Wait-For 'the question' { By-Id 'AskYes' }
    Is "$(Get-Text 'AskTitle') $(Asking)" 'Version 9.8.7 is out False' 'an update is offered when the game is damaged'
    Switch-Away; Is "$([bool](By-Id 'AskYes')) $(Asking)" 'True False' 'and stays after using another window'
    Push-Button 'Later'
    Is "$(Asking) $((Get-Text 'RomProblem') -like 'game.dat is damaged.*')" 'True True' 'Later brings the reason back'
    Close-Launcher; Open-Launcher; Wait-For 'the question' { By-Id 'AskYes' }; Press-Id 'AskYes'
    Wait-For 'the reason' { (Get-Text 'AskTitle') -eq "The update didn't work" }; Push-Button 'Keep playing'
    Is "$(Asking) $((Get-Text 'RomProblem') -like 'game.dat is damaged.*')" 'True True' 'and so does an update that fails'
    Close-Launcher; [IO.File]::WriteAllBytes($data, $whole); [IO.File]::WriteAllBytes($game, $kept); (Get-Item $game).LastWriteTime = $time
    Tell-Latest $right
    $made = (Get-Item $game).LastWriteTime; Open-Launcher; Wait-For 'the question' { By-Id 'AskYes' }
    Press-Id 'AskYes'; if (-not $p.WaitForExit(20000)) { throw 'The old launcher stayed.' }
    $script:p = $null
    Wait-For 'the new launcher' { $script:p = Get-Process 'SM64 Randomizer' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe -and [Win]::Launcher($_.Id) -ne [IntPtr]::Zero } | Select-Object -First 1; [bool]$script:p }
    Start-Sleep 3; $script:h = [Win]::Launcher($p.Id); $script:w = $A::FromHandle($h)
    Is (Get-Text 'Version') 'Version 9.8.7' 'the new version opens by itself'
    Is "$([bool](By-Id 'AskText')) $(Asking) $(State 'Dark mode')" 'False False On' 'asks nothing more, and still has your choices from the same save folder'
    Is ([IO.File]::ReadAllText((Join-Path $app 'README.txt'))) 'the new readme' 'its other files came too'
    Is "$(Test-Path (Join-Path $app 'characters\Tri_geo.bin')) $(Test-Path (Join-Path $app 'my rom.z64')) $((Get-Item $game).LastWriteTime -eq $made)" 'True True True' 'characters, ROM and game are still there'
    Is @(Get-ChildItem $app -Filter '*-version').Count 0 'and nothing is left over'
    Shot 'update-4-done'; Close-Launcher
  } finally { Stop-Process $server; $env:RANDO_UPDATES = 'off' } }
# As when you go to another window and come back
function Switch-Away { foreach ($on in 0, 1) { [void][Win]::PostMessage($h, 6, [IntPtr]$on, [IntPtr]::Zero); Start-Sleep -Milliseconds 400 }; Start-Sleep 1 }
function Close-Game { $g = Wait-Game $true; for ($i = 0; $i -lt 50 -and [Win]::Game($g.Id) -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 100 }
  Start-Sleep 2; [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 2 }
function Test-Trouble {
  $beside = Join-Path $app 'any name.z64'; $data = Join-Path $app 'game.dat'; $whole = [IO.File]::ReadAllBytes($data)
  New-Item -ItemType HardLink $beside -Target (Join-Path $root 'baserom.us.z64') | Out-Null
  # An impatient second double-click, while the first still makes the game
  $first = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru; $second = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru
  Start-Sleep 6; $open = @($first, $second | Where-Object { -not $_.HasExited })
  Is $open.Count 1 'opening the launcher twice gives one window'
  foreach ($one in $open) { [Win]::Close([Win]::Launcher($one.Id)); if (-not $one.WaitForExit(5000)) { $one.Kill() } }
  Open-Launcher; Wait-For 'the game' { (Test-Path $game) -and -not (Asking) }
  $w.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).SetWindowVisualState('Minimized'); Start-Sleep 1
  $again = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru; Start-Sleep 3
  Is "$($again.HasExited) $([Win]::IsIconic($h))" 'True False' 'and brings back the one that was minimized'
  if (-not $again.HasExited) { $again.Kill(); $w.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).SetWindowVisualState('Normal') }
  # What the game says is shown here, not in a message box
  $stars = Join-Path $save 'sm64_save_file.bin'; [IO.File]::WriteAllText($stars, 'short')
  Pick-File 2; Push-Button 'Continue'
  Wait-For 'what the game says' { (Get-Text 'AskText') -like "*stars can't be read*" }
  Is "$(Get-Text 'AskTitle') $([bool](By-Id 'AskYes')) $([Win]::IsIconic($h))" "The game couldn't go on False False" 'a star file that is damaged is explained in the launcher'
  Shot 'told'; Push-Button 'OK'
  Is "$([bool](By-Id 'AskText')) $([IO.File]::ReadAllText($stars))" 'False short' 'OK closes it, and the file is left alone'
  Remove-Item $stars; Pick-File 2
  # And what it asks, which play_saves.py makes the game do for real
  $told = Join-Path ([IO.Path]::GetTempPath()) "sm64-randomizer-$($p.Id).txt"
  function Read-Told { $f = New-Object IO.FileStream $told, 'Open', 'ReadWrite', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $f; $r.ReadToEnd(); $r.Close() }
  function Write-Told($t) { $f = New-Object IO.FileStream $told, 'Open', 'ReadWrite', 'ReadWrite, Delete'; $b = [Text.Encoding]::UTF8.GetBytes($t); $f.Write($b, 0, $b.Length); $f.Close() }
  foreach ($answer in 'Try again', 'Close anyway') {
    Push-Button 'Continue'; $g = Wait-Game $true; Start-Sleep 5
    Write-Told "ask`nIt can't be saved."; Wait-For 'the question' { By-Id 'AskYes' }
    Is (Get-Text 'AskTitle') "Your progress isn't saved yet" 'a question from the game is asked in the launcher'
    Push-Button $answer; Start-Sleep -Milliseconds 1500  # it looks for messages every second
    Is (Read-Told) @{ 'Try again' = 'retry'; 'Close anyway' = 'close' }[$answer] "and the game gets the answer $answer"
    [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 2 }
  # The launcher can hear why the game stops just before it's gone
  Push-Button 'Continue'; $g = Wait-Game $true; Start-Sleep 5
  Write-Told "stop`nIt's broken."; Wait-For 'the reason' { (Get-Text 'AskText') -eq "It's broken." }
  [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 3
  Is (Get-Text 'AskText') "It's broken." 'why the game stopped stays there until it is read'
  if (By-Id 'AskText') { Push-Button 'OK' }
  Remove-Item "$save\sm64_save_file.*"; Pick-File 1
  # As a virus scanner would, while the launcher is open
  Remove-Item $game; Push-Button 'Start new run'
  $g = $null; try { $g = Wait-Game $true } catch { }
  Is ([bool]$g) 'True' 'a game that disappeared is made again, and starts'
  if ($g) { Close-Game }
  # An update that is unzipped while the old game still runs
  if (-not (Test-Path $game)) { Switch-Away; Start-Sleep 3 }
  Push-Button 'Continue'; [void](Wait-Game $true)
  $other = [byte[]]$whole.Clone(); $other[12] = $other[12] -bxor 1; [IO.File]::WriteAllBytes($data, $other)
  Close-Game; Wait-For 'the update' { Asking }
  Is ((Get-Text 'RomProblem') -like 'game.dat is damaged*') 'True' 'an update that came while playing is used once the game closes'
  Close-Launcher
  [Array]::Clear($other, 0, 512); [IO.File]::WriteAllBytes($data, $other); Open-Launcher
  Is "$($p.HasExited) $((Get-Text 'RomProblem') -like 'game.dat is damaged*')" 'False True' 'a damaged game.dat is explained'
  Close-Launcher; [IO.File]::WriteAllBytes($data, $whole); Remove-Item $beside, $save -Recurse -Force; New-Item -ItemType Directory $save | Out-Null
}
# Whether the red triangle is there
function Is-Drawn($picture) { $b = New-Object Drawing.Bitmap (Join-Path $Out "$picture.png"); $red = 0
  for ($x = 0; $x -lt $b.Width / 2; $x += 4) { for ($y = 0; $y -lt $b.Height; $y += 4) { $c = $b.GetPixel($x, $y); if ($c.R -gt 90 -and $c.G -lt 40 -and $c.B -lt 40) { $red++ } } }; $b.Dispose()
  $red -gt 100 }
function Test-Characters {
  $cast = Join-Path $app 'characters'
  New-Item -ItemType HardLink (Join-Path $app 'any name.z64') -Target (Join-Path $root 'baserom.us.z64') | Out-Null
  Open-Launcher; Wait-For 'the game' { (Test-Path $game) -and -not (Asking) }
  [Spoken]::Listen($w); Pick-File 1; Set-Seed '54321'
  Is "$(Test-Path $cast) $(List-Value 'Character') $([bool](By-Id 'SomeoneName'))" 'True Mario False' 'there is a characters folder, and you are Mario'
  $plain = Get-Text 'Code'
  foreach ($one in 'peach', 'Toon_Link') { [IO.File]::WriteAllBytes("$cast\${one}_geo.bin", $shape) }
  Switch-Away; Pick-Item 'Character' 'Peach'; $hers = Get-Text 'Code'
  Is "$(List-Value 'Character') $(Get-Text 'SomeoneName') $($hers -like "$plain-?????") $($hers -match 'peach')" 'Peach Peach True False' 'a new character is in the list, and in the code without a name'
  Shot 'who-1-peach'
  [IO.File]::WriteAllBytes("$cast\Luigi_geo.bin", $triangle); Switch-Away; Pick-Item 'Character' 'Luigi'
  Is "$([bool](By-Id 'SomeoneName')) $((By-Id 'MarioView').Current.Name)" 'False Luigi' 'a character with something to see is drawn'
  Shot 'who-1-model'; Is (Is-Drawn 'who-1-model') 'True' 'in its own color'
  Close-Launcher; Open-Launcher; Wait-For 'the model' { (By-Id 'MarioView').Current.Name -eq 'Luigi' }
  Is "$(List-Value 'Character') $([bool](By-Id 'SomeoneName'))" 'Luigi False' 'and still there when the launcher is opened again'
  Start-Sleep 2; Shot 'who-1-again'; Is (Is-Drawn 'who-1-again') 'True' 'and drawn'
  [Spoken]::Listen($w)
  Pick-Item 'Character' 'Peach'; Is (Get-Text 'SomeoneName') 'Peach' 'and one without is just a name'
  Set-Seed '54322'; Is ((Get-Text 'Code').Substring($plain.Length) -ceq $hers.Substring($plain.Length)) 'False' 'another seed has another ending'
  Pick-Item 'Character' 'Mario'; Is (Get-Text 'Code') $plain.Replace('54321', '54322') 'Mario has none'
  [Windows.Forms.Clipboard]::SetText($hers); Push-Button 'Paste'
  Is "$(List-Value 'Character') $(Get-Text 'SomeoneName') $((Get-Text 'Code') -ceq $hers) $([bool](By-Id 'MarioView'))" 'Surprise ? True False' 'a pasted code keeps the secret'
  Is ([bool](Get-Code | Where-Object { $_ -match 'You''ll play as|Playing as Peach' })) 'False' 'nowhere in the window'
  Start-Sleep -Milliseconds 500; Is ([Spoken]::All -like "*You'll see who in the game*") 'True' 'and a screen reader only hears that there is one'
  Shot 'who-2-secret'
  Close-Launcher; Is ([IO.File]::ReadAllText((Join-Path $save 'launcher.txt')) -match 'peach') 'False' 'nor in what the launcher remembers'
  Open-Launcher; [Spoken]::Listen($w); Is "$(List-Value 'Character') $((Get-Text 'Code') -ceq $hers)" 'Surprise True' 'it is still a secret the next time'
  Remove-Item "$cast\peach_geo.bin"; Switch-Away
  Is "$(Get-Text 'WhoHelp') $([bool](By-Id 'SomeoneName'))" "You don't have the character your friend picked, so you'll play as Mario. False" 'without that character you are Mario'
  Shot 'who-3-missing'
  [IO.File]::WriteAllText("$cast\Peach.bin", 'hello'); Switch-Away; Pick-File 3
  Push-Button 'Start new run'; Wait-For 'what the game says' { (Get-Text 'AskText') -like '*can''t be used here*' }
  Is ([bool](Get-Code | Where-Object { $_ -match 'peach' })) 'False' 'a broken secret character is still a secret'; Push-Button 'OK'
  Is "$(List-Value 'Character') $(Get-Text 'SomeoneName')" 'Surprise ?' 'after that too'
  [IO.File]::WriteAllBytes("$cast\Peach.bin", $shape); Switch-Away
  Push-Button 'Start new run'; $g = Wait-Game $true; Start-Sleep 3
  Is "$((Game-Line) -like '*--play-as "Peach" --character*Peach.bin"*') $((Read-Run 3) -like '*;character=Peach')" 'True True' 'the game plays as the secret character'
  Close-Game; Is "$(List-Value 'Character') $(Get-Text 'Code')" "Peach $hers" 'and then it is no secret any more'
  Pick-Item 'Character' 'Toon Link'
  Is "$(Red 'Continue') $(Get-Text 'Note')" 'True ' 'another character needs no new run'
  Push-Button 'Continue'; Close-Game
  Is "$((Read-Run 3) -like '*seed=54321;*;character=Toon Link') $(List-Value 'Character')" 'True Toon Link' 'the run goes on with them'
  Remove-Item "$cast\Toon_Link_geo.bin"; Switch-Away
  Is "$(List-Value 'Character') $(Get-Text 'WhoHelp')" "Toon Link You don't have Toon Link, so you'll play as Mario." 'a run knows who is missing'
  Push-Button 'Continue'; Close-Game
  Is ((Read-Run 3) -like '*;character=Toon Link') 'True' 'and still does after playing as Mario'
  [IO.File]::WriteAllText("$cast\Broken_geo.bin", 'hello'); Switch-Away; Pick-Item 'Character' 'Broken'; Push-Button 'Continue'
  Wait-For 'what the game says' { (Get-Text 'AskText') -like "*character can't be used*" }; Push-Button 'OK'
  Is ((Read-Run 3) -like '*seed=54321;*;character=Toon Link') 'True' 'a broken character is explained, and the run is left alone'
  Remove-Item "$cast\*.bin"; Remove-Item "$save\slot3.run", "$save\sm64_save_file.*" -ErrorAction SilentlyContinue; Switch-Away
  [Windows.Forms.Clipboard]::SetText($plain); Push-Button 'Paste'
  Is "$(List-Value 'Character') $(Get-Text 'Code')" "Mario $plain" "a code without a character is Mario's"
  Close-Launcher
}
$keep = if ($env:RANDO_SHOW -and [Windows.Forms.Clipboard]::ContainsText()) { [Windows.Forms.Clipboard]::GetText() }
try {
  if ($Part -in 'rom', 'all') { $runs = Get-ChildItem $save | ForEach-Object { , ($_.FullName, [IO.File]::ReadAllText($_.FullName)) }; Test-Rom; foreach ($r in $runs) { [IO.File]::WriteAllText($r[0], $r[1]) } }
  if ($Part -in 'trouble', 'all') { $runs = Get-ChildItem $save | ForEach-Object { , ($_.FullName, [IO.File]::ReadAllText($_.FullName)) }; Test-Trouble; foreach ($r in $runs) { [IO.File]::WriteAllText($r[0], $r[1]) } }
  if ($Part -in 'update', 'all') { Test-Update }
  if ($Part -in 'characters', 'all') { Test-Characters }
  if ($Part -in 'options', 'all') {
  Remove-Item $game -ErrorAction SilentlyContinue
  New-Item -ItemType HardLink (Join-Path $app 'any name.z64') -Target (Join-Path $root 'baserom.us.z64') | Out-Null
  Open-Launcher; Wait-For 'the game' { (Test-Path $game) -and -not (Asking) }
  Is (Get-Text 'RomName') 'any name.z64' 'a ROM beside the launcher is used without asking'
  Is (Chosen) 'Default' 'starts on Default'
  Is ([bool](By-Id 'LooksHint')) 'True' 'which has the original colors, and says how to change them'
  Push-Button 'Default Plus'; Is ([bool](By-Id 'LooksHint')) 'False' 'a preset with colors needs no hint'; Shot 'looks-plus'; Push-Button 'Default'
  [Spoken]::Listen($w)
  Shot '1-start'
  Is "$(State 'Dark mode') $(Corner '1-start')" 'Off light' 'starts light'
  $sun = (Get-Item2 'Dark mode' CheckBox).Current.BoundingRectangle; $options = (Get-Item2 'Extended Moveset' CheckBox).Current.BoundingRectangle.Left - 300
  Is "$($sun.Right -lt $options) $($sun.Width -gt 40)" 'True True' 'the sun and moon are on the left, away from the options'
  Is "$(State 'Unlimited draw distance') $(State 'Texture fixes')" 'On On' 'draw distance and texture fixes start on'
  Is (State 'Free camera') 'Off' 'and the free camera off'
  $code = Get-Text 'Code'; Flip 'Texture fixes'; Flip 'Free camera'
  Is "$(Chosen) $((Get-Text 'Code') -eq $code)" 'Default True' "and aren't part of a preset or the share code"
  foreach ($about in 'Random swaps the songs*', 'Stars only moves the stars*', '*moneybags*', 'Grab a star and keep playing*', '*hunts you down*') {
    Is ([bool](Get-Code | Where-Object { $_ -like "|$about" })) 'True' "a line says $about" }
  Flip 'Dark mode'; Shot '1-dark'
  Is (Corner '1-dark') 'dark' 'Dark mode makes it dark'
  Is ((Title-Light '1-dark') -ge 8) 'True' 'with light titles'
  Is (Chosen) 'Default' 'and changes no option'
  $list = (Get-Item2 'Final door' ComboBox).GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern); $list.Expand(); Start-Sleep -Milliseconds 500
  Is $list.Current.ExpandCollapseState 'Expanded' 'a list opens'
  $list.Collapse(); Start-Sleep -Milliseconds 250
  Push-Button 'Easy'
  Is "$(Chosen) $(List-Value 'Star doors') $(List-Value 'Nonstop')" 'Easy No stars On' 'a preset moves the options'
  Flip 'Skip popups'
  Is "$(Chosen) $(State 'Skip popups')" 'Custom Off' 'changing a switch makes it Custom'
  Shot '2-custom'
  Flip 'Skip popups'
  Is (Chosen) 'Easy' 'changing it back is Easy again'
  Push-Button 'Calm'
  Is (Get-Item2 'Leaving a level' ComboBox).Current.IsEnabled 'False' 'no exits choice while levels are not shuffled'
  Pick-File 2
  Is "$(Get-Text 'Seed') $(Chosen)" '40277 Sprint' 'a used file shows its own run'
  Is (File-Name 2) 'File 2, Seed 40277, 0 stars, Sprint' 'and says so'
  Pick-File 3
  Is (Chosen) 'Calm' 'an empty file shows your own choices'
  Pick-File 4
  Is (Get-Text 'Note') "This file's run is damaged, or from a newer version of the game." 'a damaged run'
  Is ([bool](Get-Item2 'Continue' Button)) 'False' 'which cannot be continued'
  Pick-File 1
  [Windows.Forms.Clipboard]::SetText('hello'); Push-Button 'Paste'
  Is (Get-Text 'Note').Substring(0, 39) "That doesn't look like a share code. Co" 'a wrong code'
  Start-Sleep -Milliseconds 500; Is ([Spoken]::All -like "*That doesn't look like a share code*") 'True' 'which a screen reader says'
  [Windows.Forms.Clipboard]::SetText('SMR2-00777-222580-65'); Push-Button 'Paste'
  Is "$(Get-Text 'Seed') $(State 'Keep progress') $(State 'Extended Moveset') $(State 'Respawning Koopa Shell blocks')" '777 Off On On' 'a pasted code'
  Set-Seed '54321'; Push-Button 'Copy'
  Is ([Windows.Forms.Clipboard]::GetText()) 'SMR2-54321-222580-65' 'a copied code'
  Push-Button 'Default Plus'; Flip 'Easy airborne coins'
  Push-Button 'Start new run'
  $g = Wait-Game $true; Start-Sleep 5
  Is ([Win]::IsIconic($h)) 'True' 'the launcher steps aside'
  Is (Read-Run 1) 'layout=2;seed=54321;settings=74606;extras=123;looks=1,1,1,1,1' 'the game started that run'
  Is "$((Game-Line) -like '* --draw-far*') $((Game-Line) -like '* --texture-fix*')" 'True False' 'with the draw distance, and without the texture fixes'
  Is ((Game-Line) -like '* --free-camera*') 'True' 'and with the free camera'
  Is (Get-Item2 'Continue' Button).Current.IsEnabled '' 'nothing to continue meanwhile'
  $running = $w.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern); $running.SetWindowVisualState('Normal'); Start-Sleep 1
  Is (Red 'Start new run') 'False' 'Start is not red while the game runs'
  [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 2
  Is ([Win]::IsIconic($h)) 'False' 'and comes back'
  Is (File-Name 1) 'File 1, Seed 54321, 0 stars, Custom' 'with the new run in its file'
  Push-Button 'Extreme'
  Is (Get-Text 'Note').Substring(0, 32) 'Your changes are for a new run. ' 'changes are for a new run'
  Shot '3-changed'
  Is "$(Red 'New run') $(Red 'Continue')" 'True False' 'so New run is the red button'
  (Get-Item2 'Seed' Edit).SetFocus(); Press 0x0D
  Is "$([bool](Get-Item2 'Erase and start' Button)) $([bool](Get-Process 'SM64 Randomizer Game' -ErrorAction SilentlyContinue))" 'True False' 'and Enter asks before it erases, instead of playing the old run'
  if (Get-Item2 'Cancel' Button) { Push-Button 'Cancel' }
  Is (State 'Free camera') 'On' 'the game remembered the free camera'
  Flip 'Unlimited draw distance'; Flip 'Texture fixes'; Flip 'Free camera'
  Push-Button 'Continue'
  $g = Wait-Game $true; Start-Sleep 5
  Is "$((Game-Line) -like '* --draw-far*') $((Game-Line) -like '* --texture-fix*')" 'False True' 'a run you go on with uses them as they are now'
  Is ((Game-Line) -like '* --original-camera*') 'True' 'with the original camera again'
  Is (Read-Run 1) 'layout=2;seed=54321;settings=74606;extras=123;looks=1,1,1,1,1' 'Continue keeps the run as it was'
  [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 2
  # A new run on a used file asks first. Cancel is the default.
  Push-Button 'New run'
  $said = "$(Get-Text 'AskTitle') $(Get-Text 'AskText')"
  Is ([Spoken]::All -like '*Start over in file 1?*') 'True' 'a screen reader hears the question'
  Is (Get-Item2 'Cancel' Button).Current.HelpText 'Start over in file 1? This erases your run on seed 54321 and its 0 stars.' 'and what Cancel is about'
  Is $said 'Start over in file 1? This erases your run on seed 54321 and its 0 stars.' 'it asks before erasing'
  Is (Get-Item2 'Cancel' Button).Current.HasKeyboardFocus 'True' 'with Cancel chosen'
  Is (Get-Item2 'Continue' Button).Current.IsEnabled 'False' 'and nothing behind it can be pressed'
  Shot '5-ask-dark'
  Push-Button 'Cancel'
  Is "$([bool](Get-Item2 'Erase and start' Button)) $((Get-Item2 'Continue' Button).Current.IsEnabled)" 'False True' 'Cancel closes it'
  Is (Read-Run 1).Substring(0, 19) 'layout=2;seed=54321' 'and keeps the run'
  Flip 'Dark mode'; Push-Button 'New run'; Shot '5-ask-light'
  $key = [Win]::PostMessage($h, 0x100, [IntPtr]0x1B, [IntPtr]::Zero); Start-Sleep -Milliseconds 400
  Is ([bool](Get-Item2 'Erase and start' Button)) 'False' 'Escape closes it too'
  Flip 'Dark mode'; Set-Seed '11111'; Push-Button 'New run'; Push-Button 'Erase and start'
  $g = Wait-Game $true; Start-Sleep 5
  Is (Read-Run 1).Substring(0, 19) 'layout=2;seed=11111' 'Erase and start starts the new run'
  [Win]::Close([Win]::Game($g.Id)); [void](Wait-Game $false); Start-Sleep 2
  Pick-File 3; [Win]::Close([Win]::Launcher($p.Id)); [void]$p.WaitForExit(5000)
  # The last choices can be from a version before layouts matched 1.1.2
  $memory = Join-Path $save 'launcher.txt'; [IO.File]::WriteAllText($memory, [IO.File]::ReadAllText($memory).Replace('SMR2-', 'SMR1-'))
  Is ([IO.File]::ReadAllText($memory) -match 'SMR1-11111-') 'True' 'the memory holds an old code'
  [IO.File]::WriteAllText((Join-Path $save 'sm64config.txt'), "fullscreen true`nbettercam_enable true`n")
  Open-Launcher
  Is "$(Get-Text 'Seed') $(Chosen)" '11111 Custom' 'it remembers your last choices'
  Is "$(State 'Fullscreen') $(State 'Free camera')" 'On On' 'and what was chosen in the game'
  Is "$(State 'Unlimited draw distance') $(State 'Texture fixes')" 'Off On' 'and both of those'
  Shot '4-dark'
  Is "$(State 'Dark mode') $(Corner '4-dark')" 'On dark' 'and dark mode'
  $w.GetCurrentPattern([System.Windows.Automation.TransformPattern]::Pattern).Resize(960, 540)
  Is (Get-Item2 'Start new run' Button).Current.IsOffscreen 'False' 'Start stays in view in a small window'
  Shot '4-small'
  # Four used files, with the longest texts there are
  [Win]::Close([Win]::Launcher($p.Id)); [void]$p.WaitForExit(5000)
  foreach ($n in 1..4) { [IO.File]::WriteAllText((Join-Path $save "slot$n.run"), "layout=1`nseed=88888`nsettings=74606`nextras=127`nlooks=1,1,1,1,1`nvisits=`n") }
  foreach ($n in 1, 3) { [IO.File]::AppendAllText((Join-Path $save "slot$n.run"), "beaten=1`n") }
  Open-Launcher; Shot '6-four-files'
  Is "$(File-Name 1); $(File-Name 2)" 'File 1, Beaten, Seed 88888, 0 stars, Default Plus; File 2, Seed 88888, 0 stars, Default Plus' 'a beaten file says so'
  Is (Get-Item2 'Continue' Button).Current.IsEnabled 'True' 'and can still be continued'
  foreach ($size in 1180, 960) {
    $w.GetCurrentPattern([System.Windows.Automation.TransformPattern]::Pattern).Resize($size, 700); Start-Sleep -Milliseconds 500
    $edge = (Get-Item2 'Extended Moveset' CheckBox).Current.BoundingRectangle.Left - 200
    foreach ($n in 1..4) { $one = $w.FindAll($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::RadioButton)))[$n - 1].Current
      $text = $one.BoundingRectangle; Is "$($one.IsOffscreen) $($text.Width -gt 60 -and $text.Right -lt $edge)" 'False True' "File $n is in view at width $size" } }
  }
} finally {
  if ($keep) { [Windows.Forms.Clipboard]::SetText($keep) }
  if ($p -and -not $p.HasExited) { [Win]::Close([Win]::Launcher($p.Id)); if (-not $p.WaitForExit(3000)) { $p.Kill() } }
}
if ($bad) { "FAIL launcher window: $bad"; exit 1 } else { 'PASS launcher window' }
