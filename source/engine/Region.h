// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <climits>
#include <vector>

namespace dkd
{

// Extended CC space (ARIA-style). 0-127 are MIDI CCs; 128+ are pseudo/extended CCs.
constexpr int kNumCCs = 512;
constexpr int kCcPolyAftertouch = 130;
constexpr int kUnset = INT_MIN;

struct CcMod
{
    int cc = 0;
    float depth = 0.0f;
    int curve = 0; // curve index (built-in 0..6 or custom)
};

struct CcRange
{
    int cc = 0;
    float lo = 0.0f;   // in 0..127 units
    float hi = 127.0f; // in 0..127 units
};

enum class Trigger { attack, release, cc };
enum class LoopMode { noLoop, oneShot, loopContinuous, loopSustain };
enum class OffMode { fast, normal, time };
enum class FilterType { none, lpf1p, lpf2p, hpf1p, hpf2p, bpf2p };

struct Region
{
    // Sample
    juce::String samplePath;   // absolute path; empty if silence
    bool silence = false;
    int sampleIndex = -1;      // index into the SampleStore

    // Key / velocity / sequence
    int lokey = 0, hikey = 127;
    int lovel = 0, hivel = 127;
    int seqLength = 1, seqPosition = 1;
    float lorand = 0.0f, hirand = 1.0f;
    Trigger trigger = Trigger::attack;
    std::vector<CcRange> conditions; // locc/hicc
    std::vector<CcRange> onCc;       // on_locc/on_hicc (cc triggers)

    // Pitch
    int pitchKeycenter = 60;
    float pitchKeytrack = 100.0f;
    float tune = 0.0f;      // cents
    int transpose = 0;      // semitones

    // Amplitude
    float volume = 0.0f;    // dB
    float amplitude = 100.0f; // percent
    float pan = 0.0f;       // -100..100
    float ampVeltrack = 100.0f;
    bool hasVelCurve = false;
    std::array<float, 128> velCurve {};
    bool phaseInvert = false;

    // Envelope (seconds / percent)
    float ampegAttack = 0.0f, ampegHold = 0.0f, ampegDecay = 0.0f, ampegSustain = 100.0f, ampegRelease = 0.001f;

    // Playback
    LoopMode loopMode = LoopMode::noLoop;
    bool loopModeSet = false;
    juce::int64 loopStart = -1, loopEnd = -1;
    juce::int64 offset = 0;
    juce::int64 end = -1;
    float delay = 0.0f;

    // Groups / choke / polyphony
    int group = 0;
    int offBy = kUnset;
    OffMode offMode = OffMode::fast;
    float offTime = 0.006f;
    float offShape = 0.0f;
    int polyphony = -1;
    int notePolyphony = -1;
    int scopeId = 0; // unique id of the <group> header instance that defined this region

    // Filter
    FilterType filType = FilterType::none;
    float cutoff = -1.0f; // Hz, <0 = disabled
    float resonance = 0.0f; // dB

    // CC modulations
    std::vector<CcMod> amplitudeCc, volumeCc, panCc, tuneCc, offsetCc, delayCc, cutoffCc;

    // Mixer channel (0..7), assigned by the kit manifest or by note
    int channel = 0;

    // Labels (informational)
    juce::String groupLabel, regionLabel;

    // Runtime (owned by the engine; reset on load)
    juce::uint32 seqCounter = 0;
};

} // namespace dkd
