#include "PluginEditor.h"
#include "Presets.h"

namespace subchoke
{
const juce::Colour CyberLookAndFeel::bg      { 0xff07080d };
const juce::Colour CyberLookAndFeel::panel   { 0xff10131d };
const juce::Colour CyberLookAndFeel::cyan    { 0xff19f0ff };
const juce::Colour CyberLookAndFeel::magenta { 0xffff2bd6 };
const juce::Colour CyberLookAndFeel::text    { 0xffd8e4f0 };
const juce::Colour CyberLookAndFeel::dim     { 0xff56607a };

CyberLookAndFeel::CyberLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.08f));
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, dim);
    setColour (juce::ComboBox::arrowColourId, cyan);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, cyan.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::buttonColourId, panel.brighter (0.08f));
    setColour (juce::TextButton::textColourOffId, cyan);
    setColour (juce::TextEditor::backgroundColourId, panel);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
}

void CyberLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float start, float end, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();
    const float rad = size * 0.5f;
    const float thick = juce::jmax (3.0f, rad * 0.14f);
    const float angle = start + pos * (end - start);
    const bool learning = s.getProperties()["learning"];
    const auto accent = learning ? magenta : cyan;

    juce::Path track;
    track.addCentredArc (c.x, c.y, rad - thick, rad - thick, 0, start, end, true);
    g.setColour (dim.withAlpha (0.45f));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, rad - thick, rad - thick, 0, start, angle, true);
    for (int i = 3; i >= 1; --i) // glow
    {
        g.setColour (accent.withAlpha (0.08f * (float) i));
        g.strokePath (arc, juce::PathStrokeType (thick + (float) (4 - i) * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (accent);
    g.strokePath (arc, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float inner = rad - thick * 2.2f;
    g.setGradientFill (juce::ColourGradient (panel.brighter (0.25f), c.x, c.y - inner, panel.darker (0.4f), c.x, c.y + inner, false));
    g.fillEllipse (c.x - inner, c.y - inner, inner * 2, inner * 2);
    g.setColour (accent.withAlpha (0.5f));
    g.drawEllipse (c.x - inner, c.y - inner, inner * 2, inner * 2, 1.0f);

    juce::Path ptr;
    ptr.addRoundedRectangle (-thick * 0.35f, -inner + 3.0f, thick * 0.7f, inner * 0.45f, thick * 0.3f);
    g.setColour (juce::Colours::white);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c));
}

void CyberLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hi, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const bool learning = b.getProperties()["learning"];
    const auto accent = learning ? magenta : cyan;
    g.setColour (on ? accent.withAlpha (0.22f) : panel.brighter (hi ? 0.15f : 0.06f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? accent : dim);
    g.drawRoundedRectangle (r, 4.0f, on ? 1.6f : 1.0f);
    g.setColour (on ? juce::Colours::white : text.withAlpha (0.7f));
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

void CyberLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    const bool learning = box.getProperties()["learning"];
    g.setColour (findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (learning ? magenta : (box.hasKeyboardFocus (true) ? cyan : dim));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (cyan);
    g.fillPath (arrow);
}

//==============================================================================
bool MidiLearnable::handleRightClick (const juce::MouseEvent& e, juce::Component& self)
{
    if (! e.mods.isPopupMenu() || editor == nullptr || paramIndex < 0) return false;

    auto& proc = editor->proc;
    juce::PopupMenu m;
    const int cc = proc.getCcForParam (paramIndex);
    m.addSectionHeader (proc.getParameters()[paramIndex]->getName (64));
    m.addItem (1, "MIDI Learn");
    m.addItem (2, cc >= 0 ? "Clear MIDI (CC " + juce::String (cc) + ")" : "Clear MIDI", cc >= 0);
    if (proc.getLearningParam() == paramIndex) m.addItem (3, "Cancel MIDI Learn");

    juce::Component::SafePointer<juce::Component> safe (&self);
    const int idx = paramIndex;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&self), [safe, idx, &proc] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) proc.startMidiLearn (idx);
        if (r == 2) proc.clearMidiMapping (idx);
        if (r == 3) proc.cancelMidiLearn();
    });
    return true;
}

//==============================================================================
Knob::Knob (SubChokeEditor& ed, const char* id, const juce::String& label, bool big) : isBig (big)
{
    setComponentID (id);
    slider.editor = &ed;
    slider.paramIndex = ed.indexOf (id);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, big ? 110 : 76, big ? 22 : 16);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setDoubleClickReturnValue (true, ed.proc.apvts.getParameter (id)->convertFrom0to1 (ed.proc.apvts.getParameter (id)->getDefaultValue()));
    if (big) slider.setColour (juce::Slider::textBoxTextColourId, CyberLookAndFeel::cyan);
    addAndMakeVisible (slider);
    name.setText (label.toUpperCase(), juce::dontSendNotification);
    name.setJustificationType (juce::Justification::centred);
    name.setFont (juce::FontOptions (big ? 18.0f : 11.5f, juce::Font::bold));
    name.setColour (juce::Label::textColourId, big ? CyberLookAndFeel::magenta : CyberLookAndFeel::text.withAlpha (0.8f));
    name.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (name);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ed.proc.apvts, id, slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    name.setBounds (r.removeFromTop (isBig ? 24 : 15));
    slider.setBounds (r);
}

void Knob::paint (juce::Graphics&) {}

Choice::Choice (SubChokeEditor& ed, const char* id, const juce::String& label)
{
    setComponentID (id);
    box.editor = &ed;
    box.paramIndex = ed.indexOf (id);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (ed.proc.apvts.getParameter (id)))
        box.addItemList (c->choices, 1);
    addAndMakeVisible (box);
    name.setText (label.toUpperCase(), juce::dontSendNotification);
    name.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    name.setColour (juce::Label::textColourId, CyberLookAndFeel::text.withAlpha (0.65f));
    addAndMakeVisible (name);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (ed.proc.apvts, id, box);
}

void Choice::resized()
{
    auto r = getLocalBounds();
    name.setBounds (r.removeFromTop (14));
    box.setBounds (r.reduced (0, 1));
}

void Choice::paint (juce::Graphics&) {}

Toggle::Toggle (SubChokeEditor& ed, const char* id, const juce::String& label)
{
    setComponentID (id);
    button.editor = &ed;
    button.paramIndex = ed.indexOf (id);
    button.setButtonText (label.toUpperCase());
    addAndMakeVisible (button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (ed.proc.apvts, id, button);
}

void Toggle::paint (juce::Graphics&) {}

//==============================================================================
void Scope::paint (juce::Graphics& g)
{
    using L = CyberLookAndFeel;
    auto r = getLocalBounds().toFloat();
    g.setColour (L::panel);
    g.fillRoundedRectangle (r, 6.0f);
    r = r.reduced (6.0f);

    const float midY = r.getCentreY();
    const float scale = r.getHeight() * 0.5f / 2.0f; // +/-2 x ceiling visible
    g.setColour (L::dim.withAlpha (0.35f));
    g.drawHorizontalLine ((int) midY, r.getX(), r.getRight());
    g.setColour (L::cyan.withAlpha (0.35f));
    const float ceilTop = midY - scale, ceilBot = midY + scale;
    for (float yy : { ceilTop, ceilBot })
        for (float xx = r.getX(); xx < r.getRight(); xx += 8.0f)
            g.drawHorizontalLine ((int) yy, xx, juce::jmin (r.getRight(), xx + 4.0f));

    const int points = juce::jmin ((int) r.getWidth(), Telemetry::scopeSize - 1);
    const int w = tel.scopeWrite.load (std::memory_order_acquire);
    auto yOf = [&] (float v) { return juce::jlimit (r.getY(), r.getBottom(), midY - v * scale); };

    for (int pass = 0; pass < 2; ++pass)
    {
        auto& mn = pass == 0 ? tel.preMin : tel.postMin;
        auto& mx = pass == 0 ? tel.preMax : tel.postMax;
        g.setColour (pass == 0 ? L::magenta.withAlpha (0.45f) : L::cyan.withAlpha (0.9f));
        for (int i = 0; i < points; ++i)
        {
            const int idx = (w - points + i + Telemetry::scopeSize) % Telemetry::scopeSize;
            const float x = r.getX() + (float) i * r.getWidth() / (float) points;
            const float y1 = yOf (mx[(size_t) idx].load (std::memory_order_relaxed));
            const float y2 = yOf (mn[(size_t) idx].load (std::memory_order_relaxed));
            g.drawVerticalLine ((int) x, juce::jmin (y1, y2), juce::jmax (y1, y2) + 1.0f);
        }
    }
    g.setColour (L::text.withAlpha (0.5f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("DRIVEN INPUT", r.removeFromTop (14).removeFromLeft (100), juce::Justification::left);
    g.setColour (L::cyan.withAlpha (0.8f));
    g.drawText ("CLIPPED OUTPUT", r.removeFromTop (14).removeFromLeft (120), juce::Justification::left);
}

void Meters::set (float in, float clipDb, float out)
{
    auto todb = [] (float v) { return v > 1.0e-5f ? 20.0f * std::log10 (v) : -100.0f; };
    inDb = juce::jmax (todb (in), inDb - 1.5f);
    outDb = juce::jmax (todb (out), outDb - 1.5f);
    clip = juce::jmax (clipDb, clip - 0.6f);
    repaint();
}

void Meters::paint (juce::Graphics& g)
{
    using L = CyberLookAndFeel;
    auto r = getLocalBounds().toFloat();
    g.setColour (L::panel);
    g.fillRoundedRectangle (r, 6.0f);
    r = r.reduced (8.0f, 6.0f);
    auto labels = r.removeFromBottom (14);
    const float bw = r.getWidth() / 3.0f;

    auto bar = [&] (int i, float norm, juce::Colour c, const juce::String& label, const juce::String& value)
    {
        auto b = juce::Rectangle<float> (r.getX() + bw * (float) i, r.getY(), bw, r.getHeight()).reduced (5.0f, 0.0f);
        auto lb = juce::Rectangle<float> (b.getX() - 4.0f, labels.getY(), b.getWidth() + 8.0f, labels.getHeight());
        g.setColour (L::bg);
        g.fillRoundedRectangle (b, 3.0f);
        auto fill = b.withTop (b.getBottom() - b.getHeight() * juce::jlimit (0.0f, 1.0f, norm));
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.5f), fill.getX(), b.getBottom(), c, fill.getX(), b.getY(), false));
        g.fillRoundedRectangle (fill, 3.0f);
        g.setColour (L::text.withAlpha (0.6f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (label, lb, juce::Justification::centred);
        g.setColour (L::text);
        g.drawText (value, b.withHeight (14.0f), juce::Justification::centred);
    };
    auto dbNorm = [] (float db) { return (db + 48.0f) / 48.0f; };
    auto num = [] (float db) { return db > -99 ? juce::String (juce::roundToInt (db)) : juce::String ("-"); };
    bar (0, dbNorm (inDb), L::cyan, "IN", num (inDb));
    bar (1, clip / 24.0f, L::magenta, "CLIP", juce::String (clip, 1));
    bar (2, dbNorm (outDb), L::cyan, "OUT", num (outDb));
}

//==============================================================================
Content::Content (SubChokeEditor& e) : ed (e), scope (e.proc.telemetry)
{
    using namespace pid;
    auto addK = [this] (const char* id, const char* label, bool big = false) -> Knob& { return *knobs.add (new Knob (ed, id, label, big)); };
    auto addC = [this] (const char* id, const char* label) -> Choice& { return *choices.add (new Choice (ed, id, label)); };
    auto addT = [this] (const char* id, const char* label) -> Toggle& { return *toggles.add (new Toggle (ed, id, label)); };

    addC (noteSource, "Note Source"); addC (note, "Note");
    addK (octave, "Octave"); addK (glide, "Glide"); addK (fineTune, "Fine");
    addC (trigSource, "Trigger"); addC (trigMode, "Mode");
    addK (detCutoff, "Cutoff"); addK (sensitivity, "Sens"); addK (hysteresis, "Hyst"); addK (attack, "Attack"); addK (tail, "Tail");
    addK (dropAmount, "Pitch Drop"); addK (dropTime, "Drop Time"); addK (drivePre, "808 Drive");
    addK (subLevel, "808 Level"); addK (dryLevel, "Dry"); addK (duckDepth, "Kick Duck"); addK (duckRelease, "Duck Rel");
    addT (subSolo, "808 Solo");
    driveKnob = &addK (drive, "Drive", true);
    addK (shape, "Shape"); addK (ceiling, "Ceiling"); addK (output, "Output");
    addT (autoGain, "Auto-Gain");
    addC (oversample, "Oversampling"); addC (mode, "Latency Mode");

    for (auto* c : knobs) addAndMakeVisible (c);
    for (auto* c : choices) addAndMakeVisible (c);
    for (auto* c : toggles) addAndMakeVisible (c);
    addAndMakeVisible (scope);
    addAndMakeVisible (meters);
    addAndMakeVisible (presetBox);
    addAndMakeVisible (saveButton);
    addAndMakeVisible (latencyLabel);
    addAndMakeVisible (statusLabel);
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    statusLabel.setJustificationType (juce::Justification::centred);
    statusLabel.setFont (juce::FontOptions (12.0f));
    statusLabel.setColour (juce::Label::textColourId, CyberLookAndFeel::magenta);
    presetBox.setTextWhenNothingSelected ("Presets");
}

void Content::paint (juce::Graphics& g)
{
    using L = CyberLookAndFeel;
    g.setGradientFill (juce::ColourGradient (L::bg.brighter (0.04f), 0, 0, L::bg, 0, (float) getHeight(), false));
    g.fillAll();

    // subtle grid
    g.setColour (L::cyan.withAlpha (0.025f));
    for (int x = 0; x < getWidth(); x += 20) g.drawVerticalLine (x, 0, (float) getHeight());
    for (int y = 0; y < getHeight(); y += 20) g.drawHorizontalLine (y, 0, (float) getWidth());

    // title
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (L::magenta.withAlpha (0.12f * (float) i));
        g.drawText ("SUBCHOKE", 18 - i, 12, 220, 36, juce::Justification::left);
    }
    g.setColour (juce::Colours::white);
    g.drawText ("SUBCHOKE", 18, 12, 220, 36, juce::Justification::left);
    g.setFont (juce::FontOptions (11.0f));
    g.setColour (L::cyan.withAlpha (0.7f));
    g.drawText ("808 SUB // CHOKE CLIPPER", 190, 26, 200, 16, juce::Justification::left);

    for (auto& [title, rect] : sections)
    {
        auto r = rect.toFloat();
        g.setColour (L::panel.withAlpha (0.85f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (L::cyan.withAlpha (0.18f));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setColour (L::cyan);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (title.substring (2), r.reduced (12, 6).removeFromTop (14), juce::Justification::left);
    }

    // trigger LED
    auto led = ledArea.toFloat();
    const auto ledCol = ledOn ? L::magenta : (gateOn ? L::magenta.withAlpha (0.35f) : L::dim.withAlpha (0.4f));
    if (ledOn)
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (L::magenta.withAlpha (0.12f * (float) i));
            g.fillEllipse (led.expanded ((float) (4 - i) * 3.0f));
        }
    g.setColour (ledCol);
    g.fillEllipse (led);
    g.setColour (L::text.withAlpha (0.6f));
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("CHUG", ledArea.translated (-38, 0).withWidth (34), juce::Justification::centredRight);
}

void Content::resized()
{
    using namespace pid;
    sections.clear();

    // Header
    presetBox.setBounds (372, 16, 210, 28);
    saveButton.setBounds (588, 16, 56, 28);
    choice (mode).setBounds (656, 6, 100, 40);
    latencyLabel.setBounds (764, 8, 150, 40);
    ledArea = { 962, 22, 16, 16 };
    statusLabel.setBounds (300, 48, 400, 16);

    auto placeKnobs = [] (juce::Rectangle<int> row, std::initializer_list<Knob*> ks)
    {
        const int w = row.getWidth() / (int) ks.size();
        for (auto* k : ks) k->setBounds (row.removeFromLeft (w).reduced (2, 0));
    };

    // Left column: NOTE + DETECTOR
    juce::Rectangle<int> noteR (14, 68, 320, 150), detR (14, 226, 320, 206);
    sections["1 NOTE"] = noteR;
    sections["2 DETECTOR"] = detR;
    {
        auto r = noteR.reduced (12, 0).withTrimmedTop (26).withTrimmedBottom (6);
        auto top = r.removeFromTop (38);
        choice (noteSource).setBounds (top.removeFromLeft (200));
        top.removeFromLeft (10);
        choice (note).setBounds (top);
        r.removeFromTop (4);
        placeKnobs (r, { &knob (octave), &knob (glide), &knob (fineTune) });
    }
    {
        auto r = detR.reduced (8, 0).withTrimmedTop (26).withTrimmedBottom (8);
        auto top = r.removeFromTop (38).reduced (4, 0);
        choice (trigSource).setBounds (top.removeFromLeft (145));
        top.removeFromLeft (10);
        choice (trigMode).setBounds (top);
        r.removeFromTop (10);
        placeKnobs (r.withHeight (juce::jmin (r.getHeight(), 112)),
                    { &knob (detCutoff), &knob (sensitivity), &knob (hysteresis), &knob (attack), &knob (tail) });
    }

    // Centre: CLIPPER
    juce::Rectangle<int> clipR (344, 68, 312, 364);
    sections["5 CLIPPER"] = clipR;
    {
        auto r = clipR.reduced (12, 0).withTrimmedTop (22).withTrimmedBottom (8);
        driveKnob->setBounds (r.removeFromTop (196).reduced (30, 0));
        r.removeFromTop (4);
        auto row = r.removeFromTop (86);
        placeKnobs (row, { &knob (shape), &knob (ceiling), &knob (output) });
        r.removeFromTop (4);
        auto bottom = r.removeFromTop (42);
        toggle (autoGain).setBounds (bottom.removeFromLeft (120).withTrimmedTop (14));
        bottom.removeFromLeft (16);
        choice (oversample).setBounds (bottom);
    }

    // Right: 808 + MIX
    juce::Rectangle<int> genR (666, 68, 320, 136), mixR (666, 212, 320, 220);
    sections["3 808 GENERATOR"] = genR;
    sections["4 MIX"] = mixR;
    placeKnobs (genR.reduced (12, 0).withTrimmedTop (26).withTrimmedBottom (8),
                { &knob (dropAmount), &knob (dropTime), &knob (drivePre) });
    {
        auto r = mixR.reduced (12, 0).withTrimmedTop (26).withTrimmedBottom (8);
        auto row1 = r.removeFromTop (r.getHeight() - 40);
        placeKnobs (row1.withSizeKeepingCentre (row1.getWidth(), juce::jmin (row1.getHeight(), 120)),
                    { &knob (subLevel), &knob (dryLevel), &knob (duckDepth), &knob (duckRelease) });
        toggle (subSolo).setBounds (r.withSizeKeepingCentre (130, 28));
    }

    scope.setBounds (14, 442, 840, 184);
    meters.setBounds (864, 442, 122, 184);
}

//==============================================================================
SubChokeEditor::SubChokeEditor (SubChokeProcessor& p) : AudioProcessorEditor (p), proc (p), content (*this)
{
    setLookAndFeel (&lnf);
    content.setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.setBounds (0, 0, designW, designH);

    content.presetBox.onChange = [this] { presetChosen(); };
    content.saveButton.onClick = [this] { savePreset(); };
    refreshPresetList();
    content.presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    setResizable (true, true);
    setResizeLimits (designW * 6 / 10, designH * 6 / 10, designW * 2, designH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) designW / designH);
    setSize (designW, designH);
    startTimerHz (30);
}

SubChokeEditor::~SubChokeEditor()
{
    proc.cancelMidiLearn();
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

int SubChokeEditor::indexOf (const char* id) const
{
    const auto& ps = proc.getParameters();
    for (int i = 0; i < ps.size(); ++i)
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ps[i]))
            if (rp->getParameterID() == id) return i;
    return -1;
}

void SubChokeEditor::resized()
{
    const float s = (float) getWidth() / (float) designW;
    content.setTransform (juce::AffineTransform::scale (s));
}

void SubChokeEditor::refreshPresetList()
{
    auto& box = content.presetBox;
    box.clear (juce::dontSendNotification);
    const auto& fp = getFactoryPresets();
    box.addSectionHeading ("Factory");
    for (int i = 0; i < (int) fp.size(); ++i) box.addItem (fp[(size_t) i].name, i + 1);

    userPresets.clear();
    auto folder = getUserPresetFolder();
    if (folder.isDirectory())
        for (auto& f : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + userPresetExtension))
            userPresets.add (f);
    userPresets.sort();
    if (! userPresets.isEmpty())
    {
        box.addSectionHeading ("User");
        for (int i = 0; i < userPresets.size(); ++i) box.addItem (userPresets[i].getFileNameWithoutExtension(), 100 + i);
    }
    box.addSeparator();
    box.addItem ("Load preset file...", 999);
}

void SubChokeEditor::presetChosen()
{
    const int id = content.presetBox.getSelectedId();
    if (id >= 1 && id < 100)
    {
        proc.setCurrentProgram (id - 1);
    }
    else if (id >= 100 && id < 999)
    {
        if (auto xml = juce::XmlDocument::parse (userPresets[id - 100]))
            proc.apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }
    else if (id == 999)
    {
        chooser = std::make_unique<juce::FileChooser> ("Load SUBCHOKE preset", getUserPresetFolder(), juce::String ("*") + userPresetExtension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (auto xml = juce::XmlDocument::parse (fc.getResult()))
                                      if (xml->hasTagName (proc.apvts.state.getType()))
                                          proc.apvts.replaceState (juce::ValueTree::fromXml (*xml));
                                  content.presetBox.setSelectedId (0, juce::dontSendNotification);
                              });
    }
}

void SubChokeEditor::savePreset()
{
    auto folder = getUserPresetFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save SUBCHOKE preset", folder.getChildFile (juce::String ("My Preset") + userPresetExtension),
                                                   juce::String ("*") + userPresetExtension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              f = f.withFileExtension (userPresetExtension);
                              if (auto xml = proc.apvts.copyState().createXml())
                                  xml->writeTo (f);
                              refreshPresetList();
                          });
}

void SubChokeEditor::timerCallback()
{
    auto& t = proc.telemetry;
    content.meters.set (t.inPeak.exchange (0.0f), t.clipDb.exchange (0.0f), t.outPeak.exchange (0.0f));
    content.scope.repaint();

    const int tc = t.triggerCount.load();
    if (tc != lastTriggerCount) { lastTriggerCount = tc; ledFrames = 4; }
    const bool ledOn = ledFrames > 0;
    if (ledFrames > 0) --ledFrames;
    const bool gate = t.gate.load();
    if (ledOn != content.ledOn || gate != content.gateOn)
    {
        content.ledOn = ledOn; content.gateOn = gate;
        content.repaint (content.ledArea.expanded (12));
    }

    const int lat = proc.getReportedLatency();
    const double ms = 1000.0 * lat / juce::jmax (1.0, proc.getSampleRate());
    const bool studio = (int) proc.apvts.getRawParameterValue (pid::mode)->load() == (int) Mode::studio;
    content.latencyLabel.setText ("LATENCY\n" + juce::String (ms, 2) + " ms / " + juce::String (lat) + " smp", juce::dontSendNotification);
    content.latencyLabel.setColour (juce::Label::textColourId, (! studio && ms < 1.0) ? CyberLookAndFeel::cyan : CyberLookAndFeel::magenta);

    // MIDI-learn status + highlight
    const int learning = proc.getLearningParam();
    juce::String status;
    if (learning >= 0)
        status = "MIDI LEARN: move a control on your MIDI device for \"" + proc.getParameters()[learning]->getName (40) + "\"";
    else if ((int) proc.apvts.getRawParameterValue (pid::noteSource)->load() == (int) NoteSource::track)
        status = proc.isTrackActive() ? "TRACK: pitch tracking on (adds latency)" : "TRACK needs Latency Mode = Studio (using Note param)";
    content.statusLabel.setText (status, juce::dontSendNotification);

    auto mark = [learning] (juce::Component& c, int idx)
    {
        const bool l = idx == learning;
        if ((bool) c.getProperties()["learning"] != l) { c.getProperties().set ("learning", l); c.repaint(); }
    };
    for (auto* k : content.knobs) mark (k->slider, k->slider.paramIndex);
    for (auto* c : content.choices) mark (c->box, c->box.paramIndex);
    for (auto* b : content.toggles) mark (b->button, b->button.paramIndex);
}
} // namespace subchoke
