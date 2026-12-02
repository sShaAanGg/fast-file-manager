# build.ps1 - builds fast-file-manager with llvm-mingw (clang).
#
# Usage:
#   .\build.ps1                 # debug build (default)
#   .\build.ps1 -Config profile
#   .\build.ps1 -Config release
#   .\build.ps1 -Run -- C:\Windows\System32    # build, then run with arguments
#
# If scripts are blocked by execution policy, run:
#   powershell -ExecutionPolicy Bypass -File .\build.ps1

param(
    [ValidateSet('debug', 'profile', 'release')]
    [string]$Config = 'debug',
    [switch]$Run,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$RunArgs
)

$ErrorActionPreference = 'Stop'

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
    '-municode',            # lets us use wmain() for UTF-16 command-line args
    "-I$PSScriptRoot\src",  # includes are written relative to src/, e.g. "fs/dir_list.h"
    '-DUNICODE', '-D_UNICODE',
    '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX'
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

# Libraries to link (add more here later, e.g. -ld2d1 -ldwrite -lole32)
$libs = @()

# --- Build --------------------------------------------------------------------
$outDir = Join-Path $PSScriptRoot "build\$Config"
New-Item -ItemType Directory -Force $outDir | Out-Null
$exe = Join-Path $outDir 'ffm.exe'

# @( ) forces an array even when there is only one .cpp file; otherwise @sources
# would splat a single string character-by-character.
$sources = @(Get-ChildItem (Join-Path $PSScriptRoot 'src') -Filter *.cpp -Recurse | ForEach-Object FullName)

$linkFlags = @()
if ($Config -ne 'release') { $linkFlags += '-Wl,--pdb=' }   # write ffm.pdb next to ffm.exe
# Bake the C++ runtime (libc++, libunwind) into the exe so it has no DLL dependencies.
# Not for debug: ASan needs the dynamic runtime, so we copy those DLLs instead (below).
if ($Config -ne 'debug') { $linkFlags += '-static' }

Write-Host "[$Config] $clang" -ForegroundColor Cyan
& $clang @common @flags @sources -o $exe @linkFlags @libs
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

# Debug builds load ASan + the C++ runtime as DLLs; copy them next to the exe so it
# runs even if llvm-mingw\bin is not on PATH (otherwise: exit 0xC0000135, DLL not found).
if ($Config -eq 'debug') {
    foreach ($dll in 'libclang_rt.asan_dynamic-x86_64.dll', 'libc++.dll', 'libunwind.dll') {
        Copy-Item (Join-Path $llvmBin $dll) $outDir -Force
    }
}

Write-Host "Built $exe" -ForegroundColor Green

if ($Run) { & $exe @RunArgs }
