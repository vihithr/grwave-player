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

    float snap(float v) const;                         // to the device-pixel grid
    float sx(float x) const { return st.x + x * u; }   // stage units -> CSS px
    float sy(float y) const { return st.y + y * u; }
    Rect rect(float x, float y, float w, float h) const;
};

Geo fit(Rect vp, float dpr);

// Scene body in CSS px: the face's stage window (fixed in every state; scenes never draw outside it).
Rect body(const Geo& g);

// Letterbox, stage screen and the DORMANT window graticule. Drawn before the face and the scene.
void backdrop(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, Rect body, const forms::Look& k);

// Boot, SIGNAL LOST, standby and the scene title card, inside body. replaces_scene is true when the
// overlay replaces the scene this frame (boot / lost).
bool replaces_scene(const ShowOut& sh);
void overlay(DrawList& dl, const Geo& g, const Frame& f, const ShowOut& sh, const Scene& scene, Rect body,
             const forms::Look& k);

}  // namespace stage
}  // namespace grwave
