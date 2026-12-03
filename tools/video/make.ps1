# Re-render the whole demo video from scratch (about 10 minutes):
#   setup (copy web/ from the repo, build render.html, self-made drop file) -> frame render -> music bed
#   -> loudnorm mux, contact sheet, EDL -> sync check
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
& .\setup.ps1 | Out-Null
node render.mjs
node bed.mjs
node finish.mjs
node sync.mjs grwave-demo.mp4
node sync-grid.mjs
node cutcheck.mjs
