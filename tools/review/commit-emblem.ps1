# Commit the POSSESSED emblem aura (EMF ring, trigram ring + ash, hitodama) on the feature branch and push the branch.
Set-Location (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
node scripts/check-baseline.mjs
if ($LASTEXITCODE -ne 0) { exit 1 }
git switch phase2e-emblem-eyes
git add core/src/costumes/archetype.h core/src/costumes/archetypes.cpp core/src/costumes/forms.h core/src/costumes/forms_field.cpp core/src/scenes/telemetry_scene.cpp core/src/layouts/stage.cpp .kiro/steering/visual-design.md tools/review/commit-emblem.ps1
git -c user.name=vihithr -c user.email=vihithr@users.noreply.github.com commit -q -m "POSSESSED aura around the emblem: C-01 EMF ring, C-03 trigram ring and ash, C-04 circling hitodama"
git push -q origin phase2e-emblem-eyes
git log --oneline -1
