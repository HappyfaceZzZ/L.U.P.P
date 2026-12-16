#pragma once

// Isolates a frequency band: Solo keeps only the band, Mute removes it.
// Built from Linkwitz-Riley crossovers (24 dB/oct, or two in series for 48 dB/oct),
// with the low band all-pass aligned so Mute sums flat outside the band.
// Switching on/off is crossfaded so it never clicks.

#include <juce_dsp/juce_dsp.h>

namespace lupp
{

class BandIsolator
{
public:
    enum class Mode { Solo = 0, Mute = 1 };

    void prepare (double sampleRate, int maxBlockSize)
    {
        fs = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, maxBlockSize), 2 };
        for (auto* f : { &lo1, &lo2, &hi1, &hi2, &loAlign1, &loAlign2 })
            f->prepare (spec);
        for (auto* f : { &loAlign1, &loAlign2 })
            f->setType (juce::dsp::LinkwitzRileyFilterType::allpass);

        dry.setSize (2, juce::jmax (1, maxBlockSize), false, true, false);
        mixSmooth.reset (sampleRate, 0.02);
        mixSmooth.setCurrentAndTargetValue (enabled ? 1.0f : 0.0f);
        loSmooth.reset (sampleRate / 64.0, 0.05);
        hiSmooth.reset (sampleRate / 64.0, 0.05);
        loSmooth.setCurrentAndTargetValue (loHz);
        hiSmooth.setCurrentAndTargetValue (hiHz);
        applyCutoffs (loHz, hiHz);
        resetFilters();
    }

    void setParameters (bool shouldBeEnabled, Mode newMode, float lowHz, float highHz, bool steep48)
    {
        const float nyquistLimit = (float) fs * 0.45f;
        lowHz  = juce::jlimit (20.0f, juce::jmin (20000.0f, nyquistLimit), lowHz);
        highHz = juce::jlimit (20.0f, juce::jmin (20000.0f, nyquistLimit), highHz);
        if (highHz < lowHz) std::swap (lowHz, highHz);
        highHz = juce::jmin (juce::jmin (20000.0f, nyquistLimit), juce::jmax (highHz, lowHz * 1.12f));   // at least 1/6 octave

        if (shouldBeEnabled && ! enabled && mixSmooth.getCurrentValue() <= 0.0f)
        {
            // Starting from fully off: jump straight to the new band, clean filter state
            loSmooth.setCurrentAndTargetValue (lowHz);
            hiSmooth.setCurrentAndTargetValue (highHz);
            applyCutoffs (lowHz, highHz);
            resetFilters();
        }

        if (newMode != mode && mixSmooth.getCurrentValue() > 0.0f)
            modeSwitchPending = true;   // fade out, switch, fade in

        enabled = shouldBeEnabled;
        requestedMode = newMode;
        steep = steep48;
        loHz = lowHz; hiHz = highHz;
        loSmooth.setTargetValue (lowHz);
        hiSmooth.setTargetValue (highHz);
    }

    bool isActive() const { return enabled || mixSmooth.isSmoothing() || mixSmooth.getCurrentValue() > 0.0f; }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        if (! modeSwitchPending && mode != requestedMode && mixSmooth.getCurrentValue() <= 0.0f)
            mode = requestedMode;

        const float target = (enabled && ! modeSwitchPending) ? 1.0f : 0.0f;
        mixSmooth.setTargetValue (target);

        if (! mixSmooth.isSmoothing() && mixSmooth.getCurrentValue() <= 0.0f)
        {
            if (modeSwitchPending) { mode = requestedMode; modeSwitchPending = false; resetFilters(); }
            return;   // fully bypassed
        }

        if (dry.getNumSamples() < numSamples)
            return;   // host broke its promise about the block size; stay safe

        for (int ch = 0; ch < 2; ++ch)
            dry.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        int pos = 0;
        while (pos < numSamples)
        {
            const int n = juce::jmin (64, numSamples - pos);
            applyCutoffs (loSmooth.skip (1), hiSmooth.skip (1));   // coefficient update every 64 samples

            for (int ch = 0; ch < 2; ++ch)
            {
                auto* x = buffer.getWritePointer (ch, pos);
                for (int i = 0; i < n; ++i)
                    x[i] = processSample (ch, x[i]);
            }
            pos += n;
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* wet = buffer.getWritePointer (ch);
            const auto* d = dry.getReadPointer (ch);
            auto smooth = mixSmooth;   // same ramp for both channels
            for (int i = 0; i < numSamples; ++i)
            {
                const float w = smooth.getNextValue();
                wet[i] = d[i] + w * (wet[i] - d[i]);
            }
            if (ch == 1) mixSmooth = smooth;
        }

        if (modeSwitchPending && mixSmooth.getCurrentValue() <= 0.0f && ! mixSmooth.isSmoothing())
        {
            mode = requestedMode;
            modeSwitchPending = false;
            resetFilters();
        }
    }

private:
    float processSample (int ch, float x)
    {
        // Split at the low edge, then split the upper part at the high edge
        float low, rest, mid, high;
        lo1.processSample (ch, x, low, rest);
        hi1.processSample (ch, rest, mid, high);

        if (mode == Mode::Solo)
        {
            if (steep)
            {
                float l2, m2, h2, unused;
                lo2.processSample (ch, mid, l2, m2);
                hi2.processSample (ch, m2, h2, unused);
                juce::ignoreUnused (l2, unused);
                return h2;   // second LR stage: low-pass part of the second high split
            }
            return mid;
        }

        // Mute: low band (phase aligned with the high split) + high band
        float lowAligned = loAlign1.processSample (ch, low);
        if (steep)
        {
            float l2, unusedHigh, unusedLow, h2;
            lo2.processSample (ch, lowAligned, l2, unusedHigh);
            hi2.processSample (ch, high, unusedLow, h2);
            juce::ignoreUnused (unusedHigh, unusedLow);
            lowAligned = loAlign2.processSample (ch, l2);
            high = h2;
        }
        return lowAligned + high;
    }

    void applyCutoffs (float lowHz, float highHz)
    {
        lo1.setCutoffFrequency (lowHz);
        lo2.setCutoffFrequency (lowHz);
        hi1.setCutoffFrequency (highHz);
        hi2.setCutoffFrequency (highHz);
        loAlign1.setCutoffFrequency (highHz);
        loAlign2.setCutoffFrequency (highHz);
    }

    void resetFilters()
    {
        for (auto* f : { &lo1, &lo2, &hi1, &hi2, &loAlign1, &loAlign2 })
            f->reset();
    }

    double fs = 48000.0;
    bool enabled = false, steep = true, modeSwitchPending = false;
    Mode mode = Mode::Solo, requestedMode = Mode::Solo;
    float loHz = 200.0f, hiHz = 2000.0f;

    juce::dsp::LinkwitzRileyFilter<float> lo1, lo2, hi1, hi2, loAlign1, loAlign2;
    juce::SmoothedValue<float> mixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> loSmooth, hiSmooth;
    juce::AudioBuffer<float> dry;
};

} // namespace lupp
