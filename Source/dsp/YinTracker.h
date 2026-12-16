#pragma once

#include "Detector.h"
#include <vector>
#include <cmath>

namespace subchoke
{
/** Studio-only "Track" note source: YIN pitch detection on the low string, snapped to the
    nearest semitone. Works on a ~4 kHz decimated copy of the input to stay cheap. Needs about
    two periods of the lowest note (B0 ~ 31 Hz), so the plugin delays the audio by
    getLatencySamples() to line the detected pitch up with the notes it belongs to. */
class YinTracker
{
public:
    static constexpr double analysisRate = 4000.0;
    static constexpr double minFreq = 29.0, maxFreq = 400.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        decim = juce::jmax (1, (int) std::lround (sr / analysisRate));
        const double rate = sr / decim;
        tauMax = (int) std::ceil (rate / minFreq);
        tauMin = juce::jmax (2, (int) std::floor (rate / maxFreq));
        window = tauMax;
        size = window + tauMax;
        ring.assign ((size_t) (size * 2), 0.0f);   // doubled so a window is always contiguous
        diff.assign ((size_t) tauMax + 2, 0.0f);
        aa1.setLowPass (sr, rate * 0.4, 0.5411961);
        aa2.setLowPass (sr, rate * 0.4, 1.3065630);
        hop = juce::jmax (1, (int) (rate * 0.004));
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        writePos = 0; decimCount = 0; hopCount = 0; lastNote = -1; candidate = -1; candidateCount = 0;
        aa1.reset(); aa2.reset();
    }

    /** Base-rate samples of audio delay the plugin should add when tracking is on. */
    int getLatencySamples() const { return size * decim; }

    /** Feed one mono base-rate sample. */
    inline void push (float x) noexcept
    {
        const float y = aa2.process (aa1.process (x));
        if (++decimCount < decim) return;
        decimCount = 0;
        ring[(size_t) writePos] = y;
        ring[(size_t) (writePos + size)] = y;
        writePos = (writePos + 1) % size;
        if (++hopCount >= hop) { hopCount = 0; analyse(); }
    }

    /** Last stable detected MIDI note, or -1 if none yet. */
    int getNote() const noexcept { return lastNote; }

private:
    void analyse() noexcept
    {
        const float* buf = ring.data() + writePos; // oldest sample first, 'size' samples long

        float energy = 0;
        for (int i = 0; i < size; ++i) energy += buf[i] * buf[i];
        if (energy / (float) size < 1.0e-6f) { candidateCount = 0; return; } // ~ -60 dBFS: silence

        // Difference function d(tau) and cumulative-mean-normalised d'(tau)
        float running = 0;
        int best = -1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float d = 0;
            for (int i = 0; i < window; ++i)
            {
                const float delta = buf[i] - buf[i + tau];
                d += delta * delta;
            }
            running += d;
            diff[(size_t) tau] = running > 0 ? d * (float) tau / running : 1.0f;
        }
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (diff[(size_t) tau] < 0.2f)
            {
                while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0) { candidateCount = 0; return; }

        // Parabolic interpolation
        float t = (float) best;
        if (best > 1 && best < tauMax)
        {
            const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
            const float den = a - 2 * b + c;
            if (std::abs (den) > 1.0e-9f) t += 0.5f * (a - c) / den;
        }
        const double f0 = (sr / decim) / t;
        const int note = (int) std::lround (69.0 + 12.0 * std::log2 (f0 / 440.0));

        // Require two consecutive agreeing frames before switching (kills octave blips).
        if (note == candidate) ++candidateCount; else { candidate = note; candidateCount = 1; }
        if (candidateCount >= 2) lastNote = candidate;
    }

    double sr = 48000;
    int decim = 12, tauMin = 10, tauMax = 140, window = 140, size = 280, hop = 16;
    int writePos = 0, decimCount = 0, hopCount = 0;
    int lastNote = -1, candidate = -1, candidateCount = 0;
    std::vector<float> ring, diff;
    Biquad aa1, aa2;
};
} // namespace subchoke
