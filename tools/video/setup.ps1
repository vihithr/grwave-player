# Copy the player site (commit b95a732) into the scratch area. Repo files stay untouched.
$ErrorActionPreference = 'Stop'
$src = (Get-ChildItem 'F:\' -Directory -Filter 'GR*AVE Player' | Select-Object -First 1).FullName   # non-ASCII name; PS 5.1 reads this file as ANSI
$dst = Join-Path $PSScriptRoot 'site'
New-Item -ItemType Directory -Force -Path (Join-Path $dst 'scripts') | Out-Null
robocopy (Join-Path $src 'web') (Join-Path $dst 'web') /E /XD tests /NFL /NDL /NJH /NJS | Out-Null
Copy-Item (Join-Path $src 'scripts\serve.mjs') (Join-Path $dst 'scripts\serve.mjs') -Force
# render.html = the real index.html + the render host (loaded before main.js) + rail hidden so the stage fills 960x540
$html = [IO.File]::ReadAllText((Join-Path $src 'web\index.html'), [Text.Encoding]::UTF8)
$inject = '<meta charset="utf-8">' + "`n  <script src=""render-host.js""></script>`n  <style>.rail{display:none!important}</style>"
$html = $html.Replace('<meta charset="utf-8">', $inject)
[IO.File]::WriteAllText((Join-Path $dst 'web\render.html'), $html, (New-Object Text.UTF8Encoding $false))
Copy-Item (Join-Path $PSScriptRoot 'render-host.js') (Join-Path $dst 'web\render-host.js') -Force -ErrorAction SilentlyContinue
# use the exact WASM the live site serves (built by CI from main); keep the local build if offline
foreach ($f in 'grwave.wasm', 'grwave.js') {
  try { Invoke-WebRequest "https://vihithr.github.io/grwave-player/wasm/$f" -OutFile (Join-Path $dst "web\wasm\$f") -UseBasicParsing }
  catch { Write-Host "live $f not reachable, using the local build" }
}
Get-ChildItem (Join-Path $dst 'web') | Select-Object Name
# the "drop your own file" track: self-made with ffmpeg's expression source (theremin line + a kick), 16 s
$own = Join-Path $dst 'web\own'
New-Item -ItemType Directory -Force -Path $own | Out-Null
$expr = '0.22*sin(2*PI*t*(330+25*sin(2*PI*6*t))*pow(2,floor(mod(t,4))*5/12))+0.5*sin(2*PI*52*t)*exp(-14*mod(t,0.5))'
ffmpeg -v error -y -f lavfi -i "aevalsrc='$expr|$expr':s=44100:d=16" -c:a pcm_s16le (Join-Path $own 'my-haunted-loop.wav')
Get-Item (Join-Path $own 'my-haunted-loop.wav') | Select-Object Name, Length
