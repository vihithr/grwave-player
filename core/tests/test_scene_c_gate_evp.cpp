// Workstream C tests for the S-06 GATE and S-07 EVP RECORDER redesign: neither scene repeats what the face
// shows (spectrum, L/R levels, play time). GATE: two channel streams whose density follows env_l / env_r and
// whose columns merge with correlation; a seek drops them. EVP: a take / EVP-mark log and one tape-tension
// gauge.
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "analysis/params.h"
#include "render/theme_slots.h"
#include "scenes/scene.h"
#include "test.h"

using namespace grwave;

namespace {

alignas(16) unsigned char g_mem[kSceneMemBytes];

struct Rig {
    float bands[kBandCount] = {};
    float peaks[kBandCount] = {};
    float levels[4] = {};
    ScopeTraces scope{};
    Features ft{};
    Frame f{};
    SceneCtx c{};
    char text[8192];
    TextBuf sink{text, 8191, 0};

    Rig() {
        f.bands = bands;
        f.peaks = peaks;
        f.levels = levels;
        f.scope = &scope;
        f.level_db_floor = -60.0f;
        f.db_floor = -72.0f;
        f.state = 1;
        f.dpr = 1.0f;
        f.duration_s = 180.0f;
        f.feat = &ft;
        ft.band = bands;
        const float u = 1280.0f / 960.0f;
        c.u = u;
        c.body = Rect{92.0f * u, 45.0f * u, 776.0f * u, 303.0f * u};
        c.clip = c.body;
        c.dt = 1.0f / 60.0f;
        c.cut_t = 1.0f;
        c.mem = g_mem;
        c.px = std::floor(1.7f * u + 0.5f);
        c.look.hair = 1.0f;
        c.look.s = u;
        c.look.a = &archetype(0);
        for (float& b : bands) b = 0.5f;
        ft.playing = true;
    }
    void frame(DrawList& dl, const Scene& sc) {
        sink.len = 0;
        f.text_sink = &sink;
        dl.begin();
        sc.build(dl, f, c);
        dl.end();
        text[sink.len] = '\0';
        f.position_s += c.dt;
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

int dots_of(const DrawList& dl, int want) {
    int n = 0;
    walk(dl, [&](int op, int slot, const float* a, int) {
        if (op == kOpDots && slot == want) n += static_cast<int>(a[1]);
    });
    return n;
}

}  // namespace

// The face owns the spectrum: changing a band moves nothing in the gate (rail included at DORMANT).
GW_TEST(gate_c_does_not_redraw_the_spectrum) {
    DrawList a(kDrawListCapacity, kStringCapacity), b(kDrawListCapacity, kStringCapacity);
    Rig rig;
    rig.c.dt = 0.0f;
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneGate.reset(g_mem);
    rig.bands[7] = 0.25f;
    rig.frame(a, kSceneGate);
    rig.bands[7] = 0.75f;
    rig.frame(b, kSceneGate);
    GW_CHECK(a.length() == b.length() && std::memcmp(a.data(), b.data(), sizeof(float) * a.length()) == 0);
}

// Stream density follows each channel's envelope: a loud left and a quiet right channel.
GW_TEST(gate_c_stream_density_follows_each_channel) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig;
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneGate.reset(g_mem);
    rig.ft.env_l = 0.9f;
    rig.ft.env_r = 0.05f;
    for (int i = 0; i < 60 * 3; ++i) rig.frame(dl, kSceneGate);
    const int l = dots_of(dl, kSlotPrimary), r = dots_of(dl, kSlotSecondary);
    GW_CHECK_MSG(l > 3 * r && l > 60, "left %d motes, right %d", l, r);
    // a seek drops every mote
    rig.ft.jumped = true;
    rig.c.dt = 0.0f;
    rig.frame(dl, kSceneGate);
    GW_CHECK_MSG(dots_of(dl, kSlotPrimary) + dots_of(dl, kSlotSecondary) == 0, "motes survived the seek");
}

// Correlation decides where the streams rise: mono = one central column, wide = two columns far apart.
// The route guides are the 24-point polylines; their last point is the top of each column.
GW_TEST(gate_c_columns_merge_with_correlation) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    float spread[2] = {0.0f, 0.0f};
    const float corr[2] = {1.0f, 0.0f};
    for (int k = 0; k < 2; ++k) {
        Rig rig;
        std::memset(g_mem, 0, sizeof(g_mem));
        kSceneGate.reset(g_mem);
        rig.ft.env_l = rig.ft.env_r = 0.6f;
        rig.ft.width = 0.5f;
        rig.ft.corr = corr[k];
        for (int i = 0; i < 60 * 3; ++i) rig.frame(dl, kSceneGate);
        float lo = 1e9f, hi = -1e9f;
        int n = 0;
        walk(dl, [&](int op, int, const float* a, int) {
            if (op != kOpPolyline || static_cast<int>(a[1]) != 24) return;
            const float x = a[2 + 2 * 23];
            lo = std::fmin(lo, x);
            hi = std::fmax(hi, x);
            ++n;
        });
        GW_CHECK_MSG(n == 4, "corr %.0f: %d route guides", corr[k], n);
        spread[k] = hi - lo;
        if (k == 0) GW_CHECK_MSG(std::strstr(rig.text, "MERGE 100%") != nullptr, "%s", rig.text);
        GW_CHECK_MSG(std::strstr(rig.text, "TAIL ") != nullptr, "%s", rig.text);
    }
    GW_CHECK_MSG(spread[0] < 1.0f, "mono columns %.1f px apart", spread[0]);
    GW_CHECK_MSG(spread[1] > 100.0f, "wide columns only %.1f px apart", spread[1]);
}

// EVP log: take 01 on the first play; the first kick is an EVP (nothing before it); steady kicks are not;
// a hit after >= 1 s of quiet opens a take, and after >= 2 s without a kick it is an EVP (a return); a kick
// that stands out of the recent kicks is an EVP; a seek opens a take.
GW_TEST(evp_c_takes_and_marks) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig;
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEvpRecorder.reset(g_mem);
    float t = 0.0f;
    auto run = [&](float secs, bool kicks, float accent_at) {
        const int n = static_cast<int>(secs * 60.0f + 0.5f);
        for (int i = 0; i < n; ++i, t += 1.0f / 60.0f) {
            const float ph = std::fmod(t, 0.5f);
            rig.ft.low_hit = kicks ? std::exp(-ph / 0.06f) : 0.0f;
            rig.ft.kick_now = kicks ? 0.5f : 0.0f;
            if (accent_at >= 0.0f && std::fabs(t - accent_at) < 0.25f) rig.ft.kick_now = 0.95f;
            rig.ft.quiet_s = kicks ? 0.0f : rig.ft.quiet_s + 1.0f / 60.0f;
            rig.frame(dl, kSceneEvpRecorder);
        }
    };
    run(3.0f, true, -1.0f);
    GW_CHECK_MSG(std::strstr(rig.text, "TAKE 01  EVP 01") != nullptr, "steady kicks: %s", rig.text);
    run(2.0f, false, -1.0f);
    run(1.0f, true, -1.0f);
    GW_CHECK_MSG(std::strstr(rig.text, "TAKE 02  EVP 02") != nullptr, "after a break: %s", rig.text);
    run(3.0f, true, t + 2.0f);
    GW_CHECK_MSG(std::strstr(rig.text, "TAKE 02  EVP 03") != nullptr, "accent: %s", rig.text);
    rig.ft.jumped = true;
    rig.frame(dl, kSceneEvpRecorder);
    rig.ft.jumped = false;
    GW_CHECK_MSG(std::strstr(rig.text, "TAKE 03") != nullptr, "after a seek: %s", rig.text);
    // no level meter pair, no play time
    GW_CHECK_MSG(std::strstr(rig.text, "PPM") == nullptr && std::strstr(rig.text, "TAPE TENSION") != nullptr, "%s",
                 rig.text);
}

// A compressed groove (every kick at the cap, the attack jittering 0.8 / 1.0) runs 40 s without a mark
// after its first kick: only a return or a kick that stands out of the track's own range is an EVP.
GW_TEST(evp_c_compressed_groove_marks_rarely) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig;
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEvpRecorder.reset(g_mem);
    float t = 0.0f;
    for (int i = 0; i < 60 * 40; ++i, t += 1.0f / 60.0f) {
        const float ph = std::fmod(t, 0.47f);
        const int k = static_cast<int>(t / 0.47f);
        rig.ft.low_hit = std::exp(-ph / 0.06f);
        rig.ft.kick_now = ph < 0.1f ? (k % 3 == 0 ? 1.0f : 0.8f) : 0.3f;
        rig.frame(dl, kSceneEvpRecorder);
    }
    GW_CHECK_MSG(std::strstr(rig.text, "EVP 01") != nullptr, "%s", rig.text);
}

// Locked tempo: one take per 8-bar phrase.
GW_TEST(evp_c_take_per_phrase_when_locked) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    Rig rig;
    std::memset(g_mem, 0, sizeof(g_mem));
    kSceneEvpRecorder.reset(g_mem);
    rig.ft.bpm = 120.0f;
    rig.ft.bpm_conf = 0.9f;
    const int n = 60 * 33;   // 66 beats = 16.5 bars at 120 BPM: phrase boundaries at bar 8 and 16
    for (int i = 0; i < n; ++i) {
        const float bt = static_cast<float>(i) / 30.0f;
        const int b = static_cast<int>(bt);
        rig.ft.beat_phase = bt - static_cast<float>(b);
        rig.ft.beat_in_bar = b % 4;
        rig.ft.bar = b / 4;
        rig.ft.downbeat = rig.ft.beat_in_bar == 0 && rig.ft.beat_phase < 1.0f / 30.0f;
        rig.frame(dl, kSceneEvpRecorder);
    }
    GW_CHECK_MSG(std::strstr(rig.text, "TAKE 03") != nullptr, "%s", rig.text);
}

// Tension: a dense master with a held low end pulls the tape taut, a punchy one with no held low is slack.
GW_TEST(evp_c_tension_gauge_follows_density_and_held_low) {
    DrawList dl(kDrawListCapacity, kStringCapacity);
    const float crest[2] = {0.0f, 1.0f}, hold[2] = {0.6f, 0.1f};
    float got[2] = {-1.0f, -1.0f};
    for (int k = 0; k < 2; ++k) {
        Rig rig;
        std::memset(g_mem, 0, sizeof(g_mem));
        kSceneEvpRecorder.reset(g_mem);
        rig.ft.crest = crest[k];
        rig.ft.low_hold = hold[k];
        rig.ft.low_floor = 0.1f;
        for (int i = 0; i < 60; ++i) rig.frame(dl, kSceneEvpRecorder);
        const char* p = std::strstr(rig.text, " DEG  ");
        GW_CHECK_MSG(p != nullptr, "%s", rig.text);
        if (p) got[k] = static_cast<float>(std::atof(p + 6));
    }
    GW_CHECK_MSG(got[0] > 0.95f && got[1] < 0.05f, "taut %.2f slack %.2f", got[0], got[1]);
}
