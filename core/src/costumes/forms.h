// Shared mount-point routines (Phase 2 design §3, §7). Each routine draws ONE mount point of ANY
// archetype from its data (Archetype form ids + glyphs), blended by the activation reveal.
// No routine branches on the archetype id. Value mapping never changes: bar top = band value,
// cap = peak, dial angle = level, scope amplitude = sample, in every state and archetype.
#pragma once

#include "analysis/scope.h"
#include "costumes/archetype.h"
#include "render/drawlist.h"
#include "render/geom.h"
#include "render/theme_slots.h"

namespace grwave {
namespace forms {

struct Look {
    const Archetype* a = nullptr;
    float r1 = 0.0f;       // AWAKE reveal 0..1
    float r2 = 0.0f;       // MANIFEST reveal 0..1
    float surge = 0.0f;    // POSSESSED envelope 0..1
    float flash = 0.0f;
    int state = 0;
    float time = 0.0f;
    float hair = 1.0f;     // one device pixel in CSS px
    float s = 1.0f;        // face scale (1 ~ 1000 px wide)
    float alpha = 1.0f;    // layer multiplier (reduced-motion crossfade)
    bool reduced = false;

    int acc(int k) const { return a->accent_slot_base + k; }
    // Colour with the layer multiplier applied.
    void color(DrawList& dl, int slot, float alpha_) const { dl.set_color(slot, alpha_ * alpha); }
};

// ---- spectrum -----------------------------------------------------------------------------------
// plot: the area of the 43 bars. bands / peaks: 0..1. The bar top of band b is at
// plot.bottom - bands[b] * plot.h for every form. Returns nothing; draws bars, caps and burst.
void spectrum(DrawList& dl, const Look& k, Rect plot, const float* bands, const float* peaks, int count);

// Geometry the spectrum uses, shared with tests and the graticule.
struct BarGrid {
    float slot_w;
    float bar_w;
    float x(int b, Rect plot) const { return plot.x + static_cast<float>(b) * slot_w + 0.5f * (slot_w - bar_w); }
};
BarGrid bar_grid(Rect plot, int count);

// ---- dial ---------------------------------------------------------------------------------------
// One L/R level gauge in box (its largest centred square). level / peak 0..1 (Phase 1 mapping).
// ch picks the data colour (0 primary, 1 secondary). db_floor is the dB at level 0.
void dial(DrawList& dl, const Look& k, Rect box, float level, float peak, int ch, float db_floor);
// Angle (canvas radians, clockwise from +x) of a 0..1 level on every dial.
float dial_angle(float level);

// ---- rails, corners, fields, emblem, scope ----------------------------------------------------
// Horizontal pattern strip. bands feeds the sway / per-band reaction.
void rail(DrawList& dl, const Look& k, Rect r, const float* bands, int count, bool top);
// Corner glyph at one corner of box; corner is one of shapes::kTL..kBL. size in CSS px.
void corner(DrawList& dl, const Look& k, Rect box, int corner, float size);
// Background pattern, clipped to area by the caller (it never draws outside area + ~0).
void field(DrawList& dl, const Look& k, Rect area, float energy);
// Central sigil: outline trace -> full stroke -> dot matrix lit by the spectrum.
void emblem(DrawList& dl, const Look& k, Rect box, const float* bands, int count);
// Both scope traces (CH1 upper half, CH2 lower half) in plot, with the archetype style.
void scope(DrawList& dl, const Look& k, Rect plot, const ScopeTraces& tr);

// Peak-burst particles for POSSESSED (called by spectrum()); exposed for tests.
void burst(DrawList& dl, const Look& k, Rect plot, const float* peaks, int count);

}  // namespace forms
}  // namespace grwave
