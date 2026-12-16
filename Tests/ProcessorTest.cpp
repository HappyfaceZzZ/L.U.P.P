// End-to-end check of the processor without a DAW:
// writes a reference WAV, loads it, fakes a playing host transport and checks
// loudness matching, A/B switching, offline pass-through and state restore.
// Optionally renders the editor to a PNG: ProcessorTest <out.png>

#include "PluginProcessor.h"
#include "PluginEditor.h"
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
        auto stream = f.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.release(), rate, 2, 24, {}, 0));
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

    bool waitFor (std::function<bool()> cond, int ms = 10000)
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

    // State save / restore
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    auto proc2 = std::make_unique<LuppProcessor>();
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    const auto restored = proc2->library.getEntries();
    expect ("restored reference count", (double) restored.size(), 1, 0);
    expect ("restored loudness from cache", restored.empty() ? 0.0 : restored[0].integratedLufs, -10.0, 0.15);
    expect ("restored match mode", proc2->params.getRawParameterValue (ParamIDs::matchMode)->load(), (float) MatchMode::Target, 0);

    // Editor screenshot
    if (argc > 1)
    {
        setParam (*proc, ParamIDs::matchMode, (float) MatchMode::RefToMix);
        setParam (*proc, ParamIDs::ab, 1.0f);
        run (*proc, ph, 4.0, -23.0);

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
        editor->resized();
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const juce::File out { juce::String (argv[1]) };
        out.deleteFile();
        juce::PNGImageFormat png;
        if (auto os = out.createOutputStream())
            png.writeImageToStream (img, *os);
        std::printf ("wrote %s\n", argv[1]);
        editor.reset();
    }

    proc2.reset();
    proc.reset();
    std::printf (failures == 0 ? "\nAll processor tests passed\n" : "\n%d processor test(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
