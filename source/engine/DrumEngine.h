// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "Kit.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace dkd
{

class DrumEngine
{
public:
    DrumEngine();
    ~DrumEngine();

    // Message / any thread
    void prepare (double sampleRate, int maxBlockSize);
    void setKit (std::unique_ptr<Kit> kit);          // takes ownership; applied at next process()
    void setNonRealtime (bool b) noexcept { nonRealtime.store (b); }
    void setMaxVoices (int n) noexcept { maxVoices.store (juce::jlimit (8, kMaxVoices - kReserveVoices, n)); }
    void setRandomSeed (juce::int64 seed) noexcept { pendingSeed.store (seed); }
    void setMasterGain (float linear) noexcept { masterGain.store (linear); }

    // Audio thread
    void process (juce::AudioBuffer<float>& output, const juce::MidiBuffer& midi);

    // Status (any thread)
    bool hasKit() const noexcept { return kitActive.load(); }
    int getActiveVoices() const noexcept { return activeVoiceCount.load(); }
    int getUnderruns() const noexcept { return underruns.load(); }
    float getKeyActivity (int key) const noexcept { return keyVelocity[(size_t) (key & 127)].load(); }
    juce::uint32 getKeyHits (int key) const noexcept { return keyHits[(size_t) (key & 127)].load(); }

    // Mixer (per microphone / piece channel), thread-safe setters
    static constexpr int kMixChannels = 8;
    void setChannel (int ch, float gain, float pan, bool mute, bool solo, float reverbSend = 0.0f) noexcept;
    void setReverb (float roomSize, float damping, float returnGain) noexcept;
    float takeChannelPeak (int ch) noexcept; // peak since last call (post-fader)
    float takeMasterPeak (int side) noexcept;

    static constexpr int kMaxVoices = 512;
    static constexpr int kReserveVoices = 64;

private:
    struct Voice;
    class StreamThread;

    double sampleRate = 44100.0;
    std::atomic<bool> nonRealtime { false };
    std::atomic<int> maxVoices { 256 };
    std::atomic<float> masterGain { 1.0f };
    std::atomic<juce::int64> pendingSeed { -1 };

    // Kit handover
    std::atomic<Kit*> pendingKit { nullptr };
    Kit* currentKit = nullptr;              // audio thread only
    std::atomic<Kit*> streamKit { nullptr }; // kit serviced by the streaming thread
    juce::AbstractFifo retiredFifo { 32 };
    std::array<Kit*, 32> retired {};
    std::atomic<bool> kitActive { false };

    std::unique_ptr<StreamThread> streamThread;

    // Voices
    std::vector<std::unique_ptr<Voice>> voices;
    juce::uint64 startCounter = 0;
    juce::uint32 eventCounter = 0;
    juce::Random rng;

    // State
    std::array<float, kNumCCs> cc {};
    std::array<float, 128> polyAt {};
    std::array<int, 128> lastVelocity {};
    std::array<int, 128> noteRemap {};

    // UI feedback
    std::array<std::atomic<float>, 128> keyVelocity {};
    std::array<std::atomic<juce::uint32>, 128> keyHits {};
    std::atomic<int> activeVoiceCount { 0 };

    // Mixer state
    static constexpr int kMixChunk = 1024;
    juce::AudioBuffer<float> mixBus { 2 * kMixChannels, kMixChunk };
    std::array<std::atomic<float>, kMixChannels> chGain {}, chPan {}, chPeak {};
    std::array<std::atomic<bool>, kMixChannels> chMute {}, chSolo {};
    std::array<float, kMixChannels> chCurL {}, chCurR {};
    std::array<std::atomic<float>, 2> masterPeak {};
    std::array<std::atomic<float>, kMixChannels> chSend {};
    std::array<float, kMixChannels> chSendCur {};
    juce::AudioBuffer<float> reverbBus { 2, kMixChunk };
    juce::Reverb reverb;
    std::atomic<float> revSize { 0.55f }, revDamp { 0.5f }, revReturn { 1.0f };
    float revSizeCur = -1.0f, revDampCur = -1.0f;
    int revTail = 0;
    std::atomic<int> underruns { 0 };

    void swapInPendingKit();
    void retire (Kit*);
    void deleteRetired();
    void killAllVoices();

    void handleMidi (const juce::MidiMessage&);
    void noteOn (int key, int velocity);
    void noteOff (int key);
    void controller (int number, float normalised, int keyForPolyAt);
    void startRegion (int regionIndex, int key, int velocity, juce::uint32 eventId);
    bool conditionsMet (const Region&, int key) const noexcept;
    float ccValue (int number, int key) const noexcept;
    void computeGains (const Voice&, float& left, float& right) const noexcept;
    void renderSegment (juce::AudioBuffer<float>& out, int start, int num);
    void renderVoices (int num);

    friend class StreamThread;
};

} // namespace dkd
