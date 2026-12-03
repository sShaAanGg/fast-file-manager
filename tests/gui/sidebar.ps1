# sidebar.ps1 - default pins, sidebar clicks (incl. the lazy WSL home), pin -> pinned.txt,
# right-click -> Unpin, Esc closing the menu, hand-edited and empty pinned.txt.
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [string]$Out, [switch]$SkipWsl)
. "$PSScriptRoot\common.ps1"
Initialize-GuiTest 'sidebar'

$file = Join-Path $script:ConfigDir 'pinned.txt'
# Center of the n-th item (1-based, headings not counted) in sidebar pixels.
# Layout in DIPs: 4 top padding, "Pinned" heading 30, items 28 each, then a "WSL" heading 30.
function Item-Y([int]$N, [int]$PinCount) {
    $dip = if ($N -le $PinCount) { 4 + 30 + ($N - 1) * 28 + 14 } else { 4 + 30 + $PinCount * 28 + 30 + ($N - $PinCount - 1) * 28 + 14 }
    Px $dip
}
function Click-Side([int]$N, [int]$PinCount) { Post $script:Side $WM_LBUTTONUP 0 (MakeLParam (Px 60) (Item-Y $N $PinCount)) }
function Get-Pins { if (Test-Path $file) { @(Get-Content $file -Encoding UTF8) } else { @() } }

Write-Host '-- run 1: first run, no pinned.txt'
Start-Ffm 'C:\Windows'
Check (Wait-Title 'Windows - ffm') 'starts in C:\Windows' "title [$(Get-Title)]"
Save-Shot '1-first-run'
Check (-not (Test-Path $file)) 'defaults are not written to disk until the pins change'

Click-Side 2 5
Check (Wait-Title 'Downloads - ffm') 'clicking the 2nd default pin opens Downloads' "title [$(Get-Title)]"

$distro = if ($SkipWsl) { $null } else { Get-DefaultDistro }
if ($distro) {
    Click-Side 6 5
    Check (Wait-Title "*$distro - ffm" 20000) "clicking the distro opens its root ($distro)" "title [$(Get-Title)]"
    $root = Get-Title
    Click-Side 7 5   # the first click finds the home folder in /etc/passwd (may boot the distro)
    Check (Wait-Until { (Get-Title) -ne $root -and (Get-Title) -like '* - ffm' } 30000) 'clicking Home opens the Linux home folder' "title [$(Get-Title)]  status [$(Get-StatusText)]"
    Save-Shot '2-wsl-home'
} else { Note 'WSL steps skipped (no distro, or -SkipWsl)' }

Go-To 'C:\Windows'
Check (Wait-Title 'Windows - ffm') 'typing C:\Windows goes back there' "title [$(Get-Title)]"
Click $script:Buttons[3] 10 10
Check (Wait-Until { (Get-StatusText) -eq 'Pinned C:\Windows' }) 'the star pins the current folder' "status [$(Get-StatusText)]"
$pins = Get-Pins
Check ($pins.Count -eq 6 -and $pins[5] -eq 'C:\Windows') 'pinned.txt = the 5 defaults + C:\Windows at the end' ($pins -join ' | ')
Save-Shot '3-pinned-windows'

# Right-click the new 6th pin: a menu opens; Esc closes it without unpinning.
Post $script:Side $WM_RBUTTONUP 0 (MakeLParam (Px 60) (Item-Y 6 6))
Check (Wait-Until { [FfmGui]::FindTop([uint32]$script:Proc.Id, 'FfmPopupMenu') -ne [IntPtr]::Zero } 2000) 'right-clicking a pin opens a menu'
Save-Shot '4-context-menu'
Post $script:Main $WM_KEYDOWN 0x1B
Check (Wait-Until { [FfmGui]::FindTop([uint32]$script:Proc.Id, 'FfmPopupMenu') -eq [IntPtr]::Zero } 2000) 'Esc closes the menu'
Check ((Get-Pins).Count -eq 6) 'closing the menu unpins nothing'

# Right-click again and choose "Unpin" (the only item: 4 DIP padding + 30-DIP row).
Post $script:Side $WM_RBUTTONUP 0 (MakeLParam (Px 60) (Item-Y 6 6))
[void](Wait-Until { ($script:Menu = [FfmGui]::FindTop([uint32]$script:Proc.Id, 'FfmPopupMenu')) -ne [IntPtr]::Zero } 2000)
Post $script:Menu $WM_LBUTTONUP 0 (MakeLParam (Px 30) (Px 19))
Check (Wait-Until { (Get-StatusText) -eq 'Unpinned C:\Windows' }) 'Unpin removes it' "status [$(Get-StatusText)]"
$pins = Get-Pins
Check ($pins.Count -eq 5 -and -not ($pins -contains 'C:\Windows')) 'pinned.txt is back to the 5 defaults' ($pins -join ' | ')
Stop-Ffm

Write-Host '-- run 2: hand-edited pinned.txt'
# A blank line, a relative path and a duplicate in different case must all be ignored.
Set-Content -Encoding UTF8 $file "C:\Windows`r`n`r`nnot-absolute`r`nC:\Users`r`nc:\windows\"
$before = Get-Content $file -Raw
Start-Ffm 'C:\'
Check (Wait-Title 'C:\ - ffm') 'starts in C:\ (a trailing backslash on the command line)' "title [$(Get-Title)]"
Save-Shot '5-hand-edited'
Click-Side 2 2
Check (Wait-Title 'Users - ffm') 'the 2nd valid line (C:\Users) is the 2nd pin' "title [$(Get-Title)]"
Check ((Get-Content $file -Raw) -eq $before) 'reading pinned.txt does not rewrite it'
Stop-Ffm

Write-Host '-- run 3: empty pinned.txt (the user unpinned everything)'
[IO.File]::WriteAllText($file, '')
Start-Ffm 'C:\'
Check (Wait-Title 'C:\ - ffm') 'starts in C:\' "title [$(Get-Title)]"
Save-Shot '6-empty'
Post $script:Side $WM_LBUTTONUP 0 (MakeLParam (Px 60) (Px 48))   # where the 1st pin would be
Start-Sleep -Milliseconds 500
Check ((Get-Title) -eq 'C:\ - ffm') 'an empty file means no pins (defaults are not restored)' "title [$(Get-Title)]"

Complete-GuiTest
