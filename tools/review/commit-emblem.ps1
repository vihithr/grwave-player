# Commit the TELEMETRY emblem follow-up (phone size, clearer matrix, flaring eyes) on the feature branch and push the branch.
Set-Location (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
git switch phase2e-emblem-eyes
git add core/src/costumes/forms_field.cpp core/src/scenes/telemetry_scene.cpp .kiro/steering/visual-design.md tools/review/shoot.mjs tools/review/commit-emblem.ps1
git -c user.name=vihithr -c user.email=vihithr@users.noreply.github.com commit -q -m "TELEMETRY emblem fits the phone, POSSESSED matrix clearer and inside the outline, eyes flare and flicker"
git push -q origin phase2e-emblem-eyes
git log --oneline -1
git status -s
