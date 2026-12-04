# Print the song map plan of one track with the native CLI: per bar time, state, intensity, section label.
# Usage: tools/songmap-proto/states.ps1 [audio file] [t0] [t1]
param([string]$Audio = 'web/audio/mm3-possession-protocol.opus', [double]$T0 = 0, [double]$T1 = 70)
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root
$out = 'tools/songmap-proto/out'
New-Item -ItemType Directory -Force -Path $out | Out-Null
$name = [IO.Path]::GetFileNameWithoutExtension($Audio)
$f32 = Join-Path $out "$name.f32"
if (-not (Test-Path $f32)) { ffmpeg -v error -y -i $Audio -f f32le -ac 2 -ar 48000 $f32 }
$json = Join-Path $out "$name.map.json"
& build-native/grwave_songmap_cli.exe $f32 48000 | Out-File -Encoding utf8 $json
node tools/songmap-proto/states.mjs $json $T0 $T1
