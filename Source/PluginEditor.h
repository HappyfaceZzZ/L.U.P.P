#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/AnalyserPanel.h"
#include "ui/Pages.h"
#include <map>

namespace lupp
{

// Big split A | B switch
class ABSwitch : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    std::function<void()> onToggle;
    void setState (bool isB) { if (isB != b) { b = isB; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onToggle) onToggle(); }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
private:
    bool b = false, hover = false;
};

// Loudness panel for one side (A = mix or B = reference)
class MeterPanel : public juce::Component
{
public:
    MeterPanel (const LoudnessMeter& m, bool isReference) : meter (m), isRef (isReference) {}
    void setActive (bool a)                 { active = a; }
    void setGainDb (float g)                { gainDb = g; }
    void setTrackInfo (const juce::String& n, float fileLufs) { trackName = n; trackLufs = fileLufs; }
    void setInactiveMessage (const juce::String& m) { inactiveMessage = m; }
    void paint (juce::Graphics&) override;
private:
    void drawBar (juce::Graphics&, juce::Rectangle<float>, const juce::String& label, float value, float maxValue, juce::Colour);
    const LoudnessMeter& meter;
    const bool isRef;
    bool active = false;
    float gainDb = 0.0f, trackLufs = std::numeric_limits<float>::quiet_NaN();
    juce::String trackName, inactiveMessage;
};

// Reference track list: click to select, drag to reorder, x to remove
class ReferenceList : public juce::Component,
                      public juce::TooltipClient
{
public:
    explicit ReferenceList (ReferenceLibrary& lib) : library (lib) {}
    void refresh();
    void setDropHighlight (bool h) { if (h != dropHighlight) { dropHighlight = h; repaint(); } }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override  { dragId = 0; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverRow = -1; repaint(); }
    juce::String getTooltip() override;

private:
    static constexpr int kHeader = 30, kRow = 38;
    int rowAt (int y) const;
    juce::Rectangle<int> rowBounds (int row) const;
    juce::Rectangle<int> removeBounds (int row) const;
    juce::Rectangle<int> visibleBounds (int row) const;
    juce::Rectangle<int> corridorBounds (int row) const;

    ReferenceLibrary& library;
    std::vector<ReferenceEntry> entries;
    std::map<int, juce::Colour> colours;
    int activeId = 0, hoverRow = -1, dragId = 0;
    juce::Point<int> lastMouse;
    bool dropHighlight = false;
};

class LuppEditor : public juce::AudioProcessorEditor,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer,
                       private juce::ChangeListener
{
public:
    explicit LuppEditor (LuppProcessor&);
    ~LuppEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { refList.setDropHighlight (true); }
    void fileDragExit (const juce::StringArray&) override            { refList.setDropHighlight (false); }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refList.refresh(); updateTrackInfo(); }
    void updateTrackInfo();
    void openFileChooser();

    LuppProcessor& proc;
    theme::LookAndFeel lnf;

    ABSwitch abSwitch;
    MeterPanel mixPanel, refPanel;
    ReferenceList refList;

    ViewData viewData;
    PageTabs tabs;
    AnalyserPanel spectrumPage;
    PlaybackPage playbackPage;
    CorrelationPage correlationPage;
    StereoPage stereoPage;
    DynamicsPage dynamicsPage;
    LoudnessPage loudnessPage;
    juce::Component* pageFor (int index);
    void showPage (int index);

    juce::TextButton addButton { "Add..." };
    juce::TextButton resetButton { "Reset meters" };
    juce::TextButton alignButton { "Align to playhead" };

    juce::OwnedArray<juce::TextButton> monitorButtons;
    juce::ComboBox matchBox;
    juce::Slider targetSlider, offsetSlider;
    juce::Label matchLabel, offsetLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> matchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> targetAttachment, offsetAttachment;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this };

    juce::Rectangle<int> topBar, statusBar;
    juce::String statusText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LuppEditor)
};

} // namespace lupp
