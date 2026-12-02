#include "analysis/levels.h"

#include <cmath>

namespace grwave {

float db_to_unit(float db, float floor_db) {
    float v = (db - floor_db) / -floor_db;
    if (!(v > 0.0f)) v = 0.0f;
    return v > 1.0f ? 1.0f : v;
}

float unit_to_db(float unit, float floor_db) { return floor_db + unit * -floor_db; }

void measure_levels(const float* left, const float* right, int n, bool silent, float floor_db,
                    RawLevels& out) {
    const float* ch[2] = {left, right};
    for (int c = 0; c < 2; ++c) {
        float sum = 0.0f;
        float peak = 0.0f;
        if (!silent) {
            const float* x = ch[c];
            for (int i = 0; i < n; ++i) {
                float s = x[i];
                if (!(s == s)) s = 0.0f;
                sum += s * s;
                const float a = s < 0.0f ? -s : s;
                if (a > peak) peak = a;
            }
        }
        const float rms = std::sqrt(sum / static_cast<float>(n > 0 ? n : 1));
        float rms_db = 20.0f * std::log10(rms + 1e-10f);
        if (rms_db < floor_db) rms_db = floor_db;
        const float peak_db = 20.0f * std::log10(peak + 1e-10f);
        out.rms_db[c] = rms_db;
        out.rms[c] = db_to_unit(rms_db, floor_db);
        out.peak[c] = db_to_unit(peak_db, floor_db);
    }
}

}  // namespace grwave
