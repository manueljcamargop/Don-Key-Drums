// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Kit.h"

#include <algorithm>
#include <map>
#include <regex>
#include <set>
#include <unordered_map>

namespace dkd
{

static const char* const kDefaultChannelNames[] = { "Kick", "Snare", "Hi-Hat", "Tom 1", "Tom 2", "Floor", "Overheads", "Room" };

static int channelForNote (int n)
{
    switch (n)
    {
        case 35: case 36: return 0;
        case 37: case 38: case 39: case 40: return 1;
        case 42: case 44: case 46: return 2;
        case 48: case 50: return 3;
        case 45: case 47: return 4;
        case 41: case 43: return 5;
        default: break;
    }
    return (n >= 49 && n <= 59) ? 6 : 7;
}

// donkey-kit.json up to 4 folders above the sfz (empty var if none). Its folder is stored in "_dir".
juce::var Kit::findManifest (const juce::File& sfz)
{
    auto dir = sfz.getParentDirectory();
    for (int up = 0; up < 5 && dir.exists(); ++up, dir = dir.getParentDirectory())
    {
        const auto manifest = dir.getChildFile ("donkey-kit.json");
        if (manifest.existsAsFile())
        {
            auto json = juce::JSON::parse (manifest);
            if (auto* o = json.getDynamicObject())
                o->setProperty ("_dir", dir.getFullPathName());
            return json;
        }
    }
    return {};
}

// Manifest extras:
//  "include": [ { "sfz": "extras/sticks/sticks.sfz" } ]          adds the regions of another SFZ
//  "aliases": [ { "note": 50, "from": 48, "tune": 300, "volume": 0 } ]
//      replaces `note` with a copy of the regions of `from`, retuned (cents) / gain (dB)
void Kit::applyManifestExtras (Kit& kit)
{
    const auto manifest = findManifest (kit.file);
    const juce::File dir (manifest.getProperty ("_dir", "").toString());

    if (auto* inc = manifest.getProperty ("include", {}).getArray())
        for (const auto& item : *inc)
        {
            const auto f = dir.getChildFile (item.getProperty ("sfz", "").toString());
            if (! f.existsAsFile())
            {
                kit.warnings.add ("Included SFZ not found: " + f.getFullPathName());
                continue;
            }
            auto extra = SfzParser::parseFile (f);
            for (auto& r : extra.regions)
                kit.regions.push_back (std::move (r));
        }

    if (auto* al = manifest.getProperty ("aliases", {}).getArray())
        for (const auto& a : *al)
        {
            const int note = (int) a.getProperty ("note", -1), from = (int) a.getProperty ("from", -1);
            if (! juce::isPositiveAndBelow (note, 128) || ! juce::isPositiveAndBelow (from, 128))
                continue;
            const float tune = (float) (double) a.getProperty ("tune", 0.0);
            const float vol = (float) (double) a.getProperty ("volume", 0.0);
            kit.regions.erase (std::remove_if (kit.regions.begin(), kit.regions.end(),
                                               [note] (const Region& r) { return r.lokey == note && r.hikey == note; }),
                               kit.regions.end());
            std::vector<Region> copies;
            for (const auto& r : kit.regions)
                if (r.trigger != Trigger::cc && r.lokey <= from && from <= r.hikey)
                {
                    auto c = r;
                    const float semis = (float) (from - c.pitchKeycenter) * c.pitchKeytrack / 100.0f;
                    c.lokey = c.hikey = note;
                    c.pitchKeytrack = 0.0f;
                    c.tune += semis * 100.0f + tune;
                    c.volume += vol;
                    c.channel = -2; // channel from the source note, see assignChannels
                    c.scopeId += (note + 1) * 1000000; // own polyphony scope
                    c.groupLabel = juce::String (from);
                    copies.push_back (std::move (c));
                }
            for (auto& c : copies)
                kit.regions.push_back (std::move (c));
        }
}

// Looks for donkey-kit.json up to 4 folders above the sfz. Optional "channels":
// [{ "name": "Kick", "match": "KdrumL|KdrumR" }, ...] (regex on the sample file name).
void Kit::assignChannels (Kit& kit)
{
    for (auto* n : kDefaultChannelNames)
        kit.channelNames.add (n);

    const juce::var channels = findManifest (kit.file).getProperty ("channels", {});

    std::vector<std::regex> matchers;
    if (auto* arr = channels.getArray())
    {
        for (int i = 0; i < juce::jmin (arr->size(), (int) std::size (kDefaultChannelNames)); ++i)
        {
            const auto& c = arr->getReference (i);
            if (c.hasProperty ("name"))
                kit.channelNames.set (i, c["name"].toString());
            try
            {
                matchers.emplace_back (c["match"].toString().toStdString(), std::regex::icase);
            }
            catch (const std::regex_error&)
            {
                kit.warnings.add ("Bad channel regex in donkey-kit.json: " + c["match"].toString());
                matchers.emplace_back ("$^");
            }
        }
    }

    std::map<int, std::set<int>> seqByKey;
    std::map<int, std::set<int>> velByKey;
    for (auto& r : kit.regions)
    {
        const int noteForChannel = r.channel == -2 ? r.groupLabel.getIntValue() : r.lokey;
        r.channel = -1;
        if (! matchers.empty() && r.samplePath.isNotEmpty())
        {
            const auto fname = juce::File (r.samplePath).getFileName().toStdString();
            for (size_t i = 0; i < matchers.size(); ++i)
                if (std::regex_search (fname, matchers[i]))
                {
                    r.channel = (int) i;
                    break;
                }
        }
        if (r.channel < 0)
            r.channel = channelForNote (noteForChannel);
        seqByKey[r.lokey].insert (r.seqLength);
        velByKey[r.lokey].insert (r.lovel);
    }
    for (const auto& [k, s] : seqByKey)
        kit.maxRoundRobin = juce::jmax (kit.maxRoundRobin, *s.rbegin());
    for (const auto& [k, s] : velByKey)
        kit.maxVelocityLayers = juce::jmax (kit.maxVelocityLayers, (int) s.size());
}

std::unique_ptr<Kit> Kit::load (const juce::File& sfzFile,
                                const LoadOptions& options,
                                const std::function<void (float)>& progress,
                                const std::function<bool()>& shouldCancel,
                                juce::String& error)
{
    if (! sfzFile.existsAsFile())
    {
        error = "SFZ file not found: " + sfzFile.getFullPathName();
        return nullptr;
    }

    auto parsed = SfzParser::parseFile (sfzFile);
    if (parsed.regions.empty())
    {
        error = "No playable regions in " + sfzFile.getFileName();
        return nullptr;
    }

    auto kit = std::make_unique<Kit>();
    kit->file = sfzFile;
    kit->name = sfzFile.getFileNameWithoutExtension();
    kit->regions = std::move (parsed.regions);
    kit->ccDefaults = parsed.ccDefaults;
    kit->ccLabels = std::move (parsed.ccLabels);
    kit->warnings = parsed.warnings;
    kit->unknownOpcodes = parsed.unknownOpcodes;

    // Curves
    int maxCurve = 6;
    for (const auto& [idx, c] : parsed.customCurves)
        maxCurve = juce::jmax (maxCurve, idx);
    maxCurve = juce::jmin (maxCurve, 255);
    kit->curves.resize ((size_t) maxCurve + 1);
    for (int i = 0; i <= maxCurve; ++i)
        kit->curves[(size_t) i] = Curve::builtin (i <= 6 ? i : 0);
    for (const auto& [idx, c] : parsed.customCurves)
        if (idx >= 0 && idx <= maxCurve)
            kit->curves[(size_t) idx] = c;

    applyManifestExtras (*kit);
    assignChannels (*kit);

    // Unique samples
    juce::StringArray paths;
    std::unordered_map<std::string, int> indexOf;
    for (auto& r : kit->regions)
    {
        if (r.silence)
            continue;
        const auto key = r.samplePath.toStdString();
        auto it = indexOf.find (key);
        if (it == indexOf.end())
        {
            it = indexOf.emplace (key, paths.size()).first;
            paths.add (r.samplePath);
        }
        r.sampleIndex = it->second;
    }

    kit->store = std::make_unique<SampleStore> (options.store);
    kit->failedSamples = kit->store->load (paths, progress, shouldCancel);
    if (shouldCancel && shouldCancel())
    {
        error = "Cancelled";
        return nullptr;
    }

    // Regions whose sample failed become silent (but keep choke behaviour)
    for (auto& r : kit->regions)
    {
        if (r.sampleIndex >= 0 && ! kit->store->get (r.sampleIndex).ok)
        {
            kit->warnings.add ("Could not read sample: " + r.samplePath);
            r.silence = true;
            r.sampleIndex = -1;
        }
    }

    // Lookup tables
    for (int i = 0; i < (int) kit->regions.size(); ++i)
    {
        const auto& r = kit->regions[(size_t) i];
        if (r.trigger == Trigger::cc)
        {
            kit->ccTriggered.push_back (i);
            continue;
        }
        const int lo = juce::jlimit (0, 127, r.lokey), hi = juce::jlimit (0, 127, r.hikey);
        if (r.lokey > r.hikey || r.hikey < 0)
            continue;
        for (int k = lo; k <= hi; ++k)
        {
            kit->mappedKeys[(size_t) k] = true;
            if (! r.silence && r.trigger == Trigger::attack)
                kit->soundingKeys[(size_t) k] = true;
            if (r.trigger == Trigger::release)
                kit->releaseByKey[(size_t) k].push_back (i);
            else
                kit->attackByKey[(size_t) k].push_back (i);
        }
    }

    if (progress)
        progress (1.0f);
    return kit;
}

} // namespace dkd
