// TELEMETRY layout (layout 0): spectrum, entity window, L/R dials, dual scope and HUD on the hard
// chassis. It only arranges modules; archetype looks come from costumes/forms.
#pragma once

#include "layouts/frame.h"
#include "render/drawlist.h"

namespace grwave {
namespace telemetry {

constexpr float kNarrowWidth = 640.0f;

struct Panels {
    Rect face;
    Rect header;
    Rect rail_top, rail_bot;
    Rect spectrum, spectrum_plot;
    Rect entity;
    Rect dial[2];
    Rect scope, scope_plot;
    Rect readout;
    float corner;       // corner glyph size
    float hud_px;       // HUD pixel-font pixel size
    float label_px;
    float hair;
    float s;
    bool narrow;
    int header_rows;
    bool valid;
};

// Geometry only (also used by tests).
Panels layout(Rect vp, float dpr, int header_rows);

void build(DrawList& dl, const Frame& f, Rect vp);

}  // namespace telemetry
}  // namespace grwave
