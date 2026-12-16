// SUBCHOKE unit tests. Run: subchoke_tests   (exit code 0 = all passed)
// Each test drives the real plugin processor (the same code that ends up in the VST3).

#include "PluginProcessor.h"
#include "../tools/TestSignals.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>

//==============================================================================
// Allocation counter: proves processBlock never touches the heap.
static std::atomic<bool> g_countAllocs { false };
static std::atomic<long> g_allocs { 0 };

void* operator new (std::size_t sz)
{
    if (g_countAllocs.load (std::memory_order_relaxed)) g_allocs.fetch_add (1);
    if (void* p = std::malloc (sz ? sz : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t sz) { return operator new (sz); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

//==============================================================================
using namespace subchoke;

static int g_failures = 0, g_checks = 0;
#define CHECK(cond, ...) do { ++g_checks; if (! (cond)) { ++g_failures; std::printf ("    FAIL: %s  ", #cond); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Rig
{
    std::unique_ptr<SubChokeProcessor> proc = std::make_unique<SubChokeProcessor>();
    double sr;
    int block;

    Rig (double sampleRate, int blockSize, bool sidechain = false, bool mono = false) : sr (sampleRate), block (blockSize)
    {
        auto layout = proc->getBusesLayout();
        if (mono)
        {
            layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
            layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        }
        if (sidechain) layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        proc->setBusesLayout (layout);
    }

    void set (const char* id, float realValue)
    {
        auto* p = proc->apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
    }

    void prepare()
    {
        proc->setRateAndBufferSizeDetails (sr, block);
        proc->prepareToPlay (sr, block);
    }

    /** Render `in` (2ch) through the plugin. blockSizes: if empty, uses fixed `block`.
        midiAt: optional (sample, message) events. sc: optional sidechain. */
    juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in,
                                     std::function<int (juce::Random&)> blockSize = {},
                                     std::vector<std::pair<int, juce::MidiMessage>> midiAt = {},
                                     const juce::AudioBuffer<float>* sc = nullptr,
                                     std::function<void (int)> beforeBlock = {})
    {
        const int n = in.getNumSamples();
        const int inCh = proc->getTotalNumInputChannels();
        const int mainCh = proc->getMainBusNumInputChannels();
        juce::AudioBuffer<float> out (mainCh, n);
        juce::AudioBuffer<float> io (juce::jmax (inCh, proc->getTotalNumOutputChannels()), juce::jmax (block, 8192));
        juce::MidiBuffer mb;
        mb.ensureSize (4096);
        juce::Random rng (99);

        int pos = 0;
        size_t mi = 0;
        while (pos < n)
        {
            int bs = blockSize ? blockSize (rng) : block;
            bs = juce::jlimit (1, juce::jmin (n - pos, io.getNumSamples()), bs);
            if (beforeBlock) beforeBlock (pos);
            io.clear();
            for (int c = 0; c < mainCh; ++c) io.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), pos, bs);
            if (sc != nullptr)
                for (int c = 0; c < inCh - mainCh; ++c) io.copyFrom (mainCh + c, 0, *sc, c % sc->getNumChannels(), pos, bs);
            mb.clear();
            while (mi < midiAt.size() && midiAt[mi].first < pos + bs)
            {
                mb.addEvent (midiAt[mi].second, juce::jmax (0, midiAt[mi].first - pos));
                ++mi;
            }
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), bs);
            proc->processBlock (view, mb);
            for (int c = 0; c < mainCh; ++c) out.copyFrom (c, pos, view, c, 0, bs);
            pos += bs;
        }
        return out;
    }
};

static float peakOf (const juce::AudioBuffer<float>& b, int from = 0)
{
    float m = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        m = juce::jmax (m, b.getMagnitude (c, from, b.getNumSamples() - from));
    return m;
}

static double estimateFreq (const juce::AudioBuffer<float>& b, int from, int to, double sr)
{
    const float* x = b.getReadPointer (0);
    int first = -1, last = -1, count = 0;
    for (int i = from + 1; i < to; ++i)
        if (x[i - 1] <= 0.0f && x[i] > 0.0f)
        {
            if (first < 0) first = i; else ++count;
            last = i;
        }
    return count > 0 ? sr * count / (double) (last - first) : 0.0;
}

static void setupSubOnly (Rig& r)
{
    // Hear only the generator, unclipped: solo, no drive, soft-free hard clip far above signal.
    r.set (pid::subSolo, 1); r.set (pid::drive, 0); r.set (pid::ceiling, 0); r.set (pid::autoGain, 0);
    r.set (pid::subLevel, -6); r.set (pid::oversample, 0); r.set (pid::output, 0);
}

//==============================================================================
static void testCeiling()
{
    std::printf ("[1] Clipper output never exceeds the Ceiling\n");
    juce::Random rng (7);
    const double rates[] = { 44100, 48000, 88200, 96000, 192000 };
    int runs = 0;
    float worstOver = -100;

    for (int iter = 0; iter < 60; ++iter)
    {
        const double sr = rates[iter % 5];
        const int block = 32 << rng.nextInt (5);
        Rig r (sr, block);
        const float ceilingDb = iter % 3 == 0 ? -12.0f : (iter % 3 == 1 ? -0.3f : -rng.nextFloat() * 12.0f);
        const float driveDb = iter < 10 ? 36.0f : rng.nextFloat() * 36.0f;
        r.set (pid::mode, (float) (iter % 2));
        r.set (pid::oversample, (float) (iter / 2 % 4));
        r.set (pid::shape, iter % 4 == 0 ? 0.0f : (iter % 4 == 1 ? 1.0f : rng.nextFloat()));
        r.set (pid::ceiling, ceilingDb);
        r.set (pid::drive, driveDb);
        r.set (pid::autoGain, (float) (iter % 2));
        r.set (pid::output, 0);
        r.set (pid::subLevel, 12);
        r.set (pid::drivePre, 24);
        r.set (pid::dropAmount, 24);
        r.set (pid::trigMode, (float) (iter % 2));
        r.prepare();

        auto in = testsig::chugRiff (sr, 0.6, 160, 40, nullptr, 1.0f);
        // add a full-scale square burst + white noise to stress the anti-alias filters
        for (int i = (int) (0.3 * sr); i < (int) (0.4 * sr); ++i)
            for (int c = 0; c < 2; ++c)
                in.setSample (c, i, ((i / 37) % 2 ? 1.0f : -1.0f) + (rng.nextFloat() - 0.5f));

        auto out = r.render (in, [block] (juce::Random& g) { return 1 + g.nextInt (block * 2); });
        // compare with the ceiling the parameter actually holds (it snaps to 0.01 dB steps)
        const float limit = juce::Decibels::decibelsToGain (r.proc->apvts.getRawParameterValue (pid::ceiling)->load());
        const float peak = peakOf (out);
        worstOver = juce::jmax (worstOver, juce::Decibels::gainToDecibels (peak / limit, -200.0f));
        CHECK (peak <= limit * 1.00001f, "sr=%g os=%d ceil=%.2f drive=%.1f peak=%.6f limit=%.6f",
               sr, iter / 2 % 4, ceilingDb, driveDb, peak, limit);
        ++runs;
    }

    // Automating Drive hard while playing must not break the ceiling either.
    {
        Rig r (48000, 64);
        r.set (pid::ceiling, -3); r.set (pid::subLevel, 12);
        r.prepare();
        auto in = testsig::chugRiff (48000, 1.0, 160, 40, nullptr, 1.0f);
        auto out = r.render (in, {}, {}, nullptr, [&r] (int pos) { r.set (pid::drive, (pos / 4800) % 2 ? 36.0f : 0.0f); });
        CHECK (peakOf (out) <= juce::Decibels::decibelsToGain (-3.0f) * 1.00001f, "drive automation peak %f", peakOf (out));
    }
    std::printf ("    %d configurations, highest peak relative to ceiling: %.4f dB\n", runs, worstOver);
}

static void testLatency()
{
    std::printf ("[2] Latency: Live mode < 1 ms, reported value matches the audio\n");
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int os = 0; os < 4; ++os)
        {
            Rig r (sr, 64);
            r.set (pid::mode, 0); r.set (pid::oversample, (float) os);
            r.prepare();
            const int lat = r.proc->getLatencySamples();
            const double ms = 1000.0 * lat / sr;
            CHECK (ms < 1.0, "Live sr=%g os=%d latency=%d samples (%.3f ms)", sr, os, lat, ms);
            if (sr == 48000.0)
                std::printf ("    Live  @48k  OS %s : %d samples = %.3f ms\n", os == 0 ? "Off" : (os == 1 ? "2x " : (os == 2 ? "4x " : "8x ")), lat, ms);
        }

    // Studio: reported latency must equal where an impulse actually comes out (so the DAW lines it up).
    for (int os = 1; os < 4; ++os)
    {
        Rig r (48000, 64);
        r.set (pid::mode, 1); r.set (pid::oversample, (float) os);
        r.set (pid::drive, 0); r.set (pid::ceiling, 0); r.set (pid::autoGain, 0); r.set (pid::subLevel, -60);
        r.set (pid::sensitivity, 0);
        r.prepare();
        juce::AudioBuffer<float> in (2, 4096);
        in.clear();
        in.setSample (0, 100, 0.5f); in.setSample (1, 100, 0.5f);
        auto out = r.render (in);
        int peakIdx = 0;
        for (int i = 0; i < out.getNumSamples(); ++i)
            if (std::abs (out.getSample (0, i)) > std::abs (out.getSample (0, peakIdx))) peakIdx = i;
        const int lat = r.proc->getLatencySamples();
        CHECK (peakIdx - 100 == lat, "Studio os=%d impulse at +%d, reported %d", os, peakIdx - 100, lat);
        std::printf ("    Studio @48k OS %dx : %d samples = %.2f ms (impulse measured at +%d)\n", 1 << os, lat, lat / 48.0, peakIdx - 100);
    }

    // Track mode adds its analysis delay, only in Studio.
    {
        Rig r (48000, 64);
        r.set (pid::mode, 0); r.set (pid::noteSource, 2);
        r.prepare();
        const int liveLat = r.proc->getLatencySamples();
        r.set (pid::mode, 1);
        r.proc->updateLatency();
        const int studioLat = r.proc->getLatencySamples();
        CHECK (liveLat < 48, "Track must be ignored in Live mode (latency %d)", liveLat);
        CHECK (studioLat > 1000, "Track in Studio should report its analysis delay (latency %d)", studioLat);
        std::printf ("    Studio + Track (YIN) @48k: %d samples = %.1f ms\n", studioLat, studioLat / 48.0);
    }
}

static float maxStep (const juce::AudioBuffer<float>& b, int from = 1)
{
    float m = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        auto* x = b.getReadPointer (c);
        for (int i = juce::jmax (1, from); i < b.getNumSamples(); ++i) m = juce::jmax (m, std::abs (x[i] - x[i - 1]));
    }
    return m;
}

static void testNoClicks()
{
    std::printf ("[3] No clicks on retrigger / note change / gate\n");
    const double sr = 48000;
    const float amp = juce::Decibels::decibelsToGain (-6.0f);

    // A pure sine of frequency f and amplitude A can move at most 2*pi*f/sr*A per sample.
    // A click (phase reset or amplitude jump while ringing) moves up to 2*A in one sample.
    auto sineBound = [&] (double fmax) { return (float) (2.0 * juce::MathConstants<double>::pi * fmax / sr * amp); };

    // (a) Hit mode, MIDI retriggers at awkward intervals while ringing, with pitch drop and note changes.
    {
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigSource, 1); r.set (pid::trigMode, 1); r.set (pid::noteSource, 1);
        r.set (pid::dropAmount, 12); r.set (pid::dropTime, 40); r.set (pid::attack, 0.1f); r.set (pid::tail, 2000);
        r.prepare();
        std::vector<std::pair<int, juce::MidiMessage>> ev;
        juce::Random rng (3);
        int t = 1000;
        for (int k = 0; k < 60; ++k)
        {
            const int note = 28 + rng.nextInt (13);
            ev.push_back ({ t, juce::MidiMessage::noteOn (1, note, (juce::uint8) 127) });
            t += 700 + rng.nextInt (3000);
            ev.push_back ({ t - 10, juce::MidiMessage::noteOff (1, note) });
        }
        juce::AudioBuffer<float> silence (2, t + 4800);
        silence.clear();
        auto out = r.render (silence, {}, ev);
        const double fmax = 440.0 * std::pow (2.0, (40 + 12 - 69) / 12.0);
        // During the 4 ms crossfade the old (fading) and new voice both move: up to 2 sine slopes.
        const float bound = 2.0f * sineBound (fmax) * 1.1f + amp / (0.004f * (float) sr);
        const float step = maxStep (out);
        CHECK (step <= bound, "hit retrigger max step %.5f > bound %.5f", step, bound);
        CHECK (peakOf (out) > amp * 0.8f, "808 should actually sound (peak %.3f)", peakOf (out));
        std::printf ("    Hit/MIDI retriggers: max sample step %.5f (click-free bound %.5f, a click would be ~%.2f)\n", step, bound, amp);
    }
    // (b) Gate mode driven by the guitar detector, with live note-param changes (no glide).
    {
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigSource, 0); r.set (pid::trigMode, 0); r.set (pid::attack, 0.1f); r.set (pid::tail, 120);
        r.prepare();
        auto in = testsig::chugRiff (sr, 3.0, 170);
        auto out = r.render (in, {}, {}, nullptr, [&r] (int pos) { r.set (pid::note, (float) ((pos / 9000) % 12)); });
        const double fmax = 440.0 * std::pow (2.0, (12 * 2 + 11 - 69) / 12.0);
        const float bound = sineBound (fmax) * 1.25f + amp / (0.003f * (float) sr);
        const float step = maxStep (out);
        CHECK (step <= bound, "gate max step %.5f > bound %.5f", step, bound);
        std::printf ("    Gate/guitar + note switching: max sample step %.5f (bound %.5f)\n", step, bound);
    }
    // (c) Hit mode retriggered by guitar chugs, through 2x oversampled clipper (default path).
    {
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigMode, 1); r.set (pid::oversample, 1); r.set (pid::dropAmount, 7); r.set (pid::attack, 0.5f);
        r.prepare();
        auto in = testsig::chugRiff (sr, 3.0, 180);
        auto out = r.render (in);
        const double fmax = 440.0 * std::pow (2.0, (40 + 7 - 69) / 12.0);
        const float bound = sineBound (fmax) * 1.3f + amp / (0.004f * (float) sr);
        const float step = maxStep (out);
        CHECK (step <= bound, "guitar hit max step %.5f > bound %.5f", step, bound);
        std::printf ("    Hit/guitar via 2x OS: max sample step %.5f (bound %.5f)\n", step, bound);
    }
}

static void testCpu()
{
    std::printf ("[4] CPU at 48 kHz / 64-sample buffer (limit: 3%% of one core)\n");
    struct Cfg { const char* name; int mode, os, noteSrc; bool must; };
    const Cfg cfgs[] = { { "Live, 2x (default)", 0, 1, 0, true }, { "Live, Off", 0, 0, 0, true },
                         { "Live, 4x", 0, 2, 0, true }, { "Live, 8x", 0, 3, 0, false },
                         { "Studio, 8x linear-phase", 1, 3, 0, false }, { "Studio, 2x + Track", 1, 1, 2, false } };
    const double seconds = 20.0;
    auto in = testsig::chugRiff (48000, seconds, 160);
    for (auto& c : cfgs)
    {
        Rig r (48000, 64);
        r.set (pid::mode, (float) c.mode); r.set (pid::oversample, (float) c.os); r.set (pid::noteSource, (float) c.noteSrc);
        r.set (pid::trigMode, 1); r.set (pid::dropAmount, 5); r.set (pid::drivePre, 6); r.set (pid::drive, 24);
        r.prepare();
        r.render (testsig::chugRiff (48000, 0.5, 160)); // warm-up
        const auto t0 = std::chrono::steady_clock::now();
        r.render (in);
        const double el = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double pct = 100.0 * el / seconds;
        std::printf ("    %-26s %.2f%%%s\n", c.name, pct, c.must ? "" : "  (info only)");
        if (c.must) CHECK (pct < 3.0, "%s uses %.2f%% CPU", c.name, pct);
    }
}

static void testRealtimeSafety()
{
    std::printf ("[5] Real-time safety: no heap allocation inside processBlock\n");
    for (int mode = 0; mode < 2; ++mode)
    {
        Rig r (48000, 128, true);
        r.set (pid::mode, (float) mode); r.set (pid::noteSource, mode ? 2.0f : 1.0f); r.set (pid::trigSource, 2);
        r.set (pid::duckDepth, 12);
        r.prepare();
        auto in = testsig::chugRiff (48000, 1.0);
        auto sc = testsig::kicks (48000, 1.0);
        std::vector<std::pair<int, juce::MidiMessage>> ev { { 2000, juce::MidiMessage::noteOn (1, 33, (juce::uint8) 100) },
                                                            { 9000, juce::MidiMessage::noteOff (1, 33) },
                                                            { 12000, juce::MidiMessage::controllerEvent (1, 20, 64) } };
        r.proc->startMidiLearn (5);
        r.render (in, {}, {}, &sc); // warm up (first switch of oversampler etc.)
        g_allocs = 0;
        g_countAllocs = true;
        // render() itself allocates its buffers before the loop; count only processBlock by doing it inline:
        juce::AudioBuffer<float> io (4, 128);
        juce::MidiBuffer mb;
        mb.ensureSize (1024);
        g_countAllocs = false;
        g_allocs = 0;
        for (int b = 0; b < 300; ++b)
        {
            io.clear();
            for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, (b * 128) % 40000, 128);
            for (int c = 0; c < 2; ++c) io.copyFrom (2 + c, 0, sc, c, (b * 128) % 40000, 128);
            mb.clear();
            if (b % 20 == 0) mb.addEvent (juce::MidiMessage::noteOn (1, 28 + b % 12, (juce::uint8) 100), 5);
            if (b % 20 == 10) mb.addEvent (juce::MidiMessage::noteOff (1, 28 + (b - 10) % 12), 5);
            if (b % 7 == 0) mb.addEvent (juce::MidiMessage::controllerEvent (1, 20, b % 128), 3);
            if (b == 150) r.set (pid::oversample, 3);
            g_countAllocs = true;
            r.proc->processBlock (io, mb);
            g_countAllocs = false;
        }
        CHECK (g_allocs.load() == 0, "%ld allocations in processBlock (mode %d)", g_allocs.load(), mode);
        std::printf ("    %s mode: %ld allocations over 300 blocks\n", mode ? "Studio+Track" : "Live", g_allocs.load());
    }
}

static void testNoteAndMidi()
{
    std::printf ("[6] Note selection: param E1 = 41.2 Hz, MIDI note sets pitch, fine tune\n");
    const double sr = 48000;
    {
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigSource, 1); // trigger from MIDI
        r.prepare();
        std::vector<std::pair<int, juce::MidiMessage>> ev { { 100, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127) } };
        juce::AudioBuffer<float> in (2, (int) sr); in.clear();
        auto out = r.render (in, {}, ev);
        const double f = estimateFreq (out, 4800, (int) sr, sr);
        CHECK (std::abs (f - 41.2034) < 0.3, "default note should be E1 41.2 Hz, got %.2f", f);
        std::printf ("    Note Source=Param (E1): %.2f Hz\n", f);
    }
    {
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigSource, 1); r.set (pid::noteSource, 1);
        r.prepare();
        std::vector<std::pair<int, juce::MidiMessage>> ev { { 100, juce::MidiMessage::noteOn (1, 33, (juce::uint8) 127) },
                                                            { 24000, juce::MidiMessage::noteOn (1, 38, (juce::uint8) 127) } };
        juce::AudioBuffer<float> in (2, (int) sr); in.clear();
        auto out = r.render (in, {}, ev);
        const double f1 = estimateFreq (out, 4800, 23000, sr), f2 = estimateFreq (out, 28000, (int) sr, sr);
        CHECK (std::abs (f1 - 55.0) < 0.4, "MIDI A1 should be 55 Hz, got %.2f", f1);
        CHECK (std::abs (f2 - 73.416) < 0.5, "MIDI D2 should be 73.4 Hz, got %.2f", f2);
        std::printf ("    Note Source=MIDI: A1 -> %.2f Hz, then D2 -> %.2f Hz\n", f1, f2);
    }
    {
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigSource, 1); r.set (pid::fineTune, 50);
        r.prepare();
        std::vector<std::pair<int, juce::MidiMessage>> ev { { 100, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127) } };
        juce::AudioBuffer<float> in (2, (int) sr); in.clear();
        auto out = r.render (in, {}, ev);
        const double f = estimateFreq (out, 4800, (int) sr, sr);
        const double expect = 41.2034 * std::pow (2.0, 0.5 / 12.0);
        CHECK (std::abs (f - expect) < 0.3, "fine +50ct expected %.2f got %.2f", expect, f);
    }
    {   // pitch drop: starts high, lands on the note
        Rig r (sr, 64);
        setupSubOnly (r);
        r.set (pid::trigSource, 1); r.set (pid::trigMode, 1); r.set (pid::dropAmount, 12); r.set (pid::dropTime, 150);
        r.set (pid::tail, 2000);
        r.prepare();
        std::vector<std::pair<int, juce::MidiMessage>> ev { { 0, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127) } };
        juce::AudioBuffer<float> in (2, (int) sr); in.clear();
        auto out = r.render (in, {}, ev);
        const double early = estimateFreq (out, 0, 1500, sr), late = estimateFreq (out, 12000, 40000, sr);
        CHECK (early > 60.0 && std::abs (late - 41.2) < 0.4, "drop: early %.1f Hz late %.1f Hz", early, late);
        std::printf ("    Pitch drop 12 st: first 30 ms ~%.1f Hz -> settles at %.2f Hz\n", early, late);
    }
}

static void testDetector()
{
    std::printf ("[7] Guitar detector: one trigger per chug, string noise never triggers\n");
    const double sr = 48000;
    {
        Rig r (sr, 64);
        r.set (pid::trigMode, 1);
        r.prepare();
        std::vector<int> onsets;
        auto in = testsig::chugRiff (sr, 4.0, 150, 40, &onsets);
        const int before = r.proc->telemetry.triggerCount.load();
        r.render (in);
        const int trig = r.proc->telemetry.triggerCount.load() - before;
        CHECK (trig == (int) onsets.size(), "expected %d triggers, got %d", (int) onsets.size(), trig);
        std::printf ("    %d chugs -> %d triggers\n", (int) onsets.size(), trig);
    }
    {
        Rig r (sr, 64);
        r.set (pid::trigMode, 1);
        r.prepare();
        juce::AudioBuffer<float> in (2, (int) (sr * 2));
        juce::Random rng (5);
        for (int i = 0; i < in.getNumSamples(); ++i)
        {
            const float v = (rng.nextFloat() * 2 - 1) * 0.004f + 0.003f * (float) std::sin (i * 2 * 3.14159 * 1200 / sr); // fret squeak + hiss
            in.setSample (0, i, v); in.setSample (1, i, v);
        }
        r.render (in);
        CHECK (r.proc->telemetry.triggerCount.load() == 0, "noise caused %d triggers", r.proc->telemetry.triggerCount.load());
    }
}

static void testKickDuck()
{
    std::printf ("[8] Kick sidechain ducks the 808\n");
    const double sr = 48000;
    auto runWith = [&] (float depth)
    {
        Rig r (sr, 64, true);
        setupSubOnly (r);
        r.set (pid::trigSource, 1); r.set (pid::duckDepth, depth); r.set (pid::duckRelease, 300);
        r.prepare();
        std::vector<std::pair<int, juce::MidiMessage>> ev { { 0, juce::MidiMessage::noteOn (1, 40, (juce::uint8) 127) } };
        juce::AudioBuffer<float> in (2, (int) sr); in.clear();
        auto sc = testsig::kicks (sr, 1.0, 120);
        auto out = r.render (in, {}, ev, &sc);
        return out.getRMSLevel (0, (int) (0.06 * sr), (int) (0.05 * sr)); // just after the first kick
    };
    const float dry = runWith (0), ducked = runWith (12);
    const float db = juce::Decibels::gainToDecibels (ducked / dry);
    CHECK (db < -9.0f && db > -13.0f, "12 dB duck measured %.1f dB", db);
    std::printf ("    Depth 12 dB -> measured %.1f dB during the kick\n", db);
}

static void testTrack()
{
    std::printf ("[9] Studio Track mode (YIN) snaps the low string to the nearest note\n");
    const double sr = 48000;
    for (int target : { 28, 33, 26 })
    {
        Rig r (sr, 64);
        r.set (pid::mode, 1); r.set (pid::noteSource, 2);
        r.prepare();
        auto in = testsig::chugRiff (sr, 1.5, 120, (float) target + 0.3f); // slightly sharp string
        r.render (in);
        const int got = r.proc->telemetry.trackedNote.load();
        CHECK (got == target, "expected note %d got %d", target, got);
        std::printf ("    string at MIDI %d (+30 ct) -> tracked %d\n", target, got);
    }
}

static void testMonoAndState()
{
    std::printf ("[10] Mono bus, mono compatibility, state save/restore with MIDI map\n");
    {
        Rig r (44100, 256, false, true);
        r.prepare();
        auto in = testsig::chugRiff (44100, 1.0);
        auto out = r.render (in);
        CHECK (out.getNumChannels() == 1 && peakOf (out) > 0.01f, "mono render failed");
    }
    {
        Rig r (48000, 64);
        r.prepare();
        auto in = testsig::chugRiff (48000, 1.0);
        for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (1, i, in.getSample (0, i));
        auto out = r.render (in);
        float diff = 0;
        for (int i = 0; i < out.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (out.getSample (0, i) - out.getSample (1, i)));
        CHECK (diff < 1.0e-6f, "L/R differ by %g for identical input", diff);
    }
    {
        Rig a (48000, 64);
        a.prepare();
        a.set (pid::drive, 27.5f);
        a.proc->startMidiLearn (3);
        juce::AudioBuffer<float> io (2, 64); io.clear();
        juce::MidiBuffer mb; mb.addEvent (juce::MidiMessage::controllerEvent (1, 21, 100), 0);
        a.proc->processBlock (io, mb);
        CHECK (a.proc->getCcForParam (3) == 21, "MIDI learn did not map CC21");
        juce::MemoryBlock state;
        a.proc->getStateInformation (state);
        Rig b (48000, 64);
        b.proc->setStateInformation (state.getData(), (int) state.getSize());
        CHECK (std::abs (b.proc->apvts.getRawParameterValue (pid::drive)->load() - 27.5f) < 0.02f, "drive not restored");
        CHECK (b.proc->getCcForParam (3) == 21, "MIDI map not restored");
    }
    {
        Rig r (48000, 64);
        for (int i = 0; i < r.proc->getNumPrograms(); ++i)
        {
            r.proc->setCurrentProgram (i);
            std::printf ("    preset %d: %s\n", i, r.proc->getProgramName (i).toRawUTF8());
        }
        CHECK (r.proc->getNumPrograms() == 4, "expected 4 factory presets");
    }
}

static void testAutoGain()
{
    std::printf ("[11] Auto-Gain: sweeping Drive 0..36 dB keeps the level steady\n");
    const double sr = 48000;
    auto in = testsig::chugRiff (sr, 4.0, 150);
    float lo = 100, hi = -100;
    for (float d : { 0.0f, 6.0f, 12.0f, 18.0f, 24.0f, 30.0f, 36.0f })
    {
        Rig r (sr, 64);
        r.set (pid::subLevel, -60); r.set (pid::drive, d); r.set (pid::autoGain, 1);
        r.prepare();
        auto out = r.render (in);
        const float db = juce::Decibels::gainToDecibels (out.getRMSLevel (0, (int) sr, (int) (3 * sr)));
        lo = juce::jmin (lo, db); hi = juce::jmax (hi, db);
    }
    CHECK (hi - lo < 1.5f, "level moved %.2f dB across the Drive range", hi - lo);
    std::printf ("    level spread across Drive 0..36 dB: %.2f dB (without Auto-Gain it is ~20 dB)\n", hi - lo);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("SUBCHOKE tests\n==============\n");
    testCeiling();
    testLatency();
    testNoClicks();
    testCpu();
    testRealtimeSafety();
    testNoteAndMidi();
    testDetector();
    testKickDuck();
    testTrack();
    testMonoAndState();
    testAutoGain();
    std::printf ("==============\n%d checks, %d failed -> %s\n", g_checks, g_failures, g_failures == 0 ? "ALL PASSED" : "FAILURES");
    return g_failures == 0 ? 0 : 1;
}
