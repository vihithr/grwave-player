# Builds the C++ core to WebAssembly and copies grwave.js + grwave.wasm into web/wasm/.
#   powershell -ExecutionPolicy Bypass -File scripts/build-wasm.ps1 [-Test] [-Clean]
#   -Test   also builds the core unit tests and runs them under Node via ctest.
#   -Clean  deletes this script's build directories first.
# Expects emcc, cmake and ninja on PATH, or dot-sources scripts/env.ps1 to find them.
param(
    [switch]$Test,
    [switch]$Clean
)

$ErrorActionPreference = 'Continue'   # native tools write progress to stderr; exit codes are checked instead
$root = Split-Path -Parent $PSScriptRoot

if (-not (Get-Command emcc -ErrorAction SilentlyContinue)) {
    $env:EMSDK_QUIET = '1'
    $envScript = Join-Path $PSScriptRoot 'env.ps1'
    if (Test-Path $envScript) { . $envScript }
}
foreach ($tool in 'emcmake', 'cmake', 'ninja') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "$tool not found on PATH (see scripts/env.ps1)" }
}

function Invoke-Step([string]$exe, [string[]]$argv) {
    Write-Host "> $exe $($argv -join ' ')"
    & $exe @argv
    if ($LASTEXITCODE -ne 0) { throw "$exe failed with exit code $LASTEXITCODE" }
}

Push-Location $root
try {
    if ($Clean) {
        foreach ($d in 'build-wasm', 'build-test') { if (Test-Path $d) { Remove-Item -Recurse -Force $d } }
    }

    Invoke-Step 'emcmake' @('cmake', '-G', 'Ninja', '-S', '.', '-B', 'build-wasm', '-DCMAKE_BUILD_TYPE=Release', '-DGRWAVE_BUILD_TESTS=OFF')
    Invoke-Step 'cmake' @('--build', 'build-wasm', '--target', 'grwave_wasm')

    $out = Join-Path $root 'web/wasm'
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    foreach ($f in 'grwave.js', 'grwave.wasm') {
        Copy-Item -Force (Join-Path $root "build-wasm/platform/wasm/$f") (Join-Path $out $f)
    }
    $wasm = Get-Item (Join-Path $out 'grwave.wasm')
    $js = Get-Item (Join-Path $out 'grwave.js')
    Write-Host ("web/wasm/grwave.wasm {0:N0} bytes, grwave.js {1:N0} bytes" -f $wasm.Length, $js.Length)

    if ($Test) {
        Invoke-Step 'emcmake' @('cmake', '-G', 'Ninja', '-S', '.', '-B', 'build-test', '-DCMAKE_BUILD_TYPE=Release', '-DGRWAVE_BUILD_TESTS=ON')
        Invoke-Step 'cmake' @('--build', 'build-test', '--target', 'grwave_tests')
        Invoke-Step 'ctest' @('--test-dir', 'build-test', '--output-on-failure')
    }
}
finally {
    Pop-Location
}
exit 0
