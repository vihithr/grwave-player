Set-Location $PSScriptRoot
ffmpeg -v error -y -i grwave-demo-v3.mp4 -c:v libx264 -preset slow -crf 27 -maxrate 2.2M -bufsize 4.4M -pix_fmt yuv420p -c:a copy -movflags +faststart grwave-demo-v3-share.mp4
"share MB: " + ((Get-Item grwave-demo-v3-share.mp4).Length / 1MB)
ffmpeg -hide_banner -nostats -i grwave-demo-v3-share.mp4 -map 0:a:0 -af ebur128=peak=true -f null - 2>&1 | Select-String 'I:|Peak:'
