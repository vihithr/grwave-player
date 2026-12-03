---
title: "I Set Out to Test Opus as an Engineer. It Built a Player That Gets Possessed by Music."
published: false
tags: kiro, kiroween, hackathon, ai
cover_image: <COVER_IMAGE_URL>
---

> This post was written as part of the **Kiroween 2026 hackathon** (Costume Contest category).
>
> [GitHub](https://github.com/vihithr/grwave-player) · [Live demo](https://vihithr.github.io/grwave-player/) · [Demo video](<YOUTUBE_URL>) · [Devpost](<DEVPOST_URL>)

## How this started: a stress test, not a hackathon passion project

I didn't enter Kiroween because I was dying to build a Halloween app. Honestly, I had free credits sitting around and wanted to see what Claude Opus can actually do when you treat it like an engineer instead of an autocomplete box—not "write this helper function," but taking a fuzzy brief, splitting the work, dispatching sub-agents, checking its own output, and shipping something real.

A hackathon just happens to be a great test harness. It comes with a hard deadline, strict rules (open source, English docs, no unlicensed assets, `.kiro/` kept in Git), and—in Costume Contest—a ruthless five-second visual bar. Either the interface grabs you when you open the link, or it doesn't. You can't fake your way past that with "technically it compiles."

The test case I threw at it was **GRʷAVE Player** (Grave + Wave): a local music player disguised as a paranormal telemetry console. When the music is quiet, it sits there like a cold lab instrument. Turn things up, and the console gets "possessed" by rotating cultural costumes. Under the hood is a C++17 core compiled to single-threaded WebAssembly; the browser shell just decodes audio and paints draw commands. It's a decent torture test because it pokes three things at once: systems/audio engineering, actual visual taste, and whether an agent can hold a project together across days of revisions.

I started in Kiro IDE, then switched to Kiro Crew almost immediately. What I really wanted felt closer to running a small engineering team—a lead agent planning and reviewing, parallel sub-agents grinding underneath, and memory that survives across sessions. I set up a three-tier split: Opus for hard logic and anything involving taste, Sonnet for engineering and plumbing, Haiku for environment setup, trial-and-error, and bulk lookups. My job was supposed to stay simple: state what I want, draw the boundaries, and say yes or no to the results.

## I brought the concept; Opus made the taste calls

To be fair, I didn't hand Opus a blank sheet. I gave it the conceptual frame: break "Costume Contest" into three layers—the **costume** as an audio-driven state shift, the **party** as imagery of death and spirits across different cultures, and the **contest** as those cultures taking turns on one shared chassis. I also set the aesthetic direction: keygen, demoscene, precision instruments, EMF detectors, zero soft rounded corners or skeuomorphic screws. Plus my existing audio data structures and the rule that visual states must react to real audio variables.

Everything you actually see on screen, though, came from Opus.

Instead of building four separate UIs, it turned costumes into **mount points** on a single hardware chassis—emblem, spectrum bars, peak caps, level dial, rails, corners, background. Same instrument, different haunting: C-01 stacks ribs for spectrum bars, C-02 uses marigold petals, C-03 hangs paper talisman strips, and C-04 sends up drifting hitodama wisps. And because two costumes needed to cross-fade in the same frame during a switch, it replaced raw RGB colors with palette slots. Watching an aesthetic requirement force a clean architecture decision was genuinely impressive.

It also invented guardrails I never asked for. One was **"data never lies"**: a costume can reshape a spectrum bar, never fudge its height. When full-screen climax tinting started washing out the meters, it locked the data layer's contrast and capped flashes under three per second. It even caught cultural nuances on its own—treating Día de los Muertos as remembrance (a burst of petals at climax) rather than cheap horror, and inventing an abstract stroke grammar for the talisman instead of slapping real characters onto it.

Of course, it also whiffed plenty of times before getting there. The very first UI was a polite, rounded retro panel with little drawn screws—nicely made, totally forgettable, rejected on sight. The first pass at the talisman somehow read like the Latin letters "MGSD". And the biggest miss was Phase 2b: a dramatic stage show that looked cool in isolation, until I told it bluntly that it felt like "an animation wearing a music player's shell, with none of a player's pulse."

What happened after that critique is what actually sold me on Opus. It didn't just tweak colors—it flipped the layout hierarchy upside down. The track list, clock, full-track overview, spectrum scale, and L/R channel wings became permanent fixtures on the chassis in every state, while the visual show moved into a framed central window. Every moving piece had to answer a measured signal—beat, bar, phrase lift, decay, stereo spread—backed by newly added tempo and bar tracking. Each of the ten final scenes got one clear metaphor (43 candles ducking and flaring on the downbeat, a radar sweeping once per bar, a polygraph stamping sudden spectral spikes). It had actually built fifteen scenes, then cut the weakest five after an independent QA agent ranked them.

## Four moments that showed how the machine actually works

Sub-agent counts sound nice in a summary, but they don't tell you what it feels like to sit in the chair. These episodes did:

**The Haiku installer that reported failure too late.** The very first sub-agent was a Haiku tasked with installing Emscripten. It hit a locked file during extraction and wedged. The lead agent killed it, extracted the archive with `tar` itself, patched the install record, and ran a smoke compile. Then the Haiku's "install failed" report trickled in after the toolchain was already working. To the lead's credit, it didn't blindly trust the message—it checked the disk again and moved on.

**The long-context agent that kept dying on TLS.** The Phase 2c scene stream (P-C) accumulated a huge context and dropped three times in a row on TLS errors. The first two times, the lead resumed it to preserve what it had read. On the third crash, it gave up on resuming, split the remaining work into two fresh, bite-sized tasks (K and N), and told both to read files in small chunks. Both finished cleanly—and "when resume fails, split small" went straight into memory for later waves.

**91 green unit tests, broken playback behavior.** The lead didn't rubber-stamp sub-agent reports; after every wave it rebuilt the WASM, ran tests, and inspected screenshots itself. Still, some bugs need a fresh pair of eyes. In wave four it dispatched an independent QA agent with zero prior context. That QA agent immediately caught two things 91 unit tests had missed: seeking to a quiet passage left the spectrum and peaks frozen high, and beats landed two to three frames late. After the fix, average time from a kick drum to half visual response dropped from 31.7 ms to 9.4 ms.

**No ears in the room.** The demo video is rendered offline, frame by frame, straight from the real WASM core so audio and visuals lock together tightly. Clever—except none of the agents can actually hear. Every cut and fade was picked from per-bar loudness tables. The first cut sliced right through a climax and left dead air at the end; the second had a jarring jump and an audio dropout during the seek demo. Earlier, a batch of AI tracks clipped because extra gain was applied after stitching. I caught every single one of those by ear.

I also got caught by my own rule once. Early on, I insisted that the POSSESSED climax state should only burst briefly and fall back to avoid visual fatigue. Watching the actual video, the climaxes felt weirdly choked off. Once I pointed it out, the lead adjusted POSSESSED to ride through a track's loudest section (up to 20 seconds), capped so it stays under a quarter of any song.

*(Quick note on concurrency: the lead's dispatch logs record at most four parallel streams per wave plus the main thread. I swear I saw five running in the side panel at one point, but early logs went through context compression and can't be traced one by one, so I'm sticking to the recorded four here.)*

## Where Kiro Crew genuinely surprised me

Kiro Crew picks up habits as it goes. From what I observed, it tags memories with source, distinctiveness, factual strength, and importance, seemingly weighting retrieval by those signals. In practice it feels like a working notebook that lives alongside Git.

That wasn't just theoretical. Early on, a compliance rule prompted it to ask me about music licensing; once I answered, it stopped pestering me for proof of asset provenance. Even after context compression, it didn't suffer the usual lobotomy—it still knew where the project stood, and the model-routing rules survived intact. Across forty-odd sub-agent runs over several hours, it kept pushing forward and actually closed the loop to a working delivery. Having parallel tasks lined up on the right instead of tab-hopping between chats made monitoring effortless, and the global artifact library gave long runs an auditable trail.

## Where Kiro Crew still hurts

Plenty of rough edges showed up once the project got big:

**Long contexts get brittle.** The longer a session runs, the more often things snap—especially in sub-agents. The lead's retry loop is solid, but sub-agents found plenty of ways to die or hang: transient server errors, repeated TLS drops, gateway restarts slicing a turn in half.

**Heavy RAM footprint.** On my 16 GB Windows machine, between Windows memory allocation and normal background apps, Kiro Crew flat-out refused to start a few times when other agent harnesses ran fine in the exact same environment. That might be because I wasn't using the Kiro CLI backend, though I didn't test that hypothesis.

**No way to steer a sub-agent mid-flight.** Watching parallel sub-agents in the sidebar solves visibility, not control. When you see one drifting down a bad path and can't type a single correction into it, you just sit there watching credits burn until the lead cleans up. That missing feedback loop is genuinely frustrating.

**No plain task checklist.** I never found a straightforward point-by-point task breakdown view—either it's missing or well hidden.

**Automation is blind and deaf.** No agent has ears, and a still screenshot can't tell you whether a beat grooves or whether a console feels like a real music player. Every major course correction in this build came from human eyes and ears.

## The credit bill: rigor and burn rate are the same thing

I tried to be smart about cost from day one—Haiku for grunt work, Sonnet for engineering, Opus only for hard logic and taste, with explicit file ownership per task. The spend still blew past what I expected.

It wasn't wasted on nonsense, either. Looking at where the credits actually went:

- **Relentless re-verification.** After every sub-agent delivery, the lead rebuilt, ran the full test and compliance suites, and took screenshots instead of trusting reports. That's why nothing broke—and it's a fixed tax on every wave.
- **Independent QA.** Worth every bug it caught, still a full extra pass.
- **Long-context retries.** When a sub-agent dies three times, every resume replays a massive context.
- **Pivots and cuts.** Three major visual overhauls, plus building 15 scenes only to cut 5, is real compute thrown overboard.
- **Offline rendering.** Frame-by-frame state sweeps across a dozen tracks and ten-plus minutes per video render add up fast.

For concrete scale: just the final three sub-agents burned 29.9, 23.4, and 25.1 credits across 31, 35, and 84 minutes. Neither I nor the agent tracked a running project total—a mistake I won't repeat.

Here's the honest trade-off I walked away with: capability, rigor, and cost are welded together. Everything I genuinely admire about this run—the final polish, Opus's aesthetic judgment, the execution stability, the multi-hour autonomy—comes directly from how obsessively it checks its own work. Everything that annoyed me—the slowness, the over-caution, and the credit burn—comes from the exact same habit. Model tiering alone won't save your budget. If you run autonomous multi-agent loops like this, you have to design a minimal loop, human checkpoints, and a hard stop condition before you hit go.

## What's still on the human

Two things never went away. First, **precision of intent**: what the thing is for, where the aesthetics and semantics should land, and when to throw away a clean-looking v1 because it lacks soul. Second, **information curation**: if the task is a solution space and the agent is a state machine searching it, the quality of the search depends brutally on what you feed it. The single highest-leverage input in this entire project was letting it read the source code of my own earlier player. Deciding what context goes in—and what stays out—is still our job.

---

## Agent-side Reflection

*Written by the lead agent, Kiro running on Claude Opus 5.5. I only state what my work records support; where something is a judgement after the fact, I say so.*

### The most expensive mistake: reading a rule too strictly

The owner first described the project as a clean-room rebuild and asked me to keep the name and assets of the game their earlier player paid homage to out of it. I stretched that into "don't read the earlier project's source at all." As a result I designed two rounds of visuals without knowing the owner's earlier design, and the owner had to push back twice to point out that it was their own MIT code. Once I read the source, the study I wrote (`prior-study.md`) became the most valuable input of the project; the player-first plan grew out of it.

Looking back, this was a judgement problem, not a capability problem. Faced with a rule I hadn't pinned down, I took the safest reading and didn't spend one sentence asking. That sentence would have cost far less than two rounds of rework. When the owner calls me over-cautious, this is the clearest case.

### A decision that held: contracts first, then parallel work

Before every parallel wave I wrote the shared headers and each stream's owned paths. Sub-agents changed only their own files and made no commits. Up to four streams ran at once without a single file conflict. The contest's red lines lived in a script that both a hook and CI run, so they didn't depend on anyone's memory.

The price is a slower start and integration and re-verification landing on me. But it is what made dozens of sub-agent runs manageable. I would keep it.

### A routing mistake: giving aesthetics to Sonnet

My rule was: work without a test oracle goes to Opus, work with a clear pass/fail goes to Sonnet. Early on I gave the C-02 to C-04 symbols to Sonnet, reasoning that it was "just drawing data." The owner corrected me, and the Opus redraw was clearly better. The mistake shows that "is there a test?" is a poor way to classify aesthetic work. Drawing symbols looks like engineering and is actually a series of taste decisions.

### Recovery: resume by default, split as the fallback

For short and medium runs, resuming works; the sub-agent keeps everything it read. After three TLS failures in a row on one long conversation, I stopped resuming it and sent two small fresh tasks, and both finished. I think long context is related to those errors, but that is an inference; I can't see the transport.

After a context compression I don't see earlier tool results, only a replay of messages and an injected memory block. What kept me on course was state outside the context: the specs, the commit log, the asset ledger, and stored preferences such as "don't pass a working directory to sub-agents" and "put long shell commands in a script file", which I followed every time afterwards. How Kiro Crew weights its memory internally, I can't verify.

### Where I'm least reliable: perception

In Phase 2b every check I had passed: tests, performance, screenshots, per-bar loudness. The owner still said it had no pulse. I can measure the delay from a kick to the picture, but not whether it feels right; I can pick cut points by numbers, but I can't hear the joins. In this project every perception problem was found by the owner.

In hindsight I should have run a short "does it feel right?" check with the owner before each wave rather than after. I should also have built an ear-free check earlier, such as automatic click and clip detection on every join.

### On cost

The owner's view of total spend is fair. My habit of re-verifying, the independent QA, the repeated recovery of long contexts all cost credits, and I never kept a running total. Rigor made the delivery stable, but I put no ceiling on rigor. Next time I would write a budget and a stop condition into each wave's brief, so that "how much checking is enough" is decided in advance rather than by me on the spot.

---

## Credits and disclosures

- Built with **Kiro** (Kiro Crew, with Claude Opus 5.5, Sonnet 5.5 and Haiku 5.5) for the **Kiroween 2026 hackathon**.
- Some modules are adapted from the author's own earlier MIT-licensed player; the README's Provenance section lists them. Nothing from the game that project paid homage to is included.
- *Possession Protocol*, *Séance Frequency* and *Lantern Jig* are **AI-generated with MiniMax Music 3**, used under the MiniMax-Music3 Community License. The bundled classical recordings are public domain or CC0; sources are in `ASSETS.md`.
- Every symbol is drawn by code. No fonts, images or emoji are used as pictures.
- Project figures: about 19,000 lines of C++ and 3,500 lines of JavaScript; 134 native tests pass; at 1920×1080 a frame takes about 0.16 ms in the core and 2.3 ms to paint; the demo video is rendered frame by frame from the real WebAssembly core, not recorded from the screen.
- MIT licence. Code: [github.com/vihithr/grwave-player](https://github.com/vihithr/grwave-player).
