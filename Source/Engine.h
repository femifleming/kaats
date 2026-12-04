// Kaats: a ping pong delay that is a ball in a box.
//
// The box is the delay:
//   width   how far apart the two walls are: the stereo spread of the echoes, and (with the ball's
//           speed) the time between them. The ball crosses the box once per echo, so pushing the
//           walls together makes the echoes come faster, and slide up in pitch while it happens.
//   height  how much room the ball has: the feedback. A tall box rings long and the ball bounces
//           high off its floor; a flat one gives a single slap.
//   ball    its height in the box is the brightness of the echoes. Sound throws it up (every
//           onset is a hit, loud sound holds it in the air) and gravity brings it down, so a tail
//           grows darker as it dies away. Its size is the mix.
//   shake   knocking the box (dragging the plug-in window, clicking inside the box) throws the
//           ball off its pace for a moment: the echo time wobbles like a tape and settles again.
//
// No JUCE in here: plain C++, one instance per plug-in.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace kaats
{
constexpr float kMinSize   = 0.1f;    // smallest box width / height
constexpr float kMaxDelay  = 2.0f;    // seconds
constexpr float kMinDelay  = 0.004f;
constexpr float kMinSpeed  = 0.5f;    // crossings of a full-width box per second
constexpr float kMaxSpeed  = 16.0f;
constexpr float kMaxFeedback = 0.95f;

inline float feedbackForHeight (float h)       { return kMaxFeedback * std::clamp (h, 0.0f, 1.0f); }
inline float delayFor (float width, float speed)
{
    return std::clamp (std::max (width, kMinSize) / std::max (speed, 0.01f), kMinDelay, kMaxDelay);
}
// the ball's place between floor (0) and ceiling (1) as the cutoff of the echoes
inline float toneForHeight (float yn)          { return 700.0f * std::pow (26.0f, std::clamp (yn, 0.0f, 1.0f)); }

struct Params
{
    float width  = 0.75f;   // kMinSize..1
    float height = 0.6f;    // kMinSize..1
    float speed  = 2.5f;    // kMinSpeed..kMaxSpeed
    float mix    = 0.35f;   // 0..1
};

// What the editor draws. Written by whoever steps the ball, read by the message thread.
struct View
{
    std::atomic<float> x { 0.5f };        // 0 left wall .. 1 right wall
    std::atomic<float> y { 0.0f };        // 0 floor .. 1 ceiling (of the box as it is now)
    std::atomic<float> delayMs { 300.0f };
    std::atomic<float> toneHz { 700.0f };
    std::atomic<uint32_t> hitLeft { 0 }, hitRight { 0 }, hitFloor { 0 }, hitCeiling { 0 };
};

// The ball. Stepped at control rate by the audio thread, or by the editor while the host is not
// running the plug-in, never by both at once (the processor guards it).
class Ball
{
public:
    void reset()
    {
        phase = 0.5f; ideal = 0.5f; y = 0.0f; vy = 0.0f; wob = 0.0f; wobV = 0.0f;
        sinceLock = 100.0f;
    }

    // onset: 0 (none) .. 1 (hard hit); level: 0..1 how loud the input is; nx, ny: a knock on the box
    void step (float dt, const Params& p, float onset, float level, float nx, float ny, View& view)
    {
        const float h = std::clamp (p.height, kMinSize, 1.0f);
        const float fb = feedbackForHeight (h);

        // --- across: the clock. One crossing per echo; a knock makes it wobble (a damped spring
        // around its proper pace)
        const float dir = phase < 1.0f ? 1.0f : -1.0f;
        wob = std::clamp (wob + dir * nx * 0.35f, -0.45f, 0.6f);
        const float k = 190.0f, c = 6.5f;                       // ~2.2 Hz, rings a few times
        wobV += (-k * wob - c * wobV) * dt;
        wob  += wobV * dt;
        if (std::abs (wob) < 1.0e-5f && std::abs (wobV) < 1.0e-4f) { wob = 0.0f; wobV = 0.0f; }

        const float T = delayFor (p.width, p.speed) / (1.0f + wob);
        delaySeconds = std::clamp (T, kMinDelay, kMaxDelay);
        const float rate = 1.0f / delaySeconds;                 // crossings per second

        // the echo of a hit leaves the left side one crossing later, the right side two later,
        // and so on: 'ideal' is where a ball served from the right wall at the hit would be
        sinceLock += dt;
        if (onset > 0.0f && sinceLock > 2.0f * delaySeconds)
        {
            ideal = 1.0f;
            sinceLock = 0.0f;
        }
        ideal = wrap2 (ideal + rate * dt);

        // the ball we show catches up with it without ever turning round in mid-air
        float err = ideal - phase;
        if (err > 1.0f) err -= 2.0f;
        if (err < -1.0f) err += 2.0f;
        const float chase = std::clamp (err * 6.0f, -0.85f * rate, 0.85f * rate);
        const float before = phase;
        phase += (rate + chase) * dt;
        if (before < 1.0f && phase >= 1.0f) view.hitRight.fetch_add (1, std::memory_order_relaxed);
        if (phase >= 2.0f) { phase -= 2.0f; view.hitLeft.fetch_add (1, std::memory_order_relaxed); }

        // --- up and down: the tone. y is in box-heights of a full box, so a flat box has a low
        // ceiling. Onsets hit the ball upwards, loudness carries it, gravity takes it back.
        const float g = 2.6f;
        if (onset > 0.0f)
        {
            const float apex = (0.35f + 0.75f * onset) * std::max (h, 0.35f);
            vy = std::max (vy, std::sqrt (2.0f * g * apex));
        }
        vy += ny;
        vy = std::clamp (vy, -6.0f, 6.0f);
        const float lift = 1.25f * g * level * level;
        vy += (lift - g - 0.5f * vy) * dt;
        y += vy * dt;

        if (y <= 0.0f)
        {
            y = 0.0f;
            if (vy < -0.25f)
            {
                view.hitFloor.fetch_add (1, std::memory_order_relaxed);
                vy = -vy * (0.45f + 0.5f * fb);                 // more feedback, more bounce
            }
            else if (vy < 0.0f) vy = 0.0f;                      // rolls along the floor
        }
        else if (y >= h)
        {
            y = h;
            if (vy > 0.25f) view.hitCeiling.fetch_add (1, std::memory_order_relaxed);
            if (vy > 0.0f) vy = -vy * 0.5f;
        }

        heightInBox = y / h;
        view.x.store (phase < 1.0f ? phase : 2.0f - phase, std::memory_order_relaxed);
        view.y.store (heightInBox, std::memory_order_relaxed);
        view.delayMs.store (delaySeconds * 1000.0f, std::memory_order_relaxed);
        view.toneHz.store (toneForHeight (heightInBox), std::memory_order_relaxed);
    }

    float delaySeconds = 0.3f;
    float heightInBox = 0.0f;

private:
    static float wrap2 (float v) { while (v >= 2.0f) v -= 2.0f; while (v < 0.0f) v += 2.0f; return v; }

    float phase = 0.5f;      // 0..1 moving right, 1..2 moving left
    float ideal = 0.5f;
    float y = 0.0f, vy = 0.0f;
    float wob = 0.0f, wobV = 0.0f;
    float sinceLock = 100.0f;
};

// The delay itself: two lines feeding each other, read at the ball's crossing time.
class Delay
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        size = 1;
        while (size < (int) (sr * (kMaxDelay + 0.25f)) + 8) size <<= 1;
        mask = size - 1;
        a.assign ((size_t) size, 0.0f);
        b.assign ((size_t) size, 0.0f);
        smooth = 1.0f - std::exp (-1.0f / (0.06f * sr));       // the walls move like tape, not like a switch
        fast   = 1.0f - std::exp (-1.0f / (0.02f * sr));
        hpCoef = 1.0f - std::exp (-2.0f * 3.14159265f * 90.0f / sr);
        reset();
    }

    void reset()
    {
        std::fill (a.begin(), a.end(), 0.0f);
        std::fill (b.begin(), b.end(), 0.0f);
        pos = 0; snap = true;
        lpA = lpB = lp2A = lp2B = hpA = hpB = 0.0f;
    }

    // targets for this stretch of samples
    void set (float delaySeconds, float feedback, float width, float toneHz, float mix)
    {
        tDelay = std::clamp (delaySeconds, kMinDelay, kMaxDelay) * sr;
        tFb = std::clamp (feedback, 0.0f, kMaxFeedback);
        const float th = std::clamp (width, 0.0f, 1.0f) * 0.78539816f;   // 0 = both in the middle, 1 = hard left / right
        tNear = std::cos (0.78539816f - th);
        tFar  = std::sin (0.78539816f - th);
        tLp = 1.0f - std::exp (-2.0f * 3.14159265f * std::clamp (toneHz, 200.0f, 0.45f * sr) / sr);
        const float m = std::clamp (mix, 0.0f, 1.0f);
        tDry = std::min (1.0f, 2.0f * (1.0f - m));
        tWet = std::min (1.0f, 2.0f * m);
        if (snap)
        {
            delay = tDelay; fb = tFb; nearG = tNear; farG = tFar; lp = tLp; dry = tDry; wet = tWet;
            snap = false;
        }
    }

    void process (float* left, float* right, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            delay += (tDelay - delay) * smooth;
            fb    += (tFb - fb) * fast;
            nearG += (tNear - nearG) * fast;
            farG  += (tFar - farG) * fast;
            lp    += (tLp - lp) * fast;
            dry   += (tDry - dry) * fast;
            wet   += (tWet - wet) * fast;

            const float inL = left[i], inR = right[i];
            float ea = read (a, delay), eb = read (b, delay);

            // the tone of the ball, and a little low cut so long tails do not turn to mud
            lpA += (ea - lpA) * lp;  lp2A += (lpA - lp2A) * lp;  ea = lp2A;
            lpB += (eb - lpB) * lp;  lp2B += (lpB - lp2B) * lp;  eb = lp2B;
            hpA += (ea - hpA) * hpCoef;  ea -= hpA;
            hpB += (eb - hpB) * hpCoef;  eb -= hpB;

            a[(size_t) pos] = soft (0.5f * (inL + inR) + fb * eb) + 1.0e-20f;
            b[(size_t) pos] = soft (fb * ea) + 1.0e-20f;
            pos = (pos + 1) & mask;

            left[i]  = dry * inL + wet * (nearG * ea + farG * eb);
            right[i] = dry * inR + wet * (farG * ea + nearG * eb);
        }
    }

private:
    static float soft (float v)      // clean below 1, never past 3
    {
        const float m = std::abs (v);
        if (m <= 1.0f) return v;
        const float o = 1.0f + 2.0f * std::tanh ((m - 1.0f) * 0.5f);
        return v < 0.0f ? -o : o;
    }

    float read (const std::vector<float>& buf, float d) const
    {
        const float rp = (float) pos - d;
        const float fl = std::floor (rp);
        const float t = rp - fl;
        const int i1 = ((int) fl) & mask;
        const float y0 = buf[(size_t) ((i1 - 1) & mask)], y1 = buf[(size_t) i1];
        const float y2 = buf[(size_t) ((i1 + 1) & mask)], y3 = buf[(size_t) ((i1 + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    std::vector<float> a, b;
    int size = 1, mask = 0, pos = 0;
    float sr = 48000.0f;
    bool snap = true;
    float smooth = 0.001f, fast = 0.001f, hpCoef = 0.01f;
    float tDelay = 14400.0f, tFb = 0.5f, tNear = 1.0f, tFar = 0.0f, tLp = 0.5f, tDry = 1.0f, tWet = 0.7f;
    float delay = 14400.0f, fb = 0.5f, nearG = 1.0f, farG = 0.0f, lp = 0.5f, dry = 1.0f, wet = 0.7f;
    float lpA = 0, lpB = 0, lp2A = 0, lp2B = 0, hpA = 0, hpB = 0;
};

// Hears the input for the ball: when something starts, and how loud it is.
class Ear
{
public:
    void prepare (double sampleRate)
    {
        const float sr = (float) sampleRate;
        atkF = 1.0f - std::exp (-1.0f / (0.001f * sr));  relF = 1.0f - std::exp (-1.0f / (0.05f * sr));
        atkS = 1.0f - std::exp (-1.0f / (0.06f * sr));   relS = 1.0f - std::exp (-1.0f / (0.3f * sr));
        holdSamples = (int) (0.07f * sr);
        reset();
    }

    void reset() { envF = envS = 0.0f; hold = 0; onset = 0.0f; }

    void listen (const float* left, const float* right, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = 0.5f * std::abs (left[i] + right[i]);
            envF += (v - envF) * (v > envF ? atkF : relF);
            envS += (v - envS) * (v > envS ? atkS : relS);
            if (hold > 0) --hold;
            else if (envF > 2.0f * envS + 2.0e-4f)
            {
                onset = std::max (onset, loud (envF));
                hold = holdSamples;
            }
        }
    }

    // strongest onset since the last call, 0 if none
    float takeOnset() { const float o = onset; onset = 0.0f; return o > 0.0f ? std::max (o, 0.05f) : 0.0f; }
    float level() const { return loud (envS); }

private:
    static float loud (float env)    // -48 dB .. -6 dB as 0..1
    {
        const float db = 20.0f * std::log10 (env + 1.0e-9f);
        return std::clamp ((db + 48.0f) / 42.0f, 0.0f, 1.0f);
    }

    float atkF = 0, relF = 0, atkS = 0, relS = 0;
    float envF = 0, envS = 0, onset = 0;
    int hold = 0, holdSamples = 3000;
};
}
