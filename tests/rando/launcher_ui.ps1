# Works the real launcher from the release's zip, and starts the real game from it. Saves only in its own folder.
# Run tools/package.sh first. Needs baserom.us.z64 in the source folder.
# Usage: powershell -File tests/rando/launcher_ui.ps1 <folder for pictures and saves> [-Part rom|trouble|options]
param([Parameter(Mandatory)][string]$Out, [ValidateSet('rom', 'trouble', 'options', 'all')][string]$Part = 'all')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing, System.Windows.Forms
Add-Type -ReferencedAssemblies UIAutomationClient, UIAutomationTypes, WindowsBase @'
using System; using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  delegate bool Each(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(Each f, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h, Each f, IntPtr l);
  [DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr h, out int p);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern int GetDlgCtrlID(IntPtr h);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, string l);
  static string Class(IntPtr h) { var s = new System.Text.StringBuilder(99); GetClassName(h, s, 99); return s.ToString(); }
  public static IntPtr FileWindow(int process) { IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { int p; GetWindowThreadProcessId(h, out p); if (p == process && IsWindowVisible(h) && Class(h) == "#32770" && NameBox(h) != IntPtr.Zero) found = h; return found == IntPtr.Zero; }, IntPtr.Zero); return found; }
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
$script:bad = 0
function Is($got, $want, $what) { if ("$got" -ceq "$want") { "ok   $what" } else { $script:bad++; "FAIL $what`: got <$got>, not <$want>" } }
function Open-Launcher { $script:p = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru
  for ($i = 0; $i -lt 100; $i++) { Start-Sleep -Milliseconds 100; $p.Refresh(); if ($p.MainWindowHandle -ne 0) { break } }
  # The window can be there before what's in it
  $seed = New-Object System.Windows.Automation.PropertyCondition($A::AutomationIdProperty, 'Seed')
  for ($i = 0; $i -lt 50; $i++) { $p.Refresh(); $script:h = $p.MainWindowHandle; $script:w = $A::FromHandle($h)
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
  if ($id -eq 'Seed') { $e.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value } else { $e.Current.Name } }
function Set-Seed($v) { (Get-Item2 'Seed' Edit).GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($v); Start-Sleep -Milliseconds 250 }
function List-Value($name) { (Get-Item2 $name ComboBox).GetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()[0].Current.Name }
function Get-Code { $w.FindAll($T::Descendants, [System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.GetCurrentPropertyValue($A::ItemStatusProperty) + '|' + $_.Current.Name } }
function Chosen { (Get-Code | Where-Object { $_ -like 'Selected|*' }) -replace '.*\|' }
function Shot($name) { Start-Sleep -Milliseconds 1300; $r = New-Object Win+R; [void][Win]::GetWindowRect($h, [ref]$r)
  $b = New-Object Drawing.Bitmap ($r.Rt - $r.L), ($r.B - $r.T); $g = [Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc()
  [void][Win]::PrintWindow($h, $dc, 2); $g.ReleaseHdc($dc); $b.Save((Join-Path $Out "$name.png")); $b.Dispose() }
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
function Close-Launcher { [void]$p.CloseMainWindow(); [void]$p.WaitForExit(5000) }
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
  Is $A::FocusedElement.Current.Name 'Choose ROM' 'with its button chosen'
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
  Push-Button 'Start new run'; $g = Wait-Game $true; Start-Sleep 5; $g.Refresh()
  Is ([bool]$g.MainWindowHandle) 'True' 'the game that was made runs'
  Is ((By-Id 'ChangeRom').Current.IsEnabled -eq $true) 'False' 'and its ROM stays while it does'
  $g.Refresh(); [void][Win]::PostMessage($g.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); [void](Wait-Game $false); Start-Sleep 2
  Close-Launcher; Remove-Item $save -Recurse -Force; New-Item -ItemType Directory $save | Out-Null
}
# As when you go to another window and come back
function Switch-Away { foreach ($on in 0, 1) { [void][Win]::PostMessage($h, 6, [IntPtr]$on, [IntPtr]::Zero); Start-Sleep -Milliseconds 400 }; Start-Sleep 1 }
function Close-Game { $g = Wait-Game $true; for ($i = 0; $i -lt 50 -and $g.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 100; $g.Refresh() }
  Start-Sleep 2; [void][Win]::PostMessage($g.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); [void](Wait-Game $false); Start-Sleep 2 }
function Test-Trouble {
  $beside = Join-Path $app 'any name.z64'; $data = Join-Path $app 'game.dat'; $whole = [IO.File]::ReadAllBytes($data)
  New-Item -ItemType HardLink $beside -Target (Join-Path $root 'baserom.us.z64') | Out-Null
  # An impatient second double-click, while the first still makes the game
  $first = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru; $second = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru
  Start-Sleep 6; $open = @($first, $second | Where-Object { -not $_.HasExited })
  Is $open.Count 1 'opening the launcher twice gives one window'
  foreach ($one in $open) { [void]$one.CloseMainWindow(); if (-not $one.WaitForExit(5000)) { $one.Kill() } }
  Open-Launcher; Wait-For 'the game' { (Test-Path $game) -and -not (Asking) }
  $w.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).SetWindowVisualState('Minimized'); Start-Sleep 1
  $again = Start-Process $exe -ArgumentList "--savepath `"$save`"" -PassThru; Start-Sleep 3
  Is "$($again.HasExited) $([Win]::IsIconic($h))" 'True False' 'and brings back the one that was minimized'
  if (-not $again.HasExited) { $again.Kill(); $w.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).SetWindowVisualState('Normal') }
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
$clip = [Windows.Forms.Clipboard]::GetDataObject(); $keep = if ([Windows.Forms.Clipboard]::ContainsText()) { [Windows.Forms.Clipboard]::GetText() }
try {
  if ($Part -in 'rom', 'all') { $runs = Get-ChildItem $save | ForEach-Object { , ($_.FullName, [IO.File]::ReadAllText($_.FullName)) }; Test-Rom; foreach ($r in $runs) { [IO.File]::WriteAllText($r[0], $r[1]) } }
  if ($Part -in 'trouble', 'all') { $runs = Get-ChildItem $save | ForEach-Object { , ($_.FullName, [IO.File]::ReadAllText($_.FullName)) }; Test-Trouble; foreach ($r in $runs) { [IO.File]::WriteAllText($r[0], $r[1]) } }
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
  $code = Get-Text 'Code'; Flip 'Texture fixes'
  Is "$(Chosen) $((Get-Text 'Code') -eq $code)" 'Default True' "and aren't part of a preset or the share code"
  foreach ($about in 'Random swaps the songs*', 'Stars only moves the stars*', '*moneybags*', 'Grab a star and keep playing*', '*hunts you down*') {
    Is ([bool](Get-Code | Where-Object { $_ -like "|$about" })) 'True' "a line says $about" }
  Flip 'Dark mode'; Shot '1-dark'
  Is (Corner '1-dark') 'dark' 'Dark mode makes it dark'
  Is ((Title-Light '1-dark') -ge 8) 'True' 'with light titles'
  Is (Chosen) 'Default' 'and changes no option'
  $list = (Get-Item2 'Final door' ComboBox).GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern); $list.Expand(); Start-Sleep -Milliseconds 500
  $popup = $A::RootElement.FindAll($T::Children, (New-Object System.Windows.Automation.PropertyCondition($A::ProcessIdProperty, $p.Id))) | Where-Object { $_.Current.NativeWindowHandle -ne $h } | Select-Object -First 1
  if (-not $popup) { $popup = $w.FindFirst($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::ClassNameProperty, 'Popup'))) }
  if ($popup) { $main = $h; $script:h = [IntPtr]$popup.Current.NativeWindowHandle; Shot '1-list'; $script:h = $main }
  Is ([bool]$popup) 'True' 'a list opens'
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
  Is (Get-Item2 'Continue' Button).Current.IsEnabled '' 'nothing to continue meanwhile'
  $running = $w.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern); $running.SetWindowVisualState('Normal'); Start-Sleep 1
  Is (Red 'Start new run') 'False' 'Start is not red while the game runs'
  $g.Refresh(); [void][Win]::PostMessage($g.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); [void](Wait-Game $false); Start-Sleep 2
  Is ([Win]::IsIconic($h)) 'False' 'and comes back'
  Is (File-Name 1) 'File 1, Seed 54321, 0 stars, Custom' 'with the new run in its file'
  Push-Button 'Extreme'
  Is (Get-Text 'Note').Substring(0, 32) 'Your changes are for a new run. ' 'changes are for a new run'
  Shot '3-changed'
  Is "$(Red 'New run') $(Red 'Continue')" 'True False' 'so New run is the red button'
  (Get-Item2 'Seed' Edit).SetFocus(); Press 0x0D
  Is "$([bool](Get-Item2 'Erase and start' Button)) $([bool](Get-Process 'SM64 Randomizer Game' -ErrorAction SilentlyContinue))" 'True False' 'and Enter asks before it erases, instead of playing the old run'
  if (Get-Item2 'Cancel' Button) { Push-Button 'Cancel' }
  Flip 'Unlimited draw distance'; Flip 'Texture fixes'
  Push-Button 'Continue'
  $g = Wait-Game $true; Start-Sleep 5
  Is "$((Game-Line) -like '* --draw-far*') $((Game-Line) -like '* --texture-fix*')" 'False True' 'a run you go on with uses them as they are now'
  Is (Read-Run 1) 'layout=2;seed=54321;settings=74606;extras=123;looks=1,1,1,1,1' 'Continue keeps the run as it was'
  $g.Refresh(); [void][Win]::PostMessage($g.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); [void](Wait-Game $false); Start-Sleep 2
  # A new run on a used file asks first. Cancel is the default.
  Push-Button 'New run'
  $said = "$(Get-Text 'AskTitle') $(Get-Text 'AskText')"
  Is ([Spoken]::All -like '*Start over in file 1?*') 'True' 'a screen reader hears the question'
  Is (Get-Item2 'Cancel' Button).Current.HelpText 'Start over in file 1? This erases your run on seed 54321 and its 0 stars.' 'and what Cancel is about'
  Is $said 'Start over in file 1? This erases your run on seed 54321 and its 0 stars.' 'it asks before erasing'
  Is $A::FocusedElement.Current.Name 'Cancel' 'with Cancel chosen'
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
  $g.Refresh(); [void][Win]::PostMessage($g.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); [void](Wait-Game $false); Start-Sleep 2
  Pick-File 3; [void]$p.CloseMainWindow(); [void]$p.WaitForExit(5000)
  # The last choices can be from a version before layouts matched 1.1.2
  $memory = Join-Path $save 'launcher.txt'; [IO.File]::WriteAllText($memory, [IO.File]::ReadAllText($memory).Replace('SMR2-', 'SMR1-'))
  Is ([IO.File]::ReadAllText($memory) -match 'SMR1-11111-') 'True' 'the memory holds an old code'
  [IO.File]::WriteAllText((Join-Path $save 'sm64config.txt'), "fullscreen true`n")
  Open-Launcher
  Is "$(Get-Text 'Seed') $(Chosen)" '11111 Custom' 'it remembers your last choices'
  Is (State 'Fullscreen') 'On' 'and the game''s own fullscreen choice'
  Is "$(State 'Unlimited draw distance') $(State 'Texture fixes')" 'Off On' 'and both of those'
  Shot '4-dark'
  Is "$(State 'Dark mode') $(Corner '4-dark')" 'On dark' 'and dark mode'
  $w.GetCurrentPattern([System.Windows.Automation.TransformPattern]::Pattern).Resize(960, 540)
  Is (Get-Item2 'Start new run' Button).Current.IsOffscreen 'False' 'Start stays in view in a small window'
  Shot '4-small'
  # Four used files, with the longest texts there are
  [void]$p.CloseMainWindow(); [void]$p.WaitForExit(5000)
  foreach ($n in 1..4) { [IO.File]::WriteAllText((Join-Path $save "slot$n.run"), "layout=1`nseed=88888`nsettings=74606`nextras=127`nlooks=1,1,1,1,1`nvisits=`n") }
  Open-Launcher; Shot '6-four-files'
  foreach ($size in 1180, 960) {
    $w.GetCurrentPattern([System.Windows.Automation.TransformPattern]::Pattern).Resize($size, 700); Start-Sleep -Milliseconds 500
    $edge = (Get-Item2 'Extended Moveset' CheckBox).Current.BoundingRectangle.Left - 200
    foreach ($n in 1..4) { $one = $w.FindAll($T::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::RadioButton)))[$n - 1].Current
      $text = $one.BoundingRectangle; Is "$($one.IsOffscreen) $($text.Width -gt 60 -and $text.Right -lt $edge)" 'False True' "File $n is in view at width $size" } }
  }
} finally {
  if ($keep) { [Windows.Forms.Clipboard]::SetText($keep) }
  if ($p -and -not $p.HasExited) { [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(3000)) { $p.Kill() } }
}
if ($bad) { "FAIL launcher window: $bad"; exit 1 } else { 'PASS launcher window' }
