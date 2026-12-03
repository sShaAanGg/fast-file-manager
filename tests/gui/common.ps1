# common.ps1 - shared helpers for the GUI test scripts (decision 0008). Dot-source it:
#
#   param([string]$Exe, [string]$Out, [switch]$SkipWsl)
#   . "$PSScriptRoot\common.ps1"
#   Initialize-GuiTest 'navigation'
#   Start-Ffm 'C:\Windows'
#   Check ((Get-Title) -eq 'Windows - ffm') 'starts in C:\Windows'
#   ...
#   Complete-GuiTest        # closes ffm, checks ASan logs, exits 0 (all passed) or 1
#
# The scripts drive the real window with window messages and read back the title, address bar,
# status line and button states. Screenshots go to $Out for anything only a human can judge.
# FFM_CONFIG_DIR always points at a fresh folder under $Out: never the user's real %APPDATA%\ffm.

if (-not ('FfmGui' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class FfmGui {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, StringBuilder l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr h);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] public struct GUITHREADINFO {
        public int cbSize, flags; public IntPtr active, focus, capture, menuOwner, moveSize, caret; public RECT caretRect; }
    [DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint tid, ref GUITHREADINFO g);
    // The window with the keyboard focus in the thread that owns `top` (works across processes).
    public static IntPtr Focus(IntPtr top) {
        uint pid; uint tid = GetWindowThreadProcessId(top, out pid);
        var g = new GUITHREADINFO(); g.cbSize = Marshal.SizeOf(g);
        return GetGUIThreadInfo(tid, ref g) ? g.focus : IntPtr.Zero;
    }
    public static IntPtr FindTop(uint pid, string cls) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h) && Cls(h) == cls) { found = h; return false; } return true; }, IntPtr.Zero);
        return found;
    }
    public static string Cls(IntPtr h) { var s = new StringBuilder(256); GetClassName(h, s, 256); return s.ToString(); }
    public static string Text(IntPtr h) { var s = new StringBuilder(4096); SendMessage(h, 0x000D, (IntPtr)4096, s); return s.ToString(); }
    public static IntPtr[] Children(IntPtr p) {
        var list = new System.Collections.Generic.List<IntPtr>();
        EnumChildWindows(p, (h, l) => { list.Add(h); return true; }, IntPtr.Zero);
        return list.ToArray();
    }
}
'@
    Add-Type -AssemblyName System.Drawing
}

$WM_CLOSE = 0x0010; $WM_SETTEXT = 0x000C; $WM_KEYDOWN = 0x0100; $WM_SYSKEYDOWN = 0x0104
$WM_MOUSEMOVE = 0x0200; $WM_LBUTTONDOWN = 0x0201; $WM_LBUTTONUP = 0x0202; $WM_LBUTTONDBLCLK = 0x0203
$WM_RBUTTONUP = 0x0205; $WM_MOUSEWHEEL = 0x020A; $WM_VSCROLL = 0x0115; $WM_APPCOMMAND = 0x0319

function Initialize-GuiTest([string]$Name) {
    if (-not $script:Exe) { $script:Exe = Join-Path $PSScriptRoot '..\..\build\debug\ffm.exe' }
    if (-not (Test-Path $script:Exe)) { Write-Host "FAIL  $Name`: $script:Exe doesn't exist (build it first)" -ForegroundColor Red; exit 1 }
    $script:Exe = (Resolve-Path $script:Exe).Path
    if (-not $script:Out) { $script:Out = Join-Path $env:TEMP "ffm-gui-tests\$Name" }
    New-Item -ItemType Directory -Force $script:Out | Out-Null
    Get-ChildItem $script:Out -Include *.png, 'asan*' -Recurse -ErrorAction SilentlyContinue | Remove-Item
    $script:ConfigDir = Join-Path $script:Out 'config'
    Remove-Item $script:ConfigDir -Recurse -Force -ErrorAction SilentlyContinue
    $env:FFM_CONFIG_DIR = $script:ConfigDir   # never touch the real %APPDATA%\ffm
    $env:ASAN_OPTIONS = 'log_path=asan'        # relative to $Out: a "C:" would be read as an option separator
    $script:TestName = $Name
    $script:Failures = 0; $script:Passes = 0
    $script:Proc = $null
    Write-Host "== $Name  ($script:Exe)" -ForegroundColor Cyan
}

# Records one check. Never stops the script, so one run reports every failure.
function Check([bool]$Condition, [string]$What, [string]$Detail = '') {
    if ($Condition) { $script:Passes++; Write-Host "  ok    $What" }
    else {
        $script:Failures++
        Write-Host "  FAIL  $What" -ForegroundColor Red
        if ($Detail) { Write-Host "        $Detail" -ForegroundColor Red }
    }
}

function Note([string]$Text) { Write-Host "  --    $Text" -ForegroundColor DarkGray }

function Start-Ffm([string]$Folder) {
    # Quote the folder, doubling a trailing backslash: in "C:\" the \" would be an escaped quote.
    $arg = if ($Folder.EndsWith('\')) { "`"$Folder\`"" } else { "`"$Folder`"" }
    $script:Proc = Start-Process -FilePath $script:Exe -ArgumentList $arg -WorkingDirectory $script:Out -PassThru
    $script:Main = [IntPtr]::Zero
    for ($i = 0; $i -lt 100 -and $script:Main -eq [IntPtr]::Zero; $i++) {
        Start-Sleep -Milliseconds 100
        $script:Main = [FfmGui]::FindTop([uint32]$script:Proc.Id, 'FfmMainWindow')
    }
    if ($script:Main -eq [IntPtr]::Zero) {
        Check $false 'main window appears'
        if (-not $script:Proc.HasExited) { $script:Proc | Stop-Process }
        Complete-GuiTest
    }
    $kids = [FfmGui]::Children($script:Main)
    $byClass = { param($c) @($kids | Where-Object { [FfmGui]::Cls($_) -eq $c }) }
    $script:Edit    = (& $byClass 'Edit')[0]
    $script:List    = (& $byClass 'FfmFileList')[0]
    $script:Side    = (& $byClass 'FfmSidebar')[0]
    $script:Status  = (& $byClass 'Static')[0]
    $script:Buttons = & $byClass 'FfmButton'   # back, forward, up, pin
    # The file list's own scrollbar (the sidebar has one too).
    $script:Scroll  = @(& $byClass 'FfmScrollbar' | Where-Object { [FfmGui]::GetParent($_) -eq $script:List })[0]
    $script:Dpi     = [FfmGui]::GetDpiForWindow($script:Main)
}

# Closes ffm (WM_CLOSE) and checks that it exits cleanly.
function Stop-Ffm {
    if (-not $script:Proc) { return }
    [void][FfmGui]::PostMessage($script:Main, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero)
    if ($script:Proc.WaitForExit(5000)) { Check ($script:Proc.ExitCode -eq 0) 'exits with code 0' "exit code $($script:Proc.ExitCode)" }
    else { Check $false 'exits within 5 s'; $script:Proc | Stop-Process }   # only the process we started
    $script:Proc = $null
}

function Complete-GuiTest {
    Stop-Ffm
    $logs = @(Get-ChildItem (Join-Path $script:Out 'asan*') -ErrorAction SilentlyContinue)
    Check ($logs.Count -eq 0) 'no AddressSanitizer reports'
    foreach ($l in $logs) { Get-Content $l.FullName | Select-Object -First 30 | ForEach-Object { Write-Host "        $_" -ForegroundColor Red } }
    Remove-Item Env:FFM_CONFIG_DIR, Env:ASAN_OPTIONS -ErrorAction SilentlyContinue
    $color = if ($script:Failures) { 'Red' } else { 'Green' }
    Write-Host ("== {0}: {1} passed, {2} failed  (screenshots: {3})" -f $script:TestName, $script:Passes, $script:Failures, $script:Out) -ForegroundColor $color
    exit ([int]($script:Failures -gt 0))
}

# --- Reading the window -------------------------------------------------------
function Get-Title   { [FfmGui]::Text($script:Main) }
function Get-Address { [FfmGui]::Text($script:Edit) }
function Get-StatusText { [FfmGui]::Text($script:Status) }
# 'address', 'sidebar', 'list', or the class name of whatever else has the keyboard focus.
function Get-FocusName {
    $f = [FfmGui]::Focus($script:Main)
    if ($f -eq $script:Edit) { 'address' } elseif ($f -eq $script:Side) { 'sidebar' }
    elseif ($f -eq $script:List) { 'list' } elseif ($f -eq [IntPtr]::Zero) { 'none' } else { [FfmGui]::Cls($f) }
}
# 'on'/'off' for back, forward, up, pin.
function Get-NavState { ($script:Buttons | ForEach-Object { if ([FfmGui]::IsWindowEnabled($_)) { 'on' } else { 'off' } }) -join '/' }

# Polls until $Condition (a scriptblock) is true or $Ms pass. Returns whether it became true.
function Wait-Until([scriptblock]$Condition, [int]$Ms = 5000) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $Ms) { if (& $Condition) { return $true }; Start-Sleep -Milliseconds 50 }
    return [bool](& $Condition)
}
function Wait-Title([string]$Like, [int]$Ms = 5000) { Wait-Until { (Get-Title) -like $Like } $Ms }

function Save-Shot([string]$Name) {
    $r = New-Object FfmGui+RECT; [void][FfmGui]::GetWindowRect($script:Main, [ref]$r)
    $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
    $g = [System.Drawing.Graphics]::FromImage($bmp); $hdc = $g.GetHdc()
    [void][FfmGui]::PrintWindow($script:Main, $hdc, 2)   # PW_RENDERFULLCONTENT: includes Direct2D content
    $g.ReleaseHdc($hdc); $g.Dispose(); $bmp.Save((Join-Path $script:Out "$Name.png")); $bmp.Dispose()
}

# --- Driving the window -------------------------------------------------------
function Px([double]$Dip) { [int][Math]::Round($Dip * $script:Dpi / 96) }   # controls lay out in DIPs
function MakeLParam([int]$X, [int]$Y) { [IntPtr](($Y -shl 16) -bor ($X -band 0xFFFF)) }
function Post([IntPtr]$Hwnd, [int]$Msg, $W = 0, $L = 0) { [void][FfmGui]::PostMessage($Hwnd, $Msg, [IntPtr]$W, [IntPtr]$L) }

# Types a path into the address bar and presses Enter.
function Go-To([string]$Path) {
    [void][FfmGui]::SendMessage($script:Edit, $WM_SETTEXT, [IntPtr]::Zero, $Path)
    Post $script:Edit $WM_KEYDOWN 0x0D
}
function Send-AltKey([int]$Vk) { Post $script:List $WM_SYSKEYDOWN $Vk 0x20000000 }   # bit 29: Alt is down
function Click([IntPtr]$Hwnd, [int]$X, [int]$Y) {
    Post $Hwnd $WM_LBUTTONDOWN 1 (MakeLParam $X $Y); Post $Hwnd $WM_LBUTTONUP 0 (MakeLParam $X $Y)
}

# --- Environment --------------------------------------------------------------
# The WSL distro the sidebar lists first (the default one), or $null if WSL has none.
function Get-DefaultDistro {
    $key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Lxss'
    if (-not (Test-Path $key)) { return $null }
    $default = (Get-ItemProperty $key -ErrorAction SilentlyContinue).DefaultDistribution
    $distros = @(Get-ChildItem $key | ForEach-Object { Get-ItemProperty $_.PSPath } | Where-Object { $_.State -eq 1 })
    $d = $distros | Where-Object { $_.PSChildName -eq $default } | Select-Object -First 1
    if (-not $d) { $d = $distros | Select-Object -First 1 }
    if ($d) { $d.DistributionName } else { $null }
}
