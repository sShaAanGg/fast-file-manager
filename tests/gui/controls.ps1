# controls.ps1 - our own drawn controls: the pin toggle button and the scrollbar.
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [string]$Out, [switch]$SkipWsl)
. "$PSScriptRoot\common.ps1"
Initialize-GuiTest 'controls'

$folder = 'C:\Windows\WinSxS'   # big enough to need a scrollbar
Start-Ffm $folder
Check (Wait-Title 'WinSxS - ffm') "opens $folder" "title [$(Get-Title)]"
Check ($script:Buttons.Count -eq 4) 'four buttons: back, forward, up, pin' "found $($script:Buttons.Count)"
$pin = $script:Buttons[3]
Check ([FfmGui]::IsWindowVisible($script:Scroll)) 'the scrollbar is shown for a long folder'
Save-Shot '1-initial'

# Pin button: a click is mouse-down + mouse-up inside the button.
Click $pin 10 10
Check (Wait-Until { (Get-StatusText) -eq "Pinned $folder" }) 'clicking the star pins the folder' "status [$(Get-StatusText)]"
$file = Join-Path $script:ConfigDir 'pinned.txt'
Check ((Test-Path $file) -and (@(Get-Content $file) -contains $folder)) 'the pin is saved to pinned.txt'
Save-Shot '2-pinned'

Click $pin 10 10
Check (Wait-Until { (Get-StatusText) -eq "Unpinned $folder" }) 'clicking again unpins it' "status [$(Get-StatusText)]"
Check (-not (@(Get-Content $file) -contains $folder)) 'pinned.txt no longer has it'

# Pressing inside and releasing outside must not count as a click.
Post $pin $WM_LBUTTONDOWN 1 (MakeLParam 10 10); Post $pin $WM_LBUTTONUP 0 (MakeLParam 500 500)
Start-Sleep -Milliseconds 300
Check ((Get-StatusText) -eq "Unpinned $folder") 'press inside + release outside does nothing' "status [$(Get-StatusText)]"

# Scrollbar: drag the thumb from the top to the middle of the track.
$rc = New-Object FfmGui+RECT; [void][FfmGui]::GetClientRect($script:Scroll, [ref]$rc); $mid = [int]($rc.B / 2)
Post $script:Scroll $WM_LBUTTONDOWN 1 (MakeLParam 6 6)
foreach ($y in 50, 150, $mid) { Post $script:Scroll $WM_MOUSEMOVE 1 (MakeLParam 6 $y) }
Post $script:Scroll $WM_LBUTTONUP 0 (MakeLParam 6 $mid)
Start-Sleep -Milliseconds 400; Save-Shot '3-thumb-dragged-to-middle'

# Holding the mouse on the track near the bottom pages down repeatedly (a few pages in 1.2 s).
Post $script:Scroll $WM_LBUTTONDOWN 1 (MakeLParam 6 ($rc.B - 4)); Start-Sleep -Milliseconds 1200
Post $script:Scroll $WM_LBUTTONUP 0 (MakeLParam 6 ($rc.B - 4)); Start-Sleep -Milliseconds 300
Save-Shot '4-track-held-to-bottom'
Note 'scrollbar: 3-thumb-dragged-to-middle.png shows the list part-way down; 4-track-held-to-bottom.png further down'
# Not covered: hover highlights. A posted WM_MOUSEMOVE is undone at once by the WM_MOUSELEAVE
# that TrackMouseEvent sends when the real cursor is elsewhere, and moving the real cursor
# doesn't reach a window Windows won't bring to the foreground. Check hover by hand.

Complete-GuiTest
