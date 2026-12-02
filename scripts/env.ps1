# Dot-source in a PowerShell session to put emcc, cmake and ninja on PATH:
#   . .\scripts\env.ps1
# Override locations with $env:EMSDK_ROOT / $env:PY_SCRIPTS if your machine differs.

$emsdk = if ($env:EMSDK_ROOT) { $env:EMSDK_ROOT } else { 'F:\emsdk' }
$pyScripts = if ($env:PY_SCRIPTS) { $env:PY_SCRIPTS } else { Join-Path $env:APPDATA 'Python\Python312\Scripts' }

if (Test-Path $pyScripts) { $env:Path = "$pyScripts;" + $env:Path }
. (Join-Path $emsdk 'emsdk_env.ps1') *> $null

foreach ($tool in 'emcc', 'cmake', 'ninja') {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { Write-Warning "$tool not found on PATH" }
}
