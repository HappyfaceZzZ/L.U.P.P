// Renders the plugin window for documentation and promo images.
// Plays a mix through the processor with a fake DAW transport, loads references,
// then saves every page at 2x resolution.
//
// Usage: LuppScreenshots <out dir> <mix.wav> <reference.wav> [more references...]

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/ViewData.h"
#include "ui/Overlays.h"
#include <cstdio>

using namespace lupp;

namespace
{
    struct PlayHead : juce::AudioPlayHead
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

    void setParam (LuppProcessor& p, const char* id, float v)
    {
        auto* param = p.params.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }

    void save (const juce::Image& img, const juce::File& f)
    {
        f.deleteFile();
        juce::PNGImageFormat png;
        if (auto os = f.createOutputStream())
            png.writeImageToStream (img, *os);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 4) { std::printf ("usage: LuppScreenshots <out dir> <mix.wav> <ref.wav>...\n"); return 2; }

    const juce::File outDir { juce::String (argv[1]) };
    outDir.createDirectory();
    const double rate = 44100.0;
    const int block = 512;

    LuppProcessor proc;
    proc.params.state.setProperty ("seenHelp", true, nullptr);
    PlayHead ph;
    proc.setPlayHead (&ph);
    proc.setRateAndBufferSizeDetails (rate, block);
    proc.prepareToPlay (rate, block);

    juce::StringArray refs;
    for (int i = 3; i < argc; ++i) refs.add (juce::String (argv[i]));
    proc.library.addFiles (refs);
    for (int t = 0; t < 600; ++t)
    {
        auto e = proc.library.getEntries();
        if (proc.library.isActiveLoaded() && std::all_of (e.begin(), e.end(), [] (auto& x) { return x.hasSpectrum(); })) break;
        juce::Thread::sleep (100);
    }
    auto entries = proc.library.getEntries();
    for (size_t i = 1; i < entries.size() && i < 3; ++i)
        proc.library.setVisible (entries[i].id, true);

    // The mix
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (juce::String (argv[2]))));
    if (reader == nullptr) { std::printf ("can't read mix\n"); return 1; }
    juce::AudioBuffer<float> mixAudio (2, (int) reader->lengthInSamples);
    reader->read (&mixAudio, 0, (int) reader->lengthInSamples, 0, true, true);

    setParam (proc, ParamIDs::matchMode, (float) MatchMode::RefToMix);
    auto play = [&] (double fromSeconds, double toSeconds)
    {
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        ph.time = (juce::int64) (fromSeconds * rate);
        while (ph.time < (juce::int64) (toSeconds * rate))
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                {
                    const auto idx = ph.time + i;
                    buf.setSample (ch, i, idx < mixAudio.getNumSamples() ? mixAudio.getSample (ch, (int) idx) : 0.0f);
                }
            proc.processBlock (buf, midi);
            ph.time += block;
        }
    };

    const double mixLength = (double) mixAudio.getNumSamples() / rate;
    play (0.0, mixLength - 1.0);       // the whole song once: averages, history, peaks
    play (18.0, 31.0);                 // and park the playhead in the chorus
    juce::Thread::sleep (500);
    play (31.0, 31.6);

    // cues and a loop on the active reference
    entries = proc.library.getEntries();
    const int activeId = proc.library.getActiveId();
    const double bar = 4.0 * 60.0 / 124.0;
    proc.library.setCue (activeId, 0, 2 * bar);
    proc.library.setCue (activeId, 1, 6 * bar);
    proc.library.setCue (activeId, 2, 10 * bar);
    proc.library.setLoop (activeId, 6 * bar, 10 * bar);
    for (int t = 0; t < 100; ++t)
    {
        auto a = proc.library.getActiveEntry();
        if (a && a->overview) break;
        juce::Thread::sleep (100);
    }

    auto shoot = [&] (const juce::String& name, int page, std::function<void (ViewSettings&)> tweak = {},
                      std::function<void (juce::AudioProcessorEditor&)> onEditor = {}, int width = 1440, int height = 940)
    {
        auto v = ViewSettings::load (proc.params.state);
        v.page = page;
        if (tweak) tweak (v);
        v.save (proc.params.state);
        proc.params.state.setProperty ("editorW", width, nullptr);
        proc.params.state.setProperty ("editorH", height, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        if (onEditor) onEditor (*editor);
        save (editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f), outDir.getChildFile (name + ".png"));
    };

    setParam (proc, ParamIDs::ab, 0.0f);
    shoot ("01_compare", ViewSettings::Compare);
    setParam (proc, ParamIDs::ab, 1.0f);
    shoot ("02_spectrum", ViewSettings::Spectrum, [] (ViewSettings& v) { v.split = false; v.corridor = false; v.live = false; });
    shoot ("03_spectrum_corridor", ViewSettings::Spectrum, [] (ViewSettings& v) { v.corridor = true; });
    setParam (proc, ParamIDs::bandLow, 2000.0f);
    setParam (proc, ParamIDs::bandHigh, 6500.0f);
    setParam (proc, ParamIDs::bandOn, 1.0f);
    shoot ("04_band_solo", ViewSettings::Spectrum, [] (ViewSettings& v) { v.corridor = false; });
    setParam (proc, ParamIDs::bandOn, 0.0f);
    shoot ("05_playback", ViewSettings::Playback);
    shoot ("06_correlation", ViewSettings::Correlation);
    shoot ("07_stereo", ViewSettings::Stereo);
    shoot ("08_dynamics", ViewSettings::Dynamics);
    setParam (proc, ParamIDs::stream, 1.0f);
    shoot ("09_loudness", ViewSettings::Loudness);
    setParam (proc, ParamIDs::stream, 0.0f);
    shoot ("10_help", ViewSettings::Compare, {}, [] (juce::AudioProcessorEditor& e) { e.keyPressed (juce::KeyPress ('h', juce::ModifierKeys(), 'h')); });

    // The blind test is rendered inside the editor, so it gets the L.U.P.P look and fonts
    // (a free-standing panel would fall back to the default LookAndFeel and system font)
    shoot ("11_blind", ViewSettings::Compare, {}, [] (juce::AudioProcessorEditor& e)
    {
        for (auto* child : e.getChildren())                   // same path as clicking "Blind test"
            if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText() == "Blind test" && b->onClick)
                b->onClick();
        for (auto* child : e.getChildren())
        {
            if (auto* blind = dynamic_cast<BlindTestPanel*> (child); blind != nullptr && blind->isRunning())
            {
                blind->choose (true);
                blind->choose (false);
            }
        }
    });

    // Spectrum as one B-A curve, the zoomed 36 dB range, and the smallest window size
    shoot ("12_spectrum_difference", ViewSettings::Spectrum, [] (ViewSettings& v) { v.difference = true; v.corridor = false; v.dbRange = 0; });
    shoot ("13_spectrum_zoom", ViewSettings::Spectrum, [] (ViewSettings& v) { v.difference = false; v.dbRange = 1; });
    shoot ("14_narrow_difference", ViewSettings::Spectrum, [] (ViewSettings& v) { v.difference = true; v.dbRange = 0; }, {}, 1000, 760);
    return 0;
}
