#pragma once

// Band-by-band comparison of the mix against a target (a reference or the corridor),
// in the spirit of "what should I change": tone (level-matched), stereo width,
// dynamics and phase, an overall match score and plain-language suggestions.
// Pure data, no GUI, so it can be unit tested.

#include "SpectrumCore.h"
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>

namespace lupp
{

struct CompareBand { const char* name; float lo, hi; float weight; };

inline constexpr CompareBand kCompareBands[] = {
    { "Sub",       20.0f,    60.0f,  0.6f },
    { "Bass",      60.0f,   150.0f,  1.0f },
    { "Low mids", 150.0f,   400.0f,  1.0f },
    { "Mids",     400.0f,  1500.0f,  1.0f },
    { "High mids", 1500.0f, 5000.0f, 1.0f },
    { "Presence", 5000.0f, 10000.0f, 0.9f },
    { "Air",     10000.0f, 20000.0f, 0.6f },
};
inline constexpr int kNumCompareBands = (int) (sizeof (kCompareBands) / sizeof (kCompareBands[0]));

struct BandComparison
{
    float toneDb = 0.0f;        // target minus mix (positive: the mix needs more here)
    float widthDiff = 0.0f;     // target minus mix side-energy share (positive: the mix is narrower)
    float dynamicsDb = 0.0f;    // target minus mix level variation (positive: the mix is more compressed)
    float mixCorrelation = 1.0f;     // lowest phase correlation in the band (audible part only)
    float mixCorrelationHz = 0.0f;   // where that lowest value is
    float outOfPhaseShare = 0.0f;    // share of the band's energy with negative correlation, 0..1
    bool hasDynamics = false;
};

struct Comparison
{
    std::array<BandComparison, kNumCompareBands> bands {};
    float score = 0.0f;         // 0-100, 100 = matches the target
    bool valid = false;
};

struct Suggestion
{
    std::string text;
    float severity;             // for sorting
    int band;
};

namespace compare_detail
{
    inline bool inBand (int i, const CompareBand& b)
    {
        const float f = SpectrumCore::gridFrequency (i);
        return f >= b.lo && f < b.hi;
    }
}

// Average several level-normalised profiles into one target (the corridor)
inline Profile averageProfiles (const std::vector<std::pair<const Profile*, float>>& members)
{
    Profile out;
    if (members.empty()) return out;
    const float n = (float) members.size();
    out.hasDynamics = true;
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        double p = 0.0;
        float w = 0.0f, c = 0.0f, d = 0.0f, pan = 0.0f;
        for (auto& [prof, off] : members)
        {
            p += std::pow (10.0, (prof->powerDb[(size_t) i] + off) / 10.0);
            w += prof->width[(size_t) i];
            c += prof->corr[(size_t) i];
            d += prof->dynDb[(size_t) i];
            pan += prof->pan[(size_t) i];
        }
        out.powerDb[(size_t) i] = (float) (10.0 * std::log10 (std::max (1e-12, p / n)));
        out.width[(size_t) i] = w / n;
        out.corr[(size_t) i] = c / n;
        out.dynDb[(size_t) i] = d / n;
        out.pan[(size_t) i] = pan / n;
    }
    for (auto& [prof, off] : members) out.hasDynamics = out.hasDynamics && prof->hasDynamics;
    return out;
}

inline Comparison compareProfiles (const Profile& mix, float mixOffsetDb, const Profile& target, float targetOffsetDb)
{
    using namespace compare_detail;
    Comparison c;
    const float mixMax = *std::max_element (mix.powerDb.begin(), mix.powerDb.end());
    float penalty = 0.0f;

    for (int b = 0; b < kNumCompareBands; ++b)
    {
        const auto& band = kCompareBands[b];
        double pm = 0.0, pt = 0.0, wm = 0.0, wt = 0.0, wmW = 0.0, wtW = 0.0;
        float dm = 0.0f, dt = 0.0f, corrMin = 1.0f, corrMinHz = 0.0f;
        double negW = 0.0, audW = 0.0;
        int n = 0;
        for (int i = 0; i < kSpectrumGridSize; ++i)
        {
            if (! inBand (i, band)) continue;
            const double em = std::pow (10.0, (mix.powerDb[(size_t) i] + mixOffsetDb) / 10.0);
            const double et = std::pow (10.0, (target.powerDb[(size_t) i] + targetOffsetDb) / 10.0);
            pm += em; pt += et;
            wm += em * mix.width[(size_t) i];    wmW += em;
            wt += et * target.width[(size_t) i]; wtW += et;
            dm += mix.dynDb[(size_t) i];
            dt += target.dynDb[(size_t) i];
            if (mix.powerDb[(size_t) i] > mixMax - 45.0f)
            {
                if (mix.corr[(size_t) i] < corrMin) { corrMin = mix.corr[(size_t) i]; corrMinHz = SpectrumCore::gridFrequency (i); }
                audW += em;
                if (mix.corr[(size_t) i] < 0.0f) negW += em;
            }
            ++n;
        }
        if (n == 0 || pm <= 0.0 || pt <= 0.0) continue;

        auto& r = c.bands[(size_t) b];
        r.toneDb = (float) (10.0 * std::log10 (pt / pm));
        r.widthDiff = (float) (wt / std::max (1e-20, wtW) - wm / std::max (1e-20, wmW));
        r.hasDynamics = mix.hasDynamics && target.hasDynamics;
        r.dynamicsDb = r.hasDynamics ? (dt - dm) / (float) n : 0.0f;
        r.mixCorrelation = corrMin;
        r.mixCorrelationHz = corrMinHz;
        r.outOfPhaseShare = audW > 0.0 ? (float) (negW / audW) : 0.0f;

        // 1 dB tone, 10 % width or 1 dB dynamics difference costs about 2 points
        penalty += band.weight * 2.0f * (std::abs (r.toneDb) + std::abs (r.widthDiff) * 10.0f + std::abs (r.dynamicsDb));
        if (corrMin < 0.0f) penalty += band.weight * 4.0f;
    }

    c.score = std::clamp (100.0f - penalty, 0.0f, 100.0f);
    c.valid = true;
    return c;
}

inline std::vector<Suggestion> makeSuggestions (const Comparison& c, size_t maxCount = 6)
{
    std::vector<Suggestion> out;
    if (! c.valid) return out;
    char buf[200];
    for (int b = 0; b < kNumCompareBands; ++b)
    {
        const auto& band = kCompareBands[b];
        const auto& r = c.bands[(size_t) b];
        auto range = [&]
        {
            auto f = [] (float hz) { char s[16]; if (hz >= 1000.0f) std::snprintf (s, sizeof s, "%gk", std::round (hz / 100.0f) / 10.0f); else std::snprintf (s, sizeof s, "%d", (int) hz); return std::string (s); };
            return f (band.lo) + "-" + f (band.hi) + " Hz";
        };
        if (std::abs (r.toneDb) >= 1.0f)
        {
            std::snprintf (buf, sizeof buf, "%s %.1f dB in the %s (%s)", r.toneDb > 0 ? "Add about" : "Take out about",
                           std::abs (r.toneDb), band.name, range().c_str());
            out.push_back ({ buf, band.weight * std::abs (r.toneDb), b });
        }
        if (std::abs (r.widthDiff) >= 0.08f)
        {
            std::snprintf (buf, sizeof buf, "%s is %s than the reference (%+d %% side energy)", band.name,
                           r.widthDiff > 0 ? "narrower" : "wider", (int) std::lround (-r.widthDiff * 100.0f));
            out.push_back ({ buf, band.weight * std::abs (r.widthDiff) * 10.0f, b });
        }
        if (r.hasDynamics && std::abs (r.dynamicsDb) >= 1.0f)
        {
            std::snprintf (buf, sizeof buf, "%s is %s than the reference (%.1f dB %s movement)", band.name,
                           r.dynamicsDb > 0 ? "more compressed" : "less controlled", std::abs (r.dynamicsDb), r.dynamicsDb > 0 ? "less" : "more");
            out.push_back ({ buf, band.weight * std::abs (r.dynamicsDb), b });
        }
        if (r.mixCorrelation < 0.0f)
        {
            const float hz = r.mixCorrelationHz;
            char at[24];
            if (hz >= 1000.0f) std::snprintf (at, sizeof at, "%.1f kHz", hz / 1000.0f);
            else               std::snprintf (at, sizeof at, "%d Hz", (int) (std::round (hz / 10.0f) * 10.0f));
            // Most of the band out of phase, or only a narrow spot in it (the Compare page shows the lowest value)
            if (r.outOfPhaseShare >= 0.5f)
                std::snprintf (buf, sizeof buf, "%s is out of phase in your mix (correlation %.2f at %s), it will cancel in mono",
                               band.name, r.mixCorrelation, at);
            else
                std::snprintf (buf, sizeof buf, "Out-of-phase spot at %s in the %s (%.2f), it thins out in mono",
                               at, band.name, r.mixCorrelation);
            out.push_back ({ buf, (r.outOfPhaseShare >= 0.5f ? 5.0f : 2.0f) + band.weight, b });
        }
    }
    std::sort (out.begin(), out.end(), [] (const Suggestion& a, const Suggestion& b) { return a.severity > b.severity; });
    if (out.size() > maxCount) out.resize (maxCount);
    return out;
}

} // namespace lupp
