# Per track and sample rate: share of bars in each plan state, from the native songmap CLI.
# Usage: tools/songmap-proto/shares.ps1 [label]   -> prints "track rate DOR AWK MAN POS" lines
param([string]$Label = 'now')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $root
$out = 'tools/songmap-proto/out'
New-Item -ItemType Directory -Force -Path $out | Out-Null
foreach ($a in Get-ChildItem web/audio -File) {
  foreach ($sr in 44100, 48000) {
    $f32 = Join-Path $out ("{0}-{1}.f32" -f $a.BaseName, $sr)
    if (-not (Test-Path $f32)) { ffmpeg -v error -y -i $a.FullName -f f32le -ac 2 -ar $sr $f32 }
    $json = Join-Path $out ("{0}-{1}.{2}.json" -f $a.BaseName, $sr, $Label)
    & build-native/grwave_songmap_cli.exe $f32 $sr | Out-File -Encoding utf8 $json
    node -e "const j=JSON.parse(require('fs').readFileSync(process.argv[1],'utf8').replace(/^\uFEFF/,''));const E=j.edges,c=[0,0,0,0];j.states.forEach((s,i)=>c[s]+=E[i+1]-E[i]);const T=c.reduce((a,b)=>a+b,0)||1;console.log(process.argv[2].padEnd(34),process.argv[3],c.map(v=>(100*v/T).toFixed(0).padStart(3)+'%').join(' '))" $json $a.BaseName $sr
  }
}
