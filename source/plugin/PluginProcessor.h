// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../engine/DrumEngine.h"
#include "../engine/KitLocator.h"
#include "../grooves/GroovePlayer.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

class DonKeyDrumsProcessor : public juce::AudioProcessor
{
public:
    DonKeyDrumsProcessor();
    ~DonKeyDrumsProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void setNonRealtime (bool) noexcept override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Don - Key Drums"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Kit management (message thread)
    void loadKit (const juce::File& sfz);
    juce::File getKitFile() const;
    juce::Array<dkd::KitEntry> getInstalledKits() const { return dkd::KitLocator::findKits (dkd::KitLocator::defaultKitsFolder()); }

    struct Status
    {
        bool loading = false;
        float progress = 0.0f;
        juce::String kitName, message;
        bool error = false;
        int warnings = 0;
        std::array<bool, 128> soundingKeys {}, mappedKeys {};
        juce::StringArray channelNames { "Kick", "Snare", "Hi-Hat", "Tom 1", "Tom 2", "Floor", "Overheads", "Room" };
        int maxRoundRobin = 0, maxVelocityLayers = 0;
    };
    Status getStatus() const;

    dkd::DrumEngine& getEngine() noexcept { return engine; }
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState; }
    dkd::GroovePlayer& getGroovePlayer() noexcept { return groovePlayer; }
    juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters; }
    double getCpuLoad() const noexcept { return loadMeasurer.getLoadAsProportion(); }
    juce::uint32 getMidiEventCount() const noexcept { return midiEvents.load(); }

    static juce::String chParamId (int ch, const char* what) { return "ch" + juce::String (ch + 1) + "_" + what; }

private:
    class Loader;

    dkd::DrumEngine engine;
    juce::AudioProcessorValueTreeState parameters;
    std::atomic<float>* masterDb = nullptr;
    struct ChannelParams { std::atomic<float>* vol = nullptr, * pan = nullptr, * mute = nullptr, * solo = nullptr, * rev = nullptr; };
    std::atomic<float>* revSize = nullptr, * revReturn = nullptr;
    std::array<ChannelParams, dkd::DrumEngine::kMixChannels> chParams;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    std::atomic<juce::uint32> midiEvents { 0 };
    juce::MidiKeyboardState keyboardState; // UI-triggered notes (clicks on pads)
    dkd::GroovePlayer groovePlayer;
    double currentSampleRate = 44100.0;

    std::unique_ptr<Loader> loader;
    mutable juce::CriticalSection statusLock;
    Status status;
    juce::File kitFile;
    std::atomic<bool> kitRequested { false };
    std::shared_ptr<int> aliveToken = std::make_shared<int> (0);

    void setStatus (const Status&);
    void autoLoadDefaultKit();
    void loadKitAsync (const juce::File&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DonKeyDrumsProcessor)
};
