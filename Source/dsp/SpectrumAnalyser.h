#pragma once

// Live analysis for A (mix) and B (playing reference): spectrum, stereo and phase
// per band, the long-term average of the mix, and the latest samples for the
// vectorscope. The audio thread only copies samples into lock-free FIFOs; the FFTs
// run on a background thread.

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
    static constexpr int kScopeSize = 1024;

    struct Snapshot
    {
        Profile liveA, liveB, averageA;
        bool hasLiveA = false, hasLiveB = false, hasAverageA = false;
        std::array<float, kScopeSize> scopeL[2] {}, scopeR[2] {};   // latest samples per side
        int64_t generation = 0;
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
    void setSampleRate (double newRate) { pendingRate.store (newRate); notify(); }
    void resetAverage()        { resetAverageRequested.store (true); }
    void resetLive (Side s)    { resetLiveRequested[(size_t) s].store (true); }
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
        BandSums smoothed;
        bool hasLive = false;
        std::array<float, kScopeSize> scopeL {}, scopeR {};
        int scopePos = 0;
    };

    void run() override
    {
        std::array<std::vector<float>, 2> scratch;
        for (auto& ch : scratch) ch.assign (4096, 0.0f);

        while (! threadShouldExit())
        {
            if (const double r = pendingRate.exchange (0.0); r > 0.0)
            {
                for (auto& s : sides) { s.core.prepare (r); s.smoothed = {}; s.hasLive = false; }
                average.reset();
                rate = r;
            }

            if (rate <= 0.0) { wait (50); continue; }

            if (resetAverageRequested.exchange (false))
                average.reset();

            bool anyData = false;
            for (int side = 0; side < 2; ++side)
            {
                auto& st = sides[(size_t) side];
                if (resetLiveRequested[(size_t) side].exchange (false))
                {
                    st.smoothed = {};
                    st.hasLive = false;
                    st.scopeL.fill (0.0f);
                    st.scopeR.fill (0.0f);
                }

                auto& f = fifos[(size_t) side];
                while (f.fifo.getNumReady() > 0)
                {
                    anyData = true;
                    int s1, n1, s2, n2;
                    f.fifo.prepareToRead (juce::jmin (f.fifo.getNumReady(), 4096), s1, n1, s2, n2);
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        if (n1 > 0) std::memcpy (scratch[(size_t) ch].data(), &f.data[(size_t) ch][(size_t) s1], sizeof (float) * (size_t) n1);
                        if (n2 > 0) std::memcpy (scratch[(size_t) ch].data() + n1, &f.data[(size_t) ch][(size_t) s2], sizeof (float) * (size_t) n2);
                    }
                    f.fifo.finishedRead (n1 + n2);

                    const int n = n1 + n2;
                    for (int i = 0; i < n; ++i)
                    {
                        st.scopeL[(size_t) st.scopePos] = scratch[0][(size_t) i];
                        st.scopeR[(size_t) st.scopePos] = scratch[1][(size_t) i];
                        st.scopePos = (st.scopePos + 1) % kScopeSize;
                    }
                    st.core.process (scratch[0].data(), scratch[1].data(), n,
                                     [&] (const BandSums& s, float mean) { onFrame (side, s, mean); });
                }
            }

            if (anyData || ++idlePublishes < 3)
            {
                if (anyData) idlePublishes = 0;
                publish();
            }
            wait (15);
        }
    }

    void onFrame (int side, const BandSums& s, float mean)
    {
        auto& st = sides[(size_t) side];
        const float hopSeconds = (float) st.core.getHopSize() / (float) rate;
        const float a = st.hasLive ? std::exp (-hopSeconds / liveTimeConstant.load()) : 0.0f;
        auto blend = [a] (Grid& d, const Grid& x) { for (size_t i = 0; i < d.size(); ++i) d[i] = a * d[i] + (1.0f - a) * x[i]; };
        blend (st.smoothed.pl, s.pl);
        blend (st.smoothed.pr, s.pr);
        blend (st.smoothed.cross, s.cross);
        blend (st.smoothed.mid, s.mid);
        blend (st.smoothed.side, s.side);
        auto blendD = [a] (double& d, double x) { d = a * d + (1.0 - a) * x; };
        blendD (st.smoothed.totPL, s.totPL);
        blendD (st.smoothed.totPR, s.totPR);
        blendD (st.smoothed.totCross, s.totCross);
        blendD (st.smoothed.totMid, s.totMid);
        blendD (st.smoothed.totSide, s.totSide);
        st.hasLive = true;

        if (side == A)
            average.add (s, mean);
    }

    void publish()
    {
        auto s = std::make_unique<Snapshot>();
        s->hasLiveA = sides[0].hasLive;
        s->hasLiveB = sides[1].hasLive;
        if (s->hasLiveA) s->liveA = makeProfile (sides[0].smoothed);
        if (s->hasLiveB) s->liveB = makeProfile (sides[1].smoothed);
        s->hasAverageA = ! average.isEmpty();
        if (s->hasAverageA) s->averageA = average.toProfile();
        for (int side = 0; side < 2; ++side)
        {
            // unroll the ring so the oldest sample comes first
            const auto& st = sides[(size_t) side];
            for (int i = 0; i < kScopeSize; ++i)
            {
                const int k = (st.scopePos + i) % kScopeSize;
                s->scopeL[side][(size_t) i] = st.scopeL[(size_t) k];
                s->scopeR[side][(size_t) i] = st.scopeR[(size_t) k];
            }
        }
        s->generation = ++generation;

        const juce::SpinLock::ScopedLockType sl (publishLock);
        published = *s;
    }

    std::array<SideFifo, 2> fifos;
    std::array<SideState, 2> sides;
    SpectrumAverage average;
    double rate = 0.0;
    int idlePublishes = 0;
    int64_t generation = 0;

    std::atomic<double> pendingRate { 0.0 };
    std::atomic<bool> resetAverageRequested { false };
    std::array<std::atomic<bool>, 2> resetLiveRequested {};
    std::atomic<float> liveTimeConstant { 0.3f };

    mutable juce::SpinLock publishLock;
    Snapshot published;
};

} // namespace lupp
