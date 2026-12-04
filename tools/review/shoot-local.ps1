# Serve web/ on 127.0.0.1:5173 and run one capture mode against it (default ONLY=telemetry, OUT=after).
param([string]$Only = 'telemetry', [string]$Out = 'after')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$srv = Start-Process -FilePath node -ArgumentList 'scripts/serve.mjs' -WorkingDirectory $root -PassThru -WindowStyle Hidden
Start-Sleep -Seconds 2
try {
  $env:ONLY = $Only; $env:OUT = $Out; $env:URL = 'http://127.0.0.1:5173/'
  node (Join-Path $root 'tools/review/shoot.mjs')
} finally {
  Stop-Process -Id $srv.Id -ErrorAction SilentlyContinue
}
