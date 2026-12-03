# build.ps1 - builds fast-file-manager with llvm-mingw (clang).
#
# Usage:
#   .\build.ps1                          # debug build of all programs (default)
#   .\build.ps1 -Config profile
#   .\build.ps1 -Config release
#   .\build.ps1 -Target ffm-bench        # build only one program
#   .\build.ps1 -Target ffm-bench -Run -- C:\Windows\System32   # build it, then run with arguments
#   .\build.ps1 -Target ffm-tests -Run   # build and run the unit tests
#   .\build.ps1 -CompileDb               # write compile_commands.json for clangd (no build)
#
# If scripts are blocked by execution policy, run:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1

# PositionalBinding off: otherwise the first argument meant for the program
# (e.g. C:\Windows) gets bound to -Config by position.
[CmdletBinding(PositionalBinding = $false)]
param(
    [ValidateSet('debug', 'profile', 'release')]
    [string]$Config = 'debug',
    [ValidateSet('all', 'ffm', 'ffm-bench', 'ffm-tests')]
    [string]$Target = 'all',
    [switch]$Run,
    [switch]$CompileDb,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$RunArgs
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

if ($Run -and $CompileDb) { throw '-CompileDb only writes compile_commands.json; it does not build, so it cannot -Run.' }
if ($Run -and $Target -eq 'all') { throw '-Run needs a single program: add -Target ffm, -Target ffm-bench or -Target ffm-tests.' }

# --- Programs -----------------------------------------------------------------
# Each program = its entry file + the shared source folders it is allowed to use
# (see docs/decisions/0003-layered-module-layout.md, rule 5).
$programs = @(
    @{ Name = 'ffm'; Entry = 'src\main.cpp'; Dirs = @('src'); Gui = $true
       Rc = 'src\app\ffm.rc'                                   # embeds the app manifest
       Libs = @('-ld2d1', '-ldwrite', '-lcomctl32', '-lshell32', '-ldwmapi', '-ladvapi32', '-lole32', '-luuid') },
    @{ Name = 'ffm-bench'; Entry = 'tools\bench_list.cpp'; Dirs = @('src\core', 'src\fs'); Gui = $false
       Rc = $null
       Libs = @() },
    # Unit tests (decision 0008): built from the window-free layers only, so it also fails to
    # build if those layers ever start depending on window code.
    @{ Name = 'ffm-tests'; Entry = 'tests\unit\test_main.cpp'; Dirs = @('tests\unit', 'src\core', 'src\fs', 'src\model'); Gui = $false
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

# The .cpp files compiled into a program: its entry file + every .cpp under its Dirs.
function Get-Sources($p) {
    $files = @(Join-Path $root $p.Entry) + @(foreach ($d in $p.Dirs) {
        Get-ChildItem (Join-Path $root $d) -Filter *.cpp -Recurse | ForEach-Object FullName
    })
    # The leading comma stops PowerShell from unrolling the array on return; @( ) keeps a
    # single file an array, otherwise @sources would splat it character-by-character.
    return , @($files | Select-Object -Unique)   # entry may also live under a listed dir
}

# --- Compilation database (for clangd) ----------------------------------------
# One entry per .cpp file, with the same compiler and flags as the build below.
# Always covers every program (-Target is ignored), so the editor knows all files.
if ($CompileDb) {
    if ($PSBoundParameters.ContainsKey('Target') -and $Target -ne 'all') {
        Write-Host "note: -Target is ignored with -CompileDb; the database covers every program" -ForegroundColor DarkGray
    }
    $entries = [ordered]@{}   # keyed by path: ffm-bench's sources are also ffm's, same flags
    foreach ($p in $programs) {
        if (-not (Test-Path (Join-Path $root $p.Entry))) { continue }
        foreach ($src in (Get-Sources $p)) {
            if ($entries.Contains($src)) { continue }
            $entries[$src] = [ordered]@{
                directory = $root
                file      = $src
                arguments = @($clang) + $common + $flags + @('-c', $src)
            }
        }
    }
    $dbPath = Join-Path $root 'compile_commands.json'
    $json = ConvertTo-Json -InputObject @($entries.Values) -Depth 3
    [IO.File]::WriteAllText($dbPath, $json)   # UTF-8 without BOM (Set-Content would add one)
    Write-Host "wrote $dbPath ($($entries.Count) files, $Config flags)" -ForegroundColor Green
    return
}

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

    $sources = Get-Sources $p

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
        # Skip an up-to-date copy: a running debug ffm.exe keeps these loaded (and locked),
        # which would otherwise fail the build of the *other* programs.
        $from = Get-Item (Join-Path $llvmBin $dll)
        $to = Get-Item (Join-Path $outDir $dll) -ErrorAction SilentlyContinue
        if ($to -and $to.Length -eq $from.Length -and $to.LastWriteTimeUtc -eq $from.LastWriteTimeUtc) { continue }
        Copy-Item $from.FullName $outDir -Force
    }
}

if ($Run) {
    & $built[$Target] @RunArgs
    exit $LASTEXITCODE   # pass the program's exit code on (e.g. failed unit tests -> non-zero)
}
