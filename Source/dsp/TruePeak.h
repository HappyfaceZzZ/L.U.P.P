#pragma once

// True-peak meter (ITU-R BS.1770-4, annex 2): 4x oversampling with a windowed-sinc
// polyphase FIR, then the absolute maximum. Real-time safe, no allocations.
// The signal is always oversampled 4x.

#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>

namespace lupp
{

class TruePeakMeter
{
public:
    static constexpr int kMaxPhases = 4, kTapsPerPhase = 16;

    void prepare (double sampleRate)
    {
        (void) sampleRate;
        phases = 4;   // always 4x: BS.1770 allows less at high rates, but 4x is more accurate and still cheap
        const int total = phases * kTapsPerPhase;
        const double pi = 3.14159265358979323846;
        const double centre = (total - 1) * 0.5;

        for (int p = 0; p < phases; ++p)
        {
            double sum = 0.0;
            for (int j = 0; j < kTapsPerPhase; ++j)
            {
                const int k = j * phases + p;
                const double t = ((double) k - centre) / (double) phases;
                const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (pi * t) / (pi * t);
                const double w = 0.42 - 0.5 * std::cos (2.0 * pi * (k + 0.5) / total)
                                      + 0.08 * std::cos (4.0 * pi * (k + 0.5) / total);   // Blackman
                coeffs[(size_t) p][(size_t) j] = (float) (sinc * w);
                sum += sinc * w;
            }
            for (int j = 0; j < kTapsPerPhase; ++j)   // unity gain per phase
                coeffs[(size_t) p][(size_t) j] = (float) (coeffs[(size_t) p][(size_t) j] / sum);
        }
        reset();
    }

    void reset()
    {
        for (auto& h : history) h.fill (0.0f);
        pos = 0;
        windowPeak = 0.0f;
        maxPeak.store (0.0f);
    }

    void resetMax() { maxPeak.store (0.0f); }

    void process (const float* const* channels, int numChannels, int numSamples)
    {
        numChannels = std::min (numChannels, 2);
        float peak = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < numChannels; ++c)
            {
                auto& h = history[(size_t) c];
                h[(size_t) pos] = channels[c][i];

                for (int p = 0; p < phases; ++p)
                {
                    float y = 0.0f;
                    int idx = pos;
                    for (int j = 0; j < kTapsPerPhase; ++j)
                    {
                        y += h[(size_t) idx] * coeffs[(size_t) p][(size_t) j];
                        idx = idx == 0 ? kTapsPerPhase - 1 : idx - 1;
                    }
                    peak = std::max (peak, std::abs (y));
                }
                // the input sample itself is a valid point on the curve too
                peak = std::max (peak, std::abs (channels[c][i]));
            }
            pos = (pos + 1) % kTapsPerPhase;
        }

        windowPeak = std::max (windowPeak, peak);
        if (peak > maxPeak.load())
            maxPeak.store (peak);
    }

    // Peak since the last call (used for PSR windows), linear
    float takeWindowPeak() { const float p = windowPeak; windowPeak = 0.0f; return p; }

    float maxDb() const { return toDb (maxPeak.load()); }
    static float toDb (float linear) { return linear > 0.0f ? 20.0f * std::log10 (linear) : -100.0f; }

    // One-shot helper for offline analysis
    static float measureDb (const float* const* channels, int numChannels, int numSamples, double sampleRate)
    {
        TruePeakMeter m;
        m.prepare (sampleRate);
        m.process (channels, numChannels, numSamples);
        return m.maxDb();
    }

private:
    int phases = 4;
    std::array<std::array<float, kTapsPerPhase>, kMaxPhases> coeffs {};
    std::array<std::array<float, kTapsPerPhase>, 2> history {};
    int pos = 0;
    float windowPeak = 0.0f;
    std::atomic<float> maxPeak { 0.0f };
};

} // namespace lupp
