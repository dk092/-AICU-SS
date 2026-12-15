# build.ps1 - build entry for main-repo impl/ and tests/ (Windows + MinGW gcc)
# Pure ASCII on purpose: Windows PowerShell 5.1 reads BOM-less scripts as GBK and
# mangles non-ASCII characters into parse errors.
#
# Usage:
#   .\tests\build.ps1              # build and run all suites
#   .\tests\build.ps1 -NoRun       # build only
#
# No make required. CI equivalent:
#   gcc -std=c99 -Wall -Wextra -Iimpl/crypto tests/test_sha256.c impl/crypto/sha256.c -o test_sha256

param([switch]$NoRun)

$ErrorActionPreference = 'Stop'

$root  = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$impl  = Join-Path $root 'impl'
$tests = Join-Path $root 'tests'
$kat   = Join-Path $root 'specs\kat\sha256-v1.txt'

$gccCmd = Get-Command gcc -ErrorAction SilentlyContinue
if (-not $gccCmd) { throw 'gcc not found in PATH (MinGW required)' }
$gcc = $gccCmd.Source

$suites = @(
    @{ name = 'test_sha256'; src = 'test_sha256.c'; impl = 'crypto\sha256.c'; inc = 'crypto' }
)

$failed = 0
foreach ($s in $suites) {
    $exe  = Join-Path $tests ($s.name + '.exe')
    $srcA = Join-Path $tests $s.src
    $srcB = Join-Path $impl  $s.impl
    $incD = Join-Path $impl  $s.inc

    Write-Host ("== build " + $s.name + " ==") -ForegroundColor Cyan
    & $gcc -std=c99 -Wall -Wextra -Werror -O2 -I $incD $srcA $srcB -o $exe
    if ($LASTEXITCODE -ne 0) { Write-Host ("build FAILED: " + $s.name) -ForegroundColor Red; $failed++; continue }

    if (-not $NoRun) {
        Write-Host ("== run " + $s.name + " ==") -ForegroundColor Cyan
        & $exe $kat
        if ($LASTEXITCODE -ne 0) { $failed++ }
    }
}

if ($failed) { Write-Host ("`nFAILED suites: " + $failed) -ForegroundColor Red; exit 1 }
Write-Host "`nALL PASS" -ForegroundColor Green
exit 0
