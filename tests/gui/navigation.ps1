# navigation.ps1 - typing paths, back/forward/up, double-click, errors, WSL, mouse side buttons.
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [string]$Out, [switch]$SkipWsl)
. "$PSScriptRoot\common.ps1"
Initialize-GuiTest 'navigation'

Start-Ffm 'C:\Windows'
Check (Wait-Title 'Windows - ffm') 'starts in the folder given on the command line' "title [$(Get-Title)]"
Check ((Get-Address) -eq 'C:\Windows') 'address bar shows the folder' "address [$(Get-Address)]"
Check ((Get-NavState) -eq 'off/off/on/on') 'back/forward off, up and pin on' (Get-NavState)
Check ((Get-StatusText) -like '* items*listed in * ms, sorted in * ms') 'status shows count and timings' "status [$(Get-StatusText)]"
Save-Shot '1-start'

Go-To 'C:\Windows\WinSxS'
Check (Wait-Title 'WinSxS - ffm') 'typed path + Enter opens it' "title [$(Get-Title)]"
Check ((Get-NavState) -like 'on/off/on/*') 'back is enabled after a navigation' (Get-NavState)

for ($i = 0; $i -lt 10; $i++) { Post $script:List $WM_MOUSEWHEEL ([int](-120 -shl 16)) 0 }
Start-Sleep -Milliseconds 300; Save-Shot '2-wheel-down'
Post $script:List $WM_VSCROLL 7 0   # SB_BOTTOM
Start-Sleep -Milliseconds 300; Save-Shot '3-scrolled-to-bottom'
Note 'scroll position: see 2-wheel-down.png and 3-scrolled-to-bottom.png'

Send-AltKey 0x25   # Alt+Left
Check (Wait-Title 'Windows - ffm') 'Alt+Left goes back' "title [$(Get-Title)]"
Check ((Get-NavState) -like 'off/on/on/*') 'forward is enabled after going back' (Get-NavState)

Send-AltKey 0x26   # Alt+Up
Check (Wait-Title 'C:\ - ffm') 'Alt+Up opens the parent' "title [$(Get-Title)]"
Check ((Get-NavState) -like '*/*/off/*') 'up is disabled at a drive root' (Get-NavState)

Go-To 'C:\Windows'
Check (Wait-Title 'Windows - ffm') 'typing C:\Windows goes there' "title [$(Get-Title)]"
$y = Px (26 + 12)   # first row: below the 26-DIP header; folders are listed first
Post $script:List $WM_LBUTTONDBLCLK 1 (MakeLParam (Px 40) $y)
Check (Wait-Until { (Get-Address) -like 'C:\Windows\*' }) 'double-clicking a folder opens it' "address [$(Get-Address)]"
$inside = Get-Title

$distro = if ($SkipWsl) { $null } else { Get-DefaultDistro }
if ($distro) {
    Go-To "\\wsl.localhost\$distro\usr\bin"
    Check (Wait-Title 'bin - ffm' 20000) "opens a WSL folder (\\wsl.localhost\$distro\usr\bin)" "title [$(Get-Title)]"
    Save-Shot '4-wsl'
    $inside = Get-Title
} else { Note 'WSL step skipped (no distro, or -SkipWsl)' }

Go-To 'C:\does\not\exist'
Check (Wait-Until { (Get-StatusText) -like "Can't open*" }) 'a missing folder is reported in the status line' "status [$(Get-StatusText)]"
Check ((Get-Title) -eq $inside) 'the current folder stays shown after an error' "title [$(Get-Title)]"
Check ((Get-Address) -eq 'C:\does\not\exist') 'the address bar keeps the typed text' "address [$(Get-Address)]"
Save-Shot '5-bad-path'

Go-To '%USERPROFILE%'
$profileLeaf = Split-Path $env:USERPROFILE -Leaf
Check (Wait-Title "$profileLeaf - ffm") 'environment variables are expanded' "title [$(Get-Title)]"

Post $script:Main $WM_APPCOMMAND $script:Main ([int](1 -shl 16))   # APPCOMMAND_BROWSER_BACKWARD
Check (Wait-Title $inside) 'mouse back button goes back' "title [$(Get-Title)]"
Post $script:Main $WM_APPCOMMAND $script:Main ([int](2 -shl 16))   # APPCOMMAND_BROWSER_FORWARD
Check (Wait-Title "$profileLeaf - ffm") 'mouse forward button goes forward' "title [$(Get-Title)]"

Complete-GuiTest
