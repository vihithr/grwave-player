# Commit the 2026-12-04 review fixes (pre-rise, seek, quiet tail, ceiling count) on a feature branch and push the branch.
Set-Location (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
node scripts/check-baseline.mjs
if ($LASTEXITCODE -ne 0) { exit 1 }
git switch -c phase2e-review-fixes
git add core/src/dynamics/activation.cpp core/src/analysis/songmap_sections.cpp core/tests/test_songmap_v21.cpp tools/review/commit-review-fixes.ps1
git -c user.name=vihithr -c user.email=vihithr@users.noreply.github.com commit -q -m "Songmap review fixes: pre-rise without a BUILD and on this frame's anticipation, seek clears it, no MANIFEST tail into a quiet bar, ceiling skips silent bars"
git push -q origin phase2e-review-fixes
git log --oneline -1
