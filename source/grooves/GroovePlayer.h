// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

namespace dkd
{

// Built-in groove library (original patterns, CC0): genres with intro / verses / chorus /
// fills / ending, embedded as MIDI files.
struct GroovePart
{
    enum class Kind { intro, loop, fill, ending };
    juce::String name, fileName;
    Kind kind = Kind::loop;
    int bars = 1;
    double lengthBeats = 4.0;               // in quarter notes
    struct Event { double beat; juce::uint8 note, velocity; };
    std::vector<Event> events;              // note-ons, sorted by beat
    juce::MemoryBlock midiFile;             // original file (for drag & drop)
};

struct GrooveGenre
{
    juce::String name;
    double bpm = 120.0;
    int num = 4, den = 4;
    double barBeats() const { return 4.0 * num / den; }
    std::vector<GroovePart> parts;
};

class GrooveLibrary
{
public:
    static const GrooveLibrary& get();
    const std::vector<GrooveGenre>& genres() const noexcept { return list; }

private:
    GrooveLibrary();
    std::vector<GrooveGenre> list;
};

// Plays the library through the drum engine, following the host transport when it runs,
// otherwise an internal clock. Parts switch on the next bar; fills return to the last
// loop part, the ending stops.
class GroovePlayer
{
public:
    // UI / message thread
    void trigger (int genre, int part) noexcept;   // start or queue
    void stop() noexcept { stopRequest.store (true); }
    bool isPlaying() const noexcept { return playingFlag.load(); }
    int currentGenre() const noexcept { return shownGenre.load(); }
    int currentPart() const noexcept { return shownPart.load(); }
    int queuedPart() const noexcept { return queued.load(); }
    double currentBpm() const noexcept { return shownBpm.load(); }

    // Audio thread: adds the groove's notes to `midi`.
    void process (juce::MidiBuffer& midi, int numSamples, double sampleRate, juce::AudioPlayHead*);

private:
    std::atomic<int> requestGenre { -1 }, requestPart { -1 };
    std::atomic<bool> stopRequest { false }, playingFlag { false };
    std::atomic<int> shownGenre { 0 }, shownPart { -1 }, queued { -1 };
    std::atomic<double> shownBpm { 120.0 };

    // audio thread state
    int genre = -1, part = -1, pendingPart = -1, returnPart = -1;
    double start = 0.0;       // beat where the current part instance started
    double clock = 0.0;       // internal clock (beats)
    bool hostWasPlaying = false;
    double lastHostBeat = -1.0;
};

} // namespace dkd
