# Swap the closing music to Lantern Jig without a full re-render: blank the old piano credit line
# on the end card (y 845-887, from 164.35 s), rebuild the bed, mux, share encode.
Set-Location $PSScriptRoot
ffmpeg -v error -y -i out\frames-only-no-audio.mp4 -vf "drawbox=x=660:y=845:w=600:h=42:color=0x050608:t=fill:enable='gte(t,164.35)'" -c:v libx264 -profile:v high -preset medium -crf 18 -pix_fmt yuv420p -r 60 -movflags +faststart out\video.mp4
node bed.mjs
node finish.mjs
ffmpeg -v error -y -i out\grwave-demo.mp4 -c:v libx264 -preset slow -crf 23 -maxrate 6M -bufsize 12M -pix_fmt yuv420p -c:a copy -movflags +faststart out\grwave-demo-share.mp4
ffmpeg -v error -y -ss 167 -i out\grwave-demo.mp4 -frames:v 1 -vf "crop=1920:300:0:650" out\endline.png
Remove-Item out\video.mp4
Get-ChildItem out\grwave-demo*.mp4 | Select-Object Name, @{n='MB';e={[math]::Round($_.Length/1MB,1)}}
