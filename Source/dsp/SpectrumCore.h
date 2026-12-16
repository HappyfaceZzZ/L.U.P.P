#pragma once

// FFT analysis onto a fixed logarithmic frequency grid (20 Hz - 20 kHz).
// Used both offline (long-term average of a whole reference file) and live.
// Both channels are analysed separately and their power is averaged, so wide
// stereo content is not cancelled the way a mid-only analysis would.

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <cmath>
#include <cstring>

namespace lupp
{

class SpectrumCore
{
public:
    static constexpr int kGridSize = 320;
    static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
    using Grid = std::array<float, kGridSize>;

    static float gridFrequency (int i)
    {
        return kMinHz * std::pow (kMaxHz / kMinHz, (float) i / (float) (kGridSize - 1));
    }

    // Frames quieter than this (mean power per grid point) are left out of long-term averages
    static constexpr float kSilenceGatePower = 1.0e-9f;   // -90 dB

    void prepare (double sampleRate, int fftOrder = 13)
    {
        fs = sampleRate;
        fft = std::make_unique<juce::dsp::FFT> (fftOrder);
        fftSize = 1 << fftOrder;
        hop = fftSize / 2;

        window.resize ((size_t) fftSize);
        float windowSum = 0.0f;
        for (int i = 0; i < fftSize; ++i)
        {
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) fftSize);
            windowSum += window[(size_t) i];
        }
        // A full-scale sine reads 0 dB in its bin
        magnitudeScale = 2.0f / windowSum;

        for (auto& b : input) b.assign ((size_t) fftSize, 0.0f);
        work.assign ((size_t) fftSize * 2, 0.0f);
        binPower.assign ((size_t) fftSize / 2 + 1, 0.0f);
        filled = 0;
        sinceLastFrame = 0;
        buildGridMap();
    }

    double getSampleRate() const { return fs; }

    // Feeds stereo samples. onFrame (const Grid& power, float meanPower) is called once per hop.
    template <typename Callback>
    void process (const float* left, const float* right, int numSamples, Callback&& onFrame)
    {
        int pos = 0;
        while (pos < numSamples)
        {
            const int take = std::min (numSamples - pos, hop - sinceLastFrame);

            // Slide the analysis window and append the new samples at the end
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& buf = input[(size_t) ch];
                const float* src = (ch == 0 ? left : right) + pos;
                std::memmove (buf.data(), buf.data() + take, sizeof (float) * (size_t) (fftSize - take));
                std::memcpy (buf.data() + (fftSize - take), src, sizeof (float) * (size_t) take);
            }

            filled = std::min (fftSize, filled + take);
            sinceLastFrame += take;
            pos += take;

            if (sinceLastFrame >= hop)
            {
                sinceLastFrame = 0;
                if (filled >= fftSize)
                {
                    computeFrame();
                    onFrame (grid, gridMeanPower);
                }
            }
        }
    }

    static float powerToDb (float p) { return 10.0f * std::log10 (std::max (p, 1.0e-12f)); }

private:
    struct GridPoint { int lo, hi; float frac; bool interpolate; };

    void buildGridMap()
    {
        const float binHz = (float) fs / (float) fftSize;
        const int maxBin = fftSize / 2;
        for (int i = 0; i < kGridSize; ++i)
        {
            const float f = gridFrequency (i);
            const float ratio = std::pow (kMaxHz / kMinHz, 0.5f / (float) (kGridSize - 1));
            const float fLo = f / ratio, fHi = f * ratio;
            const int lo = (int) std::ceil (fLo / binHz);
            const int hi = (int) std::floor (fHi / binHz);

            auto& gp = gridMap[(size_t) i];
            if (hi >= lo && hi - lo >= 1)
            {
                gp = { std::clamp (lo, 1, maxBin), std::clamp (hi, 1, maxBin), 0.0f, false };
            }
            else
            {
                const float exact = f / binHz;
                const int b0 = std::clamp ((int) std::floor (exact), 0, maxBin - 1);
                gp = { b0, b0 + 1, exact - (float) b0, true };
            }
        }
    }

    void computeFrame()
    {
        std::fill (binPower.begin(), binPower.end(), 0.0f);
        const int bins = fftSize / 2 + 1;

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto& buf = input[(size_t) ch];
            for (int i = 0; i < fftSize; ++i)
                work[(size_t) i] = buf[(size_t) i] * window[(size_t) i];
            std::fill (work.begin() + fftSize, work.end(), 0.0f);

            fft->performFrequencyOnlyForwardTransform (work.data(), true);

            for (int b = 0; b < bins; ++b)
            {
                const float m = work[(size_t) b] * magnitudeScale;
                binPower[(size_t) b] += 0.5f * m * m;   // average of the two channels
            }
        }

        float sum = 0.0f;
        for (int i = 0; i < kGridSize; ++i)
        {
            const auto& gp = gridMap[(size_t) i];
            float p;
            if (gp.interpolate)
            {
                p = binPower[(size_t) gp.lo] * (1.0f - gp.frac) + binPower[(size_t) gp.hi] * gp.frac;
            }
            else
            {
                p = 0.0f;
                for (int b = gp.lo; b <= gp.hi; ++b) p += binPower[(size_t) b];
                p /= (float) (gp.hi - gp.lo + 1);
            }
            grid[(size_t) i] = p;
            sum += p;
        }
        gridMeanPower = sum / (float) kGridSize;
    }

    double fs = 48000.0;
    std::unique_ptr<juce::dsp::FFT> fft;
    int fftSize = 8192, hop = 4096;
    std::vector<float> window, work, binPower;
    std::array<std::vector<float>, 2> input;
    int filled = 0, sinceLastFrame = 0;
    float magnitudeScale = 1.0f;
    std::array<GridPoint, kGridSize> gridMap {};
    Grid grid {};
    float gridMeanPower = 0.0f;
};

// Accumulates a long-term average spectrum (power), skipping silent frames.
struct SpectrumAverage
{
    std::array<double, SpectrumCore::kGridSize> sum {};
    int64_t frames = 0;

    void reset() { sum.fill (0.0); frames = 0; }

    void add (const SpectrumCore::Grid& p, float meanPower)
    {
        if (meanPower < SpectrumCore::kSilenceGatePower) return;
        for (size_t i = 0; i < sum.size(); ++i) sum[i] += p[i];
        ++frames;
    }

    bool isEmpty() const { return frames == 0; }

    // Average in dB
    void toDb (SpectrumCore::Grid& out) const
    {
        for (size_t i = 0; i < sum.size(); ++i)
            out[i] = frames > 0 ? SpectrumCore::powerToDb ((float) (sum[i] / (double) frames)) : -120.0f;
    }
};

} // namespace lupp
