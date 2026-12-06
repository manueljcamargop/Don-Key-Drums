// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "SampleStore.h"
#include "SfzParser.h"

namespace dkd
{

// A fully loaded, immutable-in-structure kit. Region runtime counters are mutated
// only by the audio thread once the kit is handed to the engine.
struct Kit
{
    juce::File file;
    juce::String name;
    juce::StringArray channelNames; // mixer channel names (8)
    int maxRoundRobin = 1, maxVelocityLayers = 1;
    std::vector<Region> regions;
    std::array<float, kNumCCs> ccDefaults {};
    std::map<int, juce::String> ccLabels;
    std::vector<Curve> curves; // index -> curve (0..6 built in, custom above/overriding)
    std::unique_ptr<SampleStore> store;

    std::array<std::vector<int>, 128> attackByKey, releaseByKey;
    std::vector<int> ccTriggered;
    std::array<bool, 128> soundingKeys {}; // keys with at least one non-silent attack region
    std::array<bool, 128> mappedKeys {};   // keys with any region (including silent chokes)

    juce::StringArray warnings;
    juce::StringArray unknownOpcodes;
    int failedSamples = 0;

    const Curve& curve (int index) const noexcept
    {
        if (index >= 0 && index < (int) curves.size())
            return curves[(size_t) index];
        return curves[0];
    }

    struct LoadOptions
    {
        SampleStore::Options store;
    };

    // Parses and loads a kit (blocking; call from a background thread).
    // Returns nullptr only if the SFZ itself could not be read. `error` gets a message.
    static void assignChannels (Kit&);
    static void applyManifestExtras (Kit&);
    static juce::var findManifest (const juce::File& sfz);

    static std::unique_ptr<Kit> load (const juce::File& sfzFile,
                                      const LoadOptions& options,
                                      const std::function<void (float)>& progress,
                                      const std::function<bool()>& shouldCancel,
                                      juce::String& error);
};

} // namespace dkd
