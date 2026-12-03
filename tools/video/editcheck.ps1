Set-Location $PSScriptRoot
$p = 'site\web\audio\mm3-possession-protocol.opus'
"--- bed full band around the cut (video 66.02)"; node gapcheck.mjs bed.wav 64.4 67.7
"--- bed >4 kHz"; node gapcheck.mjs bed.wav 64.4 67.7 highpass=f=4000,highpass=f=4000
"--- bed <150 Hz"; node gapcheck.mjs bed.wav 64.4 67.7 lowpass=f=150,lowpass=f=150
"--- source bar 33 end -> 34 (continuous, reference)  >4k"; node gapcheck.mjs $p 56.4 59.0 highpass=f=4000,highpass=f=4000
"--- source bars 66-68 >4k"; node gapcheck.mjs $p 111.2 116.2 highpass=f=4000,highpass=f=4000
"--- source bars 70-72 >4k"; node gapcheck.mjs $p 117.9 121.2 highpass=f=4000,highpass=f=4000
"--- source bars 70-72 full"; node gapcheck.mjs $p 117.9 121.2
