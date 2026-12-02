# How Kiro was used

GRʷAVE Player was built spec-first with Kiro. Everything below is in the repository under
`.kiro/`; paths are relative to the repo root.

## Steering files (`.kiro/steering/`)

Five files hold the rules that every session reads before touching code.

| File | Inclusion | What it fixes |
|------|-----------|---------------|
| `product.md` | always | What the product is, who it is for (judges with a link, listeners with their own files), the feature table, the quality bar ("visuals stay in sync with what is heard", "pause releases naturally", "costume states never flicker"), the phases, and a glossary (core, host, frame, archetype, activation state, Contest mode). Also the cut rule: when time is short, cut breadth, never sync quality or state stability. |
| `architecture.md` | always | The core and host split, the C ABI, the draw-list protocol and its versioning rule, the single-threaded static-host rule (no pthreads, no `SharedArrayBuffer`), analysis defaults, performance budgets (core ≤ 2 ms, paint ≤ 6 ms per frame) and portability rules. |
| `compliance.md` | always | The contest red lines: English submission materials, public repo with MIT licence, `.kiro/` stays committed, no unlicensed content, and the rules for reusing the owner's earlier MIT project (disclosure in README Provenance, what may and may not be taken). It also holds the asset-ledger rule behind `ASSETS.md`. |
| `cpp-core.md` | `fileMatch` on `core/**` | C++17 conventions: compile clean with `-Wall -Wextra -Wpedantic` (`/W4` on MSVC), no exceptions or RTTI across the ABI, no global state, one module per file, and a synthetic-signal test for every DSP change. Loaded only when core files are in play. |
| `visual-design.md` | `fileMatch` on `web/**`, scenes, costumes, activation and theme files | The design language: hard telemetry chassis, the four activation states, the four archetypes and their mount points, a cultural-integrity section, clarity and flash rules, Contest mode, palette slots and the scene roadmap. The fileMatch pattern keeps the long design text out of sessions that only touch audio code. |

The inclusion split is deliberate: rules that apply to every change are `always`, long domain
text is loaded only where it matters.

## Hooks (`.kiro/hooks/`)

| Hook | Trigger | Action |
|------|---------|--------|
| `core-boundary-check.kiro.hook` | A `core/**` header or source file is edited | Asks the agent to run `node scripts/check-baseline.mjs --only core`, which flags platform headers inside `core/` and forbidden names. If `grwave.h` changed an opcode or exported signature, it also checks that `GRWAVE_DRAWLIST_VERSION` was bumped as `architecture.md` requires. |
| `guard-kiro-tracked.kiro.hook` | `.gitignore`, a nested `.gitignore` or `.git/info/exclude` is edited | Runs `node scripts/check-baseline.mjs --only kiro` and, if `.kiro/` became ignored, removes the offending pattern. This protects the contest rule that `.kiro/` is committed. |

Both hooks call the same script that CI runs (`.github/workflows/pages.yml` runs
`check-baseline.mjs` before every deploy), so a rule broken in a session is caught locally first
and again in CI.

## Specs per phase (`.kiro/specs/`)

Each phase got a spec before code. The pattern is: requirements (EARS style: "WHEN ... THEN ... SHALL"),
a design that doubles as the contract between workstreams, and a task list with an owner and
owned paths per workstream. Designs carry a status line ("proposed, waiting for owner approval")
and work started after the owner approved.

| Phase | Files | Content |
|-------|-------|---------|
| `phase1-first-playable` | `requirements.md`, `design.md`, `tasks.md` | The first browser build: C++ core to WASM, web host, a synthesized demo track, GitHub Pages workflow. Tasks W1 to W5 (core, web host, demo track, dev server and deploy, integration) with owned paths and an acceptance checklist. |
| `phase2-costume-contest` | `requirements.md`, `design.md`, `tasks.md` | The costume system: activation state machine and its stability rules, archetype data model, Contest Director, draw list v1.1, readability guard, migration risks, acceptance criteria. Workstreams V1 to V6. |
| `phase2b-stage-show` | `design.md`, `tasks.md` | One canvas at 960 × 540, a show director and six scenes, each driven by named audio features. Workstreams S-A to S-D. |
| `phase2c-player-first` | `design.md`, `prior-study.md` | The "player first" redesign: the always-on face, new music features, the 15-scene set, and a reuse list from the owner's earlier player with a scrub list of what must not be carried over. |

`prior-study.md` is the largest document (a source study of the earlier project: architecture map,
signal maths, UX details, a reuse table with ADAPT / REUSE / DROP marks, and a gap list for this
project). Its section 5 is the source for the README Provenance section.

## Parallel work and model choice

Work was split along file ownership so agents could run at the same time without touching each
other's files. The contract (a header or a design section) was written first, then the streams ran
in parallel, and the lead integrated and verified.

- **Phase 1** split the work into core, web host, demo track and deploy streams (W1 to W4) with
  disjoint owned paths; the lead did integration and acceptance (W5).
- **Phase 2b** (`tasks.md`): "All visual work: Opus 5.5. Owners write only their own files; no git
  commits by agents." The lead wrote the contracts (`scene.h`, `features.h`, `Frame` additions)
  before the scene streams started, and owned integration and screenshots.
- **Phase 2c** (`design.md`, "Work split"): four streams with an explicit model for each.

| Stream | Model | Owns |
|--------|-------|------|
| P-A face, layout, track list, overview | Opus 5.5 (visual) | `core/src/layouts/face.*`, `stage.*`, overview ABI, painter |
| P-B music features (BPM, envelopes, phrase) | Sonnet 5.5 (DSP engineering) | `core/src/analysis/features.*`, tests |
| P-C wings and beat response in the scenes | Opus 5.5 (visual) | `core/src/costumes/forms_wing.*`, `core/src/scenes/*.cpp` |
| P-D web host: overview envelope, canvas hit test | Sonnet 5.5 | `web/src/**` |

The rule behind the table: visual and aesthetic design goes to the strongest model (Opus),
stable engineering with a clear test oracle goes to Sonnet. The lead (Kiro) owned planning,
contracts, integration and acceptance, and ran the checks itself instead of trusting a stream's
report: native unit tests, `check-baseline`, and screenshots from a real browser.

## Pivots driven by owner feedback

The specs record each change of direction with its reason, so the history is in the repo.

1. **From a soft retro console to hard telemetry (Phase 1 to 2).** The Phase 1 face was a rounded
   console with faux screws and brushed metal. The owner found it too soft and asked for a keygen,
   EMF-detector look. `visual-design.md` was rewritten with an explicit "Never" list (rounded panels,
   skeuomorphic hardware, clip-art) and Phase 2 requirement R1 turned it into testable rules. The
   same pass added the four activation states and four archetypes.
2. **From a page with a visualizer to one stage (Phase 2 to 2b).** The five DOM panels below the
   canvas were replaced by a single fixed-resolution canvas, a thin control rail and a drawer
   (`phase2b-stage-show/design.md`, "What changes" table).
3. **From a show to a player (Phase 2b to 2c).** After seeing 2b the owner said it did not feel like
   a music player but like an animation in a player shell (recorded under "Owner feedback" in
   `phase2c-player-first/design.md`). The spec states the new principle ("a player that wears the
   costume"), moves the six scenes into a stage window, and adds the always-on face: wings, spectrum
   with a frequency axis, overview, track list and measured tempo and loudness. The visual-design
   steering file gained a "Player first" section that overrides the older stage-first text.
4. **Disclosed reuse of the owner's earlier player (compliance change).** The owner decided on
   2026-12-02 that adapting their own earlier MIT project is allowed with disclosure. `compliance.md`
   was updated, the older "do not read its source" lines in `visual-design.md` were marked
   superseded, `prior-study.md` was written, and Phase 2c design got a "Revision 1" with the reuse
   list and a 15-scene table. `scripts/check-baseline.mjs` keeps the earlier project's name out of
   every file except `README.md`.
5. **Cutting by order.** Phase 2c lists the order of work and says which step is cut first if time
   runs short (the seven inherited scenes), so scope pressure never touches the face or the music
   features.

## What the loop looked like

1. Write or update the steering and spec; get the owner's approval.
2. Write the contract (header, ABI section, task ownership).
3. Dispatch parallel streams with owned paths and a model per stream.
4. Verify as the lead: native core tests, `node scripts/check-baseline.mjs`, a browser run with
   screenshots.
5. Record the owner's feedback in the spec and repeat.
