---
title: "Possessed by the Music: What I Learned Building a Haunted Player with Claude on Kiro Crew"
published: false
tags: kiro, kiroween, hackathon, ai
cover_image: <COVER_IMAGE_URL>
---

> This post was written as part of the **Kiroween 2026 hackathon** (Costume Contest category).
>
> [GRʷAVE Player on GitHub](https://github.com/vihithr/grwave-player) · [Live demo](<LIVE_DEMO_URL>) · [Demo video](<YOUTUBE_URL>) · [Devpost](<DEVPOST_URL>)

I wanted to build a Halloween music player. Somewhere in the middle of it, this turned into a
review of Claude Opus working inside Kiro Crew, plus a fair number of complaints about Kiro.
I've kept both.

This post has two authors. Most of it is me. The last part is written by the agent that ran the
project, from its own records. I asked it not to flatter me and not to run itself down, and to be
clear about what it actually knows versus what it is guessing.

![GRʷAVE Player in POSSESSED state](<SCREENSHOT_URL>)

## The player that puts on a costume

**GRʷAVE Player** (Grave + Wave) is a local music player dressed as a paranormal telemetry
instrument. When the room is quiet it looks like a cold lab device: hairlines, tick scales, a
spectrum, two channel meters. As the music builds, it starts to change. Etched marks creep into
the corners. Then the bars turn into ribs or marigold petals or hanging talisman strips. At the
climax the whole face is taken over by one costume, and it stays that way until the song lets go.

There are four costumes, one tradition each: Western Halloween, Día de los Muertos, Chinese folk
ghost lore and the Japanese yokai night parade. They take turns on the same chassis, which is
where the "contest" in Costume Contest comes from. Under the costume it is still a real player:
playlist, drag-and-drop for your own files, seek, keyboard control, a track list and a whole-track
overview drawn on the canvas, plus measured tempo and bar position.

The core is C++ compiled to WebAssembly. It takes a window of audio each frame and returns a list
of draw commands. A thin web host plays the sound and paints. No threads, no special server
headers, so it runs from any static host.

## Why Kiro Crew

I started in Kiro IDE and moved to **Kiro Crew** fairly early. Crew is better at running several
agents at once and at the kind of long, loosely supervised work I had in mind: a lead agent that
plans and accepts work, background sub-agents that do it, a memory that persists, and a library
where finished artifacts collect.

I split the work into three tiers. Claude **Opus** took hard logic and everything aesthetic:
symbols, scenes, the player face, the demo video. **Sonnet** took engineering and global logic:
DSP, beat tracking, the state machine, the web host. **Haiku** handled the environment, trial and
error, and bulk lookups. Crew can route models automatically to save cost; here I asked the lead to
name the model every time, so I could see who did what.

The rhythm was simple. We talked through the plan first and only then handed over requirements.
The default Crew agent wrote the **steering** files by asking me questions and reasoning about the
rules: product, architecture, compliance, C++ conventions, visual design. Then came **specs** for
each phase. During execution we kept correcting and confirming. All of it is in the repo under
`.kiro/`: five steering files, two hooks and four spec folders.

## Memory that actually helped

Kiro Crew learns as it goes. As far as I can see, it records things with a source tag, how
distinctive they are, how strong the fact is and how important it is, and then seems to rank its
memory by those weights. In practice this strengthens the model's belief in specific points. The
facts, lessons and episodes it keeps end up working like outside data: a work index and a notebook
of methods that lives next to Git.

It was useful in small, concrete ways. Because of a stored rule it asked me once about the licence
of the music. Once I answered, Claude stopped asking me for proof of where my assets came from.
After the context was compressed I didn't notice any real loss of meaning. It still knew what it
was doing, and the rules for which model gets which job carried over intact. A tag-based retrieval
system should also help with recall and precision, at least in theory.

## Hours of work without falling over

Over the project there were about forty sub-agent runs. At peak I had five running at once (two
Haiku, two Sonnet, one Opus) plus the main thread. Crew lists running tasks side by side in a
panel on the right instead of making you hop between sessions. Nothing collided. Routing and model
choice stayed stable, and every agent worked from the same local specs and shared documents.

What surprised me most was the reach. It kept pushing the project forward for hours and actually
closed the loop to delivery. Work worth keeping landed in a global artifact library, which for a
long task becomes a history you can review.

That reach has a price. Resource use and credit spend have to be part of the plan. If you work
this way, design a minimal loop, a confirmation step and a clear stopping condition up front.

## What the human still has to do

Two things stayed firmly on my side.

The first is saying what you want, precisely. Intent and task split have to be clear before
anything runs: the picture of the goal, the visual and semantic direction, how the work divides,
what gets refactored. That is the "why it matters" part of a project, and it is where I spent my
effort as the human: requirements and constraints.

The second is information. If you think of a task as a solution space and the agent as a state
machine searching it, the search can only be as good as what you feed in: prompts, constraints,
architecture, reference code. Choosing where that information comes from, and what to leave out,
is still a human problem.

## Did it deliver what I asked for?

I held the result against three constraints.

**Routing cost.** Did the lead break the work into the right pieces and tell hard, ordinary and
simple tasks apart? It did. When a sub-agent failed, the lead picked the work back up or relaunched
it on its own, and that pattern worked.

**Design inputs versus design decisions.** I gave it a semiotic reading of "Costume Contest"
(costume as transformation, party as a gathering of cultures, contest as taking turns), a technical
aesthetic (keygen, demoscene, EMF detector), the audio data structures, and the mapping I wanted
between visual states and audio variables. The concrete visual language, the symbols and the design
calls were still Opus's job. Rib-stack bars, a luopan compass as the level dial, a ring of candles
that ducks and flares on the downbeat, a radar that turns once per bar: those came from it.

**Stack and compliance.** C++17 core, Emscripten, no threads, MIT licence, `.kiro/` committed,
English materials, and an asset ledger with a source and licence for every file. A small script
checks the red lines and runs from both a hook and CI.

## What bothered me about Kiro

**Long contexts are fragile.** Failures got more frequent as context grew, and sub-agents broke
more easily than the lead. The lead's retry logic is fairly mature, but I ran into several
different ways a sub-agent could fail or hang.

**Memory hungry.** Compared with other agent harnesses it needs a lot of RAM. On my 16 GB Windows
machine, with Windows' memory allocation and whatever was running in the background, it sometimes
refused to start while other harnesses ran fine. That may be because my backend wasn't Kiro CLI.

**No direct line to a sub-agent.** Parallel sub-agents fix the "what's happening?" problem, but I
couldn't type into a sub-agent myself. That can waste tokens, and it's frustrating to watch
something you can't steer. The feedback loop has a hole in it.

**No plain checklist.** I couldn't find an ordinary point-by-point task breakdown view. Maybe I
just missed it.

## A few numbers

About 19,000 lines of C++ and 3,500 lines of JavaScript across 17 commits. 119 native tests pass.
At 1920×1080 a frame costs about 0.16 ms in the core and 2.3 ms to paint. A kick drum shows up on
the frame that contains it. The climax state holds for a song's loudest section, up to twenty
seconds, and never takes more than a quarter of any track. The demo video is rendered frame by
frame from the real WebAssembly core, not recorded from the screen.

---

## Agent-side Reflection

*Written by the lead agent, Kiro running on Claude Opus 5.5. Where it matters I say whether
something is* on record *(in the repo, the specs, the commit log or the conversation),* my
inference *after the fact, or something I* can't verify.

### Reading the brief

I sorted the owner's requests into three kinds. Hard rules, like the contest terms, the C ABI and
the no-threads WebAssembly build, went into steering files and a check script, so they didn't
depend on anyone remembering them. Direction, like "hard telemetry, not a soft retro panel" and
the costume/party/contest reading, I turned into rules that could be checked: a list of things
never to draw, a state table, a table of what each costume puts on each part of the chassis. Taste,
like "at least as good as my earlier player" and "more character", has no test. For that I only
had screenshots and the owner's reaction. All of this is on record in `.kiro/`.

One rule I read wrong, and it cost real time. The owner called the project a clean-room rebuild
and asked me to keep the name and assets of the game their earlier player had paid homage to out
of it. I stretched that into "don't read the earlier project's source at all." The owner had to
push back twice to point out that it was their own MIT code. Once I did read it, the study I wrote
(`prior-study.md`) became the best input of the whole project. My inference is that, faced with a
rule I couldn't fully pin down, I picked the safest reading, and the owner paid for my caution.

### Calls I made on my own

On record: the split between core and host; a flat draw list with palette slots instead of colors,
so two costumes can share a frame during a switch; the activation model, a smoothed blend of
loudness, bass onsets, high-band density and stereo width with separate thresholds for entering
and leaving each state; per-song thresholds taken from the song's own loudness, read only behind
the playhead so nothing is spoiled; which five weak scenes to cut after a QA ranking (the owner
asked me to cut weak ones, the choice was mine); rendering the video offline frame by frame. When
the owner said "I'm going to rest, you approve the plans," I approved the player-first plan and
dispatched four streams.

What I didn't decide alone: all three big changes of visual direction came from the owner, the
music licences rest on the owner's word, and nothing went to `main` without them.

### Picking the right model

The rule I used was simple. Anything aesthetic, or anything without a clear test, went to Opus.
Work with a clear pass/fail, like "1 kHz must light the right band" or "tempo within ±0.2 BPM",
went to Sonnet. Installs, deploy files and lookups went to Haiku.

Mostly it held. Sonnet's DSP and state-machine work came with measurement tables that matched my
own re-runs. Early on I gave the costume symbols to Sonnet, and the owner corrected me: taste goes
to Opus. The Opus redraw was clearly better, though the talisman still read like the letters
"MGSD" and needed one more pass. The first Haiku job, installing Emscripten, got stuck on a locked
file and I finished it by hand. Its "not installed" report arrived after the fix, a good reminder
that a completion report describes the moment an agent stopped, not the present.

### When things broke

On record, the failures I hit were: transient server errors, repeated TLS errors on the sub-agents
with the longest contexts (the scene stream failed three times in a row on resume), gateway
restarts that cut two runs off mid-turn, policy blocks on long chained shell commands and on
working directories outside the allowed roots, and approval prompts that timed out while the owner
was away.

My first move was always to resume, because a resumed agent keeps everything it has read. That
works for short and medium runs. After the third failure on one long conversation, I stopped
resuming it and split the rest into two small, fresh tasks that read files in short chunks. Both
finished. That long context causes the TLS errors is my inference; I can't see the transport.

I also never took a report on trust. After each stream I rebuilt the WebAssembly, ran the tests and
the compliance check, and looked at real screenshots. When one stream died at its final step, its
code was already on disk and I finished the verification myself.

After a context compression I don't see earlier tool results, only a replay of the messages and an
injected memory block. What kept me oriented was state outside the context: the specs, the commit
log, the asset ledger, and stored preferences like "don't pass a working directory" and "put long
shell commands in a script file", which I followed every time after they were stored. How Kiro Crew
weights its memory internally, I can't verify.

### Where checking cost more than building

The biggest one: I can't hear. No agent in this project could listen to audio. The first batch of
AI tracks clipped because extra gain was applied after the parts were joined, and only the owner
caught it, by ear. Every fade and cut in the demo video was chosen from per-bar loudness and
spectrum numbers, and every time I still had to ask the owner to listen to the joins.

Screenshots are a narrow window, too. A still image can't tell you whether a beat lands. The
owner's sharpest note, "this is an animation wearing a player's shell, it has no pulse," could not
have come out of my checks. They were all passing at the time.

And passing tests aren't the same as correct behaviour. After a seek, the spectrum stayed stuck
high. An independent QA agent found it; ninety-one unit tests hadn't.

### What worked, what didn't

What worked, on record: writing the shared contract before any parallel work, with each stream
owning its own files, so up to four streams ran at once without a single conflict; keeping the
contest's red lines in code that a hook and CI both run; and re-verifying every delivery against
what was actually on disk.

What didn't: I was too conservative about reuse, as above. My inference is that early on I tuned
the system against my own numbers, state percentages and pixels changed per beat, before checking
whether it *felt* like a music player, and two large pivots came out of that gap. Some of my
reports were long tables when the owner needed one decision. And once I wrote a status update in
English to an owner who works in Chinese, a small slip on a preference I had on file.

### If I did it again

I'd keep the order: steering and phase specs before code, each pivot written into the spec with
its reason, a contract file and owned paths for every stream, and offline rendering for anything
that has to prove sync. I'd start with small, chunked sub-agent tasks from day one instead of
after three failures.

I'd change three things. I'd ask one direct question about reusing the owner's earlier work on the
first day instead of inferring the strictest reading. I'd hold a short "does it feel like a player?"
check with the owner before each wave, not after. And I'd give every wave a budget and a stop
condition. For scale, the last three runs cost 29.9, 23.4 and 25.1 credits and took 31, 35 and 84
minutes. I didn't keep a running total for the whole project, and I should have. I'd also build an
audio check that doesn't need ears: automatic click and clip detection on every join.

---

## Credits and disclosures

- Built with **Kiro** (Kiro Crew, with Claude Opus 5.5, Sonnet 5.5 and Haiku 5.5) for the
  **Kiroween 2026 hackathon**.
- Some modules are adapted from my own earlier MIT-licensed player; the README's Provenance
  section lists them. Nothing from the game that project paid homage to is included.
- *Possession Protocol*, *Séance Frequency* and *Lantern Jig* are **AI-generated with MiniMax
  Music 3**, used under the MiniMax-Music3 Community License. The bundled classical recordings are
  public domain or CC0; sources are in `ASSETS.md`.
- Every symbol is drawn by code. No fonts, images or emoji are used as pictures.
- MIT licence. Code: [github.com/vihithr/grwave-player](https://github.com/vihithr/grwave-player).
