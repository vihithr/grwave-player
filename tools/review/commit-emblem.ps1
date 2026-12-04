# Commit the TELEMETRY POSSESSED costume pass (stronger emblem, instruments in the accent) on the feature branch and push the branch.
Set-Location (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
node scripts/check-baseline.mjs
if ($LASTEXITCODE -ne 0) { exit 1 }
git switch phase2e-emblem-eyes
git add core/src/scenes/telemetry_scene.cpp .kiro/steering/visual-design.md tools/review/commit-emblem.ps1
git -c user.name=vihithr -c user.email=vihithr@users.noreply.github.com commit -q -m "TELEMETRY POSSESSED: emblem stands out, bench instruments wear the costume (accent double frames, corner glyphs, tinted scales)"
git push -q origin phase2e-emblem-eyes
git log --oneline -1
