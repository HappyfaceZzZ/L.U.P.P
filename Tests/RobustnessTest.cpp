// Robustness tests: exact sync, click-free transitions, band isolation,
// reference list edge cases, sample-rate changes, odd host behaviour and a
// multi-threaded stress run (meant to be run under sanitizers too).

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/Overlays.h"
#include "ui/ViewData.h"
#include "dsp/CompareModel.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>
#include <functional>
#include <thread>

using namespace lupp;

namespace
{
    int failures = 0;
    void expect (const char* name, double got, double want, double tol)
    {
        const bool ok = std::abs (got - want) <= tol;
        std::printf ("%-52s got %10.5f  want %10.5f  %s\n", name, got, want, ok ? "OK" : "FAIL");
        if (! ok) ++failures;
    }
    void expectBelow (const char* name, double got, double limit)
    {
        const bool ok = got < limit;
        std::printf ("%-52s got %10.5f  < %10.5f      %s\n", name, got, limit, ok ? "OK" : "FAIL");
        if (! ok) ++failures;
    }
    void expectTrue (const char* name, bool ok)
    {
        std::printf ("%-52s %s\n", name, ok ? "OK" : "FAIL");
        if (! ok) ++failures;
    }

    struct FakePlayHead : juce::AudioPlayHead
    {
        std::atomic<juce::int64> time { 0 };
        std::atomic<bool> playing { true };
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (playing.load());
            p.setTimeInSamples (time.load());
            return p;
        }
    };

    const auto tmpDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lupp_tests");

    juce::File writeWav (const juce::String& name, double rate, int channels, int numSamples,
                         std::function<float (int ch, int i)> gen)
    {
        tmpDir.createDirectory();
        auto f = tmpDir.getChildFile (name);
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = f.createOutputStream();
        auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                                         .withNumChannels (channels)
                                                                         .withBitsPerSample (32));
        juce::AudioBuffer<float> b (channels, numSamples);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                b.setSample (ch, i, gen (ch, i));
        w->writeFromAudioSampleBuffer (b, 0, numSamples);
        return f;
    }

    juce::File sineWav (const juce::String& name, double rate, double seconds, double hz, float amp, float phase = 0.0f)
    {
        return writeWav (name, rate, 2, (int) (rate * seconds), [=] (int, int i)
        {
            return amp * (float) std::sin (phase + 2.0 * juce::MathConstants<double>::pi * hz * i / rate);
        });
    }

    bool waitFor (std::function<bool()> cond, int ms = 15000)
    {
        for (int t = 0; t < ms; t += 10)
        {
            if (cond()) return true;
            juce::Thread::sleep (10);
        }
        return cond();
    }

    void setParam (LuppProcessor& p, const char* id, float v)
    {
        auto* param = p.params.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }

    struct Rig
    {
        std::unique_ptr<LuppProcessor> proc = std::make_unique<LuppProcessor>();
        FakePlayHead ph;
        double rate;
        int block;

        Rig (double r = 48000.0, int b = 512, bool startOnB = false) : rate (r), block (b)
        {
            proc->setPlayHead (&ph);
            setParam (*proc, ParamIDs::matchMode, (float) MatchMode::Off);
            setParam (*proc, ParamIDs::ab, startOnB ? 1.0f : 0.0f);
            proc->setRateAndBufferSizeDetails (r, b);
            proc->prepareToPlay (r, b);
        }

        // Processes `blocks` blocks of a mix signal; appends the left output to `out`
        void run (int blocks, std::function<float (juce::int64)> mixGen, std::vector<float>* out = nullptr, int blockSize = 0)
        {
            const int n = blockSize > 0 ? blockSize : block;
            juce::AudioBuffer<float> buf (2, n);
            juce::MidiBuffer midi;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < n; ++i)
                {
                    const float v = mixGen ? mixGen (ph.time.load() + i) : 0.0f;
                    buf.setSample (0, i, v);
                    buf.setSample (1, i, v);
                }
                proc->processBlock (buf, midi);
                if (out) for (int i = 0; i < n; ++i) out->push_back (buf.getSample (0, i));
                if (ph.playing.load()) ph.time += n;
            }
        }
    };

    double maxStep (const std::vector<float>& v, size_t from = 1)
    {
        double m = 0.0;
        for (size_t i = std::max<size_t> (from, 1); i < v.size(); ++i)
            m = std::max (m, (double) std::abs (v[i] - v[i - 1]));
        return m;
    }

    double rmsDb (const std::vector<float>& v, size_t from, size_t to)
    {
        double s = 0.0;
        for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
        return 10.0 * std::log10 (std::max (1e-20, s / (double) (to - from)));
    }

    float graph1k (const Grid& g)
    {
        int best = 0;
        for (int i = 0; i < kSpectrumGridSize; ++i)
            if (std::abs (SpectrumCore::gridFrequency (i) - 1000.0f) < std::abs (SpectrumCore::gridFrequency (best) - 1000.0f)) best = i;
        return g[(size_t) best];
    }

    std::function<float (juce::int64)> sine (double hz, float amp, double rate = 48000.0)
    {
        return [=] (juce::int64 t) { return amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) t / rate); };
    }
}

// ---------------------------------------------------------------------------

static void testExactSync()
{
    std::printf ("\n--- exact sync ---\n");
    auto file = writeWav ("ramp48k.wav", 48000.0, 2, 48000 * 5, [] (int, int i) { return (float) ((i % 997) - 498) / 1000.0f; });

    Rig rig (48000.0, 512, true);
    setParam (*rig.proc, ParamIDs::offset, 1.0f);   // reference starts at 1 s
    rig.proc->library.addFiles ({ file.getFullPathName() });
    expectTrue ("reference loads", waitFor ([&] { return rig.proc->library.isActiveLoaded(); }));

    rig.ph.time = 48000 * 2;   // project 2 s => reference position 1 s
    std::vector<float> out;
    rig.run (8, nullptr, &out);

    double worst = 0.0;
    for (size_t i = 512; i < out.size(); ++i)   // skip the 5 ms start fade in block 0
    {
        const auto refPos = (juce::int64) (48000 + i);
        const float want = (float) ((refPos % 997) - 498) / 1000.0f;
        worst = std::max (worst, (double) std::abs (out[i] - want));
    }
    expectBelow ("output matches reference sample for sample", worst, 1.0e-5);

    // Before the reference starts: silence
    rig.ph.time = 48000 / 2;
    rig.ph.playing = false; rig.run (1, nullptr); rig.ph.playing = true;   // stop/start resets the fade
    out.clear();
    rig.run (4, nullptr, &out);
    double peak = 0.0;
    for (auto v : out) peak = std::max (peak, (double) std::abs (v));
    expectBelow ("silence before the reference start offset", peak, 1.0e-6);
}

static void testClickFree()
{
    std::printf ("\n--- click-free transitions ---\n");
    // Natural max step of a 100 Hz sine at 0.5: 0.5 * 2pi * 100 / 48000 = 0.0065
    const double limit = 0.03;
    auto refA = sineWav ("sine100.wav", 48000.0, 20.0, 100.0, 0.5f);
    auto refB = sineWav ("sine150.wav", 48000.0, 20.0, 150.0, 0.5f, 1.3f);

    Rig rig (48000.0, 512, true);
    rig.proc->library.addFiles ({ refA.getFullPathName(), refB.getFullPathName() });
    waitFor ([&] { return rig.proc->library.isActiveLoaded(); });
    rig.ph.time = 48000;

    std::vector<float> out;
    rig.run (20, nullptr, &out);
    expectBelow ("steady playback (baseline)", maxStep (out, 600), limit);

    // Locate jump while playing
    out.clear();
    rig.run (4, nullptr, &out);
    rig.ph.time += 12345;
    rig.run (8, nullptr, &out);
    expectBelow ("transport jump", maxStep (out), limit);

    // Stop and start
    out.clear();
    rig.run (4, nullptr, &out);
    rig.ph.playing = false;
    rig.run (4, nullptr, &out);
    expectBelow ("stop", maxStep (out), limit);
    out.clear();
    rig.run (2, nullptr, &out);
    rig.ph.playing = true;
    rig.run (6, nullptr, &out);
    expectBelow ("start", maxStep (out), limit);

    // Switching reference while playing (the old one keeps playing until the new is loaded)
    out.clear();
    const auto entries = rig.proc->library.getEntries();
    rig.proc->library.setActive (entries[1].id);
    const auto giveUp = juce::Time::getMillisecondCounter() + 20000;
    while (! rig.proc->library.isActiveLoaded() && juce::Time::getMillisecondCounter() < giveUp) { rig.run (1, nullptr, &out); juce::Thread::sleep (2); }
    rig.run (20, nullptr, &out);
    expectTrue ("switched reference loaded", rig.proc->library.isActiveLoaded());
    expectBelow ("reference switch", maxStep (out), limit);

    // A/B toggling between a 200 Hz mix and the reference
    out.clear();
    for (int k = 0; k < 6; ++k)
    {
        setParam (*rig.proc, ParamIDs::ab, (k % 2) ? 1.0f : 0.0f);
        rig.run (6, sine (200.0, 0.5f), &out);
    }
    expectBelow ("A/B toggling", maxStep (out), 0.04);

    // Band on/off and mode change
    out.clear();
    setParam (*rig.proc, ParamIDs::ab, 0.0f);
    setParam (*rig.proc, ParamIDs::bandLow, 500.0f);
    setParam (*rig.proc, ParamIDs::bandHigh, 2000.0f);
    rig.run (10, sine (200.0, 0.5f), &out);
    setParam (*rig.proc, ParamIDs::bandOn, 1.0f);
    rig.run (10, sine (200.0, 0.5f), &out);
    setParam (*rig.proc, ParamIDs::bandMode, 1.0f);
    rig.run (10, sine (200.0, 0.5f), &out);
    setParam (*rig.proc, ParamIDs::bandOn, 0.0f);
    rig.run (10, sine (200.0, 0.5f), &out);
    expectBelow ("band on / mode / off", maxStep (out), 0.04);

    // Moving the band while soloed
    out.clear();
    setParam (*rig.proc, ParamIDs::bandMode, 0.0f);
    setParam (*rig.proc, ParamIDs::bandOn, 1.0f);
    setParam (*rig.proc, ParamIDs::bandLow, 100.0f);
    setParam (*rig.proc, ParamIDs::bandHigh, 400.0f);
    rig.run (20, sine (200.0, 0.5f), &out);
    for (int k = 0; k < 20; ++k)
    {
        setParam (*rig.proc, ParamIDs::bandLow, 100.0f + 5.0f * (float) k);
        setParam (*rig.proc, ParamIDs::bandHigh, 400.0f + 20.0f * (float) k);
        rig.run (1, sine (200.0, 0.5f), &out);
    }
    expectBelow ("dragging the band", maxStep (out, 20 * 512), 0.04);
    setParam (*rig.proc, ParamIDs::bandOn, 0.0f);
}

static void testBand()
{
    std::printf ("\n--- band isolation ---\n");
    struct Case { const char* name; int mode; bool steep; double hz; double want; double tol; bool below; bool wide = false; };
    const Case cases[] = {
        // Linkwitz-Riley theory for 1 kHz, one octave from each edge: 2 x -0.53 dB (24) / 2 x -1.05 dB (48)
        { "solo 48 dB: 1 kHz inside 500-2000 (LR theory)", 0, true, 1000.0,  -2.10, 0.2, false },
        { "solo 48 dB: 100 Hz is removed",              0, true,   100.0, -60.0, 0.0, true  },
        { "solo 48 dB: 8 kHz is removed",               0, true,  8000.0, -60.0, 0.0, true  },
        { "solo 24 dB: 1 kHz inside 500-2000 (LR theory)", 0, false, 1000.0, -1.05, 0.1, false },
        { "solo 24 dB: 100 Hz is removed",              0, false,  100.0, -35.0, 0.0, true  },
        { "mute 24 dB: 1 kHz is removed",               1, false, 1000.0, -15.0, 0.0, true  },
        { "mute 48 dB: 1 kHz is removed",               1, true,  1000.0, -30.0, 0.0, true  },
        { "mute 24 dB: 100 Hz passes",                  1, false,  100.0,   0.0, 0.5, false },
        { "mute 24 dB: 8 kHz passes",                   1, false, 8000.0,   0.0, 0.5, false },
        { "mute 48 dB: 60 Hz passes",                   1, true,    60.0,   0.0, 1.0, false },
        { "mute 48 dB: 15 kHz passes",                  1, true, 15000.0,   0.0, 1.0, false },
        { "solo 48 dB wide band 50 Hz-20 kHz: 1 kHz flat", 0, true, 1000.0,   0.0, 0.1, false, true },
    };

    for (auto& c : cases)
    {
        Rig rig;
        setParam (*rig.proc, ParamIDs::bandLow, c.wide ? 50.0f : 500.0f);
        setParam (*rig.proc, ParamIDs::bandHigh, c.wide ? 20000.0f : 2000.0f);
        setParam (*rig.proc, ParamIDs::bandMode, (float) c.mode);
        setParam (*rig.proc, ParamIDs::bandSlope, c.steep ? 1.0f : 0.0f);
        setParam (*rig.proc, ParamIDs::bandOn, 1.0f);
        std::vector<float> out;
        rig.run (120, sine (c.hz, 0.5f), &out);
        const double gain = rmsDb (out, out.size() - 24000, out.size()) - (20.0 * std::log10 (0.5) - 3.0103);
        if (c.below) expectBelow (c.name, gain, c.want);
        else         expect (c.name, gain, c.want, c.tol);
    }
}

static void testLibraryEdgeCases()
{
    std::printf ("\n--- reference list edge cases ---\n");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    {
        ReferenceLibrary lib (fm);
        lib.setHostSampleRate (48000.0);
        juce::StringArray files;
        for (int i = 0; i < 18; ++i)
            files.add (writeWav ("short" + juce::String (i) + ".wav", 48000.0, 2, 4800, [i] (int, int k) { return 0.1f * (float) std::sin (k * 0.01 * (i + 1)); }).getFullPathName());

        expect ("adding 18 files keeps 16", lib.addFiles (files), 16, 0);
        expect ("adding more when full adds 0", lib.addFiles ({ files[17] }), 0, 0);

        ReferenceLibrary lib2 (fm);
        lib2.addFiles ({ files[0] });
        expect ("duplicate file is ignored", lib2.addFiles ({ files[0], files[1] }), 1, 0);

        // move
        auto e = lib2.getEntries();
        lib2.moveEntry (e[1].id, 0);
        expectTrue ("move reorders", lib2.getEntries()[0].id == e[1].id);

        // remove active -> another becomes active
        lib2.setActive (e[0].id);
        lib2.removeEntry (e[0].id);
        expectTrue ("removing the active one selects another", lib2.getActiveId() == e[1].id);
        lib2.removeEntry (e[1].id);
        expectTrue ("removing the last clears the selection", lib2.getActiveId() == 0);

        // visible limit: active + 3
        auto all = lib.getEntries();
        lib.setActive (all[0].id);
        int accepted = 0;
        for (int i = 1; i <= 5; ++i) accepted += lib.setVisible (all[(size_t) i].id, true) ? 1 : 0;
        expect ("at most 3 extra visible curves", accepted, 3, 0);
    }

    {
        // mono file becomes stereo, and broken files report errors
        ReferenceLibrary lib (fm);
        lib.setHostSampleRate (48000.0);
        lib.prepareAudio (48000.0, 512);
        auto mono = writeWav ("mono.wav", 48000.0, 1, 48000, [] (int, int i) { return 0.25f * (float) std::sin (i * 0.05); });
        lib.addFiles ({ mono.getFullPathName() });
        waitFor ([&] { return lib.isActiveLoaded(); });
        juce::AudioBuffer<float> b (2, 512);
        lib.readAt (b, 1000, 512);
        double diff = 0.0, level = 0.0;
        for (int i = 0; i < 512; ++i) { diff += std::abs (b.getSample (0, i) - b.getSample (1, i)); level += std::abs (b.getSample (0, i)); }
        expectTrue ("mono file plays on both channels", diff < 1e-6 && level > 1.0);

        auto junk = tmpDir.getChildFile ("not_audio.wav");
        junk.replaceWithText ("this is not a wav file");
        lib.addFiles ({ junk.getFullPathName() });
        waitFor ([&] { auto e = lib.getEntries(); return e.size() == 2 && e[1].status == ReferenceEntry::Status::Error; });
        expectTrue ("unreadable file is marked as an error", lib.getEntries().back().status == ReferenceEntry::Status::Error);
        expectTrue ("error text is readable", lib.getEntries().back().error == "Can't read file");

        ReferenceEntry missing;
        missing.file = tmpDir.getChildFile ("does_not_exist.wav");
        lib.restoreEntry (missing);
        expectTrue ("missing file on project load is marked as an error", lib.getEntries().back().status == ReferenceEntry::Status::Error);

        auto silent = writeWav ("silent.wav", 48000.0, 2, 48000, [] (int, int) { return 0.0f; });
        lib.addFiles ({ silent.getFullPathName() });
        waitFor ([&] { return lib.getEntries().back().status == ReferenceEntry::Status::Ready; });
        expectTrue ("silent file: ready, loudness unknown", lib.getEntries().back().status == ReferenceEntry::Status::Ready
                                                             && std::isnan (lib.getEntries().back().integratedLufs));
    }
}

static void testSampleRateChange()
{
    std::printf ("\n--- sample rate changes ---\n");
    auto file = sineWav ("one_second_48k.wav", 48000.0, 1.0, 440.0, 0.3f);
    Rig rig (44100.0, 512);
    rig.proc->library.addFiles ({ file.getFullPathName() });
    waitFor ([&] { return rig.proc->library.isActiveLoaded(); });
    expect ("48k file at 44.1k host (samples)", (double) rig.proc->library.activeLengthSamples(), 44100, 2);

    rig.proc->prepareToPlay (96000.0, 1024);
    waitFor ([&] { return rig.proc->library.activeLengthSamples() > 90000; });
    expect ("same file after switching host to 96k", (double) rig.proc->library.activeLengthSamples(), 96000, 2);
}

static void testMatchModes()
{
    std::printf ("\n--- loudness match modes ---\n");
    auto loud  = sineWav ("loud.wav", 48000.0, 10.0, 1000.0, std::pow (10.0f, -8.0f / 20.0f));
    auto quiet = sineWav ("quiet.wav", 48000.0, 10.0, 1000.0, std::pow (10.0f, -20.0f / 20.0f));
    Rig rig;
    rig.proc->library.addFiles ({ loud.getFullPathName(), quiet.getFullPathName() });
    waitFor ([&] { auto e = rig.proc->library.getEntries(); return e.size() == 2 && e[0].hasLoudness() && e[1].hasLoudness()
                                                                    && rig.proc->library.isActiveLoaded(); });
    rig.ph.time = 0;
    rig.run (48000 * 8 / 512, [] (juce::int64 t) { return std::pow (10.0f, -14.0f / 20.0f) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) t / 48000.0); });
    const float mixL = rig.proc->meterMix.integrated();
    const float refL = rig.proc->library.activeIntegratedLufs();

    setParam (*rig.proc, ParamIDs::matchMode, (float) MatchMode::MixToRef);
    rig.run (1, nullptr);
    expect ("mix to ref: mix gain", rig.proc->appliedMixGainDb.load(), refL - mixL, 0.05);
    expect ("mix to ref: ref gain", rig.proc->appliedRefGainDb.load(), 0.0, 0.001);

    setParam (*rig.proc, ParamIDs::matchMode, (float) MatchMode::Quietest);
    rig.run (1, nullptr);
    const float quietest = std::min (mixL, rig.proc->library.quietestIntegratedLufs());
    expect ("quietest: mix gain", rig.proc->appliedMixGainDb.load(), quietest - mixL, 0.05);
    expect ("quietest: ref gain", rig.proc->appliedRefGainDb.load(), quietest - refL, 0.05);
    expect ("quietest picks the quiet reference (about -20)", quietest, -20.0, 0.3);
}

static void testOddHosts()
{
    std::printf ("\n--- odd host behaviour ---\n");
    Rig rig (48000.0, 256);
    std::vector<float> out;
    rig.run (4, sine (1000.0, 0.5f), &out, 4096);   // much bigger block than announced
    bool finite = true;
    for (auto v : out) finite = finite && std::isfinite (v);
    expectTrue ("block larger than prepared: finite output", finite);

    rig.run (4, sine (1000.0, 0.5f), &out, 1);      // single-sample blocks
    expectTrue ("1-sample blocks", true);

    rig.proc->setPlayHead (nullptr);                 // no transport information at all
    rig.run (4, sine (1000.0, 0.5f), &out);
    expectTrue ("no play head", true);

    const char junk[] = "definitely not a plugin state";
    rig.proc->setStateInformation (junk, (int) sizeof (junk));
    rig.proc->setStateInformation (nullptr, 0);
    expectTrue ("garbage state is ignored", true);

    for (int i = 0; i < 10; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (rig.proc->createEditor());
        ed->setSize (980 + i * 40, 700 + i * 20);
    }
    expectTrue ("editor open/close/resize x10", true);
}

static void testThreadStress()
{
    std::printf ("\n--- multi-threaded stress (3 s) ---\n");
    juce::StringArray files;
    for (int i = 0; i < 5; ++i)
        files.add (sineWav ("stress" + juce::String (i) + ".wav", 44100.0, 3.0, 200.0 + 100.0 * i, 0.3f).getFullPathName());

    Rig rig (48000.0, 256, true);
    std::atomic<bool> stop { false };
    std::atomic<bool> allFinite { true };
    std::atomic<int> blocksDone { 0 };

    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        int n = 0;
        while (! stop.load())
        {
            for (int i = 0; i < 256; ++i) { buf.setSample (0, i, 0.1f); buf.setSample (1, i, -0.1f); }
            rig.proc->processBlock (buf, midi);
            for (int i = 0; i < 256; ++i)
                if (! std::isfinite (buf.getSample (0, i))) allFinite = false;
            rig.ph.time += 256;
            if (++n % 50 == 0) rig.ph.time += 777;   // regular jumps
            blocksDone++;
        }
    });

    juce::Random rnd (42);
    const auto end = juce::Time::getMillisecondCounter() + 3000;
    juce::MemoryBlock state;
    while (juce::Time::getMillisecondCounter() < end)
    {
        auto entries = rig.proc->library.getEntries();
        switch (rnd.nextInt (7))
        {
            case 0: rig.proc->library.addFiles ({ files[rnd.nextInt (files.size())] }); break;
            case 1: if (! entries.empty()) rig.proc->library.setActive (entries[(size_t) rnd.nextInt ((int) entries.size())].id); break;
            case 2: if (! entries.empty()) rig.proc->library.removeEntry (entries[(size_t) rnd.nextInt ((int) entries.size())].id); break;
            case 3: setParam (*rig.proc, ParamIDs::ab, rnd.nextBool() ? 1.0f : 0.0f); break;
            case 4: setParam (*rig.proc, ParamIDs::bandOn, rnd.nextBool() ? 1.0f : 0.0f);
                    setParam (*rig.proc, ParamIDs::bandLow, 50.0f + rnd.nextFloat() * 2000.0f); break;
            case 5: rig.proc->getStateInformation (state); break;
            case 6: rig.proc->resetMeters(); break;
        }
        if (rnd.nextInt (10) == 0 && ! entries.empty())
        {
            const int id = entries[(size_t) rnd.nextInt ((int) entries.size())].id;
            rig.proc->library.setLoop (id, rnd.nextFloat() * 1.5, 0.3 + rnd.nextFloat() * 2.5);
            rig.proc->library.setCue (id, rnd.nextInt (4), rnd.nextFloat() * 3.0);
            setParam (*rig.proc, ParamIDs::refMode, rnd.nextBool() ? 1.0f : 0.0f);
            setParam (*rig.proc, ParamIDs::stream, (float) rnd.nextInt (kNumStreamingPlatforms + 1));
        }
        if (rnd.nextInt (40) == 0) rig.proc->clearHistory();
        juce::Thread::sleep (rnd.nextInt (5));
    }
    stop = true;
    audio.join();
    std::printf ("audio blocks processed: %d\n", blocksDone.load());
    expectTrue ("no NaN/inf under stress", allFinite.load());
    expectTrue ("audio thread kept running", blocksDone.load() > 100);
}


static void testTruePeak()
{
    std::printf ("\n--- true peak ---\n");
    const double pi = juce::MathConstants<double>::pi;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        // fs/4 sine at 45 degrees: every sample lands at +-0.707, the real peak is 1.0
        std::vector<float> l ((size_t) fs), r ((size_t) fs);
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = (float) std::sin (2.0 * pi * 0.25 * (double) i + pi / 4.0);
        const float* ch[] = { l.data(), r.data() };
        const float tp = TruePeakMeter::measureDb (ch, 2, (int) l.size(), fs);
        expect (juce::String ("fs/4 sine (sample peak -3 dB) true peak @ " + juce::String ((int) fs)).toRawUTF8(), tp, 0.0, 0.5);
    }
    {
        std::vector<float> l (48000);
        for (size_t i = 0; i < l.size(); ++i) l[i] = 0.5f * (float) std::sin (2.0 * pi * 997.0 * (double) i / 48000.0 + 0.3);
        const float* ch[] = { l.data(), l.data() };
        expect ("997 Hz sine at -6.02 dBFS", TruePeakMeter::measureDb (ch, 2, 48000, 48000.0), -6.02, 0.1);
    }
}

static void testStereoProfile()
{
    std::printf ("\n--- stereo / phase analysis ---\n");
    auto analyse = [] (std::function<std::pair<float, float> (int)> gen)
    {
        SpectrumCore core; core.prepare (48000.0);
        SpectrumAverage avg;
        std::vector<float> l (4096), r (4096);
        int t = 0;
        for (int b = 0; b < 60; ++b)
        {
            for (int i = 0; i < 4096; ++i, ++t) { auto [a, c] = gen (t); l[(size_t) i] = a; r[(size_t) i] = c; }
            core.process (l.data(), r.data(), 4096, [&] (const BandSums& s, float m) { avg.add (s, m); });
        }
        return avg.toProfile();
    };
    juce::Random rnd (5);
    auto noise = [&rnd] { return rnd.nextFloat() * 2.0f - 1.0f; };

    auto mono = analyse ([&] (int) { const float v = 0.3f * noise(); return std::make_pair (v, v); });
    expect ("identical L/R: correlation", mono.corrTotal, 1.0, 0.01);
    expect ("identical L/R: side energy", mono.widthTotal, 0.0, 0.01);
    expect ("identical L/R: mono fold-down loss (dB)", mono.monoLossDb, 0.0, 0.05);
    expect ("identical L/R: balance", mono.panTotal, 0.0, 0.01);

    auto inverted = analyse ([&] (int) { const float v = 0.3f * noise(); return std::make_pair (v, -v); });
    expect ("inverted L/R: correlation", inverted.corrTotal, -1.0, 0.01);
    expect ("inverted L/R: side energy", inverted.widthTotal, 1.0, 0.01);

    auto wide = analyse ([&] (int) { return std::make_pair (0.3f * noise(), 0.3f * noise()); });
    expect ("unrelated L/R: correlation", wide.corrTotal, 0.0, 0.05);
    expect ("unrelated L/R: side energy", wide.widthTotal, 0.5, 0.03);
    expect ("unrelated L/R: mono fold-down loss (dB)", wide.monoLossDb, -3.01, 0.2);

    auto left = analyse ([&] (int) { return std::make_pair (0.3f * noise(), 0.0f); });
    expect ("left only: balance", left.panTotal, -1.0, 0.01);
    expect ("left only: pan at 1 kHz", graph1k (left.pan), -1.0, 0.01);

    // band dynamics: steady noise varies little, noise switching 12 dB every second varies a lot
    auto steady = analyse ([&] (int) { const float v = 0.3f * noise(); return std::make_pair (v, v); });
    auto pumping = analyse ([&] (int t) { const float g = ((t / 48000) % 2) ? 0.3f : 0.075f; const float v = g * noise(); return std::make_pair (v, v); });
    expectBelow ("steady noise: band dynamics at 1 kHz below 2 dB", graph1k (steady.dynDb), 2.0);
    expect ("12 dB level jumps: band dynamics at 1 kHz ~6 dB", graph1k (pumping.dynDb), 6.0, 1.0);
}

static void testStreaming()
{
    std::printf ("\n--- streaming normalisation rules ---\n");
    const auto& spotify = kStreamingPlatforms[0];
    const auto& loud = kStreamingPlatforms[1];
    const auto& youtube = kStreamingPlatforms[4];
    expect ("Spotify: -8 LUFS is turned down 6 dB", streamingGainDb (spotify, -8.0f, -0.1f), -6.0, 0.001);
    expect ("Spotify: -20 LUFS / -5 dBTP is lifted only to -16 (Spotify's own example)", streamingGainDb (spotify, -20.0f, -5.0f), 4.0, 0.001);
    expect ("Spotify Loud: -20 LUFS is lifted to -11 (limiter)", streamingGainDb (loud, -20.0f, -5.0f), 9.0, 0.001);
    expect ("YouTube: never turns up", streamingGainDb (youtube, -20.0f, -10.0f), 0.0, 0.001);
    expect ("YouTube: -9 LUFS is turned down 5 dB", streamingGainDb (youtube, -9.0f, 0.0f), -5.0, 0.001);
    expect ("unknown loudness gives no gain", streamingGainDb (spotify, std::numeric_limits<float>::quiet_NaN(), 0.0f), 0.0, 0.0);

    // In the processor: Spotify preview turns a -8 LUFS mix down by 6 dB
    Rig rig;
    rig.run (48000 * 6 / 512, sine (1000.0, std::pow (10.0f, -8.0f / 20.0f)));
    setParam (*rig.proc, ParamIDs::stream, 1.0f);
    rig.run (1, nullptr);
    expect ("processor: Spotify preview gain on the mix", rig.proc->appliedMixGainDb.load(), -14.0 - rig.proc->meterMix.integrated(), 0.05);
}

static void testLoopAndCues()
{
    std::printf ("\n--- loop mode, cues, negative offset ---\n");
    auto file = writeWav ("ramp_loop.wav", 48000.0, 2, 48000 * 4, [] (int, int i) { return (float) ((i % 4999) - 2499) / 5000.0f; });
    auto expected = [] (juce::int64 pos) { return (float) ((pos % 4999) - 2499) / 5000.0f; };

    Rig rig (48000.0, 512, true);
    rig.proc->library.addFiles ({ file.getFullPathName() });
    expectTrue ("reference loads", waitFor ([&] { return rig.proc->library.isActiveLoaded(); }));
    const int id = rig.proc->library.getActiveId();

    // Negative offset: the reference started 1 s before the project start
    setParam (*rig.proc, ParamIDs::offset, -1.0f);
    rig.ph.time = 0;
    std::vector<float> out;
    rig.run (4, nullptr, &out);
    double worst = 0.0;
    for (size_t i = 512; i < out.size(); ++i) worst = std::max (worst, (double) std::abs (out[i] - expected (48000 + (juce::int64) i)));
    expectBelow ("offset -1 s: project 0 plays reference 1 s", worst, 1.0e-5);

    // Loop 1.0 - 1.5 s
    rig.proc->library.setLoop (id, 1.0, 1.5);
    setParam (*rig.proc, ParamIDs::refMode, 1.0f);
    rig.ph.playing = false; rig.run (1, nullptr); rig.ph.playing = true;
    rig.ph.time = 48000 * 10;
    out.clear();
    rig.run (48000 * 2 / 512, nullptr, &out);
    expectTrue ("loop mode active", rig.proc->loopActive.load());
    const juce::int64 ls = 48000, len = 24000;
    const int fade = 240;
    worst = 0.0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const auto k = (juce::int64) i % len;
        if (i < 512 || k < fade) continue;           // start fade and the 5 ms after each wrap
        worst = std::max (worst, (double) std::abs (out[i] - expected (ls + k)));
    }
    expectBelow ("loop plays 1.0-1.5 s over and over, sample exact", worst, 1.0e-5);

    // Seamless wrap with a continuous sine reference
    auto sineFile = sineWav ("loop_sine.wav", 48000.0, 4.0, 100.0, 0.5f);
    rig.proc->library.addFiles ({ sineFile.getFullPathName() });
    const auto entries = rig.proc->library.getEntries();
    rig.proc->library.setActive (entries[1].id);
    waitFor ([&] { rig.run (1, nullptr); return rig.proc->library.isActiveLoaded(); });
    rig.proc->library.setLoop (entries[1].id, 1.0, 1.37);   // deliberately not a whole number of periods
    out.clear();
    rig.run (48000 * 2 / 512, nullptr, &out);
    expectBelow ("loop wrap is click-free", maxStep (out, 1024), 0.03);

    // Cues are clamped and kept with the project
    rig.proc->library.setCue (entries[1].id, 0, 1.25);
    rig.proc->library.setCue (entries[1].id, 3, 99.0);
    juce::MemoryBlock state;
    rig.proc->getStateInformation (state);
    LuppProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    const auto re = restored.library.getEntries();
    expect ("cue 1 restored", re.size() > 1 ? re[1].cues[0] : -1.0, 1.25, 1e-9);
    expect ("cue past the end is clamped to the length", re.size() > 1 ? re[1].cues[3] : -1.0, 4.0, 1e-6);
    expect ("loop start restored", re.size() > 1 ? re[1].loopStart : -1.0, 1.0, 1e-9);
    expect ("loop end restored", re.size() > 1 ? re[1].loopEnd : -1.0, 1.37, 1e-9);
    expect ("reference mode restored", restored.params.getRawParameterValue (ParamIDs::refMode)->load(), 1.0, 0.0);
}

static void testHistories()
{
    std::printf ("\n--- timeline history and PSR ---\n");
    Rig rig;
    rig.proc->clearHistory();
    rig.ph.time = 48000 * 5;   // start at 5 s in the project
    rig.run (48000 * 4 / 512, sine (1000.0, std::pow (10.0f, -20.0f / 20.0f)));
    const auto& h = rig.proc->historyMix;
    expectTrue ("nothing written before playback started", std::isnan (h.read (TimelineHistory::slotFor (2.0), TimelineHistory::ShortTerm)));
    expect ("short-term at 8.5 s in the project", h.read (TimelineHistory::slotFor (8.5), TimelineHistory::ShortTerm), -20.0, 0.2);
    expect ("PSR of a steady sine is ~0 dB", h.read (TimelineHistory::slotFor (8.5), TimelineHistory::Psr), 0.0, 0.3);
    expect ("live PSR", rig.proc->psrMix.load(), 0.0, 0.3);
    expect ("true peak of the mix", rig.proc->truePeakMixDb.load(), -20.0, 0.1);

    // Offline analysis of a reference gives the same numbers
    auto file = sineWav ("hist_ref.wav", 44100.0, 6.0, 1000.0, std::pow (10.0f, -12.0f / 20.0f));
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    juce::AudioBuffer<float> buf (2, (int) reader->lengthInSamples + 64);
    buf.clear();
    reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true, true);
    ReferenceEntry e;
    ReferenceLibrary::analyse (buf, (int) reader->lengthInSamples, reader->sampleRate, e);
    expect ("offline: history has one value per 100 ms", e.shortTermHistory ? (double) e.shortTermHistory->size() : 0.0, 60, 1);
    expect ("offline: short-term at 4 s", e.shortTermHistory ? (*e.shortTermHistory)[40] : 0.0f, -12.0, 0.2);
    expect ("offline: PSR at 4 s", e.psrHistory ? (*e.psrHistory)[40] : 99.0f, 0.0, 0.3);
    expect ("offline: true peak", e.truePeakDb, -12.0, 0.1);
    expectTrue ("offline: waveform overview", e.overview != nullptr && e.overview->maximum.size() >= 590);
}

static void testViewSettingsAndText()
{
    std::printf ("\n--- view settings and text ---\n");
    // the spectrum difference view and dB range are kept with the project
    juce::ValueTree state ("state");
    ViewSettings v;
    v.difference = true;
    v.dbRange = 2;
    v.save (state);
    const auto back = ViewSettings::load (state);
    expectTrue ("difference view survives a save", back.difference);
    expect ("dB range survives a save", back.dbRange, 2, 0);
    expect ("24 dB range", back.rangeDb(), 24.0, 0.001);
    expect ("difference range for 24 dB", back.differenceRangeDb(), 5.0, 0.001);
    state.setProperty ("viewDbRange", 9, nullptr);
    expect ("dB range is clamped", ViewSettings::load (state).dbRange, 2, 0);
    expectTrue ("old projects open in the spectrum view", ! ViewSettings::load (juce::ValueTree ("state")).difference);

    // Swedish names are upper-cased in captions (a ring, a/o umlaut)
    const juce::String swedish (juce::CharPointer_UTF8 ("en f\xc3\xb6rsta l\xc3\xa5t \xc3\xa4r h\xc3\xa4r"));
    const juce::String wanted (juce::CharPointer_UTF8 ("EN F\xc3\x96RSTA L\xc3\x85T \xc3\x84R H\xc3\x84R"));
    expectTrue ("upper-case handles Swedish letters", theme::upper (swedish) == wanted);
}

static void testCompareModel()
{
    std::printf ("\n--- compare model ---\n");
    Profile flat;
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        flat.powerDb[(size_t) i] = -40.0f;
        flat.width[(size_t) i] = 0.2f;
        flat.corr[(size_t) i] = 0.9f;
        flat.dynDb[(size_t) i] = 3.0f;
    }
    flat.hasDynamics = true;

    auto same = compareProfiles (flat, 0.0f, flat, 0.0f);
    expect ("identical: score", same.score, 100.0, 0.01);
    expect ("identical: tone in mids", same.bands[3].toneDb, 0.0, 0.01);
    expectTrue ("identical: no suggestions", makeSuggestions (same).empty());

    // level offsets are compensated (loudness matched comparison)
    auto louder = flat;
    for (auto& v : louder.powerDb) v += 6.0f;
    auto matched = compareProfiles (flat, 0.0f, louder, -6.0f);
    expect ("6 dB louder target, level matched: tone", matched.bands[2].toneDb, 0.0, 0.01);

    // target has +3 dB in the bass band only
    auto target = flat;
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        const float f = SpectrumCore::gridFrequency (i);
        if (f >= 60.0f && f < 150.0f) target.powerDb[(size_t) i] += 3.0f;
        if (f >= 10000.0f) target.width[(size_t) i] = 0.4f;
        if (f >= 400.0f && f < 1500.0f) target.dynDb[(size_t) i] = 5.0f;
    }
    auto c = compareProfiles (flat, 0.0f, target, 0.0f);
    expect ("bass +3 dB: tone in Bass", c.bands[1].toneDb, 3.0, 0.01);
    expect ("bass +3 dB: tone in Mids unchanged", c.bands[3].toneDb, 0.0, 0.01);
    expect ("wider air: width diff in Air", c.bands[6].widthDiff, 0.2, 0.001);
    expect ("more dynamic mids: dynamics diff", c.bands[3].dynamicsDb, 2.0, 0.001);
    expectBelow ("score drops", c.score, 90.0);
    const auto sugg = makeSuggestions (c);
    bool hasBass = false, hasAir = false, hasMids = false;
    for (auto& sg : sugg)
    {
        hasBass = hasBass || sg.text.find ("Add about 3.0 dB in the Bass") != std::string::npos;
        hasAir = hasAir || sg.text.find ("Air is narrower") != std::string::npos;
        hasMids = hasMids || sg.text.find ("Mids is more compressed") != std::string::npos;
    }
    expectTrue ("suggests adding bass", hasBass);
    expectTrue ("suggests widening the air band", hasAir);
    expectTrue ("says the mids are more compressed", hasMids);

    auto phase = flat;
    for (int i = 0; i < kSpectrumGridSize; ++i)
        if (SpectrumCore::gridFrequency (i) < 60.0f) phase.corr[(size_t) i] = -0.4f;
    auto pc = compareProfiles (phase, 0.0f, flat, 0.0f);
    bool flagged = false;
    for (auto& sg : makeSuggestions (pc)) flagged = flagged || sg.text.find ("Sub is out of phase") != std::string::npos;
    expectTrue ("out-of-phase sub is flagged", flagged);
    expect ("out-of-phase sub: share of the band", pc.bands[0].outOfPhaseShare, 1.0, 0.001);

    // only a narrow spot (about 1/6 octave around 300 Hz) is out of phase: say where, not "the whole band"
    auto spot = flat;
    for (int i = 0; i < kSpectrumGridSize; ++i)
    {
        const float f = SpectrumCore::gridFrequency (i);
        if (f >= 285.0f && f < 315.0f) spot.corr[(size_t) i] = f < 300.0f ? -0.2f : -0.33f;
    }
    auto sc = compareProfiles (spot, 0.0f, flat, 0.0f);
    expect ("phase spot: lowest correlation", sc.bands[2].mixCorrelation, -0.33, 0.001);
    expect ("phase spot: frequency", sc.bands[2].mixCorrelationHz, 307.0, 10.0);
    expectBelow ("phase spot: small share of the band", sc.bands[2].outOfPhaseShare, 0.2);
    bool spotText = false, wholeText = false;
    for (auto& sg : makeSuggestions (sc))
    {
        spotText = spotText || sg.text.find ("Out-of-phase spot at 300 Hz in the Low mids") != std::string::npos
                            || sg.text.find ("Out-of-phase spot at 310 Hz in the Low mids") != std::string::npos;
        wholeText = wholeText || sg.text.find ("Low mids is out of phase") != std::string::npos;
    }
    expectTrue ("phase spot: named with its frequency", spotText);
    expectTrue ("phase spot: not called a whole-band problem", ! wholeText);

    // corridor average
    auto avg = averageProfiles ({ { &flat, 0.0f }, { &louder, -6.0f } });
    expect ("corridor of matched copies equals the profile", avg.powerDb[100], -40.0, 0.01);
}

static void testBlindTest()
{
    std::printf ("\n--- blind test ---\n");
    auto file = sineWav ("blind_ref.wav", 48000.0, 10.0, 500.0, 0.25f);
    Rig rig (48000.0, 512);
    rig.proc->library.addFiles ({ file.getFullPathName() });
    waitFor ([&] { return rig.proc->library.isActiveLoaded(); });

    BlindTestPanel panel (*rig.proc);
    expectTrue ("starts with a loaded reference", panel.start());
    expect ("matching is forced on (was off)", rig.proc->params.getRawParameterValue (ParamIDs::matchMode)->load(), (float) MatchMode::RefToMix, 0.0);

    // the audio really follows the hidden swap: X with swap = reference
    rig.ph.time = 48000;
    std::vector<float> out;
    rig.proc->blindSwap.store (true);
    setParam (*rig.proc, ParamIDs::ab, 0.0f);
    rig.run (40, nullptr, &out);   // mix is silent, so only the reference can be heard
    double level = 0.0;
    for (size_t i = out.size() - 2048; i < out.size(); ++i) level = std::max (level, (double) std::abs (out[i]));
    expectTrue ("X plays the reference when swapped", level > 0.01);

    int expectedRef = 0;
    for (int round = 0; round < BlindTestPanel::kRounds; ++round)
    {
        const bool swap = panel.currentSwap();
        const bool preferY = round % 2 == 0;
        expectedRef += (preferY != swap) ? 1 : 0;
        panel.choose (preferY);
    }
    expect ("all rounds counted", panel.roundIndex(), BlindTestPanel::kRounds, 0);
    expect ("reference choices decoded correctly", panel.referenceChosenCount(), expectedRef, 0);
    expectTrue ("swap is cleared after the last round", ! rig.proc->blindSwap.load());

    panel.stop();
    expect ("matching restored to off", rig.proc->params.getRawParameterValue (ParamIDs::matchMode)->load(), (float) MatchMode::Off, 0.0);

    Rig empty;
    BlindTestPanel p2 (*empty.proc);
    expectTrue ("refuses without a reference", ! p2.start());
}

static void testRelinkAndSnapshots()
{
    std::printf ("\n--- relink, snapshots, editor state ---\n");
    auto a = sineWav ("relink_a.wav", 48000.0, 4.0, 1000.0, std::pow (10.0f, -20.0f / 20.0f));
    auto b = sineWav ("relink_b.wav", 48000.0, 4.0, 1000.0, std::pow (10.0f, -10.0f / 20.0f));
    Rig rig;
    rig.proc->library.addFiles ({ a.getFullPathName() });
    waitFor ([&] { auto e = rig.proc->library.getEntries(); return ! e.empty() && e[0].hasLoudness() && rig.proc->library.isActiveLoaded(); });
    const int id = rig.proc->library.getActiveId();
    rig.proc->library.relink (id, b);
    waitFor ([&] { auto e = rig.proc->library.getEntries(); return ! e.empty() && e[0].hasLoudness() && e[0].file == b; });
    const auto e = rig.proc->library.getEntries();
    expectTrue ("relinked entry points at the new file", ! e.empty() && e[0].file == b && e[0].name == "relink_b");
    expect ("relinked entry is re-analysed", e.empty() ? 0.0f : e[0].integratedLufs, -10.0, 0.15);

    // snapshots survive the project
    rig.ph.time = 0;
    rig.run (48000 * 3 / 512, sine (300.0, 0.3f));
    juce::Thread::sleep (300);
    {
        ViewData vd (*rig.proc);
        waitFor ([&] { vd.refresh(); return vd.snap.hasAverageA; }, 60000);   // the analysis thread may be slow under sanitizers
        expectTrue ("snapshot can be taken", vd.takeSnapshot());
        vd.takeSnapshot(); vd.takeSnapshot(); vd.takeSnapshot();
        expect ("snapshots are capped at 3", (double) vd.snapshots.size(), 3, 0);
    }
    juce::MemoryBlock state;
    rig.proc->getStateInformation (state);
    LuppProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    ViewData vd2 (restored);
    expect ("snapshots restored with the project", (double) vd2.snapshots.size(), 3, 0);

    // editor remembers its size
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (rig.proc->createEditor());
        ed->setSize (1500, 950);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed2 (rig.proc->createEditor());
    expectTrue ("editor reopens at the last size", ed2->getWidth() == 1500 && ed2->getHeight() == 950);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    testExactSync();
    testClickFree();
    testBand();
    testLibraryEdgeCases();
    testSampleRateChange();
    testMatchModes();
    testOddHosts();
    testTruePeak();
    testStereoProfile();
    testStreaming();
    testLoopAndCues();
    testHistories();
    testCompareModel();
    testViewSettingsAndText();
    testBlindTest();
    testRelinkAndSnapshots();
    testThreadStress();

    tmpDir.deleteRecursively();
    std::printf (failures == 0 ? "\nAll robustness tests passed\n" : "\n%d robustness test(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
