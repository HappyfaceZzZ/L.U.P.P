#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/AnalyserPanel.h"
#include "ui/Pages.h"
#include "ui/Overlays.h"
#include <map>

namespace lupp
{

// Two joined audition selectors: A (mix) | B (reference)
class ABSwitch : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    std::function<void()> onToggle;
    void setState (bool isB) { if (isB != b) { b = isB; repaint(); } }
    void setBlind (bool shouldBeBlind) { if (shouldBeBlind != blind) { blind = shouldBeBlind; repaint(); } }
    void setReferenceName (const juce::String& n) { if (n != refName) { refName = n; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onToggle) onToggle(); }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
private:
    bool b = false, hover = false, blind = false;
    juce::String refName;
};

// Loudness panel for one side (A = mix or B = reference)
class MeterPanel : public juce::Component
{
public:
    MeterPanel (const LoudnessMeter& m, bool isReference) : meter (m), isRef (isReference) {}
    void setActive (bool a)                 { active = a; }
    void setGainDb (float g)                { gainDb = g; }
    void setTruePeak (float db)             { truePeakDb = db; }
    std::function<void()> onDoubleClick;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
    void setTrackInfo (const juce::String& n, float fileLufs) { trackName = n; trackLufs = fileLufs; }
    void setInactiveMessage (const juce::String& m) { inactiveMessage = m; }
    void paint (juce::Graphics&) override;
private:
    void drawBar (juce::Graphics&, juce::Rectangle<float>, const juce::String& label, float value, float maxValue, juce::Colour);
    const LoudnessMeter& meter;
    const bool isRef;
    bool active = false;
    float gainDb = 0.0f, trackLufs = std::numeric_limits<float>::quiet_NaN(), truePeakDb = -100.0f;
    juce::String trackName, inactiveMessage;
};

// Reference track list on the sidebar: name, loudness and a waveform thumbnail per track.
// Click to select, drag to reorder, x to remove. Rows shrink (and drop the thumbnail)
// when many references are loaded, so all 16 always fit.
class ReferenceList : public juce::Component,
                      public juce::TooltipClient
{
public:
    explicit ReferenceList (ReferenceLibrary& lib) : library (lib) {}
    void refresh();
    std::function<void (int id)> onRelink;
    void setDropHighlight (bool h) { if (h != dropHighlight) { dropHighlight = h; repaint(); } }
    int contentHeight() const;   // header + rows (where the add button goes)
    int getEntriesCount() const { return (int) entries.size(); }
    std::function<void()> onLayoutChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override  { dragId = 0; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverRow = -1; repaint(); }
    juce::String getTooltip() override;

private:
    static constexpr int kHeader = 46, kMinRow = 40, kMaxRow = 92;
    int rowHeight() const;
    int rowAt (int y) const;
    void drawThumbnail (juce::Graphics&, juce::Rectangle<float>, const ReferenceEntry&) const;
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
    ComparePage comparePage;
    AnalyserPanel spectrumPage;
    PlaybackPage playbackPage;
    CorrelationPage correlationPage;
    StereoPage stereoPage;
    DynamicsPage dynamicsPage;
    LoudnessPage loudnessPage;
    juce::Component* pageFor (int index);
    void showPage (int index);

    juce::TextButton addButton { "+  Add reference" };
    juce::TextButton resetButton { "Reset meters" };
    juce::TextButton blindButton { "Blind test" }, helpButton { "?" }, saveImageButton { "Save image" };
    BlindTestPanel blindPanel { proc };
    HelpOverlay helpOverlay;
    void relinkReference (int id);
    void saveImage();
    void cycleReference (int delta);
    void flash (const juce::String& message);
    juce::String flashMessage;
    juce::uint32 flashUntil = 0;
    bool sizeRestored = false;   // don't save the window size until the saved one is applied
    juce::TextButton alignButton { "Align to playhead" };

    juce::OwnedArray<juce::TextButton> monitorButtons;
    juce::ComboBox matchBox;
    juce::Slider targetSlider, offsetSlider;
    juce::Label matchLabel, offsetLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> matchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> targetAttachment, offsetAttachment;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this };

    juce::Rectangle<int> topBar, statusBar, sidebar, sidebarControls;
    std::vector<int> topSeparators;   // x positions of the hairlines between groups in the top bar
    juce::String statusText, transportTime;
    float transportProgress = -1.0f;  // 0..1 position in the reference, < 0 = not shown

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LuppEditor)
};

} // namespace lupp
