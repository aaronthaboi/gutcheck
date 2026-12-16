#pragma once

#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

namespace subchoke
{
/** The 808: a sine with glide, fine tune, pitch drop, optional pre-drive and an amp envelope.

    Click-free by construction:
      - phase is continuous across every pitch change (glide, note switch, drop);
      - a retrigger while the 808 is still ringing hands the old voice to a "ghost" that keeps
        its phase and fades out over 4 ms while the new voice starts at zero phase from zero
        amplitude (a crossfade, never a jump);
      - when the 808 has fully decayed a new note simply starts at zero phase;
      - re-opening the gate on a still-ringing note swells it over at least 3 ms. */
class SubGenerator
{
public:
    struct Settings
    {
        float attackMs = 2, tailMs = 400, dropSemis = 0, dropMs = 40, glideMs = 0, drivePreDb = 0;
        bool hitMode = false;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        ghostFadeStep = (float) (1.0 / (0.004 * sr));
        reopenStep = (float) (1.0 / (0.003 * sr));
        drive.reset (sr, 0.03);
        fine.reset (sr, 0.03);
        reset();
    }

    void reset()
    {
        phase = ghostPhase = 0; amp = 0; ghostAmp = 0; ghostFade = 0; ghostInc = 0;
        dropPos = 1.0f; gateOpen = false; attacking = false;
        currentSemi = targetSemi; glideRemaining = 0;
    }

    void setSettings (const Settings& s)
    {
        set = s;
        attackStep = (float) (1.0 / juce::jmax (1.0, s.attackMs * 0.001 * sr));
        // Tail = time to fall 60 dB.
        tailCoef = (float) std::exp (std::log (0.001) / juce::jmax (1.0, s.tailMs * 0.001 * sr));
        dropStep = (float) (1.0 / juce::jmax (1.0, s.dropMs * 0.001 * sr));
        drive.setTargetValue (juce::Decibels::decibelsToGain (s.drivePreDb) - 1.0f);
    }

    /** Pitch in MIDI semitones (fractional allowed, fine tune included). Glides if glideMs > 0. */
    void setPitch (float semis)
    {
        if (std::abs (semis - targetSemi) < 1.0e-6f) return;
        targetSemi = semis;
        const double glideSamples = set.glideMs * 0.001 * sr;
        if (glideSamples < 1.0 || ! initialised)
        {
            currentSemi = semis; glideRemaining = 0;
        }
        else
        {
            glideRemaining = (int) glideSamples;
            glideStep = (targetSemi - currentSemi) / (float) glideRemaining;
        }
        initialised = true;
    }

    /** Fine tune in cents, smoothed (independent of glide). */
    void setFineTune (float cents) { fine.setTargetValue (cents * 0.01f); }

    /** A new hit (pick attack or MIDI note-on). velocity 0..1 */
    void trigger (float velocity = 1.0f)
    {
        if (amp > 1.0e-4f)
        {
            // Hand the ringing voice to the ghost and fade it out.
            ghostPhase = phase; ghostAmp = amp * peak; ghostFade = 1.0f; ghostInc = lastInc;
        }
        phase = 0; amp = 0; attacking = true; peak = velocity; reopenRamp = false;
        dropPos = set.dropSemis > 0.0f ? 0.0f : 1.0f;
    }

    /** Gate mode: open/close follows the detector. Opening from silence starts a new note. */
    void setGate (bool open, float velocity = 1.0f)
    {
        if (open && ! gateOpen)
        {
            if (amp < 1.0e-3f) { phase = 0; amp = 0; peak = velocity; reopenRamp = false; }
            else { peak = juce::jmax (peak, velocity); reopenRamp = true; }
            attacking = true;
            dropPos = set.dropSemis > 0.0f ? 0.0f : 1.0f;
        }
        gateOpen = open;
    }

    bool isSounding() const noexcept { return amp > 1.0e-4f || ghostFade > 0.0f; }

    inline float process() noexcept
    {
        if (glideRemaining > 0)
        {
            currentSemi += glideStep;
            if (--glideRemaining == 0) currentSemi = targetSemi;
        }

        float semi = currentSemi + fine.getNextValue();
        if (dropPos < 1.0f)
        {
            const float r = 1.0f - dropPos;
            semi += set.dropSemis * r * r;
            dropPos = juce::jmin (1.0f, dropPos + dropStep);
        }

        const double freq = 440.0 * std::exp2 ((semi - 69.0) / 12.0);
        const double inc = juce::jmin (0.45, freq / sr);
        lastInc = inc;

        // Amp envelope
        if (attacking)
        {
            // Swelling a note that is still ringing: never faster than 3 ms, otherwise a short
            // Attack would be an instant volume jump mid-cycle (= click).
            amp += reopenRamp ? juce::jmin (attackStep, reopenStep) : attackStep;
            if (amp >= 1.0f) { amp = 1.0f; attacking = false; }
        }
        else if (set.hitMode || ! gateOpen)
        {
            amp *= tailCoef;
            if (amp < 1.0e-5f) amp = 0.0f;
        }

        const float g = drive.getNextValue();
        float out = shape ((float) std::sin (phase * juce::MathConstants<double>::twoPi), g) * amp * peak;
        phase += inc; if (phase >= 1.0) phase -= 1.0;

        if (ghostFade > 0.0f)
        {
            out += shape ((float) std::sin (ghostPhase * juce::MathConstants<double>::twoPi), g) * ghostAmp * ghostFade;
            ghostPhase += ghostInc; if (ghostPhase >= 1.0) ghostPhase -= 1.0;
            ghostFade -= ghostFadeStep;
            ghostAmp *= tailCoef;
        }
        return out;
    }

    float getCurrentSemi() const noexcept { return currentSemi; }

private:
    static inline float shape (float s, float g) noexcept
    {
        // g = 0 -> clean sine; otherwise tanh saturation normalised back to unit peak.
        if (g < 1.0e-3f) return s;
        return std::tanh (g * s) / std::tanh (g);
    }

    double sr = 48000;
    Settings set;
    double phase = 0, ghostPhase = 0, ghostInc = 0, lastInc = 0;
    float amp = 0, peak = 1, ghostAmp = 0, ghostFade = 0, ghostFadeStep = 0.01f;
    float attackStep = 0.01f, tailCoef = 0.999f, dropStep = 0.001f, dropPos = 1.0f;
    float currentSemi = 28, targetSemi = 28, glideStep = 0;
    int glideRemaining = 0;
    bool gateOpen = false, attacking = false, initialised = false, reopenRamp = false;
    float reopenStep = 0.007f;
    juce::SmoothedValue<float> drive, fine;
};
} // namespace subchoke
