#pragma once

#include <cmath>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace subchoke
{
/** Minimal transposed-direct-form-II biquad (zero latency, no allocation). */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void setLowPass (double sr, double fc, double q = 0.70710678)
    {
        fc = juce::jlimit (5.0, sr * 0.45, fc);
        const double w = 2.0 * juce::MathConstants<double>::pi * fc / sr;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = (float) ((1.0 - cw) * 0.5 / a0);
        b1 = (float) ((1.0 - cw) / a0);
        b2 = b0;
        a1 = (float) (-2.0 * cw / a0);
        a2 = (float) ((1.0 - alpha) / a0);
    }
    void reset() { z1 = z2 = 0; }
    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

/** Guitar trigger: low-pass (4th-order Butterworth, IIR) -> envelope -> threshold with hysteresis.
    Also detects new pick attacks inside a sustained riff (for Hit mode) by comparing the
    envelope against its recent low point, so palm-muted chugs retrigger even if the gate never closes. */
class Detector
{
public:
    struct Settings { float cutoffHz = 150, thresholdDb = -36, hysteresisDb = 6; };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        auto coef = [this] (double ms) { return (float) std::exp (-1.0 / (ms * 0.001 * sr)); };
        fastAtt = coef (0.5);  fastRel = coef (25.0);
        valleyRise = 1.0f - coef (40.0);
        minRetrigSamples = (int) (0.045 * sr);
        lastCutoff = -1;
        reset();
    }

    void reset()
    {
        lp1.reset(); lp2.reset();
        fast = valley = 0; gate = false; armed = true; sinceTrig = 1 << 30;
    }

    void setSettings (const Settings& s)
    {
        if (std::abs (s.cutoffHz - lastCutoff) > 0.01f)
        {
            lp1.setLowPass (sr, s.cutoffHz, 0.5411961);
            lp2.setLowPass (sr, s.cutoffHz, 1.3065630);
            lastCutoff = s.cutoffHz;
        }
        openLevel  = juce::Decibels::decibelsToGain (s.thresholdDb);
        closeLevel = juce::Decibels::decibelsToGain (s.thresholdDb - std::max (0.0f, s.hysteresisDb));
    }

    struct Out { bool gate; bool onset; };

    /** Feed one mono sample. onset = a new pick attack was detected on this sample. */
    inline Out process (float x) noexcept
    {
        const float v = std::abs (lp2.process (lp1.process (x)));
        fast = v > fast ? fastAtt * fast + (1 - fastAtt) * v : fastRel * fast + (1 - fastRel) * v;
        // valley: drops with the envelope instantly, climbs back only slowly -> a new pick attack
        // stands out against it even when the previous chug hasn't died away.
        if (fast < valley) valley = fast; else valley += (fast - valley) * valleyRise;
        if (sinceTrig < (1 << 30)) ++sinceTrig;

        bool onset = false;
        if (! gate && fast > openLevel)
        {
            gate = true;
            onset = true;
        }
        else if (gate && fast < closeLevel)
        {
            gate = false;
        }

        // Re-attack inside an open gate: envelope jumps ~8 dB above its recent valley.
        if (gate && ! onset && armed && sinceTrig > minRetrigSamples && fast > openLevel && fast > 2.5f * valley)
            onset = true;

        if (onset) { armed = false; sinceTrig = 0; }
        if (! armed && fast < 1.5f * valley) armed = true;

        return { gate, onset };
    }

    float getEnvelope() const noexcept { return fast; }

private:
    double sr = 48000;
    Biquad lp1, lp2;
    float lastCutoff = -1;
    float fast = 0, valley = 0, fastAtt = 0, fastRel = 0, valleyRise = 0.001f;
    float openLevel = 0.01f, closeLevel = 0.005f;
    bool gate = false, armed = true;
    int sinceTrig = 1 << 30, minRetrigSamples = 2000;
};

/** Sidechain (kick) ducker: when the kick input passes -30 dBFS the 808 is pulled down by
    Depth within ~0.5 ms, then recovers over Release. */
class Ducker
{
public:
    void prepare (double sampleRate) { sr = sampleRate; env = 0; attCoef = 1.0f - (float) std::exp (-1.0 / (0.0005 * sr)); }
    void reset() { env = 0; }
    void setRelease (float ms) { relCoef = (float) std::exp (-1.0 / (juce::jmax (1.0f, ms) * 0.001 * sr / 4.6)); }

    /** Returns duck amount 0..1 (1 = full depth). */
    inline float process (float sidechainPeak) noexcept
    {
        if (sidechainPeak > threshold) env += (1.0f - env) * attCoef;
        else                            env *= relCoef;
        return env;
    }
private:
    double sr = 48000;
    float env = 0, attCoef = 0.5f, relCoef = 0.99f;
    const float threshold = 0.0316f; // -30 dBFS
};
} // namespace subchoke
