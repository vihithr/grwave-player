// Offline driver for the song map analysis (Phase 2d): reads an interleaved stereo float32 file, runs SongMapBuilder
// and prints the stage values as JSON, with the same key names as the research prototype's golden files.
// Usage (Node, NODERAWFS): node grwave_songmap_cli.js <file.f32> <sample_rate> [frame,frame,...] > out.json
// Timing uses std::chrono here only, never in the core.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "analysis/songmap.h"
#include "analysis/songmap_internal.h"

using namespace grwave;

namespace {

void arr_f(const char* key, const float* v, int n, bool comma = true) {
    std::printf("\"%s\":[", key);
    for (int i = 0; i < n; ++i) std::printf(i ? ",%.9g" : "%.9g", static_cast<double>(v[i]));
    std::printf("]%s", comma ? "," : "");
}
void arr_d(const char* key, const double* v, int n, bool comma = true) {
    std::printf("\"%s\":[", key);
    for (int i = 0; i < n; ++i) std::printf(i ? ",%.9g" : "%.9g", v[i]);
    std::printf("]%s", comma ? "," : "");
}

double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s file.f32 sample_rate [frame,frame,...]\n", argv[0]);
        return 2;
    }
    std::FILE* fp = std::fopen(argv[1], "rb");
    if (!fp) {
        std::fprintf(stderr, "cannot open %s\n", argv[1]);
        return 2;
    }
    const int rate = std::atoi(argv[2]);
    std::fseek(fp, 0, SEEK_END);
    const long bytes = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    const long frames_total = bytes / static_cast<long>(2 * sizeof(float));
    std::vector<int> want;
    if (argc > 3) {
        const char* s = argv[3];
        while (*s) {
            want.push_back(std::atoi(s));
            while (*s && *s != ',') ++s;
            if (*s == ',') ++s;
        }
    }

    SongMapBuilder b;
    const int rc = b.begin(rate, static_cast<float>(frames_total) / static_cast<float>(rate));
    if (rc < 0) {
        std::fprintf(stderr, "begin failed: %d\n", rc);
        return 3;
    }
    std::vector<float> inter(static_cast<size_t>(2) * kSongMapChunk);
    double feed_ms = 0.0, fin_ms = 0.0, max_step_ms = 0.0;
    int steps = 0;
    long done = 0;
    while (done < frames_total) {
        const int n = static_cast<int>(frames_total - done < kSongMapChunk ? frames_total - done : kSongMapChunk);
        if (std::fread(inter.data(), sizeof(float), static_cast<size_t>(2) * n, fp) != static_cast<size_t>(2) * n) break;
        float* l = b.buffer(0);
        float* r = b.buffer(1);
        for (int i = 0; i < n; ++i) {
            l[i] = inter[2 * i];
            r[i] = inter[2 * i + 1];
        }
        const auto t0 = std::chrono::steady_clock::now();
        b.feed(n);
        feed_ms += ms_since(t0);
        done += n;
    }
    std::fclose(fp);
    int sr = 1;
    while (sr > 0) {
        const auto t0 = std::chrono::steady_clock::now();
        sr = b.step(1);
        const double d = ms_since(t0);
        fin_ms += d;
        if (d > max_step_ms) max_step_ms = d;
        ++steps;
    }

    const sm::SongMapWork* w = b.work();
    const sm::FrameStore& f = w->fr;
    const sm::BarStore& bs = w->bars;
    std::printf("{\"rc\":%d,\"state\":%d,\"feed_ms\":%.3f,\"fin_ms\":%.3f,\"max_step_ms\":%.3f,\"steps\":%d,", sr,
                b.state(), feed_ms, fin_ms, max_step_ms, steps);
    std::printf("\"dur\":%.6f,\"an_sr\":%d,\"n_frames\":%d,\"fps\":%.9g,\"hop\":%d,", w->dur_s, w->frames.an_rate(), f.n, w->fps,
                w->hop);
    std::printf("\"bpm\":%.9g,\"conf\":%.9g,\"locked\":%s,\"beats_n\":%d,", w->bpm, w->conf,
                w->conf >= w->p.lock_conf ? "true" : "false", w->n_beats);
    std::printf("\"beats\":[");
    for (int i = 0; i < w->n_beats; ++i) std::printf(i ? ",%.4f" : "%.4f", w->beats[i] / w->fps);
    std::printf("],\"phase\":%d,", w->phase);
    // frame features at the requested frames
    std::printf("\"frames\":[");
    for (size_t i = 0; i < want.size(); ++i) std::printf(i ? ",%d" : "%d", want[i]);
    std::printf("],\"frame_feat\":{");
    const std::vector<float>* cols[9] = {&f.pow, &f.side, &f.low, &f.high, &f.cent, &f.flux, &f.lflux, &f.peaks, &f.height};
    const char* names[9] = {"pow", "side", "low", "high", "cent", "flux", "lflux", "peaks", "height"};
    for (int c = 0; c < 9; ++c) {
        std::printf("\"%s\":[", names[c]);
        for (size_t i = 0; i < want.size(); ++i) {
            const int k = want[i] < f.n ? want[i] : f.n - 1;
            std::printf(i ? ",%.9g" : "%.9g", static_cast<double>((*cols[c])[k]));
        }
        std::printf("],");
    }
    std::printf("\"chroma\":[");
    for (size_t i = 0; i < want.size(); ++i) {
        const int k = want[i] < f.n ? want[i] : f.n - 1;
        std::printf(i ? ",[" : "[");
        for (int c = 0; c < sm::kChroma; ++c) std::printf(c ? ",%.9g" : "%.9g", static_cast<double>(f.chroma[static_cast<size_t>(k) * sm::kChroma + c]));
        std::printf("]");
    }
    std::printf("]},");
    // bars
    arr_d("edges", bs.edges, bs.n + 1);
    std::printf("\"bar\":{");
    arr_f("loud", bs.loud, bs.n);
    arr_f("low", bs.low, bs.n);
    arr_f("lowshare", bs.lowshare, bs.n);
    arr_f("high", bs.high, bs.n);
    arr_f("cent", bs.cent, bs.n);
    arr_f("ons", bs.ons, bs.n);
    arr_f("width", bs.width, bs.n);
    arr_f("peaks", bs.peaks, bs.n);
    arr_f("acc", bs.acc, bs.n);
    arr_f("pc_active", bs.pc_active, bs.n);
    arr_f("entropy", bs.entropy, bs.n);
    arr_f("hchange", bs.hchange, bs.n);
    arr_f("keydist", bs.keydist, bs.n, false);
    std::printf("},\"silent\":[");
    for (int i = 0; i < bs.n; ++i) std::printf(i ? ",%d" : "%d", bs.silent[i] ? 1 : 0);
    std::printf("],");
    arr_f("I", bs.I, bs.n);
    arr_f("Is", bs.Is, bs.n);
    std::printf("\"Z\":{");
    const char* zn[sm::kZCount] = {"loud", "low", "high", "cent", "ons", "width", "peaks", "lowshare", "tension"};
    for (int k = 0; k < sm::kZCount; ++k) arr_f(zn[k], bs.z[k], bs.n, k + 1 < sm::kZCount);
    std::printf("},\"rate_trend\":{");
    arr_d("t", w->rt_t.data(), w->n_rt);
    arr_d("d", w->rt_d.data(), w->n_rt);
    arr_d("c", w->rt_c.data(), w->n_rt, false);
    std::printf("},");
    // sections, labels, plan (the prototype's secs / labels / S / thr / states / antic / possessed / possessed_s)
    static const char* kLab[kSecLabelCount] = {"INTRO", "VERSE", "LIFT", "BUILD", "CLIMAX", "BREAK", "OUTRO"};
    const SongMap& m = b.result();
    std::printf("\"valid\":%s,\"phrase\":%d,\"thr\":%.9g,\"share\":%.6f,\"secs\":[", m.valid ? "true" : "false", w->seg_ph,
                w->sec_thr, static_cast<double>(m.share));
    for (int k = 0; k < m.n_sections; ++k) std::printf(k ? ",[%d,%d]" : "[%d,%d]", m.sections[k].bar0, m.sections[k].bar1);
    std::printf("],\"labels\":[");
    for (int k = 0; k < m.n_sections; ++k) std::printf(k ? ",\"%s\"" : "\"%s\"", kLab[m.sections[k].label]);
    std::printf("],\"S\":[");
    for (int k = 0; k < m.n_sections; ++k) std::printf(k ? ",%.9g" : "%.9g", static_cast<double>(m.sections[k].score));
    std::printf("],\"states\":[");
    for (int i = 0; m.valid && i < m.n_bars; ++i) std::printf(i ? ",%d" : "%d", m.bar_state[i]);
    std::printf("],\"antic\":[");
    for (int i = 0; m.valid && i < m.n_bars; ++i) std::printf(i ? ",%.6g" : "%.6g", static_cast<double>(m.bar_anticip[i]));
    std::printf("],\"possessed\":[");
    for (int k = 0; k < m.n_regions; ++k) std::printf(k ? ",[%d,%d]" : "[%d,%d]", m.regions[k].bar0, m.regions[k].bar1);
    std::printf("],\"possessed_s\":[");
    for (int k = 0; k < m.n_regions; ++k)
        std::printf(k ? ",[%.3f,%.3f]" : "[%.3f,%.3f]", static_cast<double>(m.bar_t[m.regions[k].bar0]),
                    static_cast<double>(m.bar_t[m.regions[k].bar1] - m.bar_t[m.regions[k].bar0]));
    std::printf("]}\n");
    return 0;
}
