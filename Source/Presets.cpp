#include "Presets.h"
#include "Params.h"

namespace subchoke
{
const std::vector<FactoryPreset>& getFactoryPresets()
{
    using namespace pid;
    static const std::vector<FactoryPreset> presets {
        { "GUTCHECK Choke", {
            { trigMode, 0 }, { attack, 1.0f }, { tail, 220 }, { sensitivity, -34 },
            { dropAmount, 5 }, { dropTime, 35 }, { drivePre, 6 },
            { subLevel, 3 }, { dryLevel, 0 },
            { drive, 20 }, { shape, 1.0f }, { ceiling, -0.3f }, { autoGain, 1 }, { oversample, 1 } } },

        { "Clean Sub Only", {
            { trigMode, 0 }, { attack, 3.0f }, { tail, 450 }, { sensitivity, -36 },
            { dropAmount, 0 }, { drivePre, 0 },
            { subLevel, -2 }, { dryLevel, 0 },
            { drive, 0 }, { shape, 0.0f }, { ceiling, 0 }, { autoGain, 0 }, { oversample, 1 } } },

        { "Breakdown Max", {
            { trigMode, 1 }, { attack, 0.5f }, { tail, 900 }, { sensitivity, -38 },
            { dropAmount, 12 }, { dropTime, 70 }, { drivePre, 12 },
            { subLevel, 6 }, { dryLevel, 0 }, { duckDepth, 9 }, { duckRelease, 90 },
            { drive, 30 }, { shape, 1.0f }, { ceiling, -0.3f }, { autoGain, 1 }, { oversample, 2 } } },

        { "Subtle Glue", {
            { trigMode, 0 }, { attack, 4.0f }, { tail, 300 }, { sensitivity, -40 },
            { dropAmount, 0 }, { drivePre, 0 },
            { subLevel, -10 }, { dryLevel, 0 },
            { drive, 6 }, { shape, 0.35f }, { ceiling, -0.5f }, { autoGain, 1 }, { oversample, 1 } } },
    };
    return presets;
}

juce::File getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("SUBCHOKE Presets");
}
} // namespace subchoke
