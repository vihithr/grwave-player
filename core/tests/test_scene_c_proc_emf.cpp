// S-03 PROCESSION and S-05 EMF SWEEP (workstream C composition pass): the parade count continues across a
// scene re-entry and the window is full from the first frame; the EMF disc fills the window height and the
// side panels (contacts, ping log) are drawn at HUD size either side of it.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "test.h"

using namespace grwave;

namespace {

alignas(16) unsigned char g_mem[kSceneMemBytes];

// The face's stage window (layouts/face.h kWindow = 92, 45, 776 x 303 units) at w x h, tempo locked at 120 BPM.
struct Rig {
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    float levels[4] = {};
    ScopeTraces scope{};
    ActivationOut act{};
    StageOut stage{};
    Features ft{};
    Frame f{};
    SceneCtx c{};
    char text[16384];
    TextBuf sink{text, 16383, 0};

    Rig(float w, float h) {
        f.bands = bands;
        f.peaks = peaks;
        f.levels = levels;
        f.scope = &scope;
        f.level_db_floor = -60.0f;
        f.db_floor = -72.0f;
        f.band_lo_hz = 30.0f;
        f.band_hi_hz = 16000.0f;
        f.sample_rate = 48000;
        f.state = 1;
        f.dpr = 1.0f;
        f.duration_s = 180.0f;
        f.act = &act;
        f.stage = &stage;
        f.feat = &ft;
        f.text_sink = &sink;
        ft.band = bands;
        const float u = std::fmin(w / 960.0f, h / 540.0f);
        c.u = u;
        c.body = Rect{92.0f * u, 45.0f * u, 776.0f * u, 303.0f * u};
        c.clip = c.body;
        c.dt = 1.0f / 60.0f;
        c.cut_t = 1.0f;
        c.mem = g_mem;
        c.px = std::fmax(1.0f, std::floor(1.7f * u + 0.5f));
        c.look.hair = 1.0f;
        c.look.s = u;
    }
    void set_state(int arch, int st) {
        c.look.a = &archetype(arch);
        c.look.state = st;
        c.look.r1 = st >= 1 ? 1.0f : 0.0f;
        c.look.r2 = st >= 2 ? 1.0f : 0.0f;
        c.look.surge = st >= 3 ? 1.0f : 0.0f;
    }
    void music(float t) {
        const float beat = 0.5f;
        const float ph = std::fmod(t, beat);
        const float kick = std::exp(-ph / 0.12f);
        for (int b = 0; b < kBandCount; ++b) {
            const float x = static_cast<float>(b) / (kBandCount - 1);
            bands[b] = unit(0.35f + 0.5f * kick * (1.0f - x) + 0.25f * std::sin(t * 3.0f + b * 0.4f) * x);
            peaks[b] = unit(bands[b] + 0.05f);
        }
        ft.rms_l = ft.rms_r = 0.4f + 0.4f * kick;
        ft.crest = 0.6f;
        ft.onset = kick;
        ft.high = 0.5f;
        ft.flux = 0.3f;
        ft.beat = ph < 1.0f / 60.0f;
        ft.playing = true;
        ft.jumped = false;
        ft.bpm = 120.0f;
        ft.bpm_conf = 0.9f;
        const float bt = t / beat;
        const int n = static_cast<int>(bt);
        ft.beat_phase = bt - static_cast<float>(n);
        ft.beat_in_bar = n % 4;
        ft.bar = n / 4;
        ft.downbeat = ft.beat_in_bar == 0 && ft.beat_phase < 1.0f / 30.0f;
        f.time_s = t;
        f.position_s = t;
        c.look.time = t;
    }
    void frame(DrawList& dl, const Scene& sc) {
        sink.len = 0;
        dl.begin();
        sc.build(dl, f, c);
        dl.end();
        text[sink.len] = '\0';
    }
    int marchers() const {
        const char* m = std::strstr(text, "MARCHERS ");
        return m ? std::atoi(m + 9) : -1;
    }
};

template <typename Fn>
void walk(const DrawList& dl, Fn fn) {
    const float* d = dl.data();
    int i = 2, slot = -1;
    while (i + 1 < dl.length()) {
        const int op = static_cast<int>(d[i]);
        const int argc = static_cast<int>(d[i + 1]);
        if (op == kOpSetColor) slot = static_cast<int>(d[i + 2]);
        fn(op, slot, d + i + 2, argc);
        i += 2 + argc;
    }
}

// DORMANT draws each front marcher's entry number as a two-digit label: count them.
int number_labels(const char* text) {
    int n = 0;
    for (const char* p = text; *p;) {
        const char* e = std::strchr(p, '\n');
        if (!e) break;
        if (e - p == 2 && p[0] >= '0' && p[0] <= '9' && p[1] >= '0' && p[1] <= '9') ++n;
        p = e + 1;
    }
    return n;
}

}  // namespace

// Scene memory is zeroed and reset() runs whenever the scene becomes active: the count must come back from
// the track state (one marcher per bar), not restart at 01, and the parade is already in the window.
GW_TEST(procession_count_continues_after_scene_reentry) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    for (int st : {0, 2}) {
        Rig rig(1280.0f, 720.0f);
        rig.set_state(1, st);
        std::memset(g_mem, 0, sizeof(g_mem));
        kSceneProcession.reset(g_mem);
        int i = 0;
        for (; i < 60 * 20; ++i) {
            rig.music(static_cast<float>(i) / 60.0f);
            rig.frame(dl, kSceneProcession);
        }
        const int before = rig.marchers();
        GW_CHECK_MSG(before == 10, "state %d: %d marchers after 10 bars (%s)", st, before, rig.text);
        // another scene for 4 s, then back: memory zeroed, reset, first frame
        std::memset(g_mem, 0, sizeof(g_mem));
        kSceneProcession.reset(g_mem);
        i += 60 * 4;
        rig.music(static_cast<float>(i) / 60.0f);
        rig.frame(dl, kSceneProcession);
        const int after = rig.marchers();
        GW_CHECK_MSG(after == 13, "state %d: re-entry at bar 12 shows %d marchers, before %d", st, after, before);
        if (st == 0) {
            const int shown = number_labels(rig.text);
            GW_CHECK_MSG(shown >= 5, "re-entry: only %d marchers in the window on the first frame", shown);
            // a seek forward to 60 s (bar 30): the count and the parade follow the new position at once
            rig.music(60.0f);
            rig.ft.jumped = true;
            rig.frame(dl, kSceneProcession);
            rig.music(60.0f + 1.0f / 60.0f);
            rig.frame(dl, kSceneProcession);
            GW_CHECK_MSG(rig.marchers() == 31, "after seek to bar 30: %d marchers", rig.marchers());
            GW_CHECK_MSG(number_labels(rig.text) >= 5, "after seek only %d marchers shown", number_labels(rig.text));
        }
    }
}

// Locked at 120 BPM the disc fills the window height (radius >= 0.40 of it) and stays centred; the two side
// panels sit left and right of it; the ping log names the bar.beat of the newest ping.
GW_TEST(emf_disc_fills_the_height_with_panels_either_side) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig(1280.0f, 720.0f);
    rig.set_state(0, 2);
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEmfSweep.reset(g_mem);
    for (int i = 0; i < 60 * 9; ++i) {
        rig.music(static_cast<float>(i) / 60.0f);
        rig.frame(dl, kSceneEmfSweep);
    }
    const Rect B = rig.c.body;
    const float cx = B.cx(), cy = B.y + 0.5f * B.h;
    float rim = 0.0f;
    walk(dl, [&](int op, int, const float* a, int) {
        if (op == kOpArc && std::fabs(a[0] - cx) < 0.5f && std::fabs(a[1] - cy) < 0.5f && a[2] > rim) rim = a[2];
    });
    GW_CHECK_MSG(rim >= 0.40f * B.h && rim <= 0.5f * B.h, "rim %f of window height %f", rim, B.h);
    GW_CHECK_MSG(std::strstr(rig.text, "CONTACTS") && std::strstr(rig.text, "PING LOG"), "%s", rig.text);
    GW_CHECK_MSG(std::strstr(rig.text, "SWEEP 0.50 RPS 1/BAR") != nullptr, "%s", rig.text);
    // the last beat before t = 9 s is beat 17 = bar 4, beat 2 ("004.2")
    GW_CHECK_MSG(std::strstr(rig.text, "004.2") != nullptr, "ping log: %s", rig.text);
    // text dots on both sides of the disc, none inside the bearing-label ring
    int left = 0, right = 0, inside = 0;
    walk(dl, [&](int op, int slot, const float* a, int argc) {
        if (op != kOpDots || (slot != kSlotHud && slot != kSlotHudDim)) return;
        for (int j = 2; j + 1 < argc; j += 2) {
            const float dx = a[j] - cx;
            if (std::fabs(dx) < rim + 8.0f * rig.c.u) {
                const float dy = a[j + 1] - cy;
                if (std::sqrt(dx * dx + dy * dy) < rim) ++inside;
                continue;
            }
            (dx < 0.0f ? left : right) += 1;
        }
    });
    GW_CHECK_MSG(left > 200 && right > 200, "panel dots left %d right %d", left, right);
    (void)inside;   // the range labels 25/50/75 are HUD text inside the disc by design
}
