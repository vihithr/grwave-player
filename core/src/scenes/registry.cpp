// Scene registry. Order here is the scene index exposed by the C ABI (grwave_set_scene).
// Every kScene* symbol has a WEAK placeholder so the core links before each scene file lands;
// the real definition in scenes/<name>.cpp replaces it at link time.
#include "render/pixel_font.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"

namespace grwave {

namespace {

void pending_reset(void*) {}

void pending_build(DrawList& dl, const Frame& f, const SceneCtx& c) {
    (void)f;
    const Rect b = c.body;
    if (!(b.w > 8.0f && b.h > 8.0f)) return;
    const float hair = c.look.hair;
    const float u = c.u > 0.0f ? c.u : 1.0f;
    const float px = maxf(hair, static_cast<float>(static_cast<int>(2.0f * u / hair + 0.5f)) * hair);
    const float cx = b.cx(), cy = b.cy();
    dl.set_color(kSlotInkDim, 0.45f);
    const float arm = 18.0f * u;
    dl.line(cx - arm, cy - 12.0f * u, cx + arm, cy - 12.0f * u, hair);
    dl.line(cx - arm, cy + 12.0f * u, cx + arm, cy + 12.0f * u, hair);
    dl.set_color(kSlotHudDim, 1.0f);
    pixel_font::draw(dl, cx, cy - 3.5f * px, px, "SCENE PENDING", kAlignCenter, 1.0f, f.text_sink);
}

}  // namespace

#define GRWAVE_PENDING_SCENE(sym, code, name, readout) \
    __attribute__((weak)) const Scene sym = {code, name, readout, &pending_reset, &pending_build};

GRWAVE_PENDING_SCENE(kSceneTelemetry, "S-01", "TELEMETRY", "BENCH")
GRWAVE_PENDING_SCENE(kSceneCandleCircle, "S-02", "CANDLE CIRCLE", "FLAME")
GRWAVE_PENDING_SCENE(kSceneProcession, "S-03", "PROCESSION", "SPIRIT")
GRWAVE_PENDING_SCENE(kScenePolygraph, "S-04", "POLYGRAPH", "PEN")
GRWAVE_PENDING_SCENE(kSceneEmfSweep, "S-05", "EMF SWEEP", "CONTACT")
GRWAVE_PENDING_SCENE(kSceneGate, "S-06", "GATE", "GATE")
GRWAVE_PENDING_SCENE(kSceneEvpRecorder, "S-07", "EVP RECORDER", "TAPE")
GRWAVE_PENDING_SCENE(kSceneSpectralRecord, "S-08", "SPECTRAL RECORD", "HISTORY")
GRWAVE_PENDING_SCENE(kSceneHexDump, "S-09", "HEX DUMP", "ROWS")
GRWAVE_PENDING_SCENE(kSceneDescent, "S-10", "DESCENT", "DEPTH")
GRWAVE_PENDING_SCENE(kSceneCrossing, "S-11", "CROSSING", "THRESHOLD")
GRWAVE_PENDING_SCENE(kSceneLissajous, "S-12", "LISSAJOUS", "PHASE")
GRWAVE_PENDING_SCENE(kSceneShutter, "S-13", "SHUTTER", "APERTURE")
GRWAVE_PENDING_SCENE(kSceneWeave, "S-14", "WEAVE", "WIDTH")
GRWAVE_PENDING_SCENE(kSceneContacts, "S-15", "CONTACTS", "CONTACT")

#undef GRWAVE_PENDING_SCENE

namespace {
// Addresses resolve at link time, so a strong definition elsewhere wins over the placeholder.
const Scene* const kScenes[] = {&kSceneTelemetry,  &kSceneCandleCircle, &kSceneProcession,
                                &kScenePolygraph,  &kSceneEmfSweep,     &kSceneGate,
                                &kSceneEvpRecorder, &kSceneSpectralRecord, &kSceneHexDump,
                                &kSceneDescent,    &kSceneCrossing,     &kSceneLissajous,
                                &kSceneShutter,    &kSceneWeave,        &kSceneContacts};
constexpr int kSceneCount = static_cast<int>(sizeof(kScenes) / sizeof(kScenes[0]));
}  // namespace

int scene_count() { return kSceneCount; }

const Scene& scene_at(int i) {
    if (i < 0 || i >= kSceneCount) i = 0;
    return *kScenes[i];
}

bool scene_is_pending(int i) { return scene_at(i).build == &pending_build; }

}  // namespace grwave
