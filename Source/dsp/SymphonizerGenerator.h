// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace lowrey
{

// The tone generator that the Symphonizers share, apart from the organ's (owner, 2027-01-02): twelve notes and, by division, their
// octaves, as the MX-1's Orchestral has (its schematic 22). So the octaves are always locked to each other, and the tones are the same whichever
// organ plays. It runs on under the notes and follows the organ's tuning, glide and vibrato line. The synthesizer starts its waves where the counts
// stand here, and adds its own tuning; the Freeman's strings take the squares.
class SymphonizerGenerator
{
public:
    static constexpr int kNumTones = 65;   // C2 .. E7, as the organ's

    void prepare (double sampleRate) noexcept { sr = sampleRate; for (auto& p : phase) p = 0.0; numNeeded = 0; }

    void tick (double pitch) noexcept
    {
        for (int n = 0; n < 12; ++n)
        {
            step[n] = 0.5 * kNoteHz[n] * pitch / sr;
            phase[n] += step[n];
            if (phase[n] >= 1.0) phase[n] -= 1.0;
        }
    }

    // the tones of this block that somebody reads
    void clearNeeded() noexcept { numNeeded = 0; marked[0] = marked[1] = 0; }
    void need (int t) noexcept
    {
        const uint64_t bit = (uint64_t) 1 << (t & 63);
        if ((marked[t >> 6] & bit) != 0) return;
        marked[t >> 6] |= bit;
        needed[numNeeded++] = t;
    }
    void squares() noexcept
    {
        for (int i = 0; i < numNeeded; ++i)
        {
            const int t = needed[i];
            const double m = (double) (2 << (t / 12)), dt = std::min (step[t % 12] * m, 0.45);
            double ph = phase[t % 12] * m;
            ph -= std::floor (ph);
            sq[t] = (float) ((ph < 0.5 ? 1.0 : -1.0) + blep (ph, dt) - blep (ph < 0.5 ? ph + 0.5 : ph - 0.5, dt));
        }
    }

    // what a step of a wave is rounded with (polyBLEP)
    static double blep (double t, double dt) noexcept
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }

    double phase[12] {}, step[12] {};   // the twelve notes in their lowest octave, C1 .. B1, in cycles
    float sq[kNumTones] {};
    static constexpr double kNoteHz[12] { 65.40639, 69.29566, 73.41619, 77.78175, 82.40689, 87.30706, 92.49861, 97.99886, 103.82617, 110.0, 116.54094, 123.47083 };

private:
    double sr = 48000.0;
    int needed[kNumTones] {}, numNeeded = 0;
    uint64_t marked[2] {};
};

} // namespace lowrey
