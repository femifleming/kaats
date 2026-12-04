#include "PluginProcessor.h"
#include "PluginEditor.h"

KaatsProcessor::KaatsProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "kaats", layout())
{
    pWidth  = apvts.getRawParameterValue ("width");
    pHeight = apvts.getRawParameterValue ("height");
    pSpeed  = apvts.getRawParameterValue ("speed");
    pMix    = apvts.getRawParameterValue ("mix");
    delay.prepare (48000.0);
    ear.prepare (48000.0);
}

juce::AudioProcessorValueTreeState::ParameterLayout KaatsProcessor::layout()
{
    using P = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    const auto percent = [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)); };

    juce::NormalisableRange<float> speed (kaats::kMinSpeed, kaats::kMaxSpeed);
    speed.setSkewForCentre (2.5f);

    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<P> (juce::ParameterID { "width", 1 }, "Width",
                                juce::NormalisableRange<float> (kaats::kMinSize, 1.0f), 0.75f,
                                A().withLabel ("%").withStringFromValueFunction (percent)));
    l.add (std::make_unique<P> (juce::ParameterID { "height", 1 }, "Height",
                                juce::NormalisableRange<float> (kaats::kMinSize, 1.0f), 0.6f,
                                A().withLabel ("%").withStringFromValueFunction (percent)));
    l.add (std::make_unique<P> (juce::ParameterID { "speed", 1 }, "Speed", speed, 2.5f,
                                A().withLabel ("x/s").withStringFromValueFunction (
                                    [] (float v, int) { return juce::String (v, 2); })));
    l.add (std::make_unique<P> (juce::ParameterID { "mix", 1 }, "Mix",
                                juce::NormalisableRange<float> (0.0f, 1.0f), 0.35f,
                                A().withLabel ("%").withStringFromValueFunction (percent)));
    return l;
}

kaats::Params KaatsProcessor::params() const
{
    kaats::Params p;
    p.width  = pWidth->load (std::memory_order_relaxed);
    p.height = pHeight->load (std::memory_order_relaxed);
    p.speed  = pSpeed->load (std::memory_order_relaxed);
    p.mix    = pMix->load (std::memory_order_relaxed);
    return p;
}

void KaatsProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    delay.prepare (sampleRate);
    ear.prepare (sampleRate);
}

void KaatsProcessor::reset()
{
    delay.reset();
    ear.reset();
}

bool KaatsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void KaatsProcessor::knock (float x, float y)
{
    knockX.store (knockX.load (std::memory_order_relaxed) + x, std::memory_order_relaxed);
    knockY.store (knockY.load (std::memory_order_relaxed) + y, std::memory_order_relaxed);
}

void KaatsProcessor::takeKnock (float& x, float& y)
{
    x = std::clamp (knockX.exchange (0.0f, std::memory_order_relaxed), -2.0f, 2.0f);
    y = std::clamp (knockY.exchange (0.0f, std::memory_order_relaxed), -4.0f, 4.0f);
}

void KaatsProcessor::idle (float seconds)
{
    if (juce::Time::getMillisecondCounter() - lastAudio.load (std::memory_order_relaxed) < 250)
        return;                                              // the audio thread has the ball

    const juce::SpinLock::ScopedLockType lock (ballLock);
    float kx, ky;
    takeKnock (kx, ky);
    const auto p = params();
    float left = std::clamp (seconds, 0.0f, 0.1f);
    while (left > 0.0f)
    {
        const float dt = std::min (left, 0.002f);
        ball.step (dt, p, 0.0f, 0.0f, kx, ky, view);
        kx = ky = 0.0f;
        left -= dt;
    }
}

void KaatsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0)
        return;

    if (getMainBusNumInputChannels() < 2)                    // mono in: the same on both sides
        buffer.copyFrom (1, 0, buffer, 0, 0, n);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);

    lastAudio.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    const auto p = params();
    const float fb = kaats::feedbackForHeight (p.height);
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);

    const juce::SpinLock::ScopedTryLockType lock (ballLock);
    for (int start = 0; start < n;)
    {
        const int len = std::min (32, n - start);
        ear.listen (left + start, right + start, len);
        if (lock.isLocked())
        {
            float kx, ky;
            takeKnock (kx, ky);
            ball.step ((float) len / (float) sr, p, ear.takeOnset(), ear.level(), kx, ky, view);
        }
        delay.set (ball.delaySeconds, fb, p.width, kaats::toneForHeight (ball.heightInBox), p.mix);
        delay.process (left + start, right + start, len);
        start += len;
    }
}

void KaatsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void KaatsProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* KaatsProcessor::createEditor() { return new KaatsEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KaatsProcessor(); }
