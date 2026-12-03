# run_all.ps1 - runs every GUI test script against one build (decision 0008).
#
#   .\tests\gui\run_all.ps1                                   # build\debug\ffm.exe (ASan)
#   .\tests\gui\run_all.ps1 -Exe build\release\ffm.exe -SkipWsl
#
# Needs an interactive desktop: each script opens real ffm windows. Don't touch the mouse or
# keyboard over them while it runs. Screenshots go to %TEMP%\ffm-gui-tests\<script>\.
[CmdletBinding(PositionalBinding = $false)]
param([string]$Exe, [switch]$SkipWsl)

# Not a param() default: Windows PowerShell 5.1 leaves $PSScriptRoot empty there.
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot '..\..\build\debug\ffm.exe' }
$Exe = (Resolve-Path $Exe).Path
$extra = @(if ($SkipWsl) { '-SkipWsl' })
$failed = @()
foreach ($t in 'navigation', 'controls', 'sidebar', 'selection', 'keyboard', 'opening') {
    # A separate PowerShell per script: each one ends with `exit`, and gets a clean environment.
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "$t.ps1") -Exe $Exe @extra
    if ($LASTEXITCODE -ne 0) { $failed += $t }
}
if ($failed) { Write-Host "FAILED: $($failed -join ', ')" -ForegroundColor Red; exit 1 }
Write-Host 'All GUI tests passed.' -ForegroundColor Green
