#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

class KaatsProcessor : public juce::AudioProcessor
{
public:
    KaatsProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return true; }

    const juce::String getName() const override             { return "Kaats"; }
    bool acceptsMidi() const override                       { return false; }
    bool producesMidi() const override                      { return false; }
    bool isMidiEffect() const override                      { return false; }
    double getTailLengthSeconds() const override            { return 12.0; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- for the editor
    kaats::Params params() const;
    // a knock on the box: x in box-widths per second to the right, y in box-heights per second upwards
    void knock (float x, float y);
    // keeps the ball moving while the host is not running the plug-in
    void idle (float seconds);

    juce::AudioProcessorValueTreeState apvts;
    kaats::View view;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void takeKnock (float& x, float& y);

    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pHeight = nullptr;
    std::atomic<float>* pSpeed = nullptr;
    std::atomic<float>* pMix = nullptr;

    kaats::Delay delay;
    kaats::Ear ear;
    kaats::Ball ball;
    juce::SpinLock ballLock;
    std::atomic<float> knockX { 0.0f }, knockY { 0.0f };
    std::atomic<juce::uint32> lastAudio { 0 };
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaatsProcessor)
};
