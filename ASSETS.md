# Asset Ledger

Every non-code asset in this repository is listed here.
Only original, generated, public-domain, or CC0 / OFL-licensed material is allowed.

| Path | Author | License | Source |
|------|--------|---------|--------|
| `web/audio/pd-danse-macabre-stokowski-1925.opus` | Saint-Saëns, *Danse macabre*; Philadelphia Symphony Orchestra, cond. Leopold Stokowski (Victor 6505, recorded 1925-04-29) | Public domain (US sound recording published 1925, term expired; Commons `PD-US-record-expired`) | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:PhiladelphiaSymphonyOrchestra-DanseMacabre.ogg), from [Internet Archive](https://archive.org/details/PhiladelphiaSymphonyOrchestra-DanseMacabre); first 3:00, 1 s fades, loudnorm −14 LUFS, Opus 96 kbps |
| `web/audio/pd-hall-mountain-king-musopen.opus` | Grieg, *In the Hall of the Mountain King*; Czech National Symphony Orchestra for Musopen (2012) | Public domain, released worldwide by Musopen | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Musopen_-_In_the_Hall_Of_The_Mountain_King.ogg); full piece, loudnorm −14 LUFS, Opus 96 kbps |
| `web/audio/pd-chopin-funeral-march-xenopoulos.opus` | Chopin, Piano Sonata No. 2, III. *Marche funèbre*; Andreas Xenopoulos (Musopen) | CC0 1.0 | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Frederic_Chopin_Piano_Sonata_No.2_in_B_flat_minor_Op35_-_III_Marche_Funebre.ogg); first 3:00, 1 s fades, loudnorm −14 LUFS, Opus 96 kbps |

Encode command for the public-domain tracks:
`ffmpeg -ss 0 -t <len> -i <src> -af "afade=t=in:d=1,afade=t=out:st=<len-1>:d=1,loudnorm=I=-14:TP=-1.5:LRA=11" -ac 2 -ar 48000 -c:a libopus -b:a 96k <out>.opus`

The built-in demo track "Moth Hymn for a Dying Valve" is synthesized in code at runtime
(`web/src/audio/demo-track.js`), so it is not a stored asset.
