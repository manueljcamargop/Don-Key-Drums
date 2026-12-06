// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SampleStore.h"

#include <thread>

namespace dkd
{

SampleStore::SampleStore (Options o) : options (o)
{
    requestBuffer.resize ((size_t) requestFifo.getTotalSize());
    streamFormats.registerBasicFormats();
}

SampleStore::~SampleStore() = default;

int SampleStore::load (const juce::StringArray& paths,
                       const std::function<void (float)>& progress,
                       const std::function<bool()>& shouldCancel)
{
    samples.clear();
    samples.reserve ((size_t) paths.size());
    for (const auto& p : paths)
    {
        auto s = std::make_unique<SampleData>();
        s->path = p;
        samples.push_back (std::move (s));
    }

    std::atomic<int> next { 0 }, done { 0 }, failed { 0 };
    const int total = (int) samples.size();
    int numThreads = options.loaderThreads > 0 ? options.loaderThreads
                                               : juce::jlimit (1, 8, (int) std::thread::hardware_concurrency());

    auto worker = [&]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (;;)
        {
            if (shouldCancel && shouldCancel())
                return;
            const int i = next.fetch_add (1);
            if (i >= total)
                return;

            auto& s = *samples[(size_t) i];
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (s.path)));
            if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0)
            {
                failed.fetch_add (1);
                done.fetch_add (1);
                continue;
            }

            s.length = reader->lengthInSamples;
            s.numChannels = (int) juce::jmin (2u, reader->numChannels);
            s.sampleRate = reader->sampleRate > 0 ? reader->sampleRate : 44100.0;

            const auto& md = reader->metadataValues;
            if (md.getValue ("NumSampleLoops", "0").getIntValue() > 0)
            {
                s.loopStart = md.getValue ("Loop0Start", "-1").getLargeIntValue();
                s.loopEnd = md.getValue ("Loop0End", "-1").getLargeIntValue();
            }

            const juce::int64 want = options.loadAllIntoRam ? s.length
                                                             : juce::jmin (s.length, (juce::int64) options.preloadFrames);
            s.preload.setSize (s.numChannels, (int) want);
            reader->read (&s.preload, 0, (int) want, 0, true, s.numChannels > 1);
            s.preloadLength = want;
            s.ok = true;

            const int d = done.fetch_add (1) + 1;
            if (progress && (d % 16 == 0 || d == total))
                progress ((float) d / (float) juce::jmax (1, total));
        }
    };

    std::vector<std::thread> threads;
    for (int t = 0; t < numThreads; ++t)
        threads.emplace_back (worker);
    for (auto& t : threads)
        t.join();

    preloadBytes = 0;
    for (auto& s : samples)
        preloadBytes += (size_t) s->preload.getNumChannels() * (size_t) s->preload.getNumSamples() * sizeof (float);

    return failed.load();
}

bool SampleStore::pin (int index) noexcept
{
    auto& s = *samples[(size_t) index];
    if (! s.ok || ! s.needsStreaming())
        return false;

    int u = s.users.load (std::memory_order_acquire);
    for (;;)
    {
        if (u < 0)
            return false; // being evicted right now
        if (s.users.compare_exchange_weak (u, u + 1, std::memory_order_acq_rel))
            break;
    }
    s.lastUse.store (useClock.fetch_add (1) + 1, std::memory_order_relaxed);

    int expected = 0;
    if (s.state.compare_exchange_strong (expected, 1, std::memory_order_acq_rel))
    {
        const auto scope = requestFifo.write (1);
        if (scope.blockSize1 > 0)
            requestBuffer[(size_t) scope.startIndex1] = index;
        else if (scope.blockSize2 > 0)
            requestBuffer[(size_t) scope.startIndex2] = index;
        else
        {
            s.state.store (0, std::memory_order_release);
            droppedRequests.fetch_add (1);
        }
    }
    return true;
}

void SampleStore::unpin (int index) noexcept
{
    auto& s = *samples[(size_t) index];
    s.lastUse.store (useClock.fetch_add (1) + 1, std::memory_order_relaxed);
    s.users.fetch_sub (1, std::memory_order_acq_rel);
}

SampleView SampleStore::view (int index, bool pinned) const noexcept
{
    const auto& s = *samples[(size_t) index];
    SampleView v;
    if (pinned)
    {
        const auto d = s.decoded.load (std::memory_order_acquire);
        if (d > s.preloadLength && s.full != nullptr)
        {
            v.ch[0] = s.full->getReadPointer (0);
            v.ch[1] = s.full->getReadPointer (s.numChannels > 1 ? 1 : 0);
            v.available = d;
            return v;
        }
    }
    if (s.preloadLength > 0)
    {
        v.ch[0] = s.preload.getReadPointer (0);
        v.ch[1] = s.preload.getReadPointer (s.numChannels > 1 ? 1 : 0);
        v.available = s.preloadLength;
    }
    return v;
}

void SampleStore::startDecode (int index)
{
    auto& s = *samples[(size_t) index];
    std::unique_ptr<juce::AudioFormatReader> reader (streamFormats.createReaderFor (juce::File (s.path)));
    if (reader == nullptr)
    {
        s.state.store (0, std::memory_order_release);
        return;
    }
    s.full = std::make_unique<juce::AudioBuffer<float>> (s.numChannels, (int) s.length);
    cacheBytes.fetch_add ((size_t) s.numChannels * (size_t) s.length * sizeof (float));
    s.decoded.store (0, std::memory_order_release);
    s.state.store (2, std::memory_order_release);
    active.push_back ({ index, std::move (reader) });
}

bool SampleStore::service()
{
    bool didWork = false;

    // Take new requests
    {
        const int ready = requestFifo.getNumReady();
        if (ready > 0)
        {
            const auto scope = requestFifo.read (ready);
            for (int i = 0; i < scope.blockSize1; ++i)
                startDecode (requestBuffer[(size_t) (scope.startIndex1 + i)]);
            for (int i = 0; i < scope.blockSize2; ++i)
                startDecode (requestBuffer[(size_t) (scope.startIndex2 + i)]);
            didWork = true;
        }
    }

    // Decode one chunk of each active sample (round robin keeps latency low for all)
    constexpr int chunk = 16384;
    for (size_t a = 0; a < active.size();)
    {
        auto& ad = active[a];
        auto& s = *samples[(size_t) ad.index];
        const auto pos = s.decoded.load (std::memory_order_relaxed);
        const int n = (int) juce::jmin ((juce::int64) chunk, s.length - pos);
        if (n > 0)
        {
            ad.reader->read (s.full.get(), (int) pos, n, pos, true, s.numChannels > 1);
            s.decoded.store (pos + n, std::memory_order_release);
            didWork = true;
        }
        if (pos + n >= s.length)
        {
            s.state.store (3, std::memory_order_release);
            active.erase (active.begin() + (std::ptrdiff_t) a);
        }
        else
            ++a;
    }

    if (active.empty())
        evictIfNeeded();

    return didWork;
}

void SampleStore::evictIfNeeded()
{
    while (cacheBytes.load() > options.cacheBudgetBytes)
    {
        SampleData* victim = nullptr;
        juce::uint64 oldest = std::numeric_limits<juce::uint64>::max();
        for (auto& sp : samples)
        {
            auto& s = *sp;
            if (s.state.load (std::memory_order_acquire) == 3 && s.users.load() == 0)
            {
                const auto t = s.lastUse.load (std::memory_order_relaxed);
                if (t < oldest)
                {
                    oldest = t;
                    victim = &s;
                }
            }
        }
        if (victim == nullptr)
            return;

        int expected = 0;
        if (! victim->users.compare_exchange_strong (expected, -1, std::memory_order_acq_rel))
            continue; // got pinned meanwhile; try another

        victim->decoded.store (0, std::memory_order_release);
        cacheBytes.fetch_sub ((size_t) victim->numChannels * (size_t) victim->length * sizeof (float));
        victim->full.reset();
        victim->state.store (0, std::memory_order_release);
        victim->users.store (0, std::memory_order_release);
    }
}

} // namespace dkd
