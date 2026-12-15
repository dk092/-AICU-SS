# build.ps1 - build entry for main-repo impl/ and tests/ (Windows + MinGW gcc)
# Pure ASCII on purpose: Windows PowerShell 5.1 reads BOM-less scripts as GBK and
# mangles non-ASCII characters into parse errors.
#
# Usage:
#   .\tests\build.ps1              # build and run all suites
#   .\tests\build.ps1 -NoRun       # build only
#
# No make required. CI equivalent (per suite):
#   gcc -std=c99 -Wall -Wextra -Werror -Iimpl/crypto tests/test_sha256.c impl/crypto/sha256.c -o test_sha256
#   gcc -std=c99 -Wall -Wextra -Werror -Iimpl/seal -Iimpl/crypto -Ispecs ^
#       tests/test_seal.c impl/seal/aicu_seal.c impl/seal/storage_file.c impl/crypto/sha256.c -o test_seal
#
# include note: impl/seal/aicu_seal.h includes "aicu_witness_record.h" by BARE NAME.
# The specs dir is supplied through -I, never through a relative path, so the same
# sources compile unchanged after being copied into a sub-repo (vendor copy) where
# specs live in fw/specs or .vendor/specs.

param([switch]$NoRun)

$ErrorActionPreference = 'Stop'

$root  = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$impl  = Join-Path $root 'impl'
$tests = Join-Path $root 'tests'
$specs = Join-Path $root 'specs'
$kat   = Join-Path $root 'specs\kat\sha256-v1.txt'

$gccCmd = Get-Command gcc -ErrorAction SilentlyContinue
if (-not $gccCmd) { throw 'gcc not found in PATH (MinGW required)' }
$gcc = $gccCmd.Source

# Each suite: name, main source, impl sources (relative to impl\), include dirs.
$suites = @(
    @{ name = 'test_sha256'
       src  = 'test_sha256.c'
       impl = @('crypto\sha256.c')
       inc  = @('crypto') },
    @{ name = 'test_seal'
       src  = 'test_seal.c'
       impl = @('seal\aicu_seal.c', 'seal\storage_file.c', 'crypto\sha256.c')
       inc  = @('seal', 'crypto', $specs) },
    @{ name = 'test_bus_handler'
       src  = 'test_bus_handler.c'
       impl = @('bus\aicu_bus_handler.c')
       inc  = @('bus', $specs) },
    @{ name = 'test_port'
       src  = 'test_port.c'
       impl = @('transport\aicu_port_mem.c')
       inc  = @('transport') }
)

$failed = 0
foreach ($s in $suites) {
    $exe = Join-Path $tests ($s.name + '.exe')

    $gccArgs = @('-std=c99', '-Wall', '-Wextra', '-Werror', '-O2')
    foreach ($d in $s.inc) {
        if ($d -eq $specs) { $gccArgs += @('-I', $specs) }
        else               { $gccArgs += @('-I', (Join-Path $impl $d)) }
    }
    $gccArgs += (Join-Path $tests $s.src)
    foreach ($f in $s.impl) { $gccArgs += (Join-Path $impl $f) }
    $gccArgs += @('-o', $exe)

    Write-Host ("== build " + $s.name + " ==") -ForegroundColor Cyan
    & $gcc @gccArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Host ("build FAILED: " + $s.name) -ForegroundColor Red
        $failed++
        continue
    }

    if (-not $NoRun) {
        Write-Host ("== run " + $s.name + " ==") -ForegroundColor Cyan
        & $exe $kat
        if ($LASTEXITCODE -ne 0) { $failed++ }
    }
}

if ($failed) {
    Write-Host ("`nFAILED suites: " + $failed) -ForegroundColor Red
    exit 1
}
Write-Host "`nALL PASS" -ForegroundColor Green
exit 0
