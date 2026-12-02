// Per-channel window RMS and sample peak, mapped from dBFS to 0..1.
#pragma once

namespace grwave {

struct RawLevels {
    float rms[2];    // 0..1 (dB mapped)
    float peak[2];   // 0..1 (dB mapped)
    float rms_db[2]; // dBFS, floored
};

float db_to_unit(float db, float floor_db);
float unit_to_db(float unit, float floor_db);

void measure_levels(const float* left, const float* right, int n, bool silent, float floor_db,
                    RawLevels& out);

}  // namespace grwave
