# Print mean volume of the last 30 s of each bundled track in 3 s windows (pick a closing bed).
Set-Location $PSScriptRoot
foreach ($f in Get-ChildItem site\web\audio\*.opus) {
  $d = [double](ffprobe -v error -show_entries format=duration -of csv=p=0 $f.FullName)
  $row = @()
  for ($t = $d - 30; $t -lt $d - 0.5; $t += 3) {
    $o = ffmpeg -hide_banner -ss $t -t 3 -i $f.FullName -af volumedetect -f null - 2>&1 | Select-String 'mean_volume'
    $row += ($o -replace '.*mean_volume: ', '' -replace ' dB', '')
  }
  "{0,-42} {1}" -f $f.Name, ($row -join ' ')
}
