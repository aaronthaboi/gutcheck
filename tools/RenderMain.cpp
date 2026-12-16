// subchoke_render: run a WAV through SUBCHOKE offline, so you can A/B against a reference.
//
//   subchoke_render --in guitars.wav --out result.wav [options]
//
//   --preset "GUTCHECK Choke"     start from a factory preset
//   --set drive=24 --set note=E   set any parameter (ID=value, real units; choices by name or index)
//   --midi notes.mid              feed a MIDI file (note source / trigger / CCs)
//   --kick kick.wav               sidechain input for Kick Duck
//   --block 64                    host buffer size to simulate (default 64)
//   --compare reference.wav       print the difference to a reference render
//   --make-test-riff riff.wav     write a synthetic chug riff to use as input (no --in needed)
//   --list                        list every parameter ID with its range
//   --screenshot ui.png [--width W]  render the plugin window to a PNG (after processing --in)

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "Presets.h"
#include "TestSignals.h"
#include <cstdio>

using namespace subchoke;

static void usage()
{
    std::printf ("usage: subchoke_render --in IN.wav --out OUT.wav [--preset NAME] [--set ID=VALUE ...]\n"
                 "                       [--midi FILE.mid] [--kick KICK.wav] [--block N] [--compare REF.wav]\n"
                 "       subchoke_render --make-test-riff OUT.wav [--seconds S] [--bpm B]\n"
                 "       subchoke_render --list\n");
}

static bool readWav (const juce::File& f, juce::AudioBuffer<float>& buf, double& sr)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { std::printf ("could not read %s\n", f.getFullPathName().toRawUTF8()); return false; }
    buf.setSize ((int) juce::jmax (1u, r->numChannels), (int) r->lengthInSamples);
    r->read (&buf, 0, (int) r->lengthInSamples, 0, true, true);
    sr = r->sampleRate;
    return true;
}

static bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& buf, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (os == nullptr) return false;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned) buf.getNumChannels(), 24, {}, 0));
    if (w == nullptr) return false;
    os.release();
    return w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (argv[i]);
    auto opt = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1] : juce::String(); };
    auto cwdFile = [] (const juce::String& p) { return juce::File::getCurrentWorkingDirectory().getChildFile (p); };

    SubChokeProcessor proc;

    if (args.contains ("--list"))
    {
        for (auto* p : proc.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                juce::String range;
                if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp)) range = c->choices.joinIntoString (" | ");
                else range = rp->getText (0.0f, 32) + " .. " + rp->getText (1.0f, 32);
                std::printf ("  %-12s %-16s %s  (default %s)\n", rp->getParameterID().toRawUTF8(), rp->getName (32).toRawUTF8(),
                             range.toRawUTF8(), rp->getText (rp->getDefaultValue(), 32).toRawUTF8());
            }
        return 0;
    }

    if (auto riff = opt ("--make-test-riff"); riff.isNotEmpty())
    {
        const double secs = opt ("--seconds").isNotEmpty() ? opt ("--seconds").getDoubleValue() : 8.0;
        const double bpm = opt ("--bpm").isNotEmpty() ? opt ("--bpm").getDoubleValue() : 140.0;
        auto b = testsig::chugRiff (48000, secs, bpm);
        const bool ok = writeWav (cwdFile (riff), b, 48000);
        std::printf ("%s %s\n", ok ? "wrote" : "FAILED to write", riff.toRawUTF8());
        return ok ? 0 : 1;
    }

    const auto inPath = opt ("--in"), outPath = opt ("--out");
    if (inPath.isEmpty() || outPath.isEmpty()) { usage(); return 1; }

    juce::AudioBuffer<float> in, kick;
    double sr = 48000, kickSr = 0;
    if (! readWav (cwdFile (inPath), in, sr)) return 1;
    const bool hasKick = opt ("--kick").isNotEmpty();
    if (hasKick && ! readWav (cwdFile (opt ("--kick")), kick, kickSr)) return 1;

    // Bus layout: mono or stereo main, optional sidechain.
    auto layout = proc.getBusesLayout();
    const auto set = in.getNumChannels() == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    layout.inputBuses.getReference (0) = set;
    layout.outputBuses.getReference (0) = set;
    layout.inputBuses.getReference (1) = hasKick ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    if (! proc.setBusesLayout (layout)) { std::printf ("unsupported channel layout\n"); return 1; }

    if (auto preset = opt ("--preset"); preset.isNotEmpty())
    {
        int found = -1;
        for (int i = 0; i < proc.getNumPrograms(); ++i)
            if (proc.getProgramName (i).equalsIgnoreCase (preset)) found = i;
        if (found < 0) { std::printf ("unknown preset '%s'\n", preset.toRawUTF8()); return 1; }
        proc.setCurrentProgram (found);
    }

    for (int i = 0; i < args.size() - 1; ++i)
        if (args[i] == "--set")
        {
            const auto kv = args[i + 1];
            const auto id = kv.upToFirstOccurrenceOf ("=", false, false).trim();
            const auto val = kv.fromFirstOccurrenceOf ("=", false, false).trim();
            auto* p = proc.apvts.getParameter (id);
            if (p == nullptr) { std::printf ("unknown parameter '%s' (use --list)\n", id.toRawUTF8()); return 1; }
            float norm;
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p))
            {
                int idx = -1;
                for (int k = 0; k < c->choices.size(); ++k)
                    if (c->choices[k].equalsIgnoreCase (val) || c->choices[k].startsWithIgnoreCase (val + " ")) idx = k;
                if (idx < 0) idx = val.getIntValue();
                norm = p->convertTo0to1 ((float) idx);
            }
            else if (val.equalsIgnoreCase ("on") || val.equalsIgnoreCase ("true")) norm = 1.0f;
            else if (val.equalsIgnoreCase ("off") || val.equalsIgnoreCase ("false")) norm = 0.0f;
            else norm = p->convertTo0to1 (val.getFloatValue());
            p->setValueNotifyingHost (norm);
        }

    juce::MidiMessageSequence seq;
    if (auto midiPath = opt ("--midi"); midiPath.isNotEmpty())
    {
        juce::MidiFile mf;
        juce::FileInputStream fis (cwdFile (midiPath));
        if (! fis.openedOk() || ! mf.readFrom (fis)) { std::printf ("could not read MIDI file\n"); return 1; }
        mf.convertTimestampTicksToSeconds();
        for (int t = 0; t < mf.getNumTracks(); ++t) seq.addSequence (*mf.getTrack (t), 0.0);
        seq.sort();
    }

    const int block = opt ("--block").isNotEmpty() ? juce::jmax (1, opt ("--block").getIntValue()) : 64;
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);
    proc.updateLatency();
    const int latency = proc.getLatencySamples();

    const int n = in.getNumSamples();
    const int total = n + latency;
    const int mainCh = in.getNumChannels();
    juce::AudioBuffer<float> out (mainCh, total), io (proc.getTotalNumInputChannels(), block);
    juce::MidiBuffer mb;
    int ev = 0;

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int pos = 0; pos < total; pos += block)
    {
        const int bs = juce::jmin (block, total - pos);
        io.clear();
        for (int c = 0; c < mainCh; ++c)
            if (pos < n) io.copyFrom (c, 0, in, c, pos, juce::jmin (bs, n - pos));
        if (hasKick)
            for (int c = 0; c < io.getNumChannels() - mainCh; ++c)
                if (pos < kick.getNumSamples())
                    io.copyFrom (mainCh + c, 0, kick, c % kick.getNumChannels(), pos, juce::jmin (bs, kick.getNumSamples() - pos));
        mb.clear();
        while (ev < seq.getNumEvents())
        {
            const int s = (int) std::lround (seq.getEventPointer (ev)->message.getTimeStamp() * sr);
            if (s >= pos + bs) break;
            mb.addEvent (seq.getEventPointer (ev)->message, juce::jmax (0, s - pos));
            ++ev;
        }
        juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), bs);
        proc.processBlock (view, mb);
        for (int c = 0; c < mainCh; ++c) out.copyFrom (c, pos, view, c, 0, bs);
    }
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;

    // Remove the plugin latency so the output lines up sample-for-sample with the input.
    juce::AudioBuffer<float> aligned (mainCh, n);
    for (int c = 0; c < mainCh; ++c) aligned.copyFrom (c, 0, out, c, latency, n);

    if (! writeWav (cwdFile (outPath), aligned, sr)) { std::printf ("could not write %s\n", outPath.toRawUTF8()); return 1; }

    float peak = 0;
    for (int c = 0; c < mainCh; ++c) peak = juce::jmax (peak, aligned.getMagnitude (c, 0, n));
    std::printf ("rendered %.2f s @ %.0f Hz, block %d, latency %d samples (%.3f ms, compensated)\n",
                 n / sr, sr, block, latency, 1000.0 * latency / sr);
    std::printf ("output peak %.2f dBFS, triggers %d, render speed %.0fx realtime (%.2f%% CPU)\n",
                 juce::Decibels::gainToDecibels (peak), proc.telemetry.triggerCount.load(),
                 (n / sr * 1000.0) / ms, 100.0 * ms / (n / sr * 1000.0));

    if (auto shot = opt ("--screenshot"); shot.isNotEmpty())
    {
        // Replay the tail of the render so the meters/scope have something live to show.
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const int w = opt ("--width").isNotEmpty() ? opt ("--width").getIntValue() : 1000;
        ed->setSize (w, w * 640 / 1000);
        for (int k = 0; k < 12; ++k)
        {
            const int start = juce::jmax (0, n - (12 - k) * 2400);
            for (int pos = start; pos < start + 2400 && pos + block <= n; pos += block)
            {
                io.clear();
                for (int c = 0; c < mainCh; ++c) io.copyFrom (c, 0, in, c, pos, block);
                juce::MidiBuffer none;
                proc.processBlock (io, none);
            }
            if (auto* sc = dynamic_cast<SubChokeEditor*> (ed.get())) sc->refreshNow();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f (cwdFile (shot));
        f.deleteFile();
        juce::FileOutputStream fos (f);
        juce::PNGImageFormat().writeImageToStream (img, fos);
        std::printf ("wrote screenshot %s\n", shot.toRawUTF8());
    }

    if (auto refPath = opt ("--compare"); refPath.isNotEmpty())
    {
        juce::AudioBuffer<float> ref;
        double refSr = 0;
        if (! readWav (cwdFile (refPath), ref, refSr)) return 1;
        const int len = juce::jmin (ref.getNumSamples(), n);
        double errSq = 0, refSq = 0, maxErr = 0;
        for (int c = 0; c < mainCh; ++c)
            for (int i = 0; i < len; ++i)
            {
                const double a = aligned.getSample (c, i), b = ref.getSample (juce::jmin (c, ref.getNumChannels() - 1), i);
                errSq += (a - b) * (a - b); refSq += b * b; maxErr = std::max (maxErr, std::abs (a - b));
            }
        const double nullDb = 10.0 * std::log10 ((errSq + 1e-30) / (refSq + 1e-30));
        std::printf ("compare vs %s: null depth %.1f dB (lower = closer; < -90 is identical), max sample diff %.6f\n",
                     refPath.toRawUTF8(), nullDb, maxErr);
    }
    return 0;
}
