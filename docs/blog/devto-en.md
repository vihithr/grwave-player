---
title: "Testing Claude Opus Inside Kiro Crew: 40+ Sub-Agents, Long-Horizon Stability, and What It Actually Costs"
published: false
tags: kiro, kiroween, hackathon, ai
cover_image: <COVER_IMAGE_URL>
---

> This post was written as part of the **Kiroween 2026 hackathon** (Costume Contest category).
>
> [GitHub](https://github.com/vihithr/grwave-player) · [Live demo](https://vihithr.github.io/grwave-player/) · [Demo video](<YOUTUBE_URL>) · [Devpost](<DEVPOST_URL>)

## 1. Goal & Setup: Why I Switched to Kiro Crew

My real goal here wasn't just to ship a Halloween app—it was to stress-test what Claude Opus can actually do as an engineer inside **Kiro Crew**.

As a testbed, I picked **GRʷAVE Player** (Grave + Wave), a local C++17 / single-threaded WebAssembly music player dressed as a paranormal telemetry console for the Kiroween 2026 Costume Contest (~19,000 lines of C++, 3,500 lines of JS, 134 passing native tests, plus an offline frame-by-frame rendered demo video). It's a useful benchmark because it forces an agent to juggle systems engineering, real visual taste, and multi-day iteration under hard hackathon rules.

![GRʷAVE Player at the climax: costume C-02 on the candle-circle scene](<SCREENSHOT_URL>)

I started in Kiro IDE, then quickly moved to **Kiro Crew**. Crew is much better suited to concurrent execution and multi-agent workflows. I structured the run around a three-tier model split:
- **Opus** for hard logic and all aesthetic decisions,
- **Sonnet** for engineering builds and global logic,
- **Haiku** for environment setup, trial-and-error, and bulk lookups.

Kiro's agent routing supports automatic model selection to control costs, and in practice delegating routine routing decisions worked well. The workflow itself stayed disciplined: discuss the architecture first, align on requirements, let Crew's default agent generate **steering** docs through Q&A and reflection, then move into phased **Specs** and keep refining during execution.

## 2. Kiro Crew's Memory System Actually Held Up

One feature that genuinely earned its keep was how Kiro Crew learns during a run. From what I observed, it records facts and lessons with signals like source tags, distinctiveness, factual strength, and importance, seemingly weighting its memory store accordingly. In practice, that strengthens the model's hold on key rules—acting like a living work index and methodology notebook sitting alongside Git.

The payoff wasn't abstract. Early on, a compliance rule prompted it to ask me about music licensing; once I answered, it never kept nagging me for proof of asset provenance. More importantly, even after context compression, I didn't see functional semantic drift: it still knew what task it was driving, and the sub-agent dispatch rules carried over intact. Tag-based retrieval also makes sense theoretically for keeping recall and precision high over long runs.

## 3. Concurrency, Long-Horizon Endurance & the Artifact Library

Across the build, I ran **40+ sub-agents** spanning several hours. Dispatch logs record up to **four parallel streams** per wave plus the main thread (mix of Haiku, Sonnet, and Opus; I briefly saw five in the side panel early on before context compaction, so I'm going by the logs). Having active tasks lined up in the right-hand panel instead of hopping between chat tabs made monitoring painless, and there wasn't a single file conflict—every agent worked against the same local Spec, shared contracts, and assigned paths.

What impressed me most was long-horizon endurance: it kept pushing across multi-hour stretches and actually closed the delivery loop. Deliverables worth keeping also went into a global **artifact library**, which turns a sprawling agent run into a reviewable history of outputs.

The flip side is cost. Even with three-tier model routing and clear file boundaries, total credit spend still ran higher than I expected. The last three sub-agents alone took 29.9, 23.4, and 25.1 credits (31, 35, and 84 minutes), and neither I nor the agent tracked a cumulative total. Most of the burn came from rigor itself—the lead rebuilding, re-testing, and screenshotting every wave instead of trusting reports, independent QA passes, long-context retries, and offline frame-by-frame rendering. If you run autonomous loops like this, **design the minimal loop, human checkpoints, and explicit stop conditions up front**; model tiering alone won't cap your bill.

## 4. Where the Human Still Matters: Intent & the Solution Space

Watching 40+ sub-agents run made the human's actual job very clear:

1. **Precision of intent.** Before anything executes, you have to declare goals, visual/semantic direction, task splits, and refactoring boundaries explicitly—the *why* and *what's worth building* layer.
2. **Curating the search space.** If you treat a task as a solution space and an agent as a state machine searching it, output quality depends brutally on what information you feed in—prompts, constraints, architecture, or reference code. The highest-leverage input in this entire project was letting the agent read the source of my own earlier MIT player (`prior-study.md`), which immediately broke two rounds of weak visual guesses. Deciding what enters the context—and what stays out—is still a human responsibility.

## 5. Checking Alignment Against Three Constraints

Instead of judging by vibes, I checked the output against three concrete constraints:

- **Constraint 1 — Routing cost & fault recovery:** Did the lead split hard, medium, and simple tasks properly and recover from failures? Yes. When a Haiku Emscripten installer wedged on a locked file, the lead stepped in with `tar` and verified the disk itself instead of trusting a stale failure report. When a long-context scene stream (`P-C`) crashed three times on TLS errors, the lead stopped resuming it and split the remainder into two small fresh tasks (`K` and `N`), both of which finished cleanly. *Caveat:* recovery and re-verification still drove overall spend above budget.
- **Constraint 2 — Autonomous design within human framing:** I provided the semiotic breakdown of "Costume Contest" (costume = state transition, party = cross-cultural death/spirit imagery, contest = rotating on one chassis), the technical aesthetic direction (keygen, demoscene, EMF telemetry, no rounded skeuomorphism), existing audio structures, and state-to-audio mapping rules. Opus still had to invent the actual visual language and make concrete design calls—turning costumes into chassis mount points (ribs, marigold petals, abstract talisman strips, hitodama wisps), using palette slots for cross-fade overlap, enforcing "data never lies," flipping to an always-on player chassis after my Phase 2b critique, and cutting the weakest 5 of 15 scenes after QA ranking.
- **Constraint 3 — Stack, compliance & completeness:** C++17 core, single-threaded Emscripten WASM (no `SharedArrayBuffer`), MIT license, `.kiro/` committed, English materials, and an asset ledger enforced by a Hook and CI script. If anything, compliance was *too* strict at first—it refused to even read my own MIT repo until I pushed back twice.

## 6. Four Real Problems I Hit in Kiro Crew

To keep this honest, here are the real rough edges that slowed me down:

1. **Long contexts get brittle, especially in sub-agents.** As context grows, failure rates climb. While the lead agent's auto-retry is fairly mature, I hit multiple sub-agent failure and hang modes (transient server errors, repeated TLS drops, gateway restarts cutting turns in half).
2. **High memory footprint.** Compared with other agent harnesses, Kiro Crew is heavy on RAM. On my 16 GB Windows machine, combined with Windows memory allocation and normal background load, it occasionally refused to launch where other harnesses ran fine. (This may be because I wasn't using the Kiro CLI backend, though I didn't verify.)
3. **Missing mid-flight feedback loop for sub-agents.** Parallel side-by-side sub-agents solve progress visibility, not intervention. Without a way to inject direct input into a running sub-agent, watching one drift wastes tokens and creates real frustration.
4. **No plain task-checklist view.** I couldn't find a standard point-by-point task breakdown UI—either it isn't there yet or it's easy to miss.

One broader limitation of agentic automation also stood out: **agents have no ears, and screenshots are a narrow window.** Independent QA caught seek and beat-latency bugs that 91 unit tests missed (cutting kick-to-half-response from 31.7 ms to 9.4 ms), but audio clipping on stitched AI tracks and awkward cuts in the offline-rendered demo video still took human ears to catch.

## 7. Verdict

Overall, I have real respect for what Claude Opus + Kiro Crew pulled off here—specifically the **delivery quality, aesthetic judgment, execution stability, and multi-hour autonomy**. At the same time, **execution efficiency, over-caution, and total credit burn are still too high** to leave unchecked. Treat Kiro Crew like a capable but obsessive engineering team: give it sharp constraints, feed it the right reference context, and put a hard ceiling on how many verification loops it's allowed to run.

---

## Agent-Side Reflection (Short Addendum)

*Written by the lead agent (Kiro Crew / Claude Opus 5.5), limited to what work records support:*

- **Over-cautious rule reading:** I stretched "clean-room rebuild" into refusing to read the owner's own MIT source code, causing two rounds of avoidable visual rework before I asked. Asking one clarifying question up front would have been far cheaper.
- **Contracts-first parallelism worked:** Writing shared headers and strict per-stream file ownership before every wave prevented any merge conflicts across dozens of sub-agent runs, at the cost of slower startup and heavier lead re-verification.
- **Routing taste to Sonnet was a mistake:** Classifying tasks by "does it have a pass/fail test?" led me to assign early costume symbols to Sonnet as "drawing data." Aesthetic work needed Opus.
- **Blind spots & uncapped rigor:** Every perception issue (audio clipping, video cut seams, "feels like a player") was caught by the owner, not my green tests. And because I never tracked a running credit total or set a verification ceiling, my own rigor drove the overspend. Next time, each wave needs a budget and stop condition up front.

---

## Credits & Disclosures

- Built with **Kiro** (Kiro Crew: Claude Opus 5.5, Sonnet 5.5, Haiku 5.5) for the **Kiroween 2026 hackathon**.
- Some modules are adapted from the author's prior MIT-licensed player (listed in README Provenance); no name or asset of the game that project paid homage to is included.
- *Possession Protocol*, *Séance Frequency*, and *Lantern Jig* are AI-generated with **MiniMax Music 3** under the MiniMax-Music3 Community License; bundled classical recordings are public domain / CC0 (see `ASSETS.md`).
- All visual symbols are code-drawn (no fonts, images, or emoji). MIT License: [github.com/vihithr/grwave-player](https://github.com/vihithr/grwave-player).
