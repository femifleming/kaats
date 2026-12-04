#include "PluginEditor.h"

namespace
{
const juce::Colour paper { 0xfff3f2ee };
const juce::Colour ink   { 0xff141414 };
const juce::Colour faint { 0xff9d9b95 };

constexpr int   kW = 520, kH = 400;
constexpr float kCentreX = 260.0f, kFloorY = 300.0f;      // the floor stays where it is
constexpr float kMaxW = 420.0f, kMaxH = 250.0f;
constexpr float kGrab = 7.0f;
constexpr float kNumbersY = 338.0f;
const char* const kLabels[] = { "width", "time", "feedback", "mix" };

juce::Font font (float size) { return juce::Font (juce::FontOptions (size)); }
}

KaatsEditor::KaatsEditor (KaatsProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      width (*p.apvts.getParameter ("width")),
      height (*p.apvts.getParameter ("height")),
      speed (*p.apvts.getParameter ("speed")),
      mix (*p.apvts.getParameter ("mix"))
{
    setOpaque (true);
    setSize (kW, kH);
    seenLeft = proc.view.hitLeft.load();
    seenRight = proc.view.hitRight.load();
    seenFloor = proc.view.hitFloor.load();
    seenCeiling = proc.view.hitCeiling.load();
    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

KaatsEditor::~KaatsEditor()
{
    stopTimer();
    if (gestureW) width.endChangeGesture();
    if (gestureH) height.endChangeGesture();
    if (dragNumber >= 0) numberParam (dragNumber).endChangeGesture();
}

// ---------------------------------------------------------------- geometry

juce::Rectangle<float> KaatsEditor::box() const
{
    const auto p = proc.params();
    const float w = std::round (p.width * kMaxW), h = std::round (p.height * kMaxH);
    return { std::round (kCentreX - 0.5f * w) + 0.5f, kFloorY - h + 0.5f, w, h };
}

float KaatsEditor::ballRadius() const { return 3.0f + 11.0f * proc.params().mix; }

juce::Point<float> KaatsEditor::ballCentre() const
{
    const auto b = box();
    const float r = std::min (ballRadius(), 0.5f * std::min (b.getWidth(), b.getHeight()) - 1.0f);
    return { b.getX() + r + proc.view.x.load() * (b.getWidth() - 2.0f * r),
             b.getBottom() - r - proc.view.y.load() * (b.getHeight() - 2.0f * r) };
}

juce::Rectangle<float> KaatsEditor::numberArea (int index) const
{
    const float left = kCentreX - 0.5f * kMaxW, col = kMaxW / 4.0f;
    return { left + col * (float) index, kNumbersY, col, 44.0f };
}

juce::RangedAudioParameter& KaatsEditor::numberParam (int index) const
{
    switch (index)
    {
        case 0:  return width;
        case 1:  return speed;
        case 2:  return height;
        default: return mix;
    }
}

juce::String KaatsEditor::numberText (int index) const
{
    const auto p = proc.params();
    switch (index)
    {
        case 0: return juce::String (juce::roundToInt (p.width * 100.0f));
        case 1:
        {
            const float ms = kaats::delayFor (p.width, p.speed) * 1000.0f;
            return ms < 1000.0f ? juce::String (juce::roundToInt (ms)) + " ms"
                                : juce::String (ms / 1000.0f, 2) + " s";
        }
        case 2:  return juce::String (juce::roundToInt (kaats::feedbackForHeight (p.height) * 100.0f));
        default: return juce::String (juce::roundToInt (p.mix * 100.0f));
    }
}

int KaatsEditor::zoneAt (juce::Point<float> pt, int& numberIndex) const
{
    numberIndex = -1;
    for (int i = 0; i < 4; ++i)
        if (numberArea (i).contains (pt)) { numberIndex = i; return number; }

    const auto b = box();
    if (! b.expanded (kGrab).contains (pt))
        return none;

    int z = none;
    if (std::abs (pt.x - b.getX()) <= kGrab)      z |= wallLeft;
    if (std::abs (pt.x - b.getRight()) <= kGrab)  z |= wallRight;
    if (std::abs (pt.y - b.getY()) <= kGrab)      z |= ceiling;
    return z != none ? z : inside;
}

// ---------------------------------------------------------------- mouse

void KaatsEditor::setParam (juce::RangedAudioParameter& p, float normalised)
{
    normalised = juce::jlimit (0.0f, 1.0f, normalised);
    if (! juce::approximatelyEqual (normalised, p.getValue()))
        p.setValueNotifyingHost (normalised);
}

void KaatsEditor::mouseMove (const juce::MouseEvent& e)
{
    int n;
    const int z = zoneAt (e.position, n);
    using C = juce::MouseCursor;
    const bool side = (z & (wallLeft | wallRight)) != 0, top = (z & ceiling) != 0;
    if (side && top)      setMouseCursor (z & wallLeft ? C::TopLeftCornerResizeCursor : C::TopRightCornerResizeCursor);
    else if (side)        setMouseCursor (C::LeftRightResizeCursor);
    else if (top)         setMouseCursor (C::UpDownResizeCursor);
    else if (z == number) setMouseCursor (C::UpDownResizeCursor);
    else if (z == inside) setMouseCursor (C::PointingHandCursor);
    else                  setMouseCursor (C::NormalCursor);
}

void KaatsEditor::dragBox (juce::Point<float> pt)
{
    if (gestureW)
        setParam (width, width.convertTo0to1 (juce::jlimit (kaats::kMinSize, 1.0f, 2.0f * std::abs (pt.x - kCentreX) / kMaxW)));
    if (gestureH)
        setParam (height, height.convertTo0to1 (juce::jlimit (kaats::kMinSize, 1.0f, (kFloorY - pt.y) / kMaxH)));
}

void KaatsEditor::mouseDown (const juce::MouseEvent& e)
{
    int n;
    dragZone = zoneAt (e.position, n);
    dragNumber = -1;

    if (dragZone == number)
    {
        dragNumber = n;
        dragStartValue = numberParam (n).getValue();
        numberParam (n).beginChangeGesture();
    }
    else if (dragZone == inside)
    {
        // a knock: the ball goes towards where the box was hit
        const auto b = ballCentre();
        proc.knock (juce::jlimit (-1.5f, 1.5f, 2.5f * (e.position.x - b.x) / kMaxW),
                    juce::jlimit (-3.5f, 3.5f, 5.0f * (b.y - e.position.y) / kMaxH));
    }
    else if (dragZone != none)
    {
        if (dragZone & (wallLeft | wallRight)) { gestureW = true; width.beginChangeGesture(); }
        if (dragZone & ceiling)                { gestureH = true; height.beginChangeGesture(); }
    }
}

void KaatsEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragNumber >= 0)
    {
        // up is more; for the time that means a slower ball
        float delta = (float) -e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 1200.0f : 220.0f);
        if (dragNumber == 1) delta = -delta;
        setParam (numberParam (dragNumber), dragStartValue + delta);
    }
    else
        dragBox (e.position);
}

void KaatsEditor::mouseUp (const juce::MouseEvent&)
{
    if (dragNumber >= 0) numberParam (dragNumber).endChangeGesture();
    if (gestureW) width.endChangeGesture();
    if (gestureH) height.endChangeGesture();
    gestureW = gestureH = false;
    dragNumber = -1;
    dragZone = none;
}

void KaatsEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    int n;
    if (zoneAt (e.position, n) == number)
    {
        auto& p = numberParam (n);
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.getDefaultValue());
        p.endChangeGesture();
    }
}

void KaatsEditor::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float d = (w.isReversed ? -w.deltaY : w.deltaY) * 0.6f;
    if (std::abs (d) > 1.0e-4f)
        setParam (mix, mix.getValue() + d);
}

// ---------------------------------------------------------------- time

void KaatsEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = juce::jlimit (0.001f, 0.1f, (float) ((now - lastTick) * 0.001));
    lastTick = now;

    // the box is carried by its window: the ball stays behind when it is moved
    if (isShowing())
    {
        const auto pos = getScreenPosition();
        if (havePos)
        {
            const juce::Point<float> vel ((float) (pos.x - lastPos.x) / dt, (float) (pos.y - lastPos.y) / dt);
            const auto dv = vel - lastVel;
            if (std::abs (dv.x) > 120.0f || std::abs (dv.y) > 120.0f)
                proc.knock (juce::jlimit (-1.2f, 1.2f, -0.3f * dv.x / kMaxW),
                            juce::jlimit (-3.0f, 3.0f, 0.3f * dv.y / kMaxH));
            lastVel = vel;
        }
        lastPos = pos;
        havePos = true;
    }

    advance (dt);
    repaint();
}

void KaatsEditor::advance (float dt)
{
    proc.idle (dt);

    const auto take = [] (std::atomic<uint32_t>& counter, juce::uint32& seen)
    {
        const auto v = counter.load (std::memory_order_relaxed);
        const bool hit = v != seen;
        seen = v;
        return hit;
    };
    if (take (proc.view.hitLeft, seenLeft))       { flashLeft = 1.0f;  squashX = 1.0f; }
    if (take (proc.view.hitRight, seenRight))     { flashRight = 1.0f; squashX = 1.0f; }
    if (take (proc.view.hitFloor, seenFloor))     { flashFloor = 1.0f; squashY = 1.0f; }
    if (take (proc.view.hitCeiling, seenCeiling)) { flashCeiling = 1.0f; squashY = 1.0f; }

    const float fade = std::exp (-dt / 0.09f), spring = std::exp (-dt / 0.06f);
    flashLeft *= fade; flashRight *= fade; flashFloor *= fade; flashCeiling *= fade;
    squashX *= spring; squashY *= spring;
}

// ---------------------------------------------------------------- paint

void KaatsEditor::paint (juce::Graphics& g)
{
    g.fillAll (paper);

    // the box: four hairlines, each a little heavier for a moment when the ball meets it
    const auto b = box();
    g.setColour (ink);
    const auto wall = [&g] (float x1, float y1, float x2, float y2, float flash)
    {
        g.drawLine (x1, y1, x2, y2, 1.0f + 2.0f * flash);
    };
    wall (b.getX(), b.getY(), b.getX(), b.getBottom(), flashLeft);
    wall (b.getRight(), b.getY(), b.getRight(), b.getBottom(), flashRight);
    wall (b.getX(), b.getY(), b.getRight(), b.getY(), flashCeiling);
    wall (b.getX(), b.getBottom(), b.getRight(), b.getBottom(), flashFloor);

    // the ball
    const auto c = ballCentre();
    const float r = std::min (ballRadius(), 0.5f * std::min (b.getWidth(), b.getHeight()) - 1.0f);
    const float sx = 1.0f - 0.28f * squashX + 0.16f * squashY;
    const float sy = 1.0f - 0.28f * squashY + 0.16f * squashX;
    g.fillEllipse (c.x - r * sx, c.y - r * sy, 2.0f * r * sx, 2.0f * r * sy);

    // four numbers
    for (int i = 0; i < 4; ++i)
    {
        const auto a = numberArea (i);
        g.setColour (faint);
        g.setFont (font (10.5f));
        g.drawText (kLabels[i], a.withHeight (14.0f), juce::Justification::centredLeft, false);
        g.setColour (ink);
        g.setFont (font (15.0f));
        g.drawText (numberText (i), a.withTrimmedTop (16.0f).withHeight (20.0f), juce::Justification::centredLeft, false);
    }

    g.setColour (faint);
    g.setFont (font (10.5f));
    g.drawText ("kaats", juce::Rectangle<float> (kCentreX - 0.5f * kMaxW, 16.0f, 80.0f, 14.0f), juce::Justification::centredLeft, false);
}
