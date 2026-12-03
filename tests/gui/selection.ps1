# selection.ps1 - clicks with Ctrl/Shift, keyboard focus, type-to-find, Enter, and the selection
# kept or restored after Up, Back and F5. Works on a small folder it creates, so rows are known.
#
# Not covered here: Shift+arrows, Ctrl+arrows and Ctrl+A read the real keyboard state
# (GetKeyState), which posted messages can't set; the unit tests in selection_test.cpp cover them.
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [string]$Out, [switch]$SkipWsl)
. "$PSScriptRoot\common.ps1"
Initialize-GuiTest 'selection'

$WM_CHAR = 0x0102; $MK_LBUTTON = 1; $MK_SHIFT = 4; $MK_CONTROL = 8

# Folders come first, sorted: alpha, bravo, charlie, delta; then the files echo.txt, foxtrot.txt.
$root = Join-Path $script:Out 'tree'
Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue
foreach ($d in 'alpha', 'bravo', 'charlie', 'delta') { New-Item -ItemType Directory -Force (Join-Path $root $d) | Out-Null }
foreach ($f in 'echo.txt', 'foxtrot.txt') { Set-Content -Path (Join-Path $root $f) -Value 'x' }
New-Item -ItemType Directory -Force (Join-Path $root 'charlie\inner') | Out-Null

function Row-Y([int]$Row) { Px (26 + 24 * $Row + 12) }   # 26-DIP header, 24-DIP rows
function Click-Row([int]$Row, [int]$Keys = 0) {
    $lp = MakeLParam (Px 60) (Row-Y $Row)
    Post $script:List $WM_LBUTTONDOWN ($MK_LBUTTON -bor $Keys) $lp
    Post $script:List $WM_LBUTTONUP $Keys $lp
}
function Key([int]$Vk) { Post $script:List $WM_KEYDOWN $Vk 0 }
function Wait-Status([string]$Like) { Wait-Until { (Get-StatusText) -like $Like } 2000 }

Start-Ffm $root
Check (Wait-Title 'tree - ffm') 'opens the test folder' "title [$(Get-Title)]"
Check ((Get-StatusText) -like '6 items    listed*') 'nothing is selected at first' "status [$(Get-StatusText)]"

Click-Row 1
Check (Wait-Status '6 items    1 selected*') 'click selects a row' "status [$(Get-StatusText)]"
Click-Row 3 $MK_CONTROL
Check (Wait-Status '*    2 selected*') 'Ctrl+click adds a row' "status [$(Get-StatusText)]"
Save-Shot '1-ctrl-click'
Click-Row 5 $MK_SHIFT
Check (Wait-Status '*    3 selected*') 'Shift+click selects the range from the last click' "status [$(Get-StatusText)]"
Click-Row 0 ($MK_SHIFT -bor $MK_CONTROL)
Check (Wait-Status '*    6 selected*') 'Ctrl+Shift+click adds a range' "status [$(Get-StatusText)]"
Post $script:List $WM_LBUTTONDOWN $MK_LBUTTON (MakeLParam (Px 60) (Row-Y 12))
Check (Wait-Status '6 items    listed*') 'click on empty space clears the selection' "status [$(Get-StatusText)]"

Key 0x24   # Home
Check (Wait-Status '*    1 selected*') 'Home selects the first row' "status [$(Get-StatusText)]"
Key 0x28; Key 0x28   # Down, Down
Start-Sleep -Milliseconds 200
Save-Shot '2-keyboard-focus'   # charlie selected, with the focus rectangle
Key 0x0D   # Enter
Check (Wait-Title 'charlie - ffm') 'Down twice then Enter opens the third folder' "title [$(Get-Title)]"

Send-AltKey 0x26   # Alt+Up
Check (Wait-Title 'tree - ffm') 'Alt+Up goes back to the parent' "title [$(Get-Title)]"
Check (Wait-Status '*    1 selected*') 'the folder you came from is selected' "status [$(Get-StatusText)]"
Key 0x0D
Check (Wait-Title 'charlie - ffm') '...and focused: Enter opens it again' "title [$(Get-Title)]"
Send-AltKey 0x25   # Alt+Left
Check (Wait-Title 'tree - ffm') 'Alt+Left goes back' "title [$(Get-Title)]"
Check (Wait-Status '*    1 selected*') 'Back to the parent selects the folder you came from too' "status [$(Get-StatusText)]"

Post $script:List $WM_CHAR ([int][char]'f') 0
Start-Sleep -Milliseconds 200
Click-Row 2 $MK_CONTROL   # a second row, to check F5 keeps both
Check (Wait-Status '*    2 selected*') 'typing f selects foxtrot.txt; Ctrl+click adds charlie' "status [$(Get-StatusText)]"
New-Item -ItemType Directory -Force (Join-Path $root 'aardvark') | Out-Null   # shifts every row down
Key 0x74   # F5
Check (Wait-Status '7 items    2 selected*') 'F5 keeps the same names selected after rows move' "status [$(Get-StatusText)]"
Save-Shot '3-after-refresh'   # charlie and foxtrot.txt selected; no focus rectangle (the last list input was a click)

Stop-Ffm
Complete-GuiTest
