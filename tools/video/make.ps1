# Re-render the whole demo video from scratch (about 10-15 minutes). Outputs go to tools/video/out/.
#   setup (copy web/ from the repo + the live site's WASM, build render.html, self-made drop file)
#   -> frame render -> music bed -> loudnorm mux, contact sheet, EDL -> share encode -> sync checks
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
& .\setup.ps1 | Out-Null
node render.mjs
node bed.mjs
node finish.mjs
ffmpeg -v error -y -i out\grwave-demo.mp4 -c:v libx264 -preset slow -crf 23 -maxrate 6M -bufsize 12M -pix_fmt yuv420p -c:a copy -movflags +faststart out\grwave-demo-share.mp4
node sync-grid.mjs
node cutcheck.mjs
