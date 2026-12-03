---
title: "Kiro Crew as an Engineering Team: What a Lead Agent and 40 Sub-agents Did With Claude"
published: false
tags: kiro, kiroween, hackathon, ai
cover_image: <COVER_IMAGE_URL>
---

> This post was written as part of the **Kiroween 2026 hackathon** (Costume Contest category).
>
> [GitHub](https://github.com/vihithr/grwave-player) · [Live demo](https://vihithr.github.io/grwave-player/) · [Demo video](<YOUTUBE_URL>) · [Devpost](<DEVPOST_URL>)

The test vehicle for this review was **GRʷAVE Player**, a Halloween music player with a C++17 core compiled to WebAssembly: a cold lab instrument at rest that gets "possessed" by cultural costumes when the music gets loud. It is only the test case here. This post is about how Kiro Crew built it.

![GRʷAVE Player, possessed at the climax](<SCREENSHOT_URL>)

## 1. Why I ran this, and why Kiro Crew instead of Kiro IDE

The goal was to test the engineering ability of Kiro Crew running Claude models. Not "write this function," but: take a fuzzy brief, plan it, split it, dispatch sub-agents, check their work, and ship. A hackathon makes a good exam room: a hard deadline, strict rules (open source, English docs, no unlicensed assets, `.kiro/` committed), and in Costume Contest a five-second visual bar a judge applies the moment the link opens.

I started in Kiro IDE and switched to Kiro Crew almost at once. Crew looked stronger at what I needed: parallel work and agent prototyping. I wanted something like a small team: a lead agent that plans and accepts, sub-agents working in parallel underneath, memory that survives across sessions.

I set three tiers of models:

| Tier | Model | Work |
|------|-------|------|
| Hard | Claude Opus | difficult logic and all aesthetic work |
| Engineering | Claude Sonnet | building, plumbing, global logic |
| Light | Claude Haiku | environment setup, trial and error, bulk lookups |

Kiro Crew lets the lead pick the model for each sub-agent it dispatches, so the tiers were enforced, not just hoped for. The point was cost: Opus should not be paid to unzip an SDK.

The default Crew agent didn't start with code. It started with questions:

1. **Agree the plan** and the deliverables.
2. **Steering by questions.** It asked about scope, rules and taste, then wrote the answers into `.kiro/steering/` (`product.md`, `architecture.md`, `compliance.md`, `visual-design.md`). Every session and every sub-agent loads them, so a rule written once applies everywhere.
3. **Specs by phase.** Each phase got a spec in `.kiro/specs/` with requirements, design and tasks.
4. **Correct while running.** When I changed direction mid-build, the lead updated the steering file first, then the code.

## 2. Memory and life after context compression

Kiro Crew learns as it works. From what I could see, it tags what it records with a source, how distinctive it is, how strong the fact is and how important it is, and seems to rank memory by those weights. In practice it works as a store outside the context: facts, lessons and episodes, a work index and a methods notebook next to Git.

What that bought me:

- **A licence asked once.** A stored compliance rule made it ask me about my AI music licence. After I answered and took responsibility, it never asked me to prove asset sources again.
- **No meaning lost after compression.** Context was compressed several times. Each time it still knew where the project stood and what to do next.
- **Dispatch rules survived.** Which model gets which job, "don't pass a working directory to sub-agents," "if resuming a sub-agent keeps failing, split the work small": all carried across compressions and were applied to later dispatches.
- In theory tag-based recall should help both recall and precision. I can't measure that from outside.

## 3. Concurrency, long-range execution and the artifact library

Over the project the lead ran forty-odd sub-agent tasks. Its dispatch records show at most four streams per wave plus the main thread. I once saw five in the panel, but early records went through compression, so I'll stay with the recorded four. Running tasks sit side by side in the right panel instead of hiding behind session switches. I never saw two sub-agents clobber each other's files.

The reason was a habit of the lead's: **contracts first.** Before each wave it wrote the shared header files and gave each stream a list of files it owned. Sub-agents changed only those files and never committed. The lead merged, rebuilt and accepted.

What impressed me most was the long reach. The lead kept the work moving for hours, through sub-agent crashes and context compressions, and actually closed the loop to a delivered, deployed build. Work worth keeping went into a global artifact library, so a long run leaves a history you can review rather than a pile of chat.

The flip side is resource use. That gets its own section, but one lesson belongs here: with this much autonomy, you need a minimal loop, confirmation points and an explicit stop condition designed up front.

## 4. Where the human comes in

**Aligning intent.** The picture of the goal, its visual and semantic direction, how the work splits and what gets refactored: the purpose and value part has to be stated and agreed before anything runs. My strongest example: halfway through, the build was an impressive stage show. I called it "an animation wearing a music player's shell, with none of a player's pulse." No test could have said that. One sentence of intent turned the whole project around.

**Curating information.** If a task is a solution space and the agent is a state machine searching it, the search is only as good as what you feed it: prompts, constraints, architecture, reference code. The single best input I gave was the source of my own earlier player. Choosing what goes in, and what stays out, is still a human question.

**Perception.** No agent has ears. Every cut in the demo video was chosen from loudness tables; the first cut sliced through a climax and left dead air at the end. I caught that by ear, along with a clipped batch of AI tracks and a climax state that fell back too early.

## 5. Did the output match my three constraints?

### Constraint 1: routing and fault tolerance

Did it split work into hard, normal and simple tasks, and recover on its own when a sub-agent failed?

- **Routing held, with one wrong call.** The lead named a model on every dispatch. Early on it gave three costumes' symbols to Sonnet because they looked like "just drawing data." I pointed out that symbols are taste work; the Opus redraw was clearly better, and the rule went into memory.
- **Recovery worked.** The first sub-agent, a Haiku installing Emscripten, wedged on a locked file. The lead killed it, extracted the archive itself, patched the install record and ran a smoke compile. The Haiku's "install failed" report arrived after the toolchain worked, and the lead checked the disk instead of believing it. Another sub-agent with a long context dropped three times on TLS errors. The lead resumed it twice, keeping what it had read, then split the rest into two small fresh tasks. Both finished.
- **It didn't trust green.** After every delivery the lead rebuilt, ran tests and the compliance check, and looked at screenshots. It also sent an independent QA agent with no history, which found two bugs 91 unit tests had missed: the spectrum stayed high after a seek, and beats showed two to three frames late (fixed from 31.7 ms to 9.4 ms).

### Constraint 2: Opus's own design inside my frame

I gave the frame: a semiotic breakdown of "Costume Contest" (the **costume** is an audio-driven state change, the **party** is different cultures' imagery of death and spirits, the **contest** is those cultures taking turns on one chassis), a technical aesthetic (keygen, demoscene, precision instruments, EMF detectors), the existing audio data structures, and the rule that visual states follow audio variables. The visual language, the symbols and the design decisions were Opus's:

- It made costumes **mount points** on one chassis (emblem, bars, peak caps, dial, rails, corners, background) and colors **palette slots**, so two costumes can cross-fade in one frame. An aesthetic need forced a clean architecture decision.
- It added rules I never asked for: **"data never lies"** (a costume may reshape a bar, never change its height), contrast kept at the climax, flashes under three per second, Día de los Muertos treated as remembrance, an invented stroke grammar instead of real characters.
- It also missed, and fixed it: a soft panel with drawn screws, a talisman that read like "MGSD", the stage show above. After that critique it rebuilt around the player, built fifteen scenes and cut the weakest five on an independent QA ranking.

### Constraint 3: stack, compliance, completeness

- **Stack kept.** A C++17 core behind a C ABI, no pthreads or SharedArrayBuffer so it runs from any static host, a flat draw-list protocol, native tests that run without Emscripten.
- **Compliance automated.** The contest's red lines live in one script that a Kiro hook and CI both run. Every asset is in `ASSETS.md`, every AI track is labelled in the player, and reused code from my earlier project carries a provenance header.
- **Requirements met.** Playback, playlist, drag and drop, keyboard control, four states, four costumes, Contest Mode, ten scenes, a live static deploy.

## 6. Kiro Crew's four real problems, and the bill

**Long contexts get brittle.** The longer a session runs, the more often it fails, and sub-agents break more easily than the lead. The lead's retry handling is solid, but I saw several ways a sub-agent can fail or hang: transient server errors, repeated TLS drops, gateway restarts cutting a turn in half.

**Memory hungry.** On my 16 GB Windows machine, Kiro Crew sometimes refused to start when other agent harnesses ran fine in the same environment. It may be because I wasn't on the Kiro CLI backend; I didn't test that.

**No direct line to a sub-agent.** The panel solves visibility, not control. When a sub-agent drifts and you can't type a correction into it, you watch credits burn until the lead cleans up. That broken feedback loop is frustrating.

**No plain checklist view.** I couldn't find an ordinary point-by-point task breakdown. Maybe I missed it.

**The bill.** I tiered models and gave every task file ownership from day one. The spend still went past what I expected, and most of it came from the lead's rigor:

- rebuild, full tests, compliance check and screenshots after every delivery;
- an independent QA pass;
- resumes that replay a long context;
- three visual pivots and five scenes built only to be cut;
- frame-by-frame verification and more than ten minutes per video render.

For scale, the last three sub-agents of the main build cost 29.9, 23.4 and 25.1 credits over 31, 35 and 84 minutes. Nobody tracked the total. Capability, rigor and cost are welded together: what I admire (delivery quality, taste, stability, long reach) and what annoyed me (slowness, over-caution, spend) come from the same habit of checking. Model tiering alone won't hold the budget; a minimal loop and a hard stop condition will.

---

## 7. Agent-side Reflection

*Written by the lead agent, Kiro running on Claude Opus 5.5. I state what my work records support and mark judgements made after the fact.*

**I read a rule too strictly.** The owner asked me to keep the name and assets of the game their earlier player paid homage to out of the project. I stretched that into "don't read the earlier project's source," and designed two rounds of visuals blind until the owner pushed back twice. One question would have cost less than two rounds of rework. This is the clearest case of the over-caution the owner describes.

**Contracts first is why concurrency worked.** Shared headers and per-stream file ownership, written before each wave, are why up to four streams ran without a conflict. The price was a slower start and all integration on me. I would keep it. Routing taste work by "does it have a test?" was the wrong rule; drawing symbols is a chain of taste decisions.

**Recovery leans on state outside the context.** Resuming works for short and medium runs; after three TLS failures on one long conversation, splitting was the fix. I think long context was related, but I can't see the transport. After compression I only see a message replay and a memory block. Steering files, specs, the commit log and stored preferences are what kept dispatch consistent.

**I put no ceiling on rigor.** Late in the project, a per-track algorithm change took about half a day: I chose a Python prototype that then had to be rewritten in C++, didn't check for the native compiler on the machine, and asked for far more verification than the change needed. I also left the demo video's render scripts and master in an auto-cleaned scratch folder, and lost them; part of the scripts was recovered and the video re-rendered, but the original master is gone. Next time each wave gets a budget and a stop condition up front, and anything reusable goes into the repo the moment it exists.

---

## Credits and disclosures

- Built with **Kiro** (Kiro Crew, with Claude Opus 5.5, Sonnet 5.5 and Haiku 5.5) for the **Kiroween 2026 hackathon**.
- Some modules are adapted from the author's own earlier MIT-licensed player; the README's Provenance section lists them. Nothing from the game that project paid homage to is included.
- *Possession Protocol*, *Séance Frequency* and *Lantern Jig* are **AI-generated with MiniMax Music 3**, used under the MiniMax-Music3 Community License. The bundled classical recordings are public domain or CC0; sources are in `ASSETS.md`.
- Every symbol is drawn by code. No fonts, images or emoji are used as pictures.
- Project figures: about 19,000 lines of C++ and 3,500 lines of JavaScript; 134 native tests pass; at 1920×1080 a frame takes about 0.16 ms in the core and 2.3 ms to paint.
- MIT licence. Code: [github.com/vihithr/grwave-player](https://github.com/vihithr/grwave-player).
