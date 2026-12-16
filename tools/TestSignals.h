#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

namespace subchoke::testsig
{
/** A synthetic palm-muted low-E chug riff: band-limited saw-ish tone at the given pitch, a
    sharp pick transient and a fast decay per hit, with a little string noise in between.
    onsets (if given) receives the sample index of every chug. */
inline juce::AudioBuffer<float> chugRiff (double sr, double seconds, double bpm = 140.0, float midiNote = 40.0f,
                                          std::vector<int>* onsets = nullptr, float level = 0.5f)
{
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    juce::Random rng (1234);

    const double sixteenth = 60.0 / bpm / 4.0;
    // Pattern of 16ths: 1 = chug, 0 = rest (gallop-ish)
    const int pattern[16] = { 1,0,1,1, 1,0,1,1, 1,0,0,1, 1,1,0,0 };
    const double f = 440.0 * std::pow (2.0, (midiNote - 69.0) / 12.0);

    double t0 = 0.05;
    int step = 0;
    while (t0 < seconds - 0.2)
    {
        if (pattern[step % 16])
        {
            const int start = (int) (t0 * sr);
            if (onsets) onsets->push_back (start);
            const int len = (int) (sixteenth * 0.9 * sr);
            double ph = 0;
            for (int i = 0; i < len && start + i < n; ++i)
            {
                const double t = i / sr;
                const double env = std::exp (-t / 0.045) * (1.0 - std::exp (-t / 0.0007));
                double s = 0;
                for (int h = 1; h <= 12; ++h) s += std::sin (ph * h) / h * (h == 1 ? 1.0 : 0.8);
                ph += 2.0 * juce::MathConstants<double>::pi * f / sr;
                const double pick = i < (int) (0.002 * sr) ? (rng.nextFloat() * 2 - 1) * 0.6 * (1.0 - t / 0.002) : 0.0;
                const float v = (float) ((s * 0.45 + pick) * env * level);
                b.addSample (0, start + i, v);
                b.addSample (1, start + i, v * 0.97f);
            }
        }
        t0 += sixteenth;
        ++step;
    }
    // string noise floor around -60 dBFS
    for (int i = 0; i < n; ++i)
    {
        const float nz = (rng.nextFloat() * 2 - 1) * 0.001f;
        b.addSample (0, i, nz);
        b.addSample (1, i, nz);
    }
    return b;
}

/** Kick-drum-ish pulses (sidechain) every beat. */
inline juce::AudioBuffer<float> kicks (double sr, double seconds, double bpm = 140.0)
{
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    const int period = (int) (60.0 / bpm * sr);
    for (int start = (int) (0.05 * sr); start < n; start += period)
    {
        double ph = 0;
        for (int i = 0; i < (int) (0.15 * sr) && start + i < n; ++i)
        {
            const double t = i / sr;
            const double f = 50.0 + 120.0 * std::exp (-t / 0.02);
            ph += 2.0 * juce::MathConstants<double>::pi * f / sr;
            const float v = (float) (std::sin (ph) * std::exp (-t / 0.05) * 0.8);
            b.setSample (0, start + i, v);
            b.setSample (1, start + i, v);
        }
    }
    return b;
}
} // namespace subchoke::testsig
