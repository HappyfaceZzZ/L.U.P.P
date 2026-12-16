#pragma once

// EBU R128 / ITU-R BS.1770-4 loudness meter.
// - Momentary (400 ms), short-term (3 s), integrated (gated) and loudness range (LRA)
// - Sample peak
// Real-time safe: no allocations after prepare(). Results are published as atomics
// every 100 ms so a GUI thread can read them without locks.
// No JUCE dependency, so it can be unit tested on its own.

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace lupp
{

class LoudnessMeter
{
public:
    static constexpr float kSilence = -100.0f;   // what we report when there is nothing to measure

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::clamp (numChannels, 1, kMaxChannels);
        designKWeighting (sampleRate);
        subBlockLength = (int) std::lround (sampleRate * 0.1); // 100 ms
        reset();
    }

    void reset()
    {
        for (auto& s : filterState) s = {};
        subBlockAccum.fill (0.0);
        subBlockPos = 0;
        ring.fill (0.0);
        ringPos = 0;
        ringFilled = 0;
        resetIntegrated();
        peakLinear = 0.0f;
        publishedMomentary.store (kSilence);
        publishedShortTerm.store (kSilence);
        publishedPeak.store (kSilence);
        subBlocks.store (0);
    }

    // Resets integrated, LRA and max values but keeps the sliding windows running.
    void resetIntegrated()
    {
        intCount.fill (0);
        intEnergy.fill (0.0);
        lraCount.fill (0);
        maxMomentary = kSilence;
        maxShortTerm = kSilence;
        peakLinear = 0.0f;
        publishedIntegrated.store (kSilence);
        publishedLra.store (0.0f);
        publishedMaxMomentary.store (kSilence);
        publishedMaxShortTerm.store (kSilence);
        publishedPeak.store (kSilence);
    }

    // channelData[c][i], numChannels <= prepared channels (extra ones are ignored)
    void process (const float* const* channelData, int numChannels, int numSamples)
    {
        numChannels = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < numChannels; ++c)
            {
                const float x = channelData[c][i];
                peakLinear = std::max (peakLinear, std::abs (x));
                const double y = kWeight (c, (double) x);
                subBlockAccum[(size_t) c] += y * y;
            }

            if (++subBlockPos >= subBlockLength)
                finishSubBlock (numChannels);
        }
    }

    // --- readers (any thread) -------------------------------------------------
    float momentary() const      { return publishedMomentary.load(); }
    float shortTerm() const      { return publishedShortTerm.load(); }
    float integrated() const     { return publishedIntegrated.load(); }
    float loudnessRange() const  { return publishedLra.load(); }
    float maxMomentaryValue() const { return publishedMaxMomentary.load(); }
    float maxShortTermValue() const { return publishedMaxShortTerm.load(); }
    float samplePeakDb() const   { return publishedPeak.load(); }

    // Number of finished 100 ms sub-blocks since prepare() (for timeline history)
    int64_t subBlockCount() const { return subBlocks.load(); }

    static double energyToLufs (double e)  { return e > 0.0 ? -0.691 + 10.0 * std::log10 (e) : (double) kSilence; }
    static double lufsToEnergy (double l)  { return std::pow (10.0, (l + 0.691) / 10.0); }

private:
    static constexpr int kMaxChannels = 2;
    static constexpr int kRingSize = 30;          // 30 x 100 ms = 3 s
    // Histograms: 0.1 LU bins from -70 LUFS to +10 LUFS
    static constexpr double kHistMin = -70.0;
    static constexpr double kHistStep = 0.1;
    static constexpr int kHistBins = 800;

    struct Biquad { double b0, b1, b2, a1, a2; };
    struct State  { double z1a = 0, z2a = 0, z1b = 0, z2b = 0; };

    void designKWeighting (double rate)
    {
        // Coefficients for arbitrary sample rates (same derivation as libebur128)
        const double pi = 3.14159265358979323846;
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K  = std::tan (pi * f0 / rate);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf = { (Vh + Vb * K / Q + K * K) / a0,
                      2.0 * (K * K - Vh) / a0,
                      (Vh - Vb * K / Q + K * K) / a0,
                      2.0 * (K * K - 1.0) / a0,
                      (1.0 - K / Q + K * K) / a0 };
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K  = std::tan (pi * f0 / rate);
            const double a0 = 1.0 + K / Q + K * K;
            highpass = { 1.0, -2.0, 1.0,
                         2.0 * (K * K - 1.0) / a0,
                         (1.0 - K / Q + K * K) / a0 };
        }
    }

    double kWeight (int c, double x)
    {
        auto& s = filterState[(size_t) c];
        // stage 1: high shelf (transposed direct form II)
        const double y1 = shelf.b0 * x + s.z1a;
        s.z1a = shelf.b1 * x - shelf.a1 * y1 + s.z2a;
        s.z2a = shelf.b2 * x - shelf.a2 * y1;
        // stage 2: RLB high-pass
        const double y2 = highpass.b0 * y1 + s.z1b;
        s.z1b = highpass.b1 * y1 - highpass.a1 * y2 + s.z2b;
        s.z2b = highpass.b2 * y1 - highpass.a2 * y2;
        return y2;
    }

    static int binFor (double lufs)
    {
        return std::clamp ((int) std::floor ((lufs - kHistMin) / kHistStep), 0, kHistBins - 1);
    }

    void finishSubBlock (int numChannels)
    {
        double energy = 0.0;   // channel weights are 1.0 for L/R
        for (int c = 0; c < numChannels; ++c)
            energy += subBlockAccum[(size_t) c] / (double) subBlockLength;
        subBlockAccum.fill (0.0);
        subBlockPos = 0;

        ring[(size_t) ringPos] = energy;
        ringPos = (ringPos + 1) % kRingSize;
        ringFilled = std::min (ringFilled + 1, kRingSize);

        // Momentary = last 4 sub-blocks (400 ms). Also the gating block for integrated.
        if (ringFilled >= 4)
        {
            const double e = averageOfLast (4);
            const double m = energyToLufs (e);
            publishedMomentary.store ((float) m);
            maxMomentary = std::max (maxMomentary, (float) m);
            publishedMaxMomentary.store (maxMomentary);

            if (m > kHistMin)   // absolute gate -70 LUFS
            {
                const int b = binFor (m);
                intCount[(size_t) b]++;
                intEnergy[(size_t) b] += e;
            }
            publishIntegrated();
        }

        // Short-term = last 30 sub-blocks (3 s). Also feeds the LRA histogram.
        if (ringFilled >= kRingSize)
        {
            const double s = energyToLufs (averageOfLast (kRingSize));
            publishedShortTerm.store ((float) s);
            maxShortTerm = std::max (maxShortTerm, (float) s);
            publishedMaxShortTerm.store (maxShortTerm);

            if (s > kHistMin)
                lraCount[(size_t) binFor (s)]++;
            publishLra();
        }

        publishedPeak.store (peakLinear > 0.0f ? 20.0f * std::log10 (peakLinear) : kSilence);
        subBlocks.store (subBlocks.load() + 1);
    }

    double averageOfLast (int n) const
    {
        double sum = 0.0;
        for (int k = 1; k <= n; ++k)
            sum += ring[(size_t) ((ringPos - k + kRingSize) % kRingSize)];
        return sum / (double) n;
    }

    void publishIntegrated()
    {
        // Relative gate: mean energy of blocks above the absolute gate, -10 LU
        double sumE = 0.0; uint64_t n = 0;
        for (int b = 0; b < kHistBins; ++b) { sumE += intEnergy[(size_t) b]; n += intCount[(size_t) b]; }
        if (n == 0) { publishedIntegrated.store (kSilence); return; }

        const double relGate = energyToLufs (sumE / (double) n) - 10.0;
        double sumG = 0.0; uint64_t nG = 0;
        for (int b = 0; b < kHistBins; ++b)
        {
            const double binTop = kHistMin + (b + 1) * kHistStep;
            if (binTop > relGate) { sumG += intEnergy[(size_t) b]; nG += intCount[(size_t) b]; }
        }
        publishedIntegrated.store (nG > 0 ? (float) energyToLufs (sumG / (double) nG) : kSilence);
    }

    void publishLra()
    {
        // EBU Tech 3342: relative gate -20 LU, then 10th to 95th percentile
        double sumE = 0.0; uint64_t n = 0;
        for (int b = 0; b < kHistBins; ++b)
        {
            const double centre = kHistMin + (b + 0.5) * kHistStep;
            sumE += (double) lraCount[(size_t) b] * lufsToEnergy (centre);
            n += lraCount[(size_t) b];
        }
        if (n == 0) { publishedLra.store (0.0f); return; }

        const double relGate = energyToLufs (sumE / (double) n) - 20.0;
        const int firstBin = binFor (relGate) + 1;
        uint64_t total = 0;
        for (int b = firstBin; b < kHistBins; ++b) total += lraCount[(size_t) b];
        if (total == 0) { publishedLra.store (0.0f); return; }

        auto percentile = [&] (double p)
        {
            const uint64_t target = (uint64_t) std::floor (p * (double) (total - 1));
            uint64_t acc = 0;
            for (int b = firstBin; b < kHistBins; ++b)
            {
                acc += lraCount[(size_t) b];
                if (acc > target) return kHistMin + (b + 0.5) * kHistStep;
            }
            return kHistMin + (kHistBins - 0.5) * kHistStep;
        };
        publishedLra.store ((float) (percentile (0.95) - percentile (0.10)));
    }

    double fs = 48000.0;
    int channels = 2;
    Biquad shelf {}, highpass {};
    std::array<State, kMaxChannels> filterState {};

    int subBlockLength = 4800;
    int subBlockPos = 0;
    std::array<double, kMaxChannels> subBlockAccum {};

    std::array<double, kRingSize> ring {};
    int ringPos = 0, ringFilled = 0;

    std::array<uint64_t, kHistBins> intCount {};
    std::array<double, kHistBins> intEnergy {};
    std::array<uint64_t, kHistBins> lraCount {};

    float maxMomentary = kSilence, maxShortTerm = kSilence;
    float peakLinear = 0.0f;

    std::atomic<float> publishedMomentary { kSilence }, publishedShortTerm { kSilence },
                       publishedIntegrated { kSilence }, publishedLra { 0.0f },
                       publishedMaxMomentary { kSilence }, publishedMaxShortTerm { kSilence },
                       publishedPeak { kSilence };
    std::atomic<int64_t> subBlocks { 0 };
};

} // namespace lupp
