#pragma once

// Blind test and the help overlay.

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "ui/Theme.h"

namespace lupp
{

// Blind test: the A/B switch is secretly reversed at random each round. You listen
// to X and Y, pick the one you prefer, and after a few rounds see how often you
// chose the reference. Loudness matching is forced on so the louder one can't win.
class BlindTestPanel : public juce::Component
{
public:
    static constexpr int kRounds = 5;

    explicit BlindTestPanel (LuppProcessor&);
    ~BlindTestPanel() override;

    bool start();          // false if there is no reference to test against
    void stop();           // restores everything and hides the panel
    bool isRunning() const { return running; }
    std::function<void()> onFinished;

    // Testing helpers
    bool currentSwap() const { return proc.blindSwap.load(); }
    void choose (bool preferY);
    int roundIndex() const { return numChoices; }
    int referenceChosenCount() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void newRound();
    void showResults();

    LuppProcessor& proc;
    bool running = false, showingResults = false;
    float previousMatch = 0.0f, previousStream = 0.0f;
    struct Choice { bool swap = false, preferY = false; bool choseReference() const { return preferY != swap; } };
    std::array<Choice, kRounds> choices {};
    int numChoices = 0;

    juce::TextButton preferX { "I prefer X" }, preferY { "I prefer Y" }, stopButton { "Stop test" };
    juce::TextButton againButton { "Run again" }, closeButton { "Close" };
};

class HelpOverlay : public juce::Component
{
public:
    HelpOverlay() { setWantsKeyboardFocus (false); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
};

} // namespace lupp
