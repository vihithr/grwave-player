# Copy the current demo outputs into out/<name>/ before a re-render, so the old cut stays for comparison.
param([string]$Name = 'prev')
Set-Location $PSScriptRoot
$dst = Join-Path 'out' $Name
New-Item -ItemType Directory -Force -Path $dst | Out-Null
foreach ($f in 'grwave-demo.mp4', 'grwave-demo-share.mp4', 'contact.jpg', 'edl.txt', 'frames-log.json', 'make.log') {
  $src = Join-Path 'out' $f
  if (Test-Path $src) { Copy-Item -Force $src $dst }
}
Get-ChildItem $dst | ForEach-Object { '{0}  {1:N1} MB' -f $_.Name, ($_.Length / 1MB) }
