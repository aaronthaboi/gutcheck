#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

#include "Params.h"
#include "dsp/Clipper.h"
#include "dsp/Detector.h"
#include "dsp/SubGenerator.h"
#include "dsp/YinTracker.h"

namespace subchoke
{
/** Lock-free values the editor reads (meters, LED, scope). Written only by the audio thread. */
struct Telemetry
{
    std::atomic<float> inPeak { 0 }, outPeak { 0 }, clipDb { 0 }, subPeak { 0 };
    std::atomic<int> triggerCount { 0 };
    std::atomic<bool> gate { false };
    std::atomic<int> trackedNote { -1 };

    // Scope: min/max of the driven (pre-clip) and clipped signal, both relative to the ceiling.
    static constexpr int scopeSize = 4096;
    std::array<std::atomic<float>, scopeSize> preMin {}, preMax {}, postMin {}, postMax {};
    std::atomic<int> scopeWrite { 0 };
};

class SubChokeProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    SubChokeProcessor();
    ~SubChokeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SUBCHOKE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    Telemetry telemetry;

    // ---- MIDI learn (right-click a control). Index = position in getParameters(). ----
    void startMidiLearn (int paramIndex) { learnParam.store (paramIndex); }
    void cancelMidiLearn() { learnParam.store (-1); }
    int  getLearningParam() const { return learnParam.load(); }
    int  getCcForParam (int paramIndex) const;
    void clearMidiMapping (int paramIndex);

    /** Latency currently reported to the host, in samples. */
    int getReportedLatency() const { return getLatencySamples(); }
    /** Recompute the latency from the current settings and report it if it changed.
        Called from a message-thread timer; tests call it directly. */
    void updateLatency();
    int computeLatencySamples() const;
    bool isTrackActive() const;

    /** Factory presets (also exposed to the host as programs). */
    void applyFactoryPreset (int index);

private:
    void timerCallback() override { updateLatency(); }
    void processChunk (float* const* ch, int numCh, const float* const* sc, int numSc,
                       int numSamples, const juce::MidiBuffer& midi, int midiOffset);
    void handleMidi (const juce::MidiMessage&);
    void pushScope (const float* pre, const float* post, int n);
    

    struct P
    {
        std::atomic<float> *mode, *noteSource, *note, *octave, *glide, *fineTune,
                           *trigSource, *detCutoff, *sensitivity, *hysteresis, *attack, *tail, *trigMode,
                           *dropAmount, *dropTime, *drivePre,
                           *subLevel, *dryLevel, *subSolo, *duckDepth, *duckRelease,
                           *drive, *shape, *ceiling, *output, *autoGain, *oversample;
    } p {};

    Clipper clipper;
    Detector detector;
    SubGenerator sub;
    Ducker ducker;
    YinTracker yin;

    double sr = 48000;
    int maxChunk = 512;
    juce::AudioBuffer<float> preScope, trackDelay;
    int trackDelayWrite = 0, trackDelayLen = 0;
    bool trackWasActive = false, snapSmoothers = true;
    juce::SmoothedValue<float> subGain, dryGain, duckDepthSm, fineSm;

    // MIDI note stack (last-note priority), fixed size, no allocation.
    std::array<int, 32> held {};
    int numHeld = 0;
    int midiPitchNote = -1;
    bool midiGate = false;
    float pendingVelocity = 1.0f;
    bool pendingMidiTrigger = false;

    std::array<std::atomic<int>, 128> ccMap;
    std::atomic<int> learnParam { -1 };
    juce::Array<juce::AudioProcessorParameter*> paramList;

    int scopeDecim = 12, scopeCount = 0;
    float sPreMin = 0, sPreMax = 0, sPostMin = 0, sPostMax = 0;
    float telemetryInPeak = 0;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SubChokeProcessor)
};
} // namespace subchoke
