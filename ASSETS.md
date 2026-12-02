# Asset Ledger

Every non-code asset in this repository is listed here.
Only original, generated, public-domain, or CC0 / OFL-licensed material is allowed.

| Path | Author | License | Source |
|------|--------|---------|--------|
| `web/audio/pd-danse-macabre-stokowski-1925.opus` | Saint-Saëns, *Danse macabre*; Philadelphia Symphony Orchestra, cond. Leopold Stokowski (Victor 6505, recorded 1925-04-29) | Public domain (US sound recording published 1925, term expired; Commons `PD-US-record-expired`) | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:PhiladelphiaSymphonyOrchestra-DanseMacabre.ogg), from [Internet Archive](https://archive.org/details/PhiladelphiaSymphonyOrchestra-DanseMacabre); first 3:00, 1 s fades, loudnorm −14 LUFS, Opus 96 kbps |
| `web/audio/pd-hall-mountain-king-musopen.opus` | Grieg, *In the Hall of the Mountain King*; Czech National Symphony Orchestra for Musopen (2012) | Public domain, released worldwide by Musopen | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Musopen_-_In_the_Hall_Of_The_Mountain_King.ogg); full piece, loudnorm −14 LUFS, Opus 96 kbps |
| `web/audio/pd-chopin-funeral-march-xenopoulos.opus` | Chopin, Piano Sonata No. 2, III. *Marche funèbre*; Andreas Xenopoulos (Musopen) | CC0 1.0 | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Frederic_Chopin_Piano_Sonata_No.2_in_B_flat_minor_Op35_-_III_Marche_Funebre.ogg); first 3:00, 1 s fades, loudnorm −14 LUFS, Opus 96 kbps |
| `web/audio/mm3-possession-protocol.opus` ("Possession Protocol") | **AI-generated** by vihithr with MiniMax Music 3 (local open weights) | Generated output used under the [MiniMax-Music3 Community License](https://huggingface.co/MiniMaxAI/MiniMax-Music3); not covered by this repo's MIT license | generated locally by the author; loudnorm −14 LUFS / −1.5 dBTP, Opus 128 kbps |
| `web/audio/mm3-seance-frequency.opus` ("Séance Frequency") | **AI-generated** by vihithr with MiniMax Music 3 | same as above | same pipeline |
| `web/audio/mm3-lantern-jig.opus` ("Lantern Jig") | **AI-generated** by vihithr with MiniMax Music 3 | same as above | same pipeline |

**AI-generated music disclosure.** The three `mm3-*` tracks are machine-generated with MiniMax Music 3,
not human performances. The player labels them `AI-generated · MiniMax Music 3` in the track list,
and their titles end in `[AI]` wherever the player shows them (canvas track list, NOW PLAYING),
as the license's acceptable-use policy requires. They were generated from the author's own prompts,
with no third-party lyrics, melodies or voice imitation. GRʷAVE does not run or expose the model;
it only plays these files.

Encode command for the AI-generated tracks:
`ffmpeg -i <src> -af "loudnorm=I=-14:TP=-1.5:LRA=11" -ac 2 -ar 48000 -c:a libopus -b:a 128k -map_metadata -1 <out>.opus`
`ffmpeg -ss 0 -t <len> -i <src> -af "afade=t=in:d=1,afade=t=out:st=<len-1>:d=1,loudnorm=I=-14:TP=-1.5:LRA=11" -ac 2 -ar 48000 -c:a libopus -b:a 96k <out>.opus`

The built-in demo track "Moth Hymn for a Dying Valve" is synthesized in code at runtime
(`web/src/audio/demo-track.js`), so it is not a stored asset.

## Assets generated or drawn by code (not stored files)

| What | Where | License |
|------|-------|---------|
| Demo track "Moth Hymn for a Dying Valve" (original, 70 s, 88 BPM, seeded PRNG, rendered with an `OfflineAudioContext`) | `web/src/audio/demo-track.js` | MIT (this repo) |
| Pixel font used for all HUD text | `core/src/render/pixel_font.cpp` | MIT (this repo), drawn by code |
| Archetype emblems, caps, corners, rails and wing forms (vector paths and dot-matrix glyphs) | `core/src/costumes/glyphs_c01.cpp` to `glyphs_c04.cpp`, `forms_*.cpp` | MIT (this repo), drawn by code |
| Page favicon | inline SVG data URI in `web/index.html` | MIT (this repo) |

## Not present

The repository contains no raster images, no font files, no icon packs, no video and no
third-party audio beyond the three recordings in the table above (checked with `git ls-files` for
png, jpg, gif, webp, svg, ico, ttf, otf, woff, woff2, wav, mp3, ogg, opus, flac, mp4 and webm).
Screenshots for the README, if added later under `docs/img/`, are captures of this project's own
output and get a line here when they land.
