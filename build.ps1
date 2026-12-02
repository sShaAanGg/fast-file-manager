# build.ps1 - builds fast-file-manager with llvm-mingw (clang).
#
# Usage:
#   .\build.ps1                          # debug build of all programs (default)
#   .\build.ps1 -Config profile
#   .\build.ps1 -Config release
#   .\build.ps1 -Target ffm-bench        # build only one program
#   .\build.ps1 -Target ffm-bench -Run -- C:\Windows\System32   # build it, then run with arguments
#
# If scripts are blocked by execution policy, run:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1

# PositionalBinding off: otherwise the first argument meant for the program
# (e.g. C:\Windows) gets bound to -Config by position.
[CmdletBinding(PositionalBinding = $false)]
param(
    [ValidateSet('debug', 'profile', 'release')]
    [string]$Config = 'debug',
    [ValidateSet('all', 'ffm', 'ffm-bench')]
    [string]$Target = 'all',
    [switch]$Run,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$RunArgs
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

if ($Run -and $Target -eq 'all') { throw '-Run needs a single program: add -Target ffm or -Target ffm-bench.' }

# --- Programs -----------------------------------------------------------------
# Each program = its entry file + the shared source folders it is allowed to use
# (see docs/decisions/0003-layered-module-layout.md, rule 5).
$programs = @(
    @{ Name = 'ffm'; Entry = 'src\main.cpp'; Dirs = @('src'); Gui = $true
       Rc = 'src\app\ffm.rc'                                   # embeds the app manifest
       Libs = @('-ld2d1', '-ldwrite', '-lcomctl32', '-lshell32', '-ldwmapi', '-ladvapi32', '-lole32', '-luuid') },
    @{ Name = 'ffm-bench'; Entry = 'tools\bench_list.cpp'; Dirs = @('src\core', 'src\fs'); Gui = $false
       Rc = $null
       Libs = @() }
)

# --- Locate clang++ -----------------------------------------------------------
$clang = (Get-Command clang++ -ErrorAction SilentlyContinue).Source
if (-not $clang) {
    $fallback = Get-ChildItem 'C:\Development\llvm-mingw-*\bin\clang++.exe' -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $fallback) { throw 'clang++ not found. Add llvm-mingw\bin to PATH.' }
    $clang = $fallback.FullName
}
$llvmBin = Split-Path $clang

# --- Flags --------------------------------------------------------------------
$common = @(
    '-std=c++20',
    '-Wall', '-Wextra',
    '-municode',            # UTF-16 entry points: wmain() / wWinMain()
    "-I$root\src",          # includes are written relative to src/, e.g. "fs/dir_list.h"
    '-DUNICODE', '-D_UNICODE',
    '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX',
    '-D_WIN32_WINNT=0x0A00', '-DWINVER=0x0A00'   # Windows 10+ APIs (per-monitor DPI, thread names)
)

# Debug info: emit BOTH formats.
#   -gcodeview -> .pdb, read by Windows tools (WPA, Very Sleepy, Superluminal, VS, WinDbg)
#   -gdwarf    -> embedded in the exe, read by lldb. (lldb prefers DWARF when the exe has any,
#                 and llvm-mingw's CRT startup code always brings some, so CodeView alone
#                 leaves lldb unable to find our functions.)
$debugInfo = @('-g', '-gdwarf', '-gcodeview')

switch ($Config) {
    'debug'   { $flags = @('-O0') + $debugInfo + @('-fsanitize=address', '-fno-omit-frame-pointer') }
    'profile' { $flags = @('-O2') + $debugInfo + @('-fno-omit-frame-pointer') }
    'release' { $flags = @('-O2', '-DNDEBUG') }
}

$linkFlags = @()
if ($Config -ne 'release') { $linkFlags += '-Wl,--pdb=' }   # write <name>.pdb next to <name>.exe
# Bake the C++ runtime (libc++, libunwind) into the exe so it has no DLL dependencies.
# Not for debug: ASan needs the dynamic runtime, so we copy those DLLs instead (below).
if ($Config -ne 'debug') { $linkFlags += '-static' }

$outDir = Join-Path $root "build\$Config"
New-Item -ItemType Directory -Force $outDir | Out-Null

# --- Build --------------------------------------------------------------------
Write-Host "[$Config] $clang" -ForegroundColor Cyan
$built = @{}

foreach ($p in $programs) {
    if ($Target -ne 'all' -and $Target -ne $p.Name) { continue }

    $entry = Join-Path $root $p.Entry
    if (-not (Test-Path $entry)) {
        if ($Target -eq 'all') { Write-Host "skip  $($p.Name): $($p.Entry) doesn't exist yet" -ForegroundColor DarkGray; continue }
        throw "$($p.Name): $($p.Entry) doesn't exist yet"
    }

    # @( ) forces an array even with a single file; otherwise @sources would
    # splat one string character-by-character.
    $sources = @($entry) + @(foreach ($d in $p.Dirs) {
        Get-ChildItem (Join-Path $root $d) -Filter *.cpp -Recurse | ForEach-Object FullName
    })
    $sources = @($sources | Select-Object -Unique)   # entry may also live under a listed dir

    # GUI programs use the Windows subsystem (no console window) and wWinMain.
    # (Wrap the whole `if` in @(): an `if` expression unwraps a one-element array back into a
    #  plain string, which @subsystem would then splat character-by-character.)
    $subsystem = @(if ($p.Gui) { '-mwindows' })
    $libs = @($p.Libs)

    # Resource script (manifest, icons) -> COFF object linked into the exe.
    if ($p.Rc) {
        $rc = Join-Path $root $p.Rc
        $resObj = Join-Path $outDir "$($p.Name).res.o"
        & (Join-Path $llvmBin 'windres.exe') -I (Split-Path $rc) -i $rc -o $resObj -O coff
        if ($LASTEXITCODE -ne 0) { throw "Resource compile of $($p.Name) failed ($LASTEXITCODE)" }
        $sources += $resObj
    }

    $exe = Join-Path $outDir "$($p.Name).exe"
    & $clang @common @flags @sources -o $exe @subsystem @linkFlags @libs
    if ($LASTEXITCODE -ne 0) { throw "Build of $($p.Name) failed ($LASTEXITCODE)" }
    Write-Host "built $exe" -ForegroundColor Green
    $built[$p.Name] = $exe
}

# Debug builds load ASan + the C++ runtime as DLLs; copy them next to the exes so they
# run even if llvm-mingw\bin is not on PATH (otherwise: exit 0xC0000135, DLL not found).
if ($Config -eq 'debug' -and $built.Count -gt 0) {
    foreach ($dll in 'libclang_rt.asan_dynamic-x86_64.dll', 'libc++.dll', 'libunwind.dll') {
        Copy-Item (Join-Path $llvmBin $dll) $outDir -Force
    }
}

if ($Run) { & $built[$Target] @RunArgs }
