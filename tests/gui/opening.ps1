# opening.ps1 - double-click / Enter open a file in its default app, right-click -> Open on one
# folder or several files, the confirmation above 15 files, and a launch failure.
#
# The files opened are small .cmd scripts in a folder this test creates: their default app runs
# them, and each writes "<name>.opened" next to itself, so a launch can be checked without
# registering anything. Not covered: Open with... shows Windows' own dialog (another process);
# check it by hand.
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [string]$Out, [switch]$SkipWsl)
. "$PSScriptRoot\common.ps1"
Initialize-GuiTest 'opening'

$WM_CONTEXTMENU = 0x007B; $WM_COMMAND = 0x0111
$MK_LBUTTON = 1; $MK_SHIFT = 4; $MK_CONTROL = 8
$VK_RETURN = 0x0D; $VK_ESCAPE = 0x1B; $VK_DOWN = 0x28

# Rows: 0 sub (folder), 1 missing.txt, 2 one.cmd, 3 two.cmd, 4..19 z01.cmd..z16.cmd
$root = Join-Path $script:Out 'tree'
Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force (Join-Path $root 'sub') | Out-Null
Set-Content -Path (Join-Path $root 'missing.txt') -Value 'x'
$script = "@echo off`r`necho ok> `"%~dpn0.opened`"`r`n"
$names = @('one', 'two') + (1..16 | ForEach-Object { 'z{0:D2}' -f $_ })
foreach ($n in $names) { [IO.File]::WriteAllText((Join-Path $root "$n.cmd"), $script) }

function Opened([string]$Name) { Test-Path (Join-Path $root "$Name.opened") }
function Row-Y([int]$Row) { Px (26 + 24 * $Row + 12) }
function Click-Row([int]$Row, [int]$Keys = 0) {
    $lp = MakeLParam (Px 60) (Row-Y $Row)
    Post $script:List $WM_LBUTTONDOWN ($MK_LBUTTON -bor $Keys) $lp
    Post $script:List $WM_LBUTTONUP $Keys $lp
}
function Right-Click-Row([int]$Row) {   # what a right-click ends in: WM_CONTEXTMENU with a screen point
    $r = New-Object FfmGui+RECT
    [void][FfmGui]::GetWindowRect($script:List, [ref]$r)
    Post $script:List $WM_CONTEXTMENU $script:List (MakeLParam ($r.L + (Px 60)) ($r.T + (Row-Y $Row)))
}
function Wait-Top([string]$Class, [bool]$Shown = $true) {
    Wait-Until { ([FfmGui]::FindTop([uint32]$script:Proc.Id, $Class) -ne [IntPtr]::Zero) -eq $Shown } 3000
}
function Choose-First { Post $script:Main $WM_KEYDOWN $VK_DOWN; Post $script:Main $WM_KEYDOWN $VK_RETURN }   # "Open"

Start-Ffm $root
Check (Wait-Title 'tree - ffm') 'opens the test folder' "title [$(Get-Title)]"

Post $script:List $WM_LBUTTONDBLCLK $MK_LBUTTON (MakeLParam (Px 60) (Row-Y 2))
Check (Wait-Until { Opened 'one' } 10000) 'double-clicking a file opens it in its default app'
Click-Row 3
Post $script:List $WM_KEYDOWN $VK_RETURN
Check (Wait-Until { Opened 'two' } 10000) 'Enter opens the focused file'
Remove-Item (Join-Path $root '*.opened')

# Right-click on a row that isn't selected: it becomes the selection, and a menu opens.
Right-Click-Row 0
Check (Wait-Top 'FfmPopupMenu') 'right-clicking a row opens a menu'
Check ((Get-StatusText) -like '*    1 selected*') '...after selecting that row' "status [$(Get-StatusText)]"
Save-Shot '1-menu'   # the row highlighted (the menu itself is a separate window)
Post $script:Main $WM_KEYDOWN $VK_ESCAPE
Check (Wait-Top 'FfmPopupMenu' $false) 'Esc closes the menu'
Right-Click-Row 0
[void](Wait-Top 'FfmPopupMenu')
Choose-First
Check (Wait-Title 'sub - ffm') 'Open on a single folder opens it in place' "title [$(Get-Title)]"
Send-AltKey 0x26   # Alt+Up
[void](Wait-Title 'tree - ffm')

# Two files and a folder selected; right-click on one of them keeps all three.
Click-Row 2
Click-Row 3 $MK_CONTROL
Click-Row 0 $MK_CONTROL
[void](Wait-Until { (Get-StatusText) -like '*    3 selected*' } 2000)
Right-Click-Row 2
[void](Wait-Top 'FfmPopupMenu')
Check ((Get-StatusText) -like '*    3 selected*') 'right-clicking inside the selection keeps it' "status [$(Get-StatusText)]"
Choose-First
Check (Wait-Until { (Opened 'one') -and (Opened 'two') } 10000) 'Open on several files opens each one'
Check ((Get-StatusText) -like 'Opening 2 files; skipped 1 folder*') 'the folder is skipped, and the status line says so' "status [$(Get-StatusText)]"

# 16 files: Open asks first; Cancel opens nothing.
Click-Row 4
Click-Row 19 $MK_SHIFT
[void](Wait-Until { (Get-StatusText) -like '*    16 selected*' } 2000)
Right-Click-Row 4
[void](Wait-Top 'FfmPopupMenu')
Choose-First
Check (Wait-Top '#32770') 'opening 16 files asks for confirmation'
$box = [FfmGui]::FindTop([uint32]$script:Proc.Id, '#32770')
Post $box $WM_COMMAND 2 0   # IDCANCEL
Check (Wait-Top '#32770' $false) 'Cancel closes the question'
Start-Sleep -Milliseconds 1500
Check (-not (Get-ChildItem (Join-Path $root 'z*.opened'))) '...and opens nothing'

# Last, because a reload would drop the row: a file deleted since the folder was listed.
# Windows shows its own "can't find" message (from ffm's launcher thread) and then reports the
# launch as cancelled, so ffm adds nothing: the user sees the problem once, as in Explorer.
Remove-Item (Join-Path $root 'missing.txt')
Post $script:List $WM_LBUTTONDBLCLK $MK_LBUTTON (MakeLParam (Px 60) (Row-Y 1))
Check (Wait-Top '#32770') 'opening a deleted file: Windows says it can''t find it'
Save-Shot '2-windows-message'
Post ([FfmGui]::FindTop([uint32]$script:Proc.Id, '#32770')) $WM_CLOSE
Check (Wait-Top '#32770' $false) '...and closing that message closes it'
Start-Sleep -Milliseconds 500
Check ((Get-StatusText) -notlike "Can't open*") '...without a second report in the status line' "status [$(Get-StatusText)]"
Check ([FfmGui]::IsWindowEnabled($script:Main)) 'the main window is usable again'

Stop-Ffm
Complete-GuiTest
