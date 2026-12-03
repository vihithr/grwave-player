# Grab single frames from a video at given seconds: .\grab.ps1 video-part.mp4 2 8 12
param([string]$file, [Parameter(ValueFromRemainingArguments = $true)][string[]]$times)
$dir = Join-Path $PSScriptRoot 'check'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
foreach ($t in $times) {
  ffmpeg -v error -y -ss $t -i (Join-Path $PSScriptRoot $file) -frames:v 1 -vf scale=960:-1 (Join-Path $dir "f_$t.png")
}
Get-ChildItem $dir | Select-Object Name, Length
