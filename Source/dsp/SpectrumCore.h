#pragma once

// FFT analysis onto a fixed logarithmic frequency grid (20 Hz - 20 kHz).
// Used both offline (whole reference files) and live.
//
// Per grid band we keep the power of L and R, their cross spectrum and the
// mid/side power. From those follow the spectrum, spectral pan, phase correlation,
// stereo width and the mid/side spectra. Long-term averages also track how much
// each band's level varies over time ("band dynamics").

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <cmath>
#include <cstring>

namespace lupp
{

constexpr int kSpectrumGridSize = 320;
using Grid = std::array<float, kSpectrumGridSize>;

// Power sums for one frame or an average
struct BandSums
{
    Grid pl {}, pr {}, cross {}, mid {}, side {};
    double totPL = 0, totPR = 0, totCross = 0, totMid = 0, totSide = 0;
};

// Everything the pages display for one signal
struct Profile
{
    Grid powerDb {};   // average of L and R power
    Grid pan {};       // -1 = left, +1 = right (energy balance)
    Grid corr {};      // phase correlation, -1 .. +1
    Grid width {};     // side / (mid + side): 0 mono, 0.5 uncorrelated, 1 out of phase
    Grid midDb {}, sideDb {};
    Grid dynDb {};     // standard deviation of the band level over time (long-term only)
    bool hasDynamics = false;
    float corrTotal = 1.0f, panTotal = 0.0f, widthTotal = 0.0f, monoLossDb = 0.0f;

    static constexpr int kNumGrids = 7;
    const Grid& grid (int i) const { const Grid* g[] = { &powerDb, &pan, &corr, &width, &midDb, &sideDb, &dynDb }; return *g[i]; }
    Grid& grid (int i)             { Grid* g[] = { &powerDb, &pan, &corr, &width, &midDb, &sideDb, &dynDb }; return *g[i]; }
};

inline float powerToDb (float p) { return 10.0f * std::log10 (std::max (p, 1.0e-12f)); }

inline Profile makeProfile (const BandSums& s)
{
    Profile p;
    for (size_t i = 0; i < (size_t) kSpectrumGridSize; ++i)
    {
        const float pl = s.pl[i], pr = s.pr[i], m = s.mid[i], sd = s.side[i];
        const float sum = pl + pr;
        p.powerDb[i] = powerToDb (0.5f * sum);
        p.pan[i]     = sum > 1.0e-14f ? (pr - pl) / sum : 0.0f;
        p.corr[i]    = (pl > 1.0e-14f && pr > 1.0e-14f) ? std::clamp (s.cross[i] / std::sqrt (pl * pr), -1.0f, 1.0f) : 1.0f;
        p.width[i]   = (m + sd) > 1.0e-14f ? sd / (m + sd) : 0.0f;
        p.midDb[i]   = powerToDb (m);
        p.sideDb[i]  = powerToDb (sd);
    }
    const double tsum = s.totPL + s.totPR;
    p.corrTotal  = (s.totPL > 1e-14 && s.totPR > 1e-14) ? (float) std::clamp (s.totCross / std::sqrt (s.totPL * s.totPR), -1.0, 1.0) : 1.0f;
    p.panTotal   = tsum > 1e-14 ? (float) ((s.totPR - s.totPL) / tsum) : 0.0f;
    p.widthTotal = (s.totMid + s.totSide) > 1e-14 ? (float) (s.totSide / (s.totMid + s.totSide)) : 0.0f;
    p.monoLossDb = tsum > 1e-14 ? (float) (10.0 * std::log10 (std::max (1e-12, s.totMid / (0.5 * tsum)))) : 0.0f;
    return p;
}

class SpectrumCore
{
public:
    static constexpr int kGridSize = kSpectrumGridSize;
    static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
    using Grid = lupp::Grid;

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
        magnitudeScale = 2.0f / windowSum;   // a full-scale sine reads 0 dB in its bin

        for (auto& b : input) b.assign ((size_t) fftSize, 0.0f);
        for (auto& w : work) w.assign ((size_t) fftSize * 2, 0.0f);
        const size_t bins = (size_t) fftSize / 2 + 1;
        for (auto* v : { &bPL, &bPR, &bCross, &bMid, &bSide }) v->assign (bins, 0.0f);
        filled = 0;
        sinceLastFrame = 0;
        buildGridMap();
    }

    double getSampleRate() const { return fs; }
    int getHopSize() const { return hop; }

    // Feeds stereo samples. onFrame (const BandSums&, float meanPower) is called once per hop.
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
                    onFrame (frame, meanPower);
                }
            }
        }
    }

private:
    struct GridPoint { int lo, hi; float frac; bool interpolate; };

    void buildGridMap()
    {
        const float binHz = (float) fs / (float) fftSize;
        const int maxBin = fftSize / 2;
        firstBin = std::max (1, (int) std::ceil (kMinHz / binHz));
        lastBin = std::min (maxBin, (int) std::floor (kMaxHz / binHz));
        for (int i = 0; i < kGridSize; ++i)
        {
            const float f = gridFrequency (i);
            const float ratio = std::pow (kMaxHz / kMinHz, 0.5f / (float) (kGridSize - 1));
            const int lo = (int) std::ceil ((f / ratio) / binHz);
            const int hi = (int) std::floor ((f * ratio) / binHz);

            auto& gp = gridMap[(size_t) i];
            if (hi >= lo && hi - lo >= 1)
                gp = { std::clamp (lo, 1, maxBin), std::clamp (hi, 1, maxBin), 0.0f, false };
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
        const int bins = fftSize / 2 + 1;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& w = work[(size_t) ch];
            const auto& buf = input[(size_t) ch];
            for (int i = 0; i < fftSize; ++i)
                w[(size_t) i] = buf[(size_t) i] * window[(size_t) i];
            std::fill (w.begin() + fftSize, w.end(), 0.0f);
            fft->performRealOnlyForwardTransform (w.data(), true);   // interleaved re/im, bins 0..N/2
        }

        const float k = magnitudeScale * magnitudeScale;
        const auto& L = work[0];
        const auto& R = work[1];
        double tPL = 0, tPR = 0, tC = 0, tM = 0, tS = 0;
        for (int b = 0; b < bins; ++b)
        {
            const float lr = L[(size_t) (2 * b)], li = L[(size_t) (2 * b + 1)];
            const float rr = R[(size_t) (2 * b)], ri = R[(size_t) (2 * b + 1)];
            const float pl = (lr * lr + li * li) * k;
            const float pr = (rr * rr + ri * ri) * k;
            const float c  = (lr * rr + li * ri) * k;                       // Re (L * conj R)
            const float mr = 0.5f * (lr + rr), mi = 0.5f * (li + ri);
            const float sr = 0.5f * (lr - rr), si = 0.5f * (li - ri);
            bPL[(size_t) b] = pl;
            bPR[(size_t) b] = pr;
            bCross[(size_t) b] = c;
            bMid[(size_t) b] = (mr * mr + mi * mi) * k;
            bSide[(size_t) b] = (sr * sr + si * si) * k;
            if (b >= firstBin && b <= lastBin)
            {
                tPL += pl; tPR += pr; tC += c; tM += bMid[(size_t) b]; tS += bSide[(size_t) b];
            }
        }

        frame.totPL = tPL; frame.totPR = tPR; frame.totCross = tC; frame.totMid = tM; frame.totSide = tS;

        auto gather = [&] (const std::vector<float>& src, Grid& dst)
        {
            for (int i = 0; i < kGridSize; ++i)
            {
                const auto& gp = gridMap[(size_t) i];
                float p;
                if (gp.interpolate)
                    p = src[(size_t) gp.lo] * (1.0f - gp.frac) + src[(size_t) gp.hi] * gp.frac;
                else
                {
                    p = 0.0f;
                    for (int b = gp.lo; b <= gp.hi; ++b) p += src[(size_t) b];
                    p /= (float) (gp.hi - gp.lo + 1);
                }
                dst[(size_t) i] = p;
            }
        };
        gather (bPL, frame.pl);
        gather (bPR, frame.pr);
        gather (bCross, frame.cross);
        gather (bMid, frame.mid);
        gather (bSide, frame.side);

        float sum = 0.0f;
        for (int i = 0; i < kGridSize; ++i) sum += 0.5f * (frame.pl[(size_t) i] + frame.pr[(size_t) i]);
        meanPower = sum / (float) kGridSize;
    }

    double fs = 48000.0;
    std::unique_ptr<juce::dsp::FFT> fft;
    int fftSize = 8192, hop = 4096, firstBin = 1, lastBin = 4096;
    std::vector<float> window, bPL, bPR, bCross, bMid, bSide;
    std::array<std::vector<float>, 2> input, work;
    int filled = 0, sinceLastFrame = 0;
    float magnitudeScale = 1.0f;
    std::array<GridPoint, kGridSize> gridMap {};
    BandSums frame;
    float meanPower = 0.0f;
};

// Long-term average of everything in BandSums, skipping silent frames,
// plus the spread of each band's level over time.
struct SpectrumAverage
{
    std::array<double, kSpectrumGridSize> pl {}, pr {}, cross {}, mid {}, side {}, dbSum {}, dbSqSum {};
    double totPL = 0, totPR = 0, totCross = 0, totMid = 0, totSide = 0;
    int64_t frames = 0;

    // Band dynamics are measured on 1/3-octave bands averaged over 3 frames (~250 ms),
    // otherwise the random variation of narrow noise bands would read as "dynamics".
    static constexpr int kDynFrames = 3;
    std::array<Grid, kDynFrames> dynRing {};
    int dynPos = 0, dynFilled = 0;

    void reset() { *this = SpectrumAverage(); }

    void add (const BandSums& s, float meanPower)
    {
        if (meanPower < SpectrumCore::kSilenceGatePower) return;

        constexpr int half = 5;   // +-1/6 octave on the 32-points-per-octave grid
        auto& slot = dynRing[(size_t) dynPos];
        for (int i = 0; i < kSpectrumGridSize; ++i)
        {
            float sum = 0.0f; int n = 0;
            for (int k = std::max (0, i - half); k <= std::min (kSpectrumGridSize - 1, i + half); ++k)
            {
                sum += 0.5f * (s.pl[(size_t) k] + s.pr[(size_t) k]);
                ++n;
            }
            slot[(size_t) i] = sum / (float) n;
        }
        dynPos = (dynPos + 1) % kDynFrames;
        dynFilled = std::min (dynFilled + 1, kDynFrames);

        for (size_t i = 0; i < (size_t) kSpectrumGridSize; ++i)
        {
            pl[i] += s.pl[i]; pr[i] += s.pr[i]; cross[i] += s.cross[i]; mid[i] += s.mid[i]; side[i] += s.side[i];
            float p = 0.0f;
            for (int f = 0; f < dynFilled; ++f) p += dynRing[(size_t) f][i];
            const double db = powerToDb (p / (float) dynFilled);
            dbSum[i] += db;
            dbSqSum[i] += db * db;
        }
        totPL += s.totPL; totPR += s.totPR; totCross += s.totCross; totMid += s.totMid; totSide += s.totSide;
        ++frames;
    }

    bool isEmpty() const { return frames == 0; }

    Profile toProfile() const
    {
        BandSums s;
        const double n = (double) std::max<int64_t> (1, frames);
        for (size_t i = 0; i < (size_t) kSpectrumGridSize; ++i)
        {
            s.pl[i] = (float) (pl[i] / n); s.pr[i] = (float) (pr[i] / n); s.cross[i] = (float) (cross[i] / n);
            s.mid[i] = (float) (mid[i] / n); s.side[i] = (float) (side[i] / n);
        }
        s.totPL = totPL / n; s.totPR = totPR / n; s.totCross = totCross / n; s.totMid = totMid / n; s.totSide = totSide / n;
        auto p = makeProfile (s);
        for (size_t i = 0; i < (size_t) kSpectrumGridSize; ++i)
        {
            const double mean = dbSum[i] / n;
            p.dynDb[i] = (float) std::sqrt (std::max (0.0, dbSqSum[i] / n - mean * mean));
        }
        p.hasDynamics = frames > 1;
        return p;
    }
};

} // namespace lupp
