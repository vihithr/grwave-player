# One-off: commit the TELEMETRY emblem / glowing eyes / C-03 jiangshi change on a feature branch and push the branch.
Set-Location (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
git switch -c phase2e-emblem-eyes
git add core/src/costumes/archetype.h core/src/costumes/archetypes.cpp core/src/costumes/glyphs_c03.cpp core/src/costumes/glyphs.h core/src/costumes/forms.h core/src/costumes/forms_field.cpp core/src/layouts/stage.cpp core/src/layouts/stage.h core/src/scenes/telemetry_scene.cpp core/src/scenes/candle_circle.cpp web/src/render/palettes.js README.md .kiro/steering/visual-design.md tools/review/shoot.mjs tools/review/shoot-local.ps1 tools/review/commit-emblem.ps1
git -c user.name=vihithr -c user.email=vihithr@users.noreply.github.com commit -q -m "TELEMETRY: big emblem behind the scope, POSSESSED eyes glow, C-03 emblem becomes a jiangshi face"
git push -q origin phase2e-emblem-eyes
git log --oneline -1
git status -s
