// Scene interface (Phase 2b design, visual-design.md §0 and §8).
// A scene is one full-stage composition with its own visual idea. The stage (header, footer,
// corners, HUD) is drawn by layouts/stage; a scene draws only inside SceneCtx::body.
// Contract owned by the lead: add fields at the end only.
#pragma once

#include "costumes/forms.h"
#include "layouts/frame.h"
#include "render/drawlist.h"
#include "render/geom.h"

namespace grwave {

// Fixed per-scene scratch memory owned by the context. No heap allocation in the frame loop:
// a scene keeps its particles, history rings, etc. here. Zeroed then reset() on track change,
// grwave_reset() and whenever the scene becomes active.
constexpr int kSceneMemBytes = 64 * 1024;

struct SceneCtx {
    Rect body;            // drawable area in CSS px (inside the stage frame)
    float u;              // CSS px per logical stage unit (stage is 960 x 540 units)
    float dt;             // seconds since last frame, clamped by the core to <= 0.1
    forms::Look look;     // archetype + reveal/surge for this frame (archetype forms and palette)
    float cut_t;          // 0..1 scene-enter progress after a cut (1 = settled)
    void* mem;            // kSceneMemBytes, 16-byte aligned
    // S-A addition: the clip the stage set before build() (body, or the part of it a slice wipe
    // shows). A scene that calls dl.clip_reset() must re-apply dl.clip_rect(clip) afterwards.
    Rect clip;
    // S-A2 addition: pixel-font size for the scene's own readouts, in CSS px on the device-pixel grid.
    // Same size as the HUD strips (>= 2 device px per font pixel at 1280 x 720). 0 = not set by the host.
    float px;
};

struct Scene {
    const char* code;     // "S-02"
    const char* name;     // "CANDLE CIRCLE"
    const char* readout;  // short HUD label of the scene's own variable, e.g. "FLAME"
    void (*reset)(void* mem);
    // Advance state (dt may be 0 when paused-frame redraws happen) and draw.
    void (*build)(DrawList& dl, const Frame& f, const SceneCtx& c);
};

// One definition per scene file (owner in .kiro/specs/phase2b-stage-show/tasks.md).
// registry.cpp keeps weak placeholders so the build links before every scene lands.
extern const Scene kSceneTelemetry;     // S-01  scenes/telemetry_scene.cpp
extern const Scene kSceneCandleCircle;  // S-02  scenes/candle_circle.cpp
extern const Scene kSceneProcession;    // S-03  scenes/procession.cpp
extern const Scene kScenePolygraph;     // S-04  scenes/polygraph.cpp
extern const Scene kSceneEmfSweep;      // S-05  scenes/emf_sweep.cpp
extern const Scene kSceneGate;          // S-06  scenes/gate.cpp

// Registry (scenes/registry.cpp). Order = scene index exposed by the C ABI.
int scene_count();
const Scene& scene_at(int i);

// ---- Phase 2c P-C additions (end of contract): scenes inherited from the author's prior project
extern const Scene kSceneEvpRecorder;      // S-07  scenes/evp_recorder.cpp
extern const Scene kSceneSpectralRecord;   // S-08  scenes/spectral_record.cpp
// Phase 2c wave 3 (lead contract): remaining inherited scenes.
extern const Scene kSceneHexDump;          // S-09  scenes/hex_dump.cpp        (prior TRACK)
extern const Scene kSceneDescent;          // S-10  scenes/descent.cpp         (prior SINK)
extern const Scene kSceneCrossing;         // S-11  scenes/crossing.cpp        (prior DIVE)
extern const Scene kSceneLissajous;        // S-12  scenes/lissajous.cpp       (prior RING centre XY)
extern const Scene kSceneShutter;          // S-13  scenes/shutter.cpp         (prior SHUTTER)
extern const Scene kSceneWeave;            // S-14  scenes/weave.cpp           (prior LOOM)
extern const Scene kSceneContacts;         // S-15  scenes/contacts.cpp        (prior RELAY)

}  // namespace grwave
