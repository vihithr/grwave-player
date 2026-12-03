# Devpost gallery: 3:2 PNG stills from the rendered demo (full face kept, padded top/bottom on the LAB background)
Set-Location $PSScriptRoot
$shots = @{ '1-dormant' = 8.5; '2-emf-sweep' = 39.0; '3-candle-calavera' = 86.2; '4-shutter-talisman' = 93.5; '5-procession-hyakki' = 99.0; '6-gate-tracklist' = 126.0 }
New-Item -ItemType Directory -Force -Path out\gallery | Out-Null
foreach ($k in $shots.Keys) {
  ffmpeg -v error -y -ss $shots[$k] -i out\grwave-demo.mp4 -frames:v 1 -vf "pad=1920:1280:0:100:0x050608" "out\gallery\$k.png"
}
Get-ChildItem out\gallery | Select-Object Name, @{n='MB';e={[math]::Round($_.Length/1MB,2)}}
