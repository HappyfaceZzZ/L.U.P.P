#pragma once

// Live spectrum analysis for A (mix) and B (playing reference).
// The audio thread only copies samples into lock-free FIFOs; the FFTs run on a
// background thread, which also builds the long-term average of the mix.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "SpectrumCore.h"
#include <cstring>
#include <vector>

namespace lupp
{

class SpectrumAnalyser : private juce::Thread
{
public:
    enum Side { A = 0, B = 1 };
    using Grid = SpectrumCore::Grid;

    struct Snapshot
    {
        Grid liveA {}, liveB {}, averageA {};
        bool hasLiveA = false, hasLiveB = false, hasAverageA = false;
    };

    SpectrumAnalyser() : juce::Thread ("L.U.P.P spectrum")
    {
        for (auto& f : fifos) for (auto& ch : f.data) ch.assign ((size_t) kFifoSize, 0.0f);
        startThread (juce::Thread::Priority::low);
    }

    ~SpectrumAnalyser() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (2000);
    }

    // --- any thread ---------------------------------------------------------
    void setSampleRate (double newRate)
    {
        pendingRate.store (newRate);
        notify();
    }

    void resetAverage()        { resetAverageRequested.store (true); }
    void resetLive (Side s)    { resetLiveRequested[(size_t) s].store (true); }

    // Response time of the live curves in seconds
    void setLiveResponse (float seconds) { liveTimeConstant.store (juce::jmax (0.02f, seconds)); }

    // --- audio thread -------------------------------------------------------
    void push (Side side, const float* left, const float* right, int numSamples)
    {
        auto& f = fifos[(size_t) side];
        int s1, n1, s2, n2;
        f.fifo.prepareToWrite (numSamples, s1, n1, s2, n2);   // drops what does not fit
        // Plain memory only: AudioBuffer keeps an internal "is clear" flag that
        // both threads would touch, which is a data race.
        if (n1 > 0) { std::memcpy (&f.data[0][(size_t) s1], left, sizeof (float) * (size_t) n1);
                      std::memcpy (&f.data[1][(size_t) s1], right, sizeof (float) * (size_t) n1); }
        if (n2 > 0) { std::memcpy (&f.data[0][(size_t) s2], left + n1, sizeof (float) * (size_t) n2);
                      std::memcpy (&f.data[1][(size_t) s2], right + n1, sizeof (float) * (size_t) n2); }
        f.fifo.finishedWrite (n1 + n2);
    }

    // --- GUI thread ---------------------------------------------------------
    void getSnapshot (Snapshot& out) const
    {
        const juce::SpinLock::ScopedLockType sl (publishLock);
        out = published;
    }

private:
    static constexpr int kFifoSize = 1 << 17;

    struct SideFifo
    {
        juce::AbstractFifo fifo { kFifoSize };
        std::array<std::vector<float>, 2> data;
    };

    struct SideState
    {
        SpectrumCore core;
        std::array<float, SpectrumCore::kGridSize> smoothed {};
        bool hasLive = false;
    };

    void run() override
    {
        std::array<std::vector<float>, 2> scratch;
        for (auto& ch : scratch) ch.assign (4096, 0.0f);

        while (! threadShouldExit())
        {
            if (const double r = pendingRate.exchange (0.0); r > 0.0)
            {
                for (auto& s : sides) { s.core.prepare (r); s.smoothed.fill (0.0f); s.hasLive = false; }
                average.reset();
                rate = r;
            }

            if (rate <= 0.0) { wait (50); continue; }

            if (resetAverageRequested.exchange (false))
                average.reset();

            for (int side = 0; side < 2; ++side)
            {
                if (resetLiveRequested[(size_t) side].exchange (false))
                {
                    sides[(size_t) side].smoothed.fill (0.0f);
                    sides[(size_t) side].hasLive = false;
                }

                auto& f = fifos[(size_t) side];
                while (f.fifo.getNumReady() > 0)
                {
                    int s1, n1, s2, n2;
                    f.fifo.prepareToRead (juce::jmin (f.fifo.getNumReady(), 4096), s1, n1, s2, n2);
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        if (n1 > 0) std::memcpy (scratch[(size_t) ch].data(), &f.data[(size_t) ch][(size_t) s1], sizeof (float) * (size_t) n1);
                        if (n2 > 0) std::memcpy (scratch[(size_t) ch].data() + n1, &f.data[(size_t) ch][(size_t) s2], sizeof (float) * (size_t) n2);
                    }
                    f.fifo.finishedRead (n1 + n2);

                    auto& st = sides[(size_t) side];
                    st.core.process (scratch[0].data(), scratch[1].data(), n1 + n2,
                                     [&] (const Grid& p, float mean) { onFrame (side, p, mean); });
                }
            }

            publish();
            wait (15);
        }
    }

    void onFrame (int side, const Grid& p, float mean)
    {
        auto& st = sides[(size_t) side];
        // One-pole smoothing in the power domain; hop = fftSize/2 = 4096 samples
        const float hopSeconds = 4096.0f / (float) rate;
        const float a = std::exp (-hopSeconds / liveTimeConstant.load());
        for (size_t i = 0; i < p.size(); ++i)
            st.smoothed[i] = st.hasLive ? a * st.smoothed[i] + (1.0f - a) * p[i] : p[i];
        st.hasLive = true;

        if (side == A)
            average.add (p, mean);
    }

    void publish()
    {
        Snapshot s;
        for (size_t i = 0; i < s.liveA.size(); ++i)
        {
            s.liveA[i] = SpectrumCore::powerToDb (sides[0].smoothed[i]);
            s.liveB[i] = SpectrumCore::powerToDb (sides[1].smoothed[i]);
        }
        s.hasLiveA = sides[0].hasLive;
        s.hasLiveB = sides[1].hasLive;
        s.hasAverageA = ! average.isEmpty();
        if (s.hasAverageA) average.toDb (s.averageA);

        const juce::SpinLock::ScopedLockType sl (publishLock);
        published = s;
    }

    std::array<SideFifo, 2> fifos;
    std::array<SideState, 2> sides;
    SpectrumAverage average;
    double rate = 0.0;

    std::atomic<double> pendingRate { 0.0 };
    std::atomic<bool> resetAverageRequested { false };
    std::array<std::atomic<bool>, 2> resetLiveRequested {};
    std::atomic<float> liveTimeConstant { 0.3f };

    mutable juce::SpinLock publishLock;
    Snapshot published;
};

} // namespace lupp
