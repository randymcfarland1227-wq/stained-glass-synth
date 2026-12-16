#pragma once
#include "Align/AlignProcessor.h"
#include "Common/UI.h"

// The big picture: the lead on top, your part below (where it was, faint, and where it is now, bright),
// and a strip showing how far each moment was moved. Scroll to zoom, drag to look around.
class TakeView : public juce::Component
{
public:
    explicit TakeView (AlignProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { viewA = 0; viewB = 1; repaint(); }
    void tick();   // ~30 times a second

    AlignProcessor::Overview ov;
    float morph = 1.0f;                  // 0 right after a new alignment, eases to 1
    double viewA = 0, viewB = 1;         // visible part of the take, 0..1
    std::vector<float> liveGuide, liveDub;   // scrolling levels while capturing
    float anim = 0;                      // running clock for glows

private:
    void paintEmpty (juce::Graphics&, juce::Rectangle<float>);
    void paintLive (juce::Graphics&, juce::Rectangle<float>);
    AlignProcessor& proc;
    double dragA = 0, dragB = 1; float dragX = 0;
};

// Shown in the three step cards along the top.
class StepCard : public juce::Component
{
public:
    StepCard (int n, juce::String t, juce::Colour c) : number (n), title (std::move (t)), accent (c) {}
    void paint (juce::Graphics&) override;
    int number; juce::String title; juce::Colour accent;
    juce::String line1, line2; bool done = false, active = false;
    float meter = 0, pulse = 0;
    bool showMeter = false;
    juce::String bigLeft, bigRight;      // "28 ms" -> "3 ms"
};

// Drag this into Ableton to get the aligned part as a normal audio clip.
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (AlignProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); if (onHover) onHover(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    bool enabledNow = false, hover = false, dragging = false;
    std::function<void()> onHover;
private:
    AlignProcessor& proc;
};

class AlignEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AlignEditor (AlignProcessor&);
    ~AlignEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showHelp (const juce::String& name, const juce::String& help);
    void refreshCards();

    AlignProcessor& proc;
    sg::ui::GlassLookAndFeel lnf;
    StepCard leadCard { 1, "Lead on the sidechain", sg::ui::colours::amber },
             captureCard { 2, "Capture your part", sg::ui::colours::magenta },
             alignedCard { 3, "Aligned", sg::ui::colours::teal };
    juce::TextButton captureButton { "Capture" }, filesButton { "Show files" }, clearButton { "Clear" };
    TakeView view { proc };
    sg::ui::Section settings { "Alignment", sg::ui::colours::teal, 4 };
    DragTile dragTile { proc };
    juce::Label status, helpLine;
    juce::TooltipWindow tips { this, 600 };
    int seenVersion = -1;
    float guideMeter = 0, dubMeter = 0;
    bool helpPinned = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlignEditor)
};
