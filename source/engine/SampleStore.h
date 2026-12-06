// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace dkd
{

// One sample file. The head of every sample ("preload") stays in RAM; the rest is
// decoded on demand by the streaming thread into an LRU cache with a memory budget.
struct SampleData
{
    juce::String path;
    bool ok = false;
    juce::int64 length = 0;
    int numChannels = 1;
    double sampleRate = 44100.0;
    juce::int64 loopStart = -1, loopEnd = -1; // from file metadata, if any

    juce::AudioBuffer<float> preload;
    juce::int64 preloadLength = 0;

    // Streaming cache (state: 0 empty, 1 requested, 2 decoding, 3 complete)
    std::atomic<int> users { 0 };      // -1 while being evicted
    std::atomic<int> state { 0 };
    std::atomic<juce::int64> decoded { 0 };
    std::atomic<juce::uint64> lastUse { 0 };
    std::unique_ptr<juce::AudioBuffer<float>> full;

    bool needsStreaming() const noexcept { return length > preloadLength; }
};

// Read-only view a voice uses for one audio block.
struct SampleView
{
    const float* ch[2] { nullptr, nullptr };
    juce::int64 available = 0; // frames readable from index 0
};

class SampleStore
{
public:
    struct Options
    {
        int preloadFrames = 8192;
        size_t cacheBudgetBytes = (size_t) 512 * 1024 * 1024;
        bool loadAllIntoRam = false;
        int loaderThreads = 0; // 0 = auto
    };

    explicit SampleStore (Options);
    ~SampleStore();

    // Called on a background thread. Returns number of samples that failed to load.
    int load (const juce::StringArray& paths,
              const std::function<void (float)>& progress,
              const std::function<bool()>& shouldCancel);

    int size() const noexcept { return (int) samples.size(); }
    SampleData& get (int i) noexcept { return *samples[(size_t) i]; }
    const SampleData& get (int i) const noexcept { return *samples[(size_t) i]; }

    // ---- audio thread ----
    // Pins the sample's cache entry (and requests decoding if needed). Returns false if
    // the entry could not be pinned (the voice will then play only the preloaded head).
    bool pin (int index) noexcept;
    void unpin (int index) noexcept;
    SampleView view (int index, bool pinned) const noexcept;

    // ---- streaming thread ----
    // Performs one unit of work. Returns true if there was something to do.
    bool service();

    size_t getPreloadBytes() const noexcept { return preloadBytes; }
    size_t getCacheBytes() const noexcept { return cacheBytes.load(); }
    int getDroppedRequests() const noexcept { return droppedRequests.load(); }
    const Options& getOptions() const noexcept { return options; }

private:
    Options options;
    std::vector<std::unique_ptr<SampleData>> samples;
    size_t preloadBytes = 0;
    std::atomic<size_t> cacheBytes { 0 };
    std::atomic<juce::uint64> useClock { 0 };
    std::atomic<int> droppedRequests { 0 };

    juce::AbstractFifo requestFifo { 4096 };
    std::vector<int> requestBuffer;

    struct ActiveDecode
    {
        int index;
        std::unique_ptr<juce::AudioFormatReader> reader;
    };
    std::vector<ActiveDecode> active;
    juce::AudioFormatManager streamFormats;

    void startDecode (int index);
    void evictIfNeeded();
};

} // namespace dkd
