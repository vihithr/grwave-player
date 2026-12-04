// Shared mount-point routines (Phase 2 design §3, §7). Each routine draws ONE mount point of ANY
// archetype from its data (Archetype form ids + glyphs), blended by the activation reveal.
// No routine branches on the archetype id. Value mapping never changes: bar top = band value,
// cap = peak, dial angle = level, scope amplitude = sample, in every state and archetype.
#pragma once

#include "analysis/scope.h"
#include "costumes/archetype.h"
#include "render/drawlist.h"
#include "render/geom.h"
#include "render/text_format.h"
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
// Central sigil: outline trace -> full stroke -> dot matrix lit by the spectrum. eye (absolute alpha
// 0..1, not scaled by k.alpha) lights the archetype's eyes; callers drive it in POSSESSED only.
void emblem(DrawList& dl, const Look& k, Rect box, const float* bands, int count, float eye = 0.0f);
// POSSESSED aura around an emblem drawn in box (same box as emblem()): the archetype's AuraForm, ring
// radius ~0.42..0.56 of the box side. Strength = surge; hit (low_hit 0..1) brightens and kicks it.
// Data mapping: ring ticks / trigram bars / wisp heads read the band values. Draws nothing when the
// archetype has kAuraNone or surge is ~0.
void aura(DrawList& dl, const Look& k, Rect box, const float* bands, int count, float hit);
// Both scope traces (CH1 upper half, CH2 lower half) in plot, with the archetype style.
void scope(DrawList& dl, const Look& k, Rect plot, const ScopeTraces& tr);

// Peak-burst particles for POSSESSED (called by spectrum()); exposed for tests.
void burst(DrawList& dl, const Look& k, Rect plot, const float* peaks, int count);

// ---- Phase 2c P-A additions (face) ---------------------------------------------------------------
// One channel wing (forms_wing.cpp). rows rows from top to bottom in area; row i is centred on the
// area's vertical axis with half-width width[i] * reach, where reach = 0.5 * area.w - 3 * hair.
// width 0..1 is the channel envelope (data never lies: the form changes the row's shape, never its
// extent). heat 0..1 marks rows that carry a hit. side 0 = left (data slot primary), 1 = right
// (secondary). DORMANT draws flat rows; the archetype form (chosen by the rail form id: ribs,
// papel picado, talisman strips, shide) grows in with k.r2.
void wing(DrawList& dl, const Look& k, Rect area, const float* width, const float* heat, int rows, int side);
// Half-width in CSS px of a wing row at envelope 1 for area (shared with the face's fixed edge ticks).
float wing_reach(Rect area, const Look& k);

// Telemetry bay (forms_bay.cpp): 7-segment play time with a colon that blinks only while playing,
// LO / MD / HI bars, correlation bar, pan cursor, clip latches. u = CSS px per stage unit, px = pixel
// font size. Adapted from the author's prior MIT project (see README Provenance).
struct BayIn {
    float position_s = 0.0f;
    float duration_s = 0.0f;
    bool playing = false;
    float lo = 0.0f, md = 0.0f, hi = 0.0f;   // 0..1
    float corr = 1.0f;                       // -1..1
    float pan = 0.0f;                        // -1..1
    bool clip_l = false, clip_r = false;
    float px = 1.0f;
    TextBuf* sink = nullptr;
};
void bay(DrawList& dl, const Look& k, Rect box, float u, const BayIn& in);

}  // namespace forms
}  // namespace grwave
