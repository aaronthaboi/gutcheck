#pragma once

#include <juce_core/juce_core.h>
#include <utility>
#include <vector>

namespace subchoke
{
struct FactoryPreset
{
    juce::String name;
    std::vector<std::pair<const char*, float>> values; // param ID -> real (not normalised) value
};

/** Built-in presets. A preset never touches your tuning/routing (Mode, Note Source, Note,
    Octave, Fine Tune, Glide, Trigger Source); any other parameter it doesn't list is reset
    to its default. */
const std::vector<FactoryPreset>& getFactoryPresets();

/** Folder for user presets: Documents/SUBCHOKE Presets */
juce::File getUserPresetFolder();
inline const char* userPresetExtension = ".subchoke";
} // namespace subchoke
