#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Every parameter's ID, name and range lives here. IDs are permanent: renaming one breaks
// saved sessions and automation, so add new ones rather than changing old ones.
namespace subchoke::pid
{
    // Global
    inline constexpr const char* mode        = "mode";        // Live / Studio

    // 1. Note selection
    inline constexpr const char* noteSource  = "noteSource";  // Param / MIDI / Track
    inline constexpr const char* note        = "note";        // C..B
    inline constexpr const char* octave      = "octave";      // 0..3
    inline constexpr const char* glide       = "glide";       // ms
    inline constexpr const char* fineTune    = "fineTune";    // cents

    // 2. Detector
    inline constexpr const char* trigSource  = "trigSource";  // Guitar / MIDI / Both
    inline constexpr const char* detCutoff   = "detCutoff";   // Hz
    inline constexpr const char* sensitivity = "sensitivity"; // threshold dB
    inline constexpr const char* hysteresis  = "hysteresis";  // dB
    inline constexpr const char* attack      = "attack";      // ms
    inline constexpr const char* tail        = "tail";        // ms
    inline constexpr const char* trigMode    = "trigMode";    // Gate / Hit

    // 3. 808 generator
    inline constexpr const char* dropAmount  = "dropAmount";  // semitones
    inline constexpr const char* dropTime    = "dropTime";    // ms
    inline constexpr const char* drivePre    = "drivePre";    // dB

    // 4. Mix
    inline constexpr const char* subLevel    = "subLevel";    // dB (-60 = off)
    inline constexpr const char* dryLevel    = "dryLevel";    // dB (-60 = off)
    inline constexpr const char* subSolo     = "subSolo";
    inline constexpr const char* duckDepth   = "duckDepth";   // dB
    inline constexpr const char* duckRelease = "duckRelease"; // ms

    // 5. Clipper
    inline constexpr const char* drive       = "drive";       // dB
    inline constexpr const char* shape       = "shape";       // 0 soft .. 1 hard
    inline constexpr const char* ceiling     = "ceiling";     // dBFS
    inline constexpr const char* output      = "output";      // dB
    inline constexpr const char* autoGain    = "autoGain";
    inline constexpr const char* oversample  = "oversample";  // Off/2x/4x/8x
}

namespace subchoke
{
    enum class Mode        { live = 0, studio };
    enum class NoteSource  { param = 0, midi, track };
    enum class TrigSource  { guitar = 0, midi, both };
    enum class TrigMode    { gate = 0, hit };

    inline constexpr float minusInfDb = -60.0f; // level knobs at the bottom = silence

    inline const juce::StringArray noteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
