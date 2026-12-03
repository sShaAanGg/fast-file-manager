# keyboard.ps1 - Tab between the address bar, sidebar and list; the sidebar's keyboard cursor
# (arrows, Home/End, Enter, the menu key).
#
# Not covered here: Shift+Tab reads the real keyboard state (GetKeyState), which posted messages
# can't set. The fresh config folder gives the default pins: Desktop, Downloads, Documents, ...
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [string]$Out, [switch]$SkipWsl)
. "$PSScriptRoot\common.ps1"
Initialize-GuiTest 'keyboard'

$WM_CONTEXTMENU = 0x007B
$VK_TAB = 0x09; $VK_RETURN = 0x0D; $VK_ESCAPE = 0x1B; $VK_HOME = 0x24; $VK_DOWN = 0x28
function Key([IntPtr]$Hwnd, [int]$Vk) { Post $Hwnd $WM_KEYDOWN $Vk 0 }
function Wait-Focus([string]$Name) { Wait-Until { (Get-FocusName) -eq $Name } 2000 }

Start-Ffm 'C:\Windows'
Check (Wait-Title 'Windows - ffm') 'starts in C:\Windows' "title [$(Get-Title)]"
Check (Wait-Focus 'list') 'the list has the focus at startup' "focus [$(Get-FocusName)]"

Key $script:List $VK_TAB
Check (Wait-Focus 'address') 'Tab from the list goes to the address bar' "focus [$(Get-FocusName)]"
Key $script:Edit $VK_TAB
Check (Wait-Focus 'sidebar') 'Tab from the address bar goes to the sidebar' "focus [$(Get-FocusName)]"

# C:\Windows isn't pinned, so the cursor starts on the first pin, Desktop.
Key $script:Side $VK_DOWN
Key $script:Side $VK_RETURN
Check (Wait-Title 'Downloads - ffm') 'Down then Enter opens the second pin' "title [$(Get-Title)]"
Start-Sleep -Milliseconds 200
Check ((Get-FocusName) -eq 'sidebar') 'Enter keeps the focus in the sidebar' "focus [$(Get-FocusName)]"
Save-Shot '1-sidebar-cursor'   # Downloads: current-folder highlight plus the focus ring

Key $script:Side $VK_HOME
Key $script:Side $VK_RETURN
Check (Wait-Title 'Desktop - ffm') 'Home then Enter opens the first pin' "title [$(Get-Title)]"

Post $script:Side $WM_CONTEXTMENU $script:Side ([int]-1)   # what the menu key / Shift+F10 sends
Check (Wait-Until { [FfmGui]::FindTop([uint32]$script:Proc.Id, 'FfmPopupMenu') -ne [IntPtr]::Zero } 2000) 'the menu key opens the pin''s menu'
Post $script:Main $WM_KEYDOWN $VK_ESCAPE
Check (Wait-Until { [FfmGui]::FindTop([uint32]$script:Proc.Id, 'FfmPopupMenu') -eq [IntPtr]::Zero } 2000) 'Esc closes it'

Key $script:Side $VK_TAB
Check (Wait-Focus 'list') 'Tab from the sidebar goes to the list' "focus [$(Get-FocusName)]"
Key $script:List $VK_DOWN
Start-Sleep -Milliseconds 200
Save-Shot '2-list-after-tab'   # first row selected, with the focus rectangle

Stop-Ffm
Complete-GuiTest
