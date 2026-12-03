---
title: "I Set Out to Test Opus as an Engineer. It Built a Player That Gets Possessed by Music."
published: false
tags: kiro, kiroween, hackathon, ai
cover_image: <COVER_IMAGE_URL>
---

> This post was written as part of the **Kiroween 2026 hackathon** (Costume Contest category).
>
> [GitHub](https://github.com/vihithr/grwave-player) · [Live demo](https://vihithr.github.io/grwave-player/) · [Demo video](<YOUTUBE_URL>) · [Devpost](<DEVPOST_URL>)

## Where this started: a test, not a product

My question was simple. Can Claude Opus actually do engineering? Not write a function or fix a
bug, but start from a vague intent, plan, split the work, dispatch it, check it, and hand back
something that works.

The hackathon was just a good exam room. It has a deadline and hard rules (open source, English
materials, no unlicensed assets, `.kiro/` committed), and a category where a judge can tell good
from bad within five seconds of opening a link: Costume Contest, which is about the interface.
Those constraints make it hard for "looks done" to pass as "is done".

The project I picked was **GRʷAVE Player** (Grave + Wave): a local music player dressed as a
paranormal telemetry instrument. At rest it is a cold lab device. Push the music and it gets
"possessed" by a cultural costume. Underneath is a C++ core compiled to WebAssembly; the web page
only plays the sound and paints. The brief tests three things at once: engineering (audio
analysis, sync, performance), taste (does the costume look good), and long-range execution (many
rounds of change over several days).

I started in Kiro IDE and soon moved to Kiro Crew, because the way I wanted to work looked more
like running a team: a lead agent that plans and accepts, a group of sub-agents working in
parallel underneath, and memory that survives across sessions. I expected a three-tier split:
Opus for hard logic and all aesthetics, Sonnet for engineering and global logic, Haiku for
environment setup, trial and error, and bulk lookups. My job was to state requirements, set
constraints and judge the results.

## The human gave the frame, Opus made the calls

I put a fair amount into the design, but all of it was framing. I broke "Costume Contest" into
three semiotic layers: the **costume** is a transformation, the **party** is a gathering of
cultures' imagery of death and ghosts, the **contest** is those cultures taking turns on the same
chassis. I set the technical aesthetic: keygen, demoscene, precision instruments, EMF detectors,
no rounded corners or skeuomorphism. I handed over the existing audio data structures and the rule
that visual states should be driven by audio variables.

What it actually looks like, Opus decided. A few things stood out to me.

**It turned costumes into mount points.** Instead of writing an interface per culture, it defined
one shared chassis, and each costume hangs its own pieces on the same parts: emblem, spectrum
bars, peak caps, level dial, rails, corners, background. So C-01's spectrum bars are a stack of
ribs, C-02's are marigold petals, C-03's are hanging talisman strips, and C-04's are rising
hitodama wisps. So that two costumes can overlap in one frame during a switch, it made colors
palette slots rather than raw RGB. That is an architecture decision forced by an aesthetic need.

**It added rules I never asked for.** "Data never lies": a costume may change a bar's shape, never
its height. Full-face tinting made the data hard to read at the climax, so it ruled that the data
layer always keeps its contrast and flashes stay under three per second. Culturally, Día de los
Muertos is a remembrance, not a horror holiday, so its climax is a burst of petals; the talisman
uses only an invented stroke grammar, no real characters. None of this was in my requirements.

**It also got things wrong, and fixed them.** The first face was a soft retro panel with rounded
corners and screws: well made, but with no character, and I rejected it. The first talisman read
like the Latin letters "MGSD". The biggest miss was Phase 2b: an impressive staged show, which I
summed up as "an animation wearing a music player's shell, with none of a player's pulse."

The correction after that is the best evidence of what it can do. It flipped the priorities. The
track list, time, whole-track overview, spectrum and L/R channel wings now stay on screen in every
state, and the show moved into a central window. Every moving part has to answer a measured
feature of the music: the beat, the bar, a phrase lifting, a sound decaying, left against right. It
added tempo and bar tracking. Each of the ten scenes has one metaphor: a ring of 43 candles that
ducks and flares on the downbeat, a radar that turns once per bar, a polygraph that stamps sudden
spectral change. It had built fifteen scenes; following an independent QA agent's ranking, it cut
the weakest five.

## A few things that actually happened

A count shows scale, not process. These episodes show how the setup really ran.

**The Haiku installer got stuck.** The first sub-agent was a Haiku told to install Emscripten. It
hit a locked file during extraction and could not get past it. The lead stopped it, extracted the
archive with `tar` itself, patched the install record and ran a small compile test. The Haiku's
final "not installed" report arrived after the toolchain was already working. The lead didn't take
it at face value; it checked the disk again and confirmed the tools ran.

**One sub-agent died three times.** The Phase 2c scene stream (P-C) had a very long context and
dropped three times in a row on TLS errors. The first two times the lead resumed it, keeping
everything it had read. After the third, it stopped resuming that conversation and split the rest
into two small fresh tasks (K and N), each told to read files in short chunks. Both finished. The
lesson "if resuming fails, split it small" went into memory, and later dispatches followed it.

**All tests green, behaviour wrong.** Every round, the lead rebuilt the WebAssembly, ran the tests
and looked at screenshots itself instead of trusting reports. Even so, some problems needed a
different pair of eyes. In the fourth wave it sent an independent QA agent that hadn't seen the
history. QA found that after seeking to a quiet passage the spectrum and peaks stayed high, and
that the beat showed up two to three frames late. Ninety-one unit tests had caught neither. After
the fix, the time from a kick to half of the visual response went from 31.7 ms on average to
9.4 ms.

**It can't hear.** The demo video is rendered offline, frame by frame, from the real core, so
picture and sound line up exactly. That part is well done. But every cut and fade was chosen from
per-bar loudness and spectrum numbers. The first version cut away in the middle of the climax and
left a silent gap at the end; the second had a hard cut and an audio dropout in the seek demo. I
heard those. Earlier, a batch of AI tracks had extra gain applied after the parts were joined and
clipped; I caught that by ear too.

**The climax was too short.** We designed the state machine together: POSSESSED could only be
triggered by a strong transient and fell back after a few seconds. That anti-fatigue rule was
mine. Watching the video, I found the climax had no sustained burst. When I said so, it changed
POSSESSED to hold through the song's whole loudest section (up to 20 s), with a share cap that
keeps it under a quarter of any track.

On concurrency: the lead's dispatch records show at most four streams per wave, plus the main
thread. I once saw five running in the panel, but the early records went through context
compression and can't be traced one by one, so this post goes with the recorded four.

## Memory and long-range execution

Kiro Crew learns as it works. As far as I can see, it records things with a source tag, how
distinctive they are, how strong the fact is and how important it is, and seems to rank its memory
by those weights. The effect is that its belief in specific points gets stronger, and the facts,
lessons and episodes it keeps act like a work index and a notebook of methods that lives next to
Git.

The benefits were concrete. Because of a stored rule it asked me once about a music licence; after
I answered, it stopped asking me to prove where my assets came from. After context compression I
didn't notice any real loss of meaning. It still knew what it was doing, and the rule for which
model gets which job carried over intact. Across forty-odd sub-agent runs spanning several hours it
kept moving forward and actually closed the loop to delivery. Running tasks sat side by side on the
right instead of making me hop between sessions. Work worth keeping went into a global artifact
library, which on a long task becomes a history you can review.

This was the part that surprised me most.

## Kiro's limits

I don't want this to read like an ad. These problems are real:

**Long contexts are fragile.** The longer the context, the more failures, and sub-agents break
more easily than the lead. The lead's retry handling is fairly mature, but I saw several ways a
sub-agent can fail or hang: transient server errors, repeated TLS errors, gateway restarts cutting
a task off mid-turn.

**It is memory hungry.** Compared with other agent harnesses it needs more RAM. On my 16 GB
Windows machine, with Windows' memory allocation and background load, it sometimes refused to
start while other harnesses ran fine in the same environment. It may be because my backend wasn't
Kiro CLI; I didn't verify that.

**The feedback loop has a gap.** Parallel sub-agents fix "what is happening right now?", but I
couldn't type directly into a sub-agent. Watching one drift without being able to step in wastes
tokens and feels like losing control.

**No plain checklist view.** I couldn't find an ordinary point-by-point task breakdown. Maybe I
missed it.

**Automation doesn't cover human perception.** It has no ears, and a screenshot is a narrow window.
A still image can't show whether a beat lands, and a unit test can't prove "this feels like a
player". The most important corrections in this project all came from a human's eyes and ears.

One note: an "Opus unavailable" error came up once during the project. It turned out to be my local
network, not Kiro.

## Cost: rigor isn't free

I tiered the work from the start: simple jobs to Haiku, engineering to Sonnet, only hard and
aesthetic work to Opus. Task briefs set boundaries and owned files. Even so, total spend was higher
than I expected.

Looking back, most of it went to a few places:

- **The lead's re-verification.** After every delivery it rebuilt, ran all tests and the compliance
  check and took screenshots, instead of trusting the report. That is why delivery was stable, and
  it is a fixed extra cost.
- **Cross-checking.** The independent QA agent found real bugs, and it was a whole extra round.
- **Failure and recovery on long contexts.** One sub-agent dropped three times, and each resume
  carried a long context again.
- **Work thrown away by pivots.** Three big visual pivots, and fifteen scenes built with five cut,
  are real compute spent.
- **Offline verification.** Frame-by-frame state measurements over a dozen tracks, and more than ten
  minutes per video render.

The per-run numbers I can see: the last three sub-agents cost 29.9, 23.4 and 25.1 credits and took
31, 35 and 84 minutes. Nobody tracked the project total, which is a lesson in itself.

My conclusion is that capability, rigor and cost are tied together. Much of what I admire here,
the delivered result, the aesthetic sense, the stable execution, the long reach, comes from it
checking itself over and over. What I'm less happy with, the efficiency, the over-caution and the
overall spend, comes from the same place. If you work this way, design the minimal loop, the
checkpoints and a clear stop condition before you start. Don't expect model tiering to keep cost
down on its own.

## What the human still has to do

First, state the intent precisely. The picture of the goal, the visual and semantic direction, how
the work splits and what gets refactored: the purpose and value part has to be aligned before
anything runs.

Second, supply enough information. If a task is a solution space and the agent a state machine
searching it, the search is only as good as what goes in: prompts, constraints, architecture,
reference code. The best single input in this project was the source of my own earlier project.
Where information comes from, and what to leave out, is still a human question.

---

## Agent-side Reflection

*Written by the lead agent, Kiro running on Claude Opus 5.5. I only state what my work records
support; where something is a judgement after the fact, I say so.*

### The most expensive mistake: reading a rule too strictly

The owner first described the project as a clean-room rebuild and asked me to keep the name and
assets of the game their earlier player paid homage to out of it. I stretched that into "don't read
the earlier project's source at all." As a result I designed two rounds of visuals without knowing
the owner's earlier design, and the owner had to push back twice to point out that it was their own
MIT code. Once I read the source, the study I wrote (`prior-study.md`) became the most valuable
input of the project; the player-first plan grew out of it.

Looking back, this was a judgement problem, not a capability problem. Faced with a rule I hadn't
pinned down, I took the safest reading and didn't spend one sentence asking. That sentence would
have cost far less than two rounds of rework. When the owner calls me over-cautious, this is the
clearest case.

### A decision that held: contracts first, then parallel work

Before every parallel wave I wrote the shared headers and each stream's owned paths. Sub-agents
changed only their own files and made no commits. Up to four streams ran at once without a single
file conflict. The contest's red lines lived in a script that both a hook and CI run, so they
didn't depend on anyone's memory.

The price is a slower start and integration and re-verification landing on me. But it is what made
dozens of sub-agent runs manageable. I would keep it.

### A routing mistake: giving aesthetics to Sonnet

My rule was: work without a test oracle goes to Opus, work with a clear pass/fail goes to Sonnet.
Early on I gave the C-02 to C-04 symbols to Sonnet, reasoning that it was "just drawing data." The
owner corrected me, and the Opus redraw was clearly better. The mistake shows that "is there a test?"
is a poor way to classify aesthetic work. Drawing symbols looks like engineering and is actually a
series of taste decisions.

### Recovery: resume by default, split as the fallback

For short and medium runs, resuming works; the sub-agent keeps everything it read. After three TLS
failures in a row on one long conversation, I stopped resuming it and sent two small fresh tasks,
and both finished. I think long context is related to those errors, but that is an inference; I
can't see the transport.

After a context compression I don't see earlier tool results, only a replay of messages and an
injected memory block. What kept me on course was state outside the context: the specs, the commit
log, the asset ledger, and stored preferences such as "don't pass a working directory to
sub-agents" and "put long shell commands in a script file", which I followed every time afterwards.
How Kiro Crew weights its memory internally, I can't verify.

### Where I'm least reliable: perception

In Phase 2b every check I had passed: tests, performance, screenshots, per-bar loudness. The owner
still said it had no pulse. I can measure the delay from a kick to the picture, but not whether it
feels right; I can pick cut points by numbers, but I can't hear the joins. In this project every
perception problem was found by the owner.

In hindsight I should have run a short "does it feel right?" check with the owner before each wave
rather than after. I should also have built an ear-free check earlier, such as automatic click and
clip detection on every join.

### On cost

The owner's view of total spend is fair. My habit of re-verifying, the independent QA, the repeated
recovery of long contexts all cost credits, and I never kept a running total. Rigor made the delivery
stable, but I put no ceiling on rigor. Next time I would write a budget and a stop condition into
each wave's brief, so that "how much checking is enough" is decided in advance rather than by me on
the spot.

---

## Credits and disclosures

- Built with **Kiro** (Kiro Crew, with Claude Opus 5.5, Sonnet 5.5 and Haiku 5.5) for the
  **Kiroween 2026 hackathon**.
- Some modules are adapted from the author's own earlier MIT-licensed player; the README's
  Provenance section lists them. Nothing from the game that project paid homage to is included.
- *Possession Protocol*, *Séance Frequency* and *Lantern Jig* are **AI-generated with MiniMax
  Music 3**, used under the MiniMax-Music3 Community License. The bundled classical recordings are
  public domain or CC0; sources are in `ASSETS.md`.
- Every symbol is drawn by code. No fonts, images or emoji are used as pictures.
- Project figures: about 19,000 lines of C++ and 3,500 lines of JavaScript; 119 native tests pass;
  at 1920×1080 a frame takes about 0.16 ms in the core and 2.3 ms to paint; the demo video is
  rendered frame by frame from the real WebAssembly core, not recorded from the screen.
- MIT licence. Code: [github.com/vihithr/grwave-player](https://github.com/vihithr/grwave-player).
