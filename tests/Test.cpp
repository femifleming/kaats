// Offline checks of Kaats: the delay does what the box says, the ball behaves, nothing blows up.
// usage: KaatsTest [snapshot.png]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

#include <cstdio>
#include <random>

namespace
{
int failures = 0;

void check (bool ok, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf ("%s  %s  (%.4g, %.4g)\n", ok ? "ok  " : "FAIL", what, a, b);
    if (! ok) ++failures;
}

constexpr double kSr = 48000.0;
constexpr int kBlock = 256;

void set (KaatsProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

std::unique_ptr<KaatsProcessor> make (float width, float height, float speed, float mix)
{
    auto p = std::make_unique<KaatsProcessor>();
    p->setPlayConfigDetails (2, 2, kSr, kBlock);
    set (*p, "width", width); set (*p, "height", height); set (*p, "speed", speed); set (*p, "mix", mix);
    p->prepareToPlay (kSr, kBlock);
    return p;
}

// runs `in` (stereo, same on both sides unless inR given) through the plug-in
void run (KaatsProcessor& p, const std::vector<float>& in, std::vector<float>& outL, std::vector<float>& outR,
          const std::function<void (int)>& perBlock = {})
{
    outL.assign (in.size(), 0.0f); outR.assign (in.size(), 0.0f);
    juce::AudioBuffer<float> buf (2, kBlock);
    juce::MidiBuffer midi;
    for (size_t pos = 0; pos + kBlock <= in.size(); pos += kBlock)
    {
        if (perBlock) perBlock ((int) (pos / kBlock));
        buf.copyFrom (0, 0, in.data() + pos, kBlock);
        buf.copyFrom (1, 0, in.data() + pos, kBlock);
        p.processBlock (buf, midi);
        std::copy_n (buf.getReadPointer (0), kBlock, outL.begin() + (long) pos);
        std::copy_n (buf.getReadPointer (1), kBlock, outR.begin() + (long) pos);
    }
}

double energy (const std::vector<float>& v, double fromSec, double toSec)
{
    double e = 0.0;
    for (auto i = (size_t) (fromSec * kSr); i < (size_t) (toSec * kSr) && i < v.size(); ++i) e += (double) v[i] * v[i];
    return e;
}

double peakTime (const std::vector<float>& v, double fromSec, double toSec)
{
    size_t best = 0; float top = 0.0f;
    for (auto i = (size_t) (fromSec * kSr); i < (size_t) (toSec * kSr) && i < v.size(); ++i)
        if (std::abs (v[i]) > top) { top = std::abs (v[i]); best = i; }
    return (double) best / kSr;
}

double db (double ratio) { return 10.0 * std::log10 (ratio + 1.0e-30); }

// a short click of noise at t = 0.01 s
std::vector<float> click (double seconds)
{
    std::vector<float> in ((size_t) (seconds * kSr) / kBlock * kBlock, 0.0f);
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    for (int i = 0; i < 96; ++i) in[480 + (size_t) i] = d (rng);
    return in;
}

void testPingPong()
{
    // full width, speed 4: one crossing = 250 ms. height 0.6 -> feedback 0.57
    auto p = make (1.0f, 0.6f, 4.0f, 1.0f);
    std::vector<float> L, R;
    run (*p, click (2.0), L, R);
    const double t0 = 0.01, T = 0.25;

    const double e1L = energy (L, t0 + T - 0.02, t0 + T + 0.08), e1R = energy (R, t0 + T - 0.02, t0 + T + 0.08);
    const double e2L = energy (L, t0 + 2 * T - 0.02, t0 + 2 * T + 0.08), e2R = energy (R, t0 + 2 * T - 0.02, t0 + 2 * T + 0.08);
    const double e3L = energy (L, t0 + 3 * T - 0.02, t0 + 3 * T + 0.08), e3R = energy (R, t0 + 3 * T - 0.02, t0 + 3 * T + 0.08);
    check (e1L > 1.0e-4, "first echo is there", e1L);
    check (db (e1L / e1R) > 40.0, "first echo: left only", db (e1L / e1R));
    check (db (e2R / e2L) > 40.0, "second echo: right only", db (e2R / e2L));
    check (db (e3L / e3R) > 40.0, "third echo: left again", db (e3L / e3R));
    check (e2R < e1L && e3L < e2R, "echoes fall away", db (e2R / e1L), db (e3L / e2R));
    const double pt = peakTime (L, t0 + T - 0.05, t0 + T + 0.05);
    check (std::abs (pt - (t0 + T)) < 0.004, "first echo lands one crossing later", pt, t0 + T);
    check (energy (L, 0.05, 0.2) + energy (R, 0.05, 0.2) < 1.0e-9, "silence before the first echo");
}

void testWidth()
{
    // narrowest box: both echoes nearly in the middle, and ten times sooner
    auto p = make (0.1f, 0.6f, 0.5f, 1.0f);          // 0.1 / 0.5 = 200 ms
    std::vector<float> L, R;
    run (*p, click (1.0), L, R);
    const double e1L = energy (L, 0.19, 0.29), e1R = energy (R, 0.19, 0.29);
    check (e1L > 1.0e-5 && std::abs (db (e1L / e1R)) < 2.5, "narrow box: echo nearly centred", db (e1L / e1R));

    auto q = make (0.5f, 0.6f, 4.0f, 1.0f);          // half the width at speed 4: 125 ms
    run (*q, click (1.0), L, R);
    const double pt = peakTime (L, 0.05, 0.3);
    check (std::abs (pt - 0.135) < 0.004, "half the width, half the time", pt, 0.135);
    const double sep = db (energy (L, 0.115, 0.215) / energy (R, 0.115, 0.215));
    check (sep > 3.0 && sep < 20.0, "half width: partly to the side", sep);
}

void testFeedback()
{
    // the tail of a tall box outlasts that of a flat one
    std::vector<float> L, R;
    auto tall = make (1.0f, 1.0f, 8.0f, 1.0f);
    run (*tall, click (6.0), L, R);
    const double tallTail = energy (L, 3.0, 4.0) + energy (R, 3.0, 4.0);
    auto flat = make (1.0f, 0.1f, 8.0f, 1.0f);
    run (*flat, click (6.0), L, R);
    const double flatTail = energy (L, 3.0, 4.0) + energy (R, 3.0, 4.0);
    const double flatSecond = energy (R, 0.25, 0.3), flatFirst = energy (L, 0.125, 0.175);
    check (tallTail > 1.0e-8 && flatTail < 1.0e-12, "tall box rings, flat box stops", tallTail, flatTail);
    check (db (flatSecond / flatFirst) < -15.0, "flat box: one slap", db (flatSecond / flatFirst));
}

void testDryAndMix()
{
    auto p = make (0.75f, 0.6f, 2.5f, 0.0f);
    std::vector<float> in ((size_t) kSr / kBlock * kBlock), L, R;
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> d (-0.5f, 0.5f);
    for (auto& v : in) v = d (rng);
    run (*p, in, L, R);
    double diff = 0.0;
    for (size_t i = 0; i < in.size(); ++i) diff = std::max (diff, (double) std::abs (L[i] - in[i]));
    check (diff < 1.0e-6, "mix 0: the input, untouched", diff);
}

void testBall()
{
    auto p = make (1.0f, 1.0f, 4.0f, 0.5f);
    // two seconds of loud bursts, then silence
    std::vector<float> in ((size_t) (8.0 * kSr) / kBlock * kBlock, 0.0f), L, R;
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> d (-0.7f, 0.7f);
    for (size_t i = 0; i < (size_t) (2.0 * kSr); ++i)
        if ((i / 6000) % 2 == 0) in[i] = d (rng);

    float top = 0.0f, endOfBursts = 0.0f, atRest = 1.0f;
    const auto left0 = p->view.hitLeft.load(), right0 = p->view.hitRight.load();
    run (*p, in, L, R, [&] (int block)
    {
        const double t = block * kBlock / kSr;
        const float y = p->view.y.load();
        if (t < 2.0) top = std::max (top, y);
        if (t > 1.9 && t < 2.0) endOfBursts = y;
        if (t > 7.9) atRest = y;
        const float x = p->view.x.load();
        if (x < 0.0f || x > 1.0f || y < 0.0f || y > 1.0f || ! std::isfinite (x + y)) ++failures;
    });
    check (top > 0.5f, "sound throws the ball up", top);
    check (endOfBursts > 0.2f, "loud sound keeps it in the air", endOfBursts);
    check (atRest < 0.02f, "silence lets it come to rest", atRest);
    const int hits = (int) (p->view.hitLeft.load() - left0 + p->view.hitRight.load() - right0);
    check (std::abs (hits - 32) <= 3, "one wall per echo: 4 a second for 8 seconds", hits);
    check (p->view.toneHz.load() < 800.0f, "a ball at rest: dark echoes", p->view.toneHz.load());
}

void testKnockAndFuzz()
{
    auto p = make (0.75f, 0.9f, 2.5f, 1.0f);
    std::vector<float> in ((size_t) (20.0 * kSr) / kBlock * kBlock), L, R;
    std::mt19937 rng (11);
    std::uniform_real_distribution<float> d (-1.0f, 1.0f), u (0.0f, 1.0f);
    for (auto& v : in) v = d (rng);                          // full-scale noise

    float minMs = 1.0e9f, maxMs = 0.0f;
    run (*p, in, L, R, [&] (int block)
    {
        if (block % 7 == 0) p->knock (4.0f * d (rng), 8.0f * d (rng));
        if (block % 13 == 0)
        {
            set (*p, "width", 0.1f + 0.9f * u (rng)); set (*p, "height", 0.1f + 0.9f * u (rng));
            set (*p, "speed", 0.5f + 15.5f * u (rng)); set (*p, "mix", u (rng));
        }
        minMs = std::min (minMs, p->view.delayMs.load()); maxMs = std::max (maxMs, p->view.delayMs.load());
    });
    float peak = 0.0f; bool finite = true;
    for (size_t i = 0; i < L.size(); ++i)
    {
        finite = finite && std::isfinite (L[i]) && std::isfinite (R[i]);
        peak = std::max ({ peak, std::abs (L[i]), std::abs (R[i]) });
    }
    check (finite, "20 s of noise, knocks and wild settings: finite");
    check (peak < 8.0f, "... and bounded", peak);
    check (minMs >= 3.9f && maxMs <= 2000.1f, "delay stays inside its limits", minMs, maxMs);

    // a knock bends the time and it settles back
    auto q = make (1.0f, 0.6f, 4.0f, 1.0f);
    std::vector<float> quiet ((size_t) (4.0 * kSr) / kBlock * kBlock, 0.0f);
    float bent = 0.0f, settled = 0.0f;
    run (*q, quiet, L, R, [&] (int block)
    {
        if (block == 10) q->knock (1.0f, 0.0f);
        const double t = block * kBlock / kSr;
        if (t < 1.0) bent = std::max (bent, std::abs (q->view.delayMs.load() - 250.0f));
        if (t > 3.9) settled = std::abs (q->view.delayMs.load() - 250.0f);
    });
    check (bent > 20.0f, "a knock bends the echo time", bent);
    check (settled < 0.5f, "... and it settles again", settled);
}

void testSilenceAndState()
{
    auto p = make (0.75f, 0.6f, 2.5f, 1.0f);
    std::vector<float> L, R;
    run (*p, click (30.0), L, R);
    check (energy (L, 28.0, 30.0) + energy (R, 28.0, 30.0) < 1.0e-12, "the tail ends in silence", energy (L, 28.0, 30.0));

    set (*p, "width", 0.33f); set (*p, "height", 0.81f); set (*p, "speed", 7.0f); set (*p, "mix", 0.12f);
    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto q = make (1.0f, 1.0f, 1.0f, 1.0f);
    q->setStateInformation (state.getData(), (int) state.getSize());
    const auto a = q->params();
    check (std::abs (a.width - 0.33f) < 1.0e-4f && std::abs (a.height - 0.81f) < 1.0e-4f
           && std::abs (a.speed - 7.0f) < 1.0e-3f && std::abs (a.mix - 0.12f) < 1.0e-4f, "state comes back as saved", a.width, a.speed);
}

void testOtherRates()
{
    for (double rate : { 22050.0, 44100.0, 96000.0, 192000.0 })
    {
        KaatsProcessor p;
        p.setPlayConfigDetails (2, 2, rate, 512);
        set (p, "width", 1.0f); set (p, "speed", 4.0f); set (p, "mix", 1.0f);
        p.prepareToPlay (rate, 512);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        size_t peakAt = 0; float top = 0.0f;
        for (int block = 0; block * 512 < (int) (0.4 * rate); ++block)
        {
            buf.clear();
            if (block == 0) { buf.setSample (0, 0, 1.0f); buf.setSample (1, 0, 1.0f); }
            p.processBlock (buf, midi);
            for (int i = 0; i < 512; ++i)
                if (block > 0 && std::abs (buf.getSample (0, i)) > top) { top = std::abs (buf.getSample (0, i)); peakAt = (size_t) (block * 512 + i); }
        }
        check (std::abs ((double) peakAt / rate - 0.25) < 0.004, "250 ms at every sample rate", rate, (double) peakAt / rate);
    }
}

void testEditor (const char* snapshotPath)
{
    auto p = make (0.75f, 0.6f, 2.5f, 0.35f);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    check (ed != nullptr && ed->getWidth() == 520 && ed->getHeight() == 400, "editor opens at 520 x 400");
    auto* k = dynamic_cast<KaatsEditor*> (ed.get());

    // with no audio running the editor keeps the ball going
    const auto before = p->view.hitLeft.load() + p->view.hitRight.load();
    juce::Thread::sleep (300);
    for (int i = 0; i < 240; ++i) k->advance (1.0f / 60.0f);
    const auto walls = p->view.hitLeft.load() + p->view.hitRight.load() - before;
    check (walls >= 12 && walls <= 15, "host not running: the ball still crosses the box", (double) walls);

    p->knock (0.0f, 2.2f);
    for (int i = 0; i < 14; ++i) k->advance (1.0f / 60.0f);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    int dark = 0;
    for (int y = 0; y < img.getHeight(); y += 2)
        for (int x = 0; x < img.getWidth(); x += 2)
            if (img.getPixelAt (x, y).getBrightness() < 0.3f) ++dark;
    check (dark > 500 && dark < 20000, "it draws: a little ink on a lot of paper", dark);

    // --- the mouse. Box: centred on x = 260, floor at y = 300, at most 420 x 250.
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto ev = [&] (float x, float y, float downX, float downY, bool shift = false)
    {
        return juce::MouseEvent (src, { x, y }, shift ? juce::ModifierKeys::shiftModifier : juce::ModifierKeys(),
                                 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, k, k, juce::Time::getCurrentTime(),
                                 { downX, downY }, juce::Time::getCurrentTime(), 1, true);
    };
    const auto drag = [&] (float x0, float y0, float x1, float y1)
    {
        k->mouseDown (ev (x0, y0, x0, y0));
        k->mouseDrag (ev (x1, y1, x0, y0));
        k->mouseUp (ev (x1, y1, x0, y0));
    };

    drag (260.0f + 0.5f * 0.75f * 420.0f, 250.0f, 260.0f + 105.0f, 250.0f);      // right wall in to half width
    check (std::abs (p->params().width - 0.5f) < 0.01f, "dragging a wall sets the width", p->params().width);
    check (std::abs (p->params().height - 0.6f) < 1.0e-4f, "... and leaves the height alone", p->params().height);
    drag (260.0f - 105.0f, 250.0f, 10.0f, 250.0f);                               // left wall out as far as it goes
    check (std::abs (p->params().width - 1.0f) < 1.0e-4f, "the other wall works too, and stops at full width", p->params().width);
    drag (260.0f, 300.0f - 0.6f * 250.0f, 260.0f, 300.0f - 0.9f * 250.0f);       // ceiling up
    check (std::abs (p->params().height - 0.9f) < 0.01f, "dragging the ceiling sets the height", p->params().height);
    drag (50.0f, 300.0f - 0.9f * 250.0f, 260.0f - 84.0f, 300.0f - 50.0f);        // top left corner: both
    check (std::abs (p->params().width - 0.4f) < 0.01f && std::abs (p->params().height - 0.2f) < 0.01f,
           "a top corner does both", p->params().width, p->params().height);
    drag (260.0f, 395.0f, 400.0f, 200.0f);                                       // nothing there
    check (std::abs (p->params().width - 0.4f) < 0.01f, "dragging the paper does nothing", p->params().width);

    juce::MouseWheelDetails wheel;
    wheel.deltaX = 0.0f; wheel.deltaY = 0.25f; wheel.isReversed = false; wheel.isSmooth = false; wheel.isInertial = false;
    const float mixBefore = p->params().mix;
    k->mouseWheelMove (ev (260.0f, 200.0f, 260.0f, 200.0f), wheel);
    check (p->params().mix > mixBefore + 0.1f, "scrolling grows the ball", mixBefore, p->params().mix);

    // the numbers: width, time, feedback, mix in four columns from x = 50, each 105 wide, at y = 338
    const float speedBefore = p->params().speed;
    drag (50.0f + 105.0f + 20.0f, 360.0f, 50.0f + 105.0f + 20.0f, 300.0f);       // time up: a slower ball
    check (p->params().speed < speedBefore - 0.3f, "dragging the time up slows the ball", speedBefore, p->params().speed);
    drag (50.0f + 20.0f, 360.0f, 50.0f + 20.0f, 0.0f);                           // width all the way up
    check (std::abs (p->params().width - 1.0f) < 1.0e-4f, "dragging a number changes it", p->params().width);
    k->mouseDoubleClick (ev (50.0f + 20.0f, 360.0f, 50.0f + 20.0f, 360.0f));
    check (std::abs (p->params().width - 0.75f) < 1.0e-4f, "double-click puts it back", p->params().width);

    // a click inside the box knocks the ball
    set (*p, "height", 1.0f); set (*p, "width", 1.0f); set (*p, "speed", 4.0f);
    for (int i = 0; i < 600; ++i) k->advance (1.0f / 60.0f);                     // let it settle on the floor
    const float restY = p->view.y.load();
    k->mouseDown (ev (260.0f, 80.0f, 260.0f, 80.0f));
    k->mouseUp (ev (260.0f, 80.0f, 260.0f, 80.0f));
    float topY = 0.0f;
    for (int i = 0; i < 90; ++i)
    {
        k->advance (1.0f / 60.0f);
        topY = std::max (topY, p->view.y.load());
    }
    check (restY < 0.02f && topY > 0.3f, "a click above the ball throws it up", restY, topY);

    // the smallest box with the biggest ball still holds it
    set (*p, "height", 0.1f); set (*p, "width", 0.1f); set (*p, "mix", 1.0f);
    for (int i = 0; i < 30; ++i) k->advance (1.0f / 60.0f);
    auto small = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    int outside = 0;
    for (int y = 0; y < small.getHeight(); ++y)      // (the numbers below y = 330 are ink too)
        for (int x = 0; x < small.getWidth(); ++x)
            if (y < 330 && small.getPixelAt (x, y).getBrightness() < 0.3f && (x < 237 || x > 283 || y < 273 || y > 302)) ++outside;
    check (outside == 0, "smallest box, biggest ball: nothing sticks out", outside);

    if (snapshotPath != nullptr)
    {
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (snapshotPath);
        f.deleteFile();
        juce::FileOutputStream os (f);
        if (os.openedOk()) juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("snapshot: %s\n", f.getFullPathName().toRawUTF8());
    }
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    testPingPong();
    testWidth();
    testFeedback();
    testDryAndMix();
    testBall();
    testKnockAndFuzz();
    testSilenceAndState();
    testOtherRates();
    testEditor (argc > 1 ? argv[1] : nullptr);
    std::printf (failures == 0 ? "\nall passed\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
