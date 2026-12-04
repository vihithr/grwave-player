# Commit the fixed song map analysis rate (web) and the probe tools on a feature branch and push the branch.
Set-Location (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
node scripts/check-baseline.mjs
if ($LASTEXITCODE -ne 0) { exit 1 }
git switch -c phase2e-songmap-rate
git add web/src/audio/songmap.js web/src/player.js tools/video/probe-map.mjs tools/songmap-proto/states.ps1 tools/songmap-proto/states.mjs tools/songmap-proto/shares.ps1 tools/review/commit-songmap-rate.ps1
git -c user.name=vihithr -c user.email=vihithr@users.noreply.github.com commit -q -m "Song map: analyse at 48 kHz on every device (resample a 44.1 kHz decode first), so the plan does not depend on the sound card rate"
git push -q origin phase2e-songmap-rate
git log --oneline -1
