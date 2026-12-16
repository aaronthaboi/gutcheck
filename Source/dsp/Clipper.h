#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <memory>

namespace subchoke
{
/** Drive -> (oversampled) soft..hard clip -> ceiling -> auto-gain -> output.

    Gains are folded around the clip so the oversampled loop only has to clip to +/-1:
        pre  = drive / ceiling                (applied at the base rate, before upsampling)
        clip = knee curve, |y| <= 1           (oversampled)
        post = clamp(y, +/-1) * ceiling * output * autoGain(<= 0 dB, adaptive)
    The clamp after downsampling catches the small overshoot the anti-alias filter adds,
    so with Output at 0 dB the result can never exceed the Ceiling. */
class Clipper
{
public:
    static constexpr int numFactors = 4; // Off, 2x, 4x, 8x

    struct Targets
    {
        float driveDb = 0.0f, shape = 1.0f, ceilingDb = 0.0f, outputDb = 0.0f;
        bool autoGain = false;
        bool studio = false;
        int osIndex = 1;
    };

    struct Meter
    {
        float preClipPeak = 0.0f;  // peak of the driven signal relative to the ceiling (1 = at ceiling)
        float outPeak = 0.0f;
    };

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        sr = sampleRate;
        maxBlockSize = maxBlock;
        channels = juce::jmax (1, numChannels);

        for (int studio = 0; studio < 2; ++studio)
            for (int f = 1; f < numFactors; ++f)
            {
                auto type = studio ? juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple
                                   : juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR;
                auto os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) channels, (size_t) f, type,
                                                                            studio != 0 /* max quality */,
                                                                            studio != 0 /* integer latency */);
                os->initProcessing ((size_t) maxBlock);
                oversamplers[(size_t) studio][(size_t) f] = std::move (os);
            }

        preDb.reset (sr, 0.03);
        postDb.reset (sr, 0.03);
        shapeSm.reset (sr, 0.03);
        preDb.setCurrentAndTargetValue (preTarget (current));
        postDb.setCurrentAndTargetValue (postTarget (current));
        shapeSm.setCurrentAndTargetValue (current.shape);

        snapNext = true;
        msIn = msOut = 0; agDb = 0;
        msCoef = (float) std::exp (-1.0 / (0.3 * sr));
        preGain.assign ((size_t) maxBlock, 1.0f);
        postGain.assign ((size_t) maxBlock, 1.0f);
        shapeBuf.assign ((size_t) maxBlock, 1.0f);
        activeKey = -1;
    }

    void setTargets (const Targets& t)
    {
        current = t;
        if (snapNext)
        {
            // First settings after prepare/reset: jump straight there instead of ramping.
            preDb.setCurrentAndTargetValue (preTarget (t));
            postDb.setCurrentAndTargetValue (postTarget (t));
            shapeSm.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, t.shape));
            snapNext = false;
            return;
        }
        preDb.setTargetValue (preTarget (t));
        postDb.setTargetValue (postTarget (t));
        shapeSm.setTargetValue (juce::jlimit (0.0f, 1.0f, t.shape));
    }

    /** Latency in base-rate samples for a given mode/factor (rounded, as reported to the host). */
    int getLatencySamples (bool studio, int osIndex) const
    {
        if (osIndex <= 0 || osIndex >= numFactors) return 0;
        if (auto* os = oversamplers[studio ? 1u : 0u][(size_t) osIndex].get())
            return (int) std::lround (os->getLatencyInSamples());
        return 0;
    }

    float getExactLatency (bool studio, int osIndex) const
    {
        if (osIndex <= 0 || osIndex >= numFactors) return 0.0f;
        if (auto* os = oversamplers[studio ? 1u : 0u][(size_t) osIndex].get())
            return os->getLatencyInSamples();
        return 0.0f;
    }

    void reset()
    {
        for (auto& row : oversamplers)
            for (auto& os : row)
                if (os) os->reset();
        preDb.setCurrentAndTargetValue (preDb.getTargetValue());
        postDb.setCurrentAndTargetValue (postDb.getTargetValue());
        shapeSm.setCurrentAndTargetValue (shapeSm.getTargetValue());
        snapNext = true;
        msIn = msOut = 0; agDb = 0;
    }

    /** Auto-gain is adaptive: it tracks the loudness going into the clipper (before Drive) and
        coming out of it (~300 ms windows) and turns the output down by the difference, so
        sweeping Drive changes the tone, not the volume. It only ever cuts (never above 0 dB),
        so the Ceiling guarantee still holds. Returns the current gain in dB (for display/tests). */
    float getAutoGainDb() const noexcept { return agDb; }

    static inline float clipSample (float u, float knee) noexcept
    {
        const float a = std::abs (u);
        const float t = 1.0f - knee;
        if (a <= t) return u;
        if (knee < 1.0e-4f) return u > 0.0f ? 1.0f : -1.0f;
        const float y = t + knee * std::tanh ((a - t) / knee);
        return u > 0.0f ? y : -y;
    }

    /** Process numSamples (<= maxBlock) in place. */
    Meter process (float* const* data, int numChannels, int numSamples,
                   float* preCapture = nullptr, float* postCapture = nullptr) noexcept
    {
        Meter m;
        numChannels = juce::jmin (numChannels, channels);
        jassert (numSamples <= maxBlockSize);

        const int osIndex = juce::jlimit (0, numFactors - 1, current.osIndex);
        const int key = (current.studio ? 10 : 0) + osIndex;
        if (key != activeKey)
        {
            if (osIndex > 0) oversamplers[current.studio ? 1u : 0u][(size_t) osIndex]->reset();
            activeKey = key;
        }

        constexpr float ln10over20 = 0.11512925464970228f;
        for (int i = 0; i < numSamples; ++i)
        {
            preGain[(size_t) i]  = std::exp (preDb.getNextValue() * ln10over20);
            postGain[(size_t) i] = std::exp (postDb.getNextValue() * ln10over20);
            shapeBuf[(size_t) i] = 1.0f - shapeSm.getNextValue(); // knee width
        }

        const float invCh = 1.0f / (float) numChannels;
        const float ceilGain = std::exp (current.ceilingDb * ln10over20);
        for (int i = 0; i < numSamples; ++i)
        {
            float e = 0;
            for (int ch = 0; ch < numChannels; ++ch) e += data[ch][i] * data[ch][i];
            msIn = msCoef * msIn + (1.0f - msCoef) * e * invCh;
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* x = data[ch];
            for (int i = 0; i < numSamples; ++i)
            {
                x[i] *= preGain[(size_t) i];
                m.preClipPeak = juce::jmax (m.preClipPeak, std::abs (x[i]));
            }
        }
        if (preCapture != nullptr)
            std::copy (data[0], data[0] + numSamples, preCapture);

        juce::dsp::AudioBlock<float> block (data, (size_t) numChannels, (size_t) numSamples);

        if (osIndex == 0)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* x = data[ch];
                for (int i = 0; i < numSamples; ++i)
                    x[i] = clipSample (x[i], shapeBuf[(size_t) i]);
            }
        }
        else
        {
            auto& os = *oversamplers[current.studio ? 1u : 0u][(size_t) osIndex];
            auto up = os.processSamplesUp (block);
            const int factor = 1 << osIndex;
            const int n = (int) up.getNumSamples();
            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
            {
                auto* x = up.getChannelPointer (ch);
                for (int i = 0; i < n; ++i)
                    x[i] = clipSample (x[i], shapeBuf[(size_t) (i / factor)]);
            }
            os.processSamplesDown (block);
        }

        if (postCapture != nullptr)
            for (int i = 0; i < numSamples; ++i)
                postCapture[i] = juce::jlimit (-1.0f, 1.0f, data[0][i]);

        // Auto-gain: compare clipped output (at ceiling scale, before Output) with the input.
        for (int i = 0; i < numSamples; ++i)
        {
            float e = 0;
            for (int ch = 0; ch < numChannels; ++ch) { const float y = juce::jlimit (-1.0f, 1.0f, data[ch][i]); e += y * y; }
            msOut = msCoef * msOut + (1.0f - msCoef) * e * invCh * ceilGain * ceilGain;
        }
        const float agStart = agDb;
        float agTarget = agDb;
        if (current.autoGain)
        {
            if (msIn > 1.0e-8f && msOut > 1.0e-8f) // hold while silent
                agTarget = juce::jlimit (-36.0f, 0.0f, 10.0f * std::log10 (msIn / msOut));
        }
        else agTarget = 0.0f;
        const float maxMove = 40.0f * (float) numSamples / (float) sr; // <= 40 dB/s: no pumping, no jumps
        agDb = agStart + juce::jlimit (-maxMove, maxMove, agTarget - agStart);
        const float agStep = (agDb - agStart) / (float) numSamples;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* x = data[ch];
            for (int i = 0; i < numSamples; ++i)
            {
                const float ag = std::exp ((agStart + agStep * (float) (i + 1)) * ln10over20);
                const float y = juce::jlimit (-1.0f, 1.0f, x[i]) * postGain[(size_t) i] * ag;
                x[i] = y;
                m.outPeak = juce::jmax (m.outPeak, std::abs (y));
            }
        }
        return m;
    }

private:
    static float preTarget (const Targets& t) { return t.driveDb - t.ceilingDb; }
    static float postTarget (const Targets& t)
    {
        return t.ceilingDb + t.outputDb;
    }

    double sr = 48000.0;
    int maxBlockSize = 512, channels = 2, activeKey = -1;
    bool snapNext = true;
    Targets current;
    std::array<std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, numFactors>, 2> oversamplers;
    juce::SmoothedValue<float> preDb, postDb, shapeSm;
    std::vector<float> preGain, postGain, shapeBuf;
    float msIn = 0, msOut = 0, msCoef = 0.9999f, agDb = 0;
};
} // namespace subchoke
