// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "GroovePlayer.h"

#include "DonKeyDrumsData.h"

namespace dkd
{

static const void* findResource (const juce::String& fileName, int& size)
{
    for (int i = 0; i < DonKeyDrumsData::namedResourceListSize; ++i)
        if (fileName == DonKeyDrumsData::originalFilenames[i])
            return DonKeyDrumsData::getNamedResource (DonKeyDrumsData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

const GrooveLibrary& GrooveLibrary::get()
{
    static const GrooveLibrary lib;
    return lib;
}

GrooveLibrary::GrooveLibrary()
{
    int size = 0;
    const auto* idx = findResource ("index.json", size);
    if (idx == nullptr)
        return;
    const auto json = juce::JSON::parse (juce::String::fromUTF8 (static_cast<const char*> (idx), size));
    const double ppq = (double) json.getProperty ("ppq", 480);

    if (auto* gs = json.getProperty ("grooves", {}).getArray())
        for (const auto& gv : *gs)
        {
            GrooveGenre g;
            g.name = gv["genre"].toString();
            g.bpm = (double) gv["bpm"];
            g.num = (int) gv["num"];
            g.den = (int) gv["den"];
            if (auto* ps = gv["parts"].getArray())
                for (const auto& pv : *ps)
                {
                    GroovePart p;
                    p.name = pv["name"].toString();
                    const auto kind = pv["kind"].toString();
                    p.kind = kind == "intro" ? GroovePart::Kind::intro
                           : kind == "fill" ? GroovePart::Kind::fill
                           : kind == "ending" ? GroovePart::Kind::ending : GroovePart::Kind::loop;
                    p.bars = (int) pv["bars"];
                    p.lengthBeats = p.bars * g.barBeats();
                    p.fileName = pv["file"].toString().fromLastOccurrenceOf ("/", false, false);
                    int fsize = 0;
                    if (const auto* data = findResource (p.fileName, fsize))
                    {
                        p.midiFile.append (data, (size_t) fsize);
                        juce::MemoryInputStream in (data, (size_t) fsize, false);
                        juce::MidiFile mf;
                        if (mf.readFrom (in) && mf.getNumTracks() > 0)
                            for (const auto* ev : *mf.getTrack (0))
                                if (ev->message.isNoteOn())
                                    p.events.push_back ({ ev->message.getTimeStamp() / ppq,
                                                          (juce::uint8) ev->message.getNoteNumber(),
                                                          ev->message.getVelocity() });
                    }
                    std::sort (p.events.begin(), p.events.end(), [] (const auto& a, const auto& b) { return a.beat < b.beat; });
                    g.parts.push_back (std::move (p));
                }
            list.push_back (std::move (g));
        }
}

//==============================================================================
void GroovePlayer::trigger (int g, int p) noexcept
{
    requestGenre.store (g);
    requestPart.store (p);
}

void GroovePlayer::process (juce::MidiBuffer& midi, int numSamples, double sampleRate, juce::AudioPlayHead* playHead)
{
    const auto& lib = GrooveLibrary::get().genres();

    bool hostPlaying = false;
    double hostBeat = 0.0, hostBpm = 0.0;
    if (playHead != nullptr)
        if (const auto pos = playHead->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm())
                hostBpm = *b;
            if (auto q = pos->getPpqPosition())
                hostBeat = *q;
            else
                hostPlaying = false;
        }

    // Requests from the UI
    bool startNow = false;
    if (stopRequest.exchange (false))
        part = pendingPart = -1;
    const int rp = requestPart.exchange (-1);
    const int rg = requestGenre.load();
    if (rp >= 0 && juce::isPositiveAndBelow (rg, (int) lib.size()) && juce::isPositiveAndBelow (rp, (int) lib[(size_t) rg].parts.size()))
    {
        if (part < 0 || rg != genre)
        {
            genre = rg;
            part = rp;
            pendingPart = -1;
            returnPart = -1;
            startNow = true;
        }
        else
            pendingPart = rp;
    }
    if (hostWasPlaying && ! hostPlaying)
        part = pendingPart = -1; // the host stopped: stop with it
    hostWasPlaying = hostPlaying;

    const bool valid = juce::isPositiveAndBelow (genre, (int) lib.size());
    const double bpm = hostBpm > 1.0 ? hostBpm : (valid ? lib[(size_t) genre].bpm : 120.0);
    shownBpm.store (bpm);

    if (part < 0 || ! valid)
    {
        playingFlag.store (false);
        shownPart.store (-1);
        queued.store (-1);
        clock = 0.0;
        lastHostBeat = -1.0;
        return;
    }

    const auto& gen = lib[(size_t) genre];
    const double bar = gen.barBeats();
    const double beatsPerSample = bpm / (60.0 * sampleRate);
    const double b0 = hostPlaying ? hostBeat : clock;
    const double b1 = b0 + numSamples * beatsPerSample;

    if (hostPlaying)
    {
        const bool jumped = lastHostBeat >= 0.0 && std::abs (hostBeat - lastHostBeat) > 0.01;
        if (startNow || jumped || lastHostBeat < 0.0)
            start = std::floor (b0 / bar + 1.0e-9) * bar; // enter at the current bar
        lastHostBeat = b1;
    }
    else
    {
        if (startNow)
            start = b0;
        clock = b1;
    }

    auto loopOrReturn = [&] { return returnPart >= 0 ? returnPart : -1; };

    double posBeat = b0;
    int guard = 0;
    while (posBeat < b1 && part >= 0 && ++guard < 64)
    {
        const auto& p = gen.parts[(size_t) part];
        if (p.kind == GroovePart::Kind::loop)
            returnPart = part;

        double rel = posBeat - start;
        if (rel >= p.lengthBeats - 1.0e-9)
        {
            if (p.kind == GroovePart::Kind::loop && pendingPart < 0)
            {
                start += p.lengthBeats * std::floor (rel / p.lengthBeats + 1.0e-9);
            }
            else
            {
                start += p.lengthBeats;
                int next = pendingPart >= 0 ? pendingPart
                         : (p.kind == GroovePart::Kind::ending ? -1 : (p.kind == GroovePart::Kind::loop ? part : loopOrReturn()));
                if (next < 0 && p.kind == GroovePart::Kind::intro)
                    next = 1; // after the intro, the first verse
                pendingPart = -1;
                part = next;
            }
            continue;
        }

        double segEnd = juce::jmin (b1, start + p.lengthBeats);
        // a queued part starts on the next bar line
        double switchAt = -1.0;
        if (pendingPart >= 0 && p.kind == GroovePart::Kind::loop)
        {
            switchAt = start + std::ceil (rel / bar - 1.0e-9) * bar;
            if (switchAt < segEnd)
                segEnd = switchAt;
        }

        const double r0 = posBeat - start, r1 = segEnd - start;
        for (const auto& e : p.events)
        {
            if (e.beat < r0 - 1.0e-9)
                continue;
            if (e.beat >= r1 - 1.0e-9)
                break;
            const int offset = juce::jlimit (0, numSamples - 1, (int) ((start + e.beat - b0) / beatsPerSample));
            midi.addEvent (juce::MidiMessage::noteOn (10, e.note, e.velocity), offset);
        }
        posBeat = segEnd;

        if (switchAt >= 0.0 && posBeat >= switchAt - 1.0e-9 && pendingPart >= 0)
        {
            part = pendingPart;
            pendingPart = -1;
            start = switchAt;
        }
    }

    playingFlag.store (part >= 0);
    shownGenre.store (genre);
    shownPart.store (part);
    queued.store (pendingPart);
}

} // namespace dkd
