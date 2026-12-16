#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace subchoke
{
class SubChokeEditor;

/** Neon-on-black look. */
class CyberLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CyberLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (13.0f); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (14.0f); }

    static const juce::Colour bg, panel, cyan, magenta, text, dim;
};

/** Mix-in: right-click shows MIDI Learn / Clear for the attached parameter. */
struct MidiLearnable
{
    SubChokeEditor* editor = nullptr;
    int paramIndex = -1;
    bool handleRightClick (const juce::MouseEvent&, juce::Component& self);
};

class Knob : public juce::Component
{
public:
    Knob (SubChokeEditor&, const char* paramID, const juce::String& label, bool big = false);
    void resized() override;
    void paint (juce::Graphics&) override;

    struct LearnSlider : juce::Slider, MidiLearnable
    {
        void mouseDown (const juce::MouseEvent& e) override { if (! handleRightClick (e, *this)) Slider::mouseDown (e); }
    } slider;
    juce::Label name;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    bool isBig;
};

class Choice : public juce::Component
{
public:
    Choice (SubChokeEditor&, const char* paramID, const juce::String& label);
    void resized() override;
    void paint (juce::Graphics&) override;

    struct LearnCombo : juce::ComboBox, MidiLearnable
    {
        void mouseDown (const juce::MouseEvent& e) override { if (! handleRightClick (e, *this)) ComboBox::mouseDown (e); }
    } box;
    juce::Label name;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

class Toggle : public juce::Component
{
public:
    Toggle (SubChokeEditor&, const char* paramID, const juce::String& label);
    void resized() override { button.setBounds (getLocalBounds()); }
    void paint (juce::Graphics&) override;

    struct LearnButton : juce::ToggleButton, MidiLearnable
    {
        void mouseDown (const juce::MouseEvent& e) override { if (! handleRightClick (e, *this)) ToggleButton::mouseDown (e); }
    } button;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

/** Waveform of the driven input (magenta) vs. what comes out of the clipper (cyan). */
class Scope : public juce::Component
{
public:
    explicit Scope (Telemetry& t) : tel (t) {}
    void paint (juce::Graphics&) override;
private:
    Telemetry& tel;
};

/** IN / CLIP / OUT meters. */
class Meters : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void set (float in, float clipDb, float out);
private:
    float inDb = -100, clip = 0, outDb = -100;
};

class Content : public juce::Component
{
public:
    explicit Content (SubChokeEditor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    SubChokeEditor& ed;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Choice> choices;
    juce::OwnedArray<Toggle> toggles;
    Knob* driveKnob = nullptr;
    Scope scope;
    Meters meters;
    juce::ComboBox presetBox;
    juce::TextButton saveButton { "SAVE" };
    juce::Label latencyLabel, statusLabel;
    bool ledOn = false, gateOn = false;
    juce::Rectangle<int> ledArea;
    std::map<juce::String, juce::Rectangle<int>> sections;

    Knob& knob (const char* id) { for (auto* k : knobs) if (k->getComponentID() == id) return *k; jassertfalse; return *knobs[0]; }
    Choice& choice (const char* id) { for (auto* c : choices) if (c->getComponentID() == id) return *c; jassertfalse; return *choices[0]; }
    Toggle& toggle (const char* id) { for (auto* t : toggles) if (t->getComponentID() == id) return *t; jassertfalse; return *toggles[0]; }
};

class SubChokeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designW = 1000, designH = 640;

    explicit SubChokeEditor (SubChokeProcessor&);
    ~SubChokeEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (CyberLookAndFeel::bg); }

    SubChokeProcessor& proc;
    int indexOf (const char* paramID) const;
    void refreshPresetList();
    void refreshNow() { timerCallback(); } // for the screenshot tool

private:
    void timerCallback() override;
    void presetChosen();
    void savePreset();

    CyberLookAndFeel lnf;
    Content content;
    int lastTriggerCount = 0, ledFrames = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> userPresets;
};
} // namespace subchoke
