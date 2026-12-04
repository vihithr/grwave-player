// The stage (visual-design.md §0, §0a): one 960 x 540 logical canvas, scaled to fit the viewport and
// letterboxed on the LAB background. Phase 2c: the player face (layouts/face.h) is drawn around a
// fixed stage window that hosts the active scene; this module keeps the fit, the backdrop and the
// in-window overlays (boot, SIGNAL LOST, hold plate, scene title card).
#pragma once

#include "costumes/forms.h"
#include "layouts/frame.h"
#include "render/drawlist.h"
#include "render/geom.h"
#include "scenes/scene.h"
#include "show/director.h"

namespace grwave {
namespace stage {

constexpr float kW = 960.0f;
constexpr float kH = 540.0f;

// The face's rectangles in stage units. Landscape is the 960 x 540 face; a narrow portrait viewport
// (a phone held upright) gets a 480-unit-wide stacked face instead (two-row header, window, L and R
// bars, spectrum, overview, one-column track list, telemetry bay), so the type is about twice as large.
struct FaceRects {
    float w = kW, h = kH;   // logical stage size
    Rect header{0.0f, 0.0f, 960.0f, 24.0f};
    Rect rail_top{92.0f, 24.0f, 776.0f, 6.0f};
    Rect wing_l{10.0f, 32.0f, 74.0f, 410.0f};
    Rect wing_r{876.0f, 32.0f, 74.0f, 410.0f};
    float wing_label_h = 14.0f;
    Rect tab{92.0f, 32.0f, 776.0f, 13.0f};
    Rect window{92.0f, 45.0f, 776.0f, 303.0f};
    Rect strip{92.0f, 352.0f, 776.0f, 90.0f};
    Rect plot{96.0f, 355.0f, 768.0f, 62.0f};
    Rect rail_bottom{92.0f, 444.0f, 776.0f, 5.0f};
    Rect footer{0.0f, 450.0f, 960.0f, 90.0f};
    float now_y = 454.0f;
    Rect overview{12.0f, 468.0f, 688.0f, 24.0f};
    Rect list{12.0f, 497.0f, 688.0f, 37.0f};
    Rect bay{712.0f, 453.0f, 238.0f, 83.0f};
    int list_cols = 3, list_rows = 2;   // landscape: cols * rows = face::kListPage; portrait: 1 x 6..14
    bool portrait = false;              // wings are two horizontal level bars (wing_l above wing_r)
};

constexpr FaceRects kLandscape{};
constexpr int kPortraitMaxRows = 14;   // most track rows the portrait list shows at once

// Stacked portrait face for a logical height h_avail (>= 760): the window takes the spare height.
FaceRects portrait_rects(float h_avail);

struct Geo {
    Rect vp;          // whole viewport, CSS px
    Rect st;          // the stage, CSS px (letterboxed inside vp)
    float u = 1.0f;   // CSS px per stage unit
    float dpr = 1.0f;
    float hair = 1.0f;
    float px = 1.0f;       // HUD pixel-font size (whole device pixels)
    float px_mark = 2.0f;  // GRʷAVE mark
    float px_big = 2.0f;   // boot / lost words, cut card
    bool valid = false;
    FaceRects lay{};       // face layout in stage units (landscape unless fit() chose portrait)

    float snap(float v) const;                         // to the device-pixel grid
    float sx(float x) const { return st.x + x * u; }   // stage units -> CSS px
    float sy(float y) const { return st.y + y * u; }
    Rect rect(float x, float y, float w, float h) const;
};

Geo fit(Rect vp, float dpr);

// Scene body in CSS px: the face's stage window (fixed in every state; scenes never draw outside it).
Rect body(const Geo& g);

// Scene scale: scenes are laid out for the 776-unit landscape window. In portrait the window is
// narrower, so the scene gets a smaller unit (and font pixel) that keeps its layout intact.
float scene_u(const Geo& g);
float scene_px(const Geo& g);

// Letterbox, stage screen and the DORMANT window graticule. Drawn before the face and the scene.
void backdrop(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, Rect body, const forms::Look& k);

// Field layer of the stage window (visual-design.md §3, §5): the archetype emblem behind the scene, a faint
// outline in AWAKE, traced in full in MANIFEST, a spectrum-lit dot matrix in POSSESSED; nothing in DORMANT.
// Alpha <= 0.22, drawn before the scene so scene data and readouts sit on top. Quieter or absent in the
// scenes that carry the emblem themselves (S-01 and S-02 always, S-04 from MANIFEST, S-03 / S-05 in
// POSSESSED). In POSSESSED the emblem's eyes glow (alpha <= 0.6, small, pulsing with low_hit).
void field_emblem(DrawList& dl, const Geo& g, const Frame& f, const Scene& scene, Rect body, const forms::Look& k);

// Boot, SIGNAL LOST, standby and the scene title card, inside body. replaces_scene is true when the
// overlay replaces the scene this frame (boot / lost).
bool replaces_scene(const ShowOut& sh);
void overlay(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene, Rect body,
             const forms::Look& k);

}  // namespace stage
}  // namespace grwave
