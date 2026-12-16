#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace subchoke
{
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using API = juce::AudioParameterInt;

static juce::NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
{
    juce::NormalisableRange<float> r (lo, hi, step);
    r.setSkewForCentre (centre);
    return r;
}

static juce::AudioParameterFloatAttributes withUnit (const char* unit, int decimals = 1)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (unit)
        .withStringFromValueFunction ([decimals, unit] (float v, int) { return juce::String (v, decimals) + " " + unit; });
}

static juce::AudioParameterFloatAttributes levelAttr()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int) { return v <= minusInfDb + 0.01f ? juce::String ("-inf dB") : juce::String (v, 1) + " dB"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return s.trim().startsWithIgnoreCase ("-inf") ? minusInfDb : s.getFloatValue(); });
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace pid;
    auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> ps;
    // On/off switches are two-item choices: they always read back exactly 0 or 1, so a saved
    // session restores bit-exact whatever value a host wrote to them.

    ps.push_back (std::make_unique<APC> (id (mode), "Mode", juce::StringArray { "Live", "Studio" }, 0));

    ps.push_back (std::make_unique<APC> (id (noteSource), "Note Source",
                                         juce::StringArray { "Param", "MIDI", "Track (Studio, +latency)" }, 0));
    ps.push_back (std::make_unique<APC> (id (note), "Note", noteNames, 4));
    ps.push_back (std::make_unique<API> (id (octave), "Octave", 0, 3, 1));
    ps.push_back (std::make_unique<APF> (id (glide), "Glide", juce::NormalisableRange<float> (0, 200, 0.1f), 0.0f, withUnit ("ms")));
    ps.push_back (std::make_unique<APF> (id (fineTune), "Fine Tune", juce::NormalisableRange<float> (-50, 50, 0.1f), 0.0f, withUnit ("ct")));

    ps.push_back (std::make_unique<APC> (id (trigSource), "Trigger Source", juce::StringArray { "Guitar", "MIDI", "Both" }, 0));
    ps.push_back (std::make_unique<APF> (id (detCutoff), "Detect Cutoff", skewed (60, 400, 150), 150.0f, withUnit ("Hz", 0)));
    ps.push_back (std::make_unique<APF> (id (sensitivity), "Sensitivity", juce::NormalisableRange<float> (-60, 0, 0.1f), -34.0f, withUnit ("dB")));
    ps.push_back (std::make_unique<APF> (id (hysteresis), "Hysteresis", juce::NormalisableRange<float> (0, 12, 0.1f), 6.0f, withUnit ("dB")));
    ps.push_back (std::make_unique<APF> (id (attack), "Attack", skewed (0.1f, 20, 2), 1.0f, withUnit ("ms", 2)));
    ps.push_back (std::make_unique<APF> (id (tail), "Tail", skewed (20, 2000, 300), 300.0f, withUnit ("ms", 0)));
    ps.push_back (std::make_unique<APC> (id (trigMode), "Trigger Mode", juce::StringArray { "Gate", "Hit" }, 0));

    ps.push_back (std::make_unique<APF> (id (dropAmount), "Pitch Drop", juce::NormalisableRange<float> (0, 24, 0.1f), 0.0f, withUnit ("st")));
    ps.push_back (std::make_unique<APF> (id (dropTime), "Drop Time", skewed (5, 150, 40), 40.0f, withUnit ("ms", 0)));
    ps.push_back (std::make_unique<APF> (id (drivePre), "808 Drive", juce::NormalisableRange<float> (0, 24, 0.1f), 0.0f, withUnit ("dB")));

    ps.push_back (std::make_unique<APF> (id (subLevel), "808 Level", juce::NormalisableRange<float> (minusInfDb, 12, 0.1f, 2.0f), 0.0f, levelAttr()));
    ps.push_back (std::make_unique<APF> (id (dryLevel), "Dry Level", juce::NormalisableRange<float> (minusInfDb, 6, 0.1f, 2.0f), 0.0f, levelAttr()));
    ps.push_back (std::make_unique<APC> (id (subSolo), "808 Solo", juce::StringArray { "Off", "On" }, 0));
    ps.push_back (std::make_unique<APF> (id (duckDepth), "Kick Duck", juce::NormalisableRange<float> (0, 24, 0.1f), 0.0f, withUnit ("dB")));
    ps.push_back (std::make_unique<APF> (id (duckRelease), "Duck Release", skewed (10, 300, 80), 80.0f, withUnit ("ms", 0)));

    ps.push_back (std::make_unique<APF> (id (drive), "Drive", juce::NormalisableRange<float> (0, 36, 0.01f), 12.0f, withUnit ("dB")));
    ps.push_back (std::make_unique<APF> (id (shape), "Shape", juce::NormalisableRange<float> (0, 1, 0.001f), 1.0f,
                                         juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                                             return v >= 0.999f ? juce::String ("Hard") : v <= 0.001f ? juce::String ("Soft") : juce::String (juce::roundToInt (v * 100)) + "% hard"; })));
    ps.push_back (std::make_unique<APF> (id (ceiling), "Ceiling", juce::NormalisableRange<float> (-12, 0, 0.01f), -0.3f, withUnit ("dBFS", 2)));
    ps.push_back (std::make_unique<APF> (id (output), "Output", juce::NormalisableRange<float> (-24, 6, 0.01f), 0.0f, withUnit ("dB")));
    ps.push_back (std::make_unique<APC> (id (autoGain), "Auto-Gain", juce::StringArray { "Off", "On" }, 1));
    ps.push_back (std::make_unique<APC> (id (oversample), "Oversampling", juce::StringArray { "Off", "2x", "4x", "8x" }, 1));

    return { ps.begin(), ps.end() };
}

//==============================================================================
SubChokeProcessor::SubChokeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Kick", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "SUBCHOKE", createParameterLayout())
{
    auto get = [this] (const char* s) { auto* v = apvts.getRawParameterValue (s); jassert (v != nullptr); return v; };
    using namespace pid;
    p = { get (mode), get (noteSource), get (note), get (octave), get (glide), get (fineTune),
          get (trigSource), get (detCutoff), get (sensitivity), get (hysteresis), get (attack), get (tail), get (trigMode),
          get (dropAmount), get (dropTime), get (drivePre),
          get (subLevel), get (dryLevel), get (subSolo), get (duckDepth), get (duckRelease),
          get (drive), get (shape), get (ceiling), get (output), get (autoGain), get (oversample) };

    for (auto& c : ccMap) c.store (-1);
    paramList = getParameters();
    startTimerHz (10);
}

SubChokeProcessor::~SubChokeProcessor() { stopTimer(); }

bool SubChokeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

//==============================================================================
void SubChokeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxChunk = juce::jlimit (32, 2048, samplesPerBlock > 0 ? samplesPerBlock : 512);

    clipper.prepare (sr, maxChunk, 2);
    detector.prepare (sr);
    sub.prepare (sr);
    ducker.prepare (sr);
    yin.prepare (sr);

    preScope.setSize (2, maxChunk);
    trackDelayLen = yin.getLatencySamples();
    trackDelay.setSize (2, trackDelayLen + 1);
    trackDelay.clear();
    trackDelayWrite = 0;

    for (auto* s : { &subGain, &dryGain, &duckDepthSm })
        s->reset (sr, 0.02);
    scopeDecim = juce::jmax (1, (int) std::lround (sr / 4000.0));

    reset();
    updateLatency();
}

void SubChokeProcessor::reset()
{
    clipper.reset();
    detector.reset();
    sub.reset();
    ducker.reset();
    yin.reset();
    trackDelay.clear();
    numHeld = 0; midiGate = false; pendingMidiTrigger = false;
    snapSmoothers = true;
}

bool SubChokeProcessor::isTrackActive() const
{
    return (int) p.mode->load() == (int) Mode::studio && (int) p.noteSource->load() == (int) NoteSource::track;
}

int SubChokeProcessor::computeLatencySamples() const
{
    const bool studio = (int) p.mode->load() == (int) Mode::studio;
    int lat = clipper.getLatencySamples (studio, (int) p.oversample->load());
    if (isTrackActive()) lat += trackDelayLen;
    return lat;
}

void SubChokeProcessor::updateLatency()
{
    const int lat = computeLatencySamples();
    if (lat != getLatencySamples())
        setLatencySamples (lat);
}

//==============================================================================
static inline float dbToGain (float db) { return db <= minusInfDb + 0.01f ? 0.0f : std::exp (db * 0.11512925f); }

void SubChokeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainIn = getBusBuffer (buffer, true, 0);
    const int numCh = juce::jmin (2, mainIn.getNumChannels());
    const int total = buffer.getNumSamples();

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, total);

    const float* sc[2] = { nullptr, nullptr };
    int numSc = 0;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto scBuf = getBusBuffer (buffer, true, 1);
        numSc = juce::jmin (2, scBuf.getNumChannels());
        for (int c = 0; c < numSc; ++c) sc[c] = scBuf.getReadPointer (c);
    }

    // ---- read parameters once per block ----
    const bool studio = (int) p.mode->load() == (int) Mode::studio;
    Clipper::Targets ct;
    ct.driveDb = p.drive->load(); ct.shape = p.shape->load(); ct.ceilingDb = p.ceiling->load();
    ct.outputDb = p.output->load(); ct.autoGain = p.autoGain->load() > 0.5f; ct.studio = studio;
    ct.osIndex = (int) p.oversample->load();
    clipper.setTargets (ct);

    detector.setSettings ({ p.detCutoff->load(), p.sensitivity->load(), p.hysteresis->load() });

    SubGenerator::Settings gs;
    gs.attackMs = p.attack->load(); gs.tailMs = p.tail->load();
    gs.dropSemis = p.dropAmount->load(); gs.dropMs = p.dropTime->load();
    gs.glideMs = p.glide->load(); gs.drivePreDb = p.drivePre->load();
    gs.hitMode = (int) p.trigMode->load() == (int) TrigMode::hit;
    sub.setSettings (gs);
    sub.setFineTune (p.fineTune->load());
    ducker.setRelease (p.duckRelease->load());

    subGain.setTargetValue (dbToGain (p.subLevel->load()));
    dryGain.setTargetValue (p.subSolo->load() > 0.5f ? 0.0f : dbToGain (p.dryLevel->load()));
    duckDepthSm.setTargetValue (p.duckDepth->load());
    if (snapSmoothers)
    {
        for (auto* s : { &subGain, &dryGain, &duckDepthSm }) s->setCurrentAndTargetValue (s->getTargetValue());
        snapSmoothers = false;
    }

    float inPeak = 0;
    for (int c = 0; c < numCh; ++c) inPeak = juce::jmax (inPeak, mainIn.getMagnitude (c, 0, total));

    float* chans[2] = { mainIn.getWritePointer (0), numCh > 1 ? mainIn.getWritePointer (1) : nullptr };
    for (int pos = 0; pos < total; pos += maxChunk)
    {
        const int n = juce::jmin (maxChunk, total - pos);
        float* cp[2] = { chans[0] + pos, chans[1] != nullptr ? chans[1] + pos : nullptr };
        const float* sp[2] = { sc[0] != nullptr ? sc[0] + pos : nullptr, sc[1] != nullptr ? sc[1] + pos : nullptr };
        processChunk (cp, numCh, sp, numSc, n, midi, pos);
    }

    // Telemetry (peak-hold decays in the editor)
    auto bump = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    bump (telemetry.inPeak, inPeak);
}

void SubChokeProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (const int learn = learnParam.load(); learn >= 0 && learn < paramList.size())
        {
            for (auto& c : ccMap) if (c.load() == learn) c.store (-1);
            ccMap[(size_t) cc].store (learn);
            learnParam.store (-1);
        }
        if (const int idx = ccMap[(size_t) cc].load(); idx >= 0 && idx < paramList.size())
            paramList[idx]->setValueNotifyingHost ((float) m.getControllerValue() / 127.0f);
        if (cc == 123 || cc == 120) { numHeld = 0; midiGate = false; }
        return;
    }

    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        int w = 0;
        for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] != n) held[(size_t) w++] = held[(size_t) i];
        numHeld = w;
        if (numHeld < (int) held.size()) held[(size_t) numHeld++] = n;
        midiPitchNote = n;
        pendingMidiTrigger = true;
        pendingVelocity = juce::jmax (0.05f, m.getFloatVelocity());
    }
    else if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        int w = 0;
        for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] != n) held[(size_t) w++] = held[(size_t) i];
        numHeld = w;
        if (numHeld > 0) midiPitchNote = held[(size_t) numHeld - 1]; // fall back to the previous held note
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        numHeld = 0;
    }
    midiGate = numHeld > 0;
}

void SubChokeProcessor::processChunk (float* const* ch, int numCh, const float* const* sc, int numSc,
                                      int numSamples, const juce::MidiBuffer& midi, int midiOffset)
{
    const bool trackActive = isTrackActive();
    if (trackActive != trackWasActive)
    {
        trackDelay.clear(); trackDelayWrite = 0; yin.reset();
        trackWasActive = trackActive;
    }

    // Track mode: analyse the live input, but delay the audio so pitch and notes line up.
    if (trackActive)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float mono = 0;
            for (int c = 0; c < numCh; ++c) mono += ch[c][i];
            yin.push (mono / (float) numCh);
            const int readPos = (trackDelayWrite + 1) % (trackDelayLen + 1);
            for (int c = 0; c < numCh; ++c)
            {
                trackDelay.setSample (c, trackDelayWrite, ch[c][i]);
                ch[c][i] = trackDelay.getSample (c, readPos);
            }
            trackDelayWrite = readPos;
        }
        telemetry.trackedNote.store (yin.getNote(), std::memory_order_relaxed);
    }

    const auto noteSrc = (NoteSource) juce::jlimit (0, 2, (int) p.noteSource->load());
    const auto trigSrc = (TrigSource) juce::jlimit (0, 2, (int) p.trigSource->load());
    const bool hit = (int) p.trigMode->load() == (int) TrigMode::hit;
    const bool guitarOn = trigSrc != TrigSource::midi;
    const bool midiOn = trigSrc != TrigSource::guitar;
    const int paramNote = 12 * ((int) p.octave->load() + 1) + juce::jlimit (0, 11, (int) p.note->load());

    auto pitchNote = [&]
    {
        if (noteSrc == NoteSource::midi && midiPitchNote >= 0) return midiPitchNote;
        if (noteSrc == NoteSource::track && trackActive && yin.getNote() >= 0) return yin.getNote();
        return paramNote;
    };
    sub.setPitch ((float) pitchNote());

    auto it = midi.findNextSamplePosition (midiOffset);
    const auto end = midi.end();
    float subPeak = 0;
    int triggers = 0;
    bool gateNow = false;

    for (int i = 0; i < numSamples; ++i)
    {
        while (it != end && (*it).samplePosition <= midiOffset + i)
        {
            handleMidi ((*it).getMessage());
            ++it;
            sub.setPitch ((float) pitchNote());
        }

        float mono = ch[0][i];
        if (numCh > 1) mono = 0.5f * (mono + ch[1][i]);
        const auto det = detector.process (mono);

        if (hit)
        {
            if (guitarOn && det.onset) { sub.trigger (1.0f); ++triggers; }
            if (midiOn && pendingMidiTrigger) { sub.trigger (pendingVelocity); ++triggers; }
            gateNow = (guitarOn && det.gate) || (midiOn && midiGate);
        }
        else
        {
            gateNow = (guitarOn && det.gate) || (midiOn && midiGate);
            if ((guitarOn && det.onset) || (midiOn && pendingMidiTrigger)) ++triggers;
            sub.setGate (gateNow, (midiOn && midiGate && ! (guitarOn && det.gate)) ? pendingVelocity : 1.0f);
        }
        pendingMidiTrigger = false;

        float scPeak = 0;
        for (int c = 0; c < numSc; ++c) scPeak = juce::jmax (scPeak, std::abs (sc[c][i]));
        const float duck = numSc > 0 ? ducker.process (scPeak) : ducker.process (0.0f);
        const float duckGain = std::exp (-duckDepthSm.getNextValue() * duck * 0.11512925f);

        const float s = sub.process() * subGain.getNextValue() * duckGain;
        subPeak = juce::jmax (subPeak, std::abs (s));
        const float dg = dryGain.getNextValue();
        for (int c = 0; c < numCh; ++c)
            ch[c][i] = ch[c][i] * dg + s;
    }

    auto* pre = preScope.getWritePointer (0);
    auto* post = preScope.getWritePointer (1);
    const auto m = clipper.process (ch, numCh, numSamples, pre, post);
    pushScope (pre, post, numSamples);

    auto bump = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    bump (telemetry.outPeak, m.outPeak);
    bump (telemetry.subPeak, subPeak);
    bump (telemetry.clipDb, m.preClipPeak > 1.0f ? 20.0f * std::log10 (m.preClipPeak) : 0.0f);
    telemetry.gate.store (gateNow, std::memory_order_relaxed);
    if (triggers > 0) telemetry.triggerCount.fetch_add (triggers, std::memory_order_relaxed);
}

void SubChokeProcessor::pushScope (const float* pre, const float* post, int n)
{
    auto& t = telemetry;
    for (int i = 0; i < n; ++i)
    {
        const float a = juce::jlimit (-4.0f, 4.0f, pre[i]), b = post[i];
        if (scopeCount == 0) { sPreMin = sPreMax = a; sPostMin = sPostMax = b; }
        else
        {
            sPreMin = juce::jmin (sPreMin, a); sPreMax = juce::jmax (sPreMax, a);
            sPostMin = juce::jmin (sPostMin, b); sPostMax = juce::jmax (sPostMax, b);
        }
        if (++scopeCount >= scopeDecim)
        {
            scopeCount = 0;
            const int w = t.scopeWrite.load (std::memory_order_relaxed);
            t.preMin[(size_t) w].store (sPreMin, std::memory_order_relaxed);
            t.preMax[(size_t) w].store (sPreMax, std::memory_order_relaxed);
            t.postMin[(size_t) w].store (sPostMin, std::memory_order_relaxed);
            t.postMax[(size_t) w].store (sPostMax, std::memory_order_relaxed);
            t.scopeWrite.store ((w + 1) % Telemetry::scopeSize, std::memory_order_release);
        }
    }
}

//==============================================================================
int SubChokeProcessor::getCcForParam (int paramIndex) const
{
    for (int cc = 0; cc < 128; ++cc)
        if (ccMap[(size_t) cc].load() == paramIndex) return cc;
    return -1;
}

void SubChokeProcessor::clearMidiMapping (int paramIndex)
{
    for (auto& c : ccMap) if (c.load() == paramIndex) c.store (-1);
}

int SubChokeProcessor::getNumPrograms() { return (int) getFactoryPresets().size(); }

const juce::String SubChokeProcessor::getProgramName (int i)
{
    const auto& ps = getFactoryPresets();
    return juce::isPositiveAndBelow (i, (int) ps.size()) ? ps[(size_t) i].name : juce::String();
}

void SubChokeProcessor::setCurrentProgram (int i)
{
    if (juce::isPositiveAndBelow (i, getNumPrograms()))
    {
        currentProgram = i;
        applyFactoryPreset (i);
    }
}

void SubChokeProcessor::applyFactoryPreset (int index)
{
    const auto& ps = getFactoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) ps.size())) return;
    const auto& preset = ps[(size_t) index];

    using namespace pid;
    static const juce::StringArray keep { mode, noteSource, note, octave, fineTune, glide, trigSource };

    for (auto* param : apvts.processor.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param);
        if (rp == nullptr || keep.contains (rp->getParameterID())) continue;

        float value = rp->convertFrom0to1 (rp->getDefaultValue());
        for (auto& [pidStr, v] : preset.values)
            if (rp->getParameterID() == pidStr) value = v;

        rp->beginChangeGesture();
        rp->setValueNotifyingHost (rp->convertTo0to1 (value));
        rp->endChangeGesture();
    }
    currentProgram = index;
}

//==============================================================================
void SubChokeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    auto* map = xml->createNewChildElement ("MidiMap");
    for (int cc = 0; cc < 128; ++cc)
    {
        const int idx = ccMap[(size_t) cc].load();
        if (idx >= 0 && idx < paramList.size())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (paramList[idx]))
            {
                auto* e = map->createNewChildElement ("Map");
                e->setAttribute ("cc", cc);
                e->setAttribute ("param", rp->getParameterID());
            }
    }
    xml->setAttribute ("program", currentProgram);
    copyXmlToBinary (*xml, dest);
}

void SubChokeProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    for (auto& c : ccMap) c.store (-1);
    if (auto* map = xml->getChildByName ("MidiMap"))
    {
        for (auto* e : map->getChildIterator())
        {
            const int cc = e->getIntAttribute ("cc", -1);
            const auto id = e->getStringAttribute ("param");
            for (int i = 0; i < paramList.size(); ++i)
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (paramList[i]))
                    if (rp->getParameterID() == id && juce::isPositiveAndBelow (cc, 128))
                        ccMap[(size_t) cc].store (i);
        }
        xml->removeChildElement (map, true);
    }
    currentProgram = xml->getIntAttribute ("program", 0);
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SubChokeProcessor::createEditor() { return new SubChokeEditor (*this); }
} // namespace subchoke

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new subchoke::SubChokeProcessor(); }
