// End-to-end check of the processor without a DAW:
// writes a reference WAV, loads it, fakes a playing host transport and checks
// loudness matching, A/B switching, offline pass-through and state restore.
// Optionally renders the editor to a PNG: ProcessorTest <out.png>

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/ViewData.h"
#include "ui/Overlays.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdio>

using namespace lupp;

namespace
{
    int failures = 0;
    void expect (const char* name, double got, double want, double tol)
    {
        const bool ok = std::abs (got - want) <= tol;
        std::printf ("%-48s got %9.3f  want %9.3f  %s\n", name, got, want, ok ? "OK" : "FAIL");
        if (! ok) ++failures;
    }

    struct FakePlayHead : juce::AudioPlayHead
    {
        juce::int64 time = 0;
        bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (playing);
            p.setTimeInSamples (time);
            return p;
        }
    };

    void writeSineWav (const juce::File& f, double rate, double seconds, double dbfs, double freq)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = f.createOutputStream();
        auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                                         .withNumChannels (2)
                                                                         .withBitsPerSample (24));
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        const double amp = std::pow (10.0, dbfs / 20.0);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / rate));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    // Pink noise (Paul Kellet), optional one-pole low-pass (lpHz > 0) and level in dBFS RMS
    struct Pink
    {
        juce::Random rng { 1234 };
        float b0 = 0, b1 = 0, b2 = 0, lp = 0;
        float next (float lpCoeff)
        {
            const float w = rng.nextFloat() * 2.0f - 1.0f;
            b0 = 0.99765f * b0 + w * 0.0990460f;
            b1 = 0.96300f * b1 + w * 0.2965164f;
            b2 = 0.57000f * b2 + w * 1.0526913f;
            const float p = (b0 + b1 + b2 + w * 0.1848f) * 0.11f;
            lp = lpCoeff > 0.0f ? lp + lpCoeff * (p - lp) : p;
            return lp;
        }
    };

    void writePinkWav (const juce::File& f, double rate, double seconds, float lpHz, float gain, int seed, float width = 0.35f)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = f.createOutputStream();
        auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                                         .withNumChannels (2)
                                                                         .withBitsPerSample (24));
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        // mid + width * side, with a slow level movement so dynamics graphs have something to show
        Pink m, sd; m.rng.setSeed (seed); sd.rng.setSeed (seed + 1);
        const float c = lpHz > 0 ? 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * lpHz / (float) rate) : 0.0f;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float env = 0.75f + 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * (float) i / (float) rate * 0.5f);
            const float mv = m.next (c), sv = sd.next (c);
            b.setSample (0, i, gain * env * (mv + width * sv));
            b.setSample (1, i, gain * env * (mv - width * sv));
        }
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    double rmsDb (const juce::AudioBuffer<float>& b)
    {
        return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (0, 0, b.getNumSamples()), -200.0);
    }

    // (block RMS of a 440 Hz sine varies ~0.1 dB because blocks are not whole periods)
    // Runs `seconds` of a sine mix through the processor, returns the last block
    juce::AudioBuffer<float> run (LuppProcessor& p, FakePlayHead& ph, double seconds, double mixDbfs, int block = 512)
    {
        const double rate = p.getSampleRate();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        const double amp = std::pow (10.0, mixDbfs / 20.0);
        const int blocks = (int) (seconds * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto t = ph.time + i;
                const float v = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * (double) t / rate));
                buf.setSample (0, i, v);
                buf.setSample (1, i, v);
            }
            p.processBlock (buf, midi);
            if (ph.playing) ph.time += block;
        }
        return buf;
    }

    bool waitFor (std::function<bool()> cond, int ms = 90000)   // generous: sanitizer builds are slow
    {
        for (int t = 0; t < ms; t += 20)
        {
            if (cond()) return true;
            juce::Thread::sleep (20);
        }
        return false;
    }

    void setParam (LuppProcessor& p, const char* id, float value)
    {
        auto* param = p.params.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const auto refFile = tmp.getChildFile ("lupp_ref_44k.wav");
    writeSineWav (refFile, 44100.0, 30.0, -10.0, 1000.0);   // ~ -10 LUFS, at a different rate than the host

    auto proc = std::make_unique<LuppProcessor>();
    FakePlayHead ph;
    proc->setPlayHead (&ph);
    proc->setRateAndBufferSizeDetails (48000.0, 512);
    proc->prepareToPlay (48000.0, 512);

    proc->library.addFiles ({ refFile.getFullPathName() });
    const bool loaded = waitFor ([&] { return proc->library.isActiveLoaded()
                                              && ! std::isnan (proc->library.activeIntegratedLufs()); });
    expect ("reference loaded and analysed", loaded ? 1 : 0, 1, 0);
    expect ("reference file loudness (1 kHz sine -10 dBFS)", proc->library.activeIntegratedLufs(), -10.0, 0.15);
    expect ("resampled length 44.1k -> 48k (samples)", (double) proc->library.activeLengthSamples(), 30.0 * 48000.0, 2);

    // A: mix only, 10 s so the integrated mix loudness settles
    setParam (*proc, ParamIDs::ab, 0.0f);
    run (*proc, ph, 10.0, -23.0);
    const float mixLufs = proc->meterMix.integrated();
    std::printf ("mix integrated: %.2f LUFS (440 Hz sine at -23 dBFS)\n", mixLufs);
    expect ("ref-to-mix gain = mix - ref", proc->appliedRefGainDb.load(), mixLufs - (-10.0), 0.2);
    expect ("mix gain stays 0 in ref-to-mix", proc->appliedMixGainDb.load(), 0.0, 0.001);

    auto outA = run (*proc, ph, 1.0, -23.0);
    expect ("A output = untouched mix (RMS dB)", rmsDb (outA), -23.0 - 3.01, 0.2);

    // B: reference, level matched to the mix
    setParam (*proc, ParamIDs::ab, 1.0f);
    auto outB = run (*proc, ph, 1.0, -23.0);
    const double refRmsMatched = -10.0 - 3.01 + proc->appliedRefGainDb.load();
    expect ("B output = matched reference (RMS dB)", rmsDb (outB), refRmsMatched, 0.1);
    expect ("ref meter sees the reference", proc->meterRef.momentary(), -10.0, 0.2);

    // Target mode: both sides to -14
    setParam (*proc, ParamIDs::matchMode, (float) MatchMode::Target);
    run (*proc, ph, 0.5, -23.0);
    expect ("target mode: ref gain to -14", proc->appliedRefGainDb.load(), -14.0 - (-10.0), 0.2);
    expect ("target mode: mix gain to -14", proc->appliedMixGainDb.load(), -14.0 - mixLufs, 0.05);

    // Monitor: Sides of a mono-compatible signal is silence
    setParam (*proc, ParamIDs::monitor, (float) MonitorMode::Sides);
    auto outS = run (*proc, ph, 0.5, -23.0);
    expect ("sides of identical L/R is silent", outS.getMagnitude (0, outS.getNumSamples()), 0.0, 1e-6);
    setParam (*proc, ParamIDs::monitor, (float) MonitorMode::Stereo);

    // Transport stopped: B is silent
    ph.playing = false;
    auto outStop = run (*proc, ph, 0.5, -23.0);
    expect ("stopped transport: B is silent", outStop.getMagnitude (0, outStop.getNumSamples()), 0.0, 1e-6);
    ph.playing = true;

    // Offline render passes the mix through untouched even when B is selected
    proc->setNonRealtime (true);
    auto outOffline = run (*proc, ph, 0.5, -23.0);
    expect ("offline render = dry mix (RMS dB)", rmsDb (outOffline), -23.0 - 3.01, 0.2);
    proc->setNonRealtime (false);

    // --- Spectrum ----------------------------------------------------------------
    {
        // Pink noise is flat once tilted by +3 dB/oct (equal power per octave)
        SpectrumCore core; core.prepare (48000.0);
        SpectrumAverage avg;
        Pink pl, pr; pr.rng.setSeed (99);
        std::vector<float> l (4096), r (4096);
        for (int blk = 0; blk < 48000 * 40 / 4096; ++blk)
        {
            for (int i = 0; i < 4096; ++i) { l[(size_t) i] = pl.next (0.0f); r[(size_t) i] = pr.next (0.0f); }
            core.process (l.data(), r.data(), 4096, [&] (const BandSums& p, float m) { avg.add (p, m); });
        }
        const Grid db = avg.toProfile().powerDb;
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < SpectrumCore::kGridSize; ++i)
        {
            const float f = SpectrumCore::gridFrequency (i);
            if (f < 50.0f || f > 15000.0f) continue;
            const float v = db[(size_t) i] + 3.0f * std::log2 (f / 1000.0f);
            lo = std::min (lo, v); hi = std::max (hi, v);
        }
        expect ("pink noise flat with 3 dB/oct tilt (spread dB)", hi - lo, 0.0, 3.0);

        // A 1 kHz sine peaks at the 1 kHz grid point
        SpectrumCore core2; core2.prepare (44100.0);
        Grid last {};
        std::vector<float> s1 (4096);
        double phase = 0;
        for (int blk = 0; blk < 20; ++blk)
        {
            for (auto& v : s1) { v = (float) std::sin (phase); phase += 2.0 * juce::MathConstants<double>::pi * 1000.0 / 44100.0; }
            core2.process (s1.data(), s1.data(), 4096, [&] (const BandSums& p, float) { last = p.pl; });
        }
        const auto peak = std::max_element (last.begin(), last.end()) - last.begin();
        expect ("sine 1 kHz peak position (Hz)", SpectrumCore::gridFrequency ((int) peak), 1000.0, 25.0);
    }

    {
        const auto entries = proc->library.getEntries();
        expect ("reference has a long-term profile", (! entries.empty() && entries[0].profile != nullptr) ? 1 : 0, 1, 0);
        SpectrumAnalyser::Snapshot snap;
        juce::Thread::sleep (200);
        proc->analyser.getSnapshot (snap);
        expect ("live analyser has A and B", (snap.hasLiveA && snap.hasLiveB) ? 1 : 0, 1, 0);
        expect ("mix average builds up", snap.hasAverageA ? 1 : 0, 1, 0);
    }

    // State save / restore
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    auto proc2 = std::make_unique<LuppProcessor>();
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    const auto restored = proc2->library.getEntries();
    expect ("restored reference count", (double) restored.size(), 1, 0);
    expect ("restored loudness from cache", restored.empty() ? 0.0 : restored[0].integratedLufs, -10.0, 0.15);
    expect ("restored profile from cache", (! restored.empty() && restored[0].profile != nullptr) ? 1 : 0, 1, 0);
    expect ("restored history from cache", (! restored.empty() && restored[0].shortTermHistory != nullptr && ! restored[0].shortTermHistory->empty()) ? 1 : 0, 1, 0);
    expect ("restored entry is ready without re-analysis", (! restored.empty() && restored[0].status == ReferenceEntry::Status::Ready) ? 1 : 0, 1, 0);
    expect ("restored match mode", proc2->params.getRawParameterValue (ParamIDs::matchMode)->load(), (float) MatchMode::Target, 0);

    // Editor screenshots: three noise references with different tone, a noise "mix"
    if (argc > 1)
    {
        auto p3 = std::make_unique<LuppProcessor>();
        p3->params.state.setProperty ("seenHelp", true, nullptr);   // no first-run guide in the screenshots
        FakePlayHead ph3;
        p3->setPlayHead (&ph3);
        p3->setRateAndBufferSizeDetails (48000.0, 512);
        p3->prepareToPlay (48000.0, 512);

        const juce::File refs[] = { tmp.getChildFile ("Bright Master.wav"), tmp.getChildFile ("Warm Master.wav"), tmp.getChildFile ("Dark Master.wav") };
        writePinkWav (refs[0], 44100.0, 20.0, 0.0f, 1.2f, 10, 0.6f);
        writePinkWav (refs[1], 44100.0, 20.0, 9000.0f, 1.4f, 20, 0.3f);
        writePinkWav (refs[2], 44100.0, 20.0, 3500.0f, 1.7f, 30, 0.15f);
        p3->library.addFiles ({ refs[0].getFullPathName(), refs[1].getFullPathName(), refs[2].getFullPathName() });
        waitFor ([&] { auto e = p3->library.getEntries(); return e.size() == 3 && std::all_of (e.begin(), e.end(), [] (auto& x) { return x.hasSpectrum(); })
                                                         && p3->library.isActiveLoaded(); }, 30000);
        const auto e3 = p3->library.getEntries();
        p3->library.setVisible (e3[1].id, true);
        p3->library.setVisible (e3[2].id, true);

        // mix: pink noise with a soft top end, narrow stereo, run for a while
        Pink ml, ms; ms.rng.setSeed (77);
        const float c = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 6000.0f / 48000.0f);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        setParam (*p3, ParamIDs::ab, 1.0f);
        for (int b = 0; b < 48000 * 14 / 512; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float t = (float) (ph3.time + i) / 48000.0f;
                const float env = 0.7f + 0.3f * std::sin (2.0f * juce::MathConstants<float>::pi * t * 0.25f);
                const float mv = ml.next (c), sv = ms.next (c);
                buf.setSample (0, i, 1.1f * env * (mv + 0.25f * sv));
                buf.setSample (1, i, 1.1f * env * (mv - 0.25f * sv) * 0.9f);
            }
            p3->processBlock (buf, midi);
            ph3.time += 512;
        }
        juce::Thread::sleep (300);

        auto shoot = [&] (const juce::String& path, bool split, bool corridor, int page = ViewSettings::Spectrum)
        {
            ViewSettings v = ViewSettings::load (p3->params.state);
            v.split = split; v.corridor = corridor; v.page = page;
            v.save (p3->params.state);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p3->createEditor());
            editor->resized();
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            const juce::File out { path };
            out.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = out.createOutputStream())
                png.writeImageToStream (img, *os);
            std::printf ("wrote %s\n", path.toRawUTF8());
        };

        const juce::String base (argv[1]);
        shoot (base + "_overlay.png", false, false);
        shoot (base + "_corridor.png", false, true);
        shoot (base + "_split.png", true, false);
        setParam (*p3, ParamIDs::bandLow, 1500.0f);
        setParam (*p3, ParamIDs::bandHigh, 6000.0f);
        setParam (*p3, ParamIDs::bandOn, 1.0f);
        shoot (base + "_band.png", false, false);
        setParam (*p3, ParamIDs::bandOn, 0.0f);

        // cues and a loop on the active reference for the playback page
        p3->library.setCue (e3[0].id, 0, 2.0);
        p3->library.setCue (e3[0].id, 1, 6.5);
        p3->library.setCue (e3[0].id, 2, 12.0);
        p3->library.setLoop (e3[0].id, 2.0, 6.5);
        waitFor ([&] { auto a = p3->library.getActiveEntry(); return a.has_value() && a->overview != nullptr; }, 20000);
        shoot (base + "_playback.png", false, false, ViewSettings::Playback);
        shoot (base + "_correlation.png", false, false, ViewSettings::Correlation);
        shoot (base + "_stereo.png", false, false, ViewSettings::Stereo);
        shoot (base + "_dynamics.png", false, false, ViewSettings::Dynamics);
        setParam (*p3, ParamIDs::stream, 1.0f);
        shoot (base + "_loudness.png", false, false, ViewSettings::Loudness);
        setParam (*p3, ParamIDs::stream, 0.0f);
        shoot (base + "_compare.png", false, false, ViewSettings::Compare);
        {
            std::unique_ptr<juce::AudioProcessorEditor> editor (p3->createEditor());
            editor->keyPressed (juce::KeyPress ('h', juce::ModifierKeys(), 'h'));
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            const juce::File out { base + "_help.png" };
            out.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = out.createOutputStream()) png.writeImageToStream (img, *os);
        }
        {
            BlindTestPanel blind (*p3);
            blind.setSize (860, 640);
            blind.start();
            blind.choose (true);
            auto img = blind.createComponentSnapshot (blind.getLocalBounds(), true, 1.0f);
            const juce::File out { base + "_blind.png" };
            out.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = out.createOutputStream()) png.writeImageToStream (img, *os);
            blind.stop();
        }
        p3.reset();
    }

    proc2.reset();
    proc.reset();
    std::printf (failures == 0 ? "\nAll processor tests passed\n" : "\n%d processor test(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
