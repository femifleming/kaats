#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

// The whole interface: a box, a ball, four numbers.
//   drag a side wall      width (and with it the time between echoes)
//   drag the ceiling      height: the feedback
//   click in the box      knocks the ball towards the click
//   scroll                the size of the ball: the mix
//   drag a number         the same four, exactly; double-click puts it back
//   move the window       shakes the box
class KaatsEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KaatsEditor (KaatsProcessor&);
    ~KaatsEditor() override;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // one frame of the ball's life (the timer calls it; tests call it by hand)
    void advance (float seconds);

private:
    enum Zone { none = 0, wallLeft = 1, wallRight = 2, ceiling = 4, inside = 8, number = 16 };

    void timerCallback() override;
    juce::Rectangle<float> box() const;
    juce::Point<float> ballCentre() const;
    float ballRadius() const;
    int zoneAt (juce::Point<float>, int& numberIndex) const;
    juce::Rectangle<float> numberArea (int index) const;
    juce::String numberText (int index) const;
    juce::RangedAudioParameter& numberParam (int index) const;
    void setParam (juce::RangedAudioParameter&, float normalised);
    void dragBox (juce::Point<float>);

    KaatsProcessor& proc;
    juce::RangedAudioParameter& width;
    juce::RangedAudioParameter& height;
    juce::RangedAudioParameter& speed;
    juce::RangedAudioParameter& mix;

    int dragZone = none, dragNumber = -1;
    float dragStartValue = 0.0f;
    bool gestureW = false, gestureH = false;

    juce::uint32 seenLeft = 0, seenRight = 0, seenFloor = 0, seenCeiling = 0;
    float flashLeft = 0, flashRight = 0, flashFloor = 0, flashCeiling = 0;
    float squashX = 0, squashY = 0;

    bool havePos = false;
    juce::Point<int> lastPos;
    juce::Point<float> lastVel;
    double lastTick = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaatsEditor)
};
