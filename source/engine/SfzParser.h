// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "Curves.h"
#include "Region.h"

#include <map>
#include <vector>

namespace dkd
{

struct ParsedSfz
{
    std::vector<Region> regions;
    std::map<int, Curve> customCurves;
    std::array<float, kNumCCs> ccDefaults {}; // normalised 0..1
    std::map<int, juce::String> ccLabels;
    juce::StringArray warnings;
    juce::StringArray unknownOpcodes;
    juce::File sourceFile;
};

// Parser for the subset of SFZ v2 / ARIA extensions used by drum kits:
// #define, #include, <control>/<global>/<master>/<group>/<region>/<curve>,
// CC conditions, CC modulation (amplitude/volume/pan/tune/offset/delay/cutoff),
// round robin, random, choke groups, polyphony, velocity curves, filters.
class SfzParser
{
public:
    static ParsedSfz parseFile (const juce::File& file);
    static ParsedSfz parseString (const juce::String& text, const juce::File& virtualFile);

    // Exposed for tests
    static int parseNoteName (const juce::String& value, int fallback);
};

} // namespace dkd
