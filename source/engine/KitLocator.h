// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>

namespace dkd
{

struct KitEntry
{
    juce::String name;
    juce::File sfz;
};

// Finds installed sound packs.
// macOS: ~/Library/Application Support/Don - Key Drums/Kits
// Linux: $XDG_DATA_HOME/don-key-drums/kits (default ~/.local/share/don-key-drums/kits)
// Each kit is a sub-folder with a "donkey-kit.json" manifest ({"name": ..., "sfz": "relative/path.sfz"});
// folders without a manifest fall back to the first .sfz file found (max depth 2).
struct KitLocator
{
    static juce::File defaultKitsFolder()
    {
       #if JUCE_MAC
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Application Support/Don - Key Drums/Kits");
       #else
        auto xdg = juce::SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
        juce::File base = xdg.isNotEmpty() ? juce::File (xdg)
                                           : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/share");
        return base.getChildFile ("don-key-drums/kits");
       #endif
    }

    static juce::File systemKitsFolder()
    {
       #if JUCE_MAC
        return juce::File ("/Library/Application Support/Don - Key Drums/Kits");
       #elif JUCE_WINDOWS
        return juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                   .getChildFile ("Don - Key Drums/Kits");
       #else
        return juce::File ("/usr/share/don-key-drums/kits");
       #endif
    }

    static juce::Array<KitEntry> findAllInstalledKits()
    {
        juce::Array<KitEntry> kits = findKits (defaultKitsFolder());
        const auto sysKits = findKits (systemKitsFolder());
        for (const auto& sk : sysKits)
        {
            bool exists = false;
            for (const auto& k : kits)
            {
                if (k.name == sk.name || k.sfz == sk.sfz)
                {
                    exists = true;
                    break;
                }
            }
            if (! exists)
                kits.add (sk);
        }
        std::sort (kits.begin(), kits.end(), [] (const KitEntry& a, const KitEntry& b) { return a.name < b.name; });
        return kits;
    }

    static juce::Array<KitEntry> findKits (const juce::File& folder)
    {
        juce::Array<KitEntry> kits;
        if (! folder.isDirectory())
            return kits;

        for (const auto& dir : folder.findChildFiles (juce::File::findDirectories, false))
        {
            const auto manifest = dir.getChildFile ("donkey-kit.json");
            if (manifest.existsAsFile())
            {
                const auto json = juce::JSON::parse (manifest);
                const auto sfz = dir.getChildFile (json.getProperty ("sfz", {}).toString());
                if (sfz.existsAsFile())
                {
                    kits.add ({ json.getProperty ("name", dir.getFileName()).toString(), sfz });
                    continue;
                }
            }
            auto found = dir.findChildFiles (juce::File::findFiles, false, "*.sfz");
            if (found.isEmpty())
                for (const auto& sub : dir.findChildFiles (juce::File::findDirectories, false))
                    found.addArray (sub.findChildFiles (juce::File::findFiles, false, "*.sfz"));
            if (! found.isEmpty())
            {
                found.sort();
                kits.add ({ dir.getFileName(), found.getFirst() });
            }
        }
        std::sort (kits.begin(), kits.end(), [] (const KitEntry& a, const KitEntry& b) { return a.name < b.name; });
        return kits;
    }
};

} // namespace dkd
