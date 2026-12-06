// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// dkd-test: offline render + automated checks for the Don - Key Drums engine.
//
//   dkd-test make-test-kit <dir>
//   dkd-test run-tests <kit.sfz> [--out <dir>] [--quick] [--no-ram-compare]
//   dkd-test render <kit.sfz> <file.mid> <out.wav>

#include "../../source/engine/DrumEngine.h"
#include "TestKit.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <set>
#include <thread>

using namespace dkd;

namespace
{
constexpr double kRate = 48000.0;

struct Event
{
    juce::int64 time;
    juce::MidiMessage msg;
};

struct Sequence
{
    juce::String name;
    std::vector<Event> events;
    juce::int64 length = 0;
    std::vector<juce::int64> soundOnsets; // note-ons expected to start a sound (excluded from click scan)

    void note (double sec, int key, int vel, double dur = 0.03, bool sounding = true)
    {
        const auto t = (juce::int64) std::llround (sec * kRate);
        events.push_back ({ t, juce::MidiMessage::noteOn (10, key, (juce::uint8) vel) });
        events.push_back ({ t + (juce::int64) (dur * kRate), juce::MidiMessage::noteOff (10, key) });
        if (sounding)
            soundOnsets.push_back (t);
        length = juce::jmax (length, t + (juce::int64) (8.0 * kRate));
    }
    void polyAt (double sec, int key, int value)
    {
        events.push_back ({ (juce::int64) std::llround (sec * kRate), juce::MidiMessage::aftertouchChange (10, key, value) });
    }
    void finalise()
    {
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
    }
};

// ---------------------------------------------------------------------------------------
Sequence velocitySweep (bool quick)
{
    Sequence s;
    s.name = "velocity-sweep";
    double t = 0.1;
    const int step = quick ? 9 : 1;
    for (int key = 35; key <= 81; ++key)
        for (int v = 1; v <= 127; v += step)
        {
            s.note (t, key, v);
            t += 0.06;
        }
    // All the other notes must not crash or misbehave
    for (int key = 0; key < 128; ++key)
        if (key < 35 || key > 81)
            for (int v : { 1, 64, 127 })
            {
                s.note (t, key, v);
                t += 0.03;
            }
    s.finalise();
    return s;
}

Sequence simultaneous()
{
    Sequence s;
    s.name = "simultaneous";
    double t = 0.1;
    for (int v : { 127, 90, 40, 1, 127 })
    {
        for (int key = 35; key <= 81; ++key)
            s.note (t, key, v);
        t += 1.5;
    }
    // flams (1 ms apart) and doubled notes at the same instant
    for (int i = 0; i < 20; ++i)
    {
        s.note (t, 38, 100);
        s.note (t + 0.001, 38, 70);
        s.note (t, 36, 110);
        s.note (t, 36, 60);
        t += 0.25;
    }
    // 32nd-note snare roll at 200 bpm with a crescendo + 16th double kick
    for (int i = 0; i < 64; ++i)
    {
        s.note (t + i * 0.0375, 38, 10 + i * 117 / 63);
        if (i % 2 == 0)
            s.note (t + i * 0.0375, 36, 100);
    }
    t += 64 * 0.0375 + 0.5;
    // crash wash: many overlapping long samples (streaming + polyphony)
    for (int i = 0; i < 40; ++i)
        s.note (t + i * 0.05, i % 2 ? 49 : 57, 100);
    s.finalise();
    return s;
}

Sequence hihatAndChokes()
{
    Sequence s;
    s.name = "hihat-chokes";
    double t = 0.1;
    for (int i = 0; i < 24; ++i)
    {
        s.note (t, 46, 60 + (i * 3) % 67);         // open
        if (i % 3 == 0)
            s.note (t + 0.3, 42, 90);               // closed chokes open
        else if (i % 3 == 1)
            s.note (t + 0.3, 44, 70, 0.03, false);  // pedal (may be silent) chokes open
        else
            s.note (t + 0.3, 46, 80);               // open retrigger (note polyphony)
        t += 0.7;
    }
    // Cymbal grab choke via polyphonic aftertouch
    for (int i = 0; i < 6; ++i)
    {
        s.note (t, 49, 110);
        s.polyAt (t + 0.5, 49, 127);
        s.polyAt (t + 0.6, 49, 0);
        t += 1.0;
    }
    s.finalise();
    return s;
}

// ---------------------------------------------------------------------------------------
std::unique_ptr<Kit> loadKit (const juce::File& sfz, bool loadAll, int preload, size_t cacheBytes)
{
    Kit::LoadOptions o;
    o.store.loadAllIntoRam = loadAll;
    o.store.preloadFrames = preload;
    o.store.cacheBudgetBytes = cacheBytes;
    juce::String error;
    auto kit = Kit::load (sfz, o, nullptr, nullptr, error);
    if (kit == nullptr)
        std::cerr << "ERROR: " << error << std::endl;
    return kit;
}

struct RenderResult
{
    juce::AudioBuffer<float> audio;
    int underruns = 0;
    int maxVoices = 0;
    double seconds = 0.0;
};

// blockSize <= 0: random block sizes (1..1024)
RenderResult render (std::unique_ptr<Kit> kit, const Sequence& seq, int blockSize, bool realtimePaced,
                     const std::function<void (DrumEngine&)>& setup = {})
{
    RenderResult res;
    DrumEngine engine;
    engine.prepare (kRate, 4096);
    engine.setNonRealtime (! realtimePaced);
    engine.setRandomSeed (42);
    engine.setKit (std::move (kit));
    if (setup)
        setup (engine);

    res.audio.setSize (2, (int) seq.length);
    res.audio.clear();
    juce::Random blockRng (7);
    size_t ev = 0;
    juce::int64 pos = 0;
    juce::AudioBuffer<float> block (2, 4096);
    const auto start = std::chrono::steady_clock::now();

    while (pos < seq.length)
    {
        int n = blockSize > 0 ? blockSize : 1 + blockRng.nextInt (1024);
        n = (int) juce::jmin ((juce::int64) n, seq.length - pos);
        juce::MidiBuffer midi;
        while (ev < seq.events.size() && seq.events[ev].time < pos + n)
        {
            midi.addEvent (seq.events[ev].msg, (int) juce::jmax ((juce::int64) 0, seq.events[ev].time - pos));
            ++ev;
        }
        block.setSize (2, n, false, false, true);
        engine.process (block, midi);
        for (int c = 0; c < 2; ++c)
            res.audio.copyFrom (c, (int) pos, block, c, 0, n);
        res.maxVoices = juce::jmax (res.maxVoices, engine.getActiveVoices());
        pos += n;

        if (realtimePaced)
        {
            const auto deadline = start + std::chrono::microseconds ((juce::int64) ((double) pos / kRate * 1.0e6));
            std::this_thread::sleep_until (deadline);
        }
    }
    res.underruns = engine.getUnderruns();
    res.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    return res;
}

// ---------------------------------------------------------------------------------------
struct Checks
{
    int failures = 0;
    void fail (const juce::String& s)
    {
        ++failures;
        std::cout << "  FAIL  " << s << std::endl;
    }
    void pass (const juce::String& s) { std::cout << "  ok    " << s << std::endl; }
    void info (const juce::String& s) { std::cout << "  info  " << s << std::endl; }
};

int countNonFinite (const juce::AudioBuffer<float>& b)
{
    int bad = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        const auto* d = b.getReadPointer (c);
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (d[i]))
                ++bad;
    }
    return bad;
}

// Finds isolated discontinuities: spikes in the 2nd difference that stand far above the
// local 2nd-difference RMS, outside windows that follow a sound onset.
std::vector<juce::int64> findClicks (const juce::AudioBuffer<float>& b, const std::vector<juce::int64>& onsets, juce::int64 exclude)
{
    std::vector<juce::int64> clicks;
    const int n = b.getNumSamples();
    std::vector<char> excluded ((size_t) n, 0);
    for (auto o : onsets)
        for (juce::int64 i = juce::jmax ((juce::int64) 0, o - 2); i < juce::jmin ((juce::int64) n, o + exclude); ++i)
            excluded[(size_t) i] = 1;

    const int W = 480, inner = 24;
    std::vector<double> d2 ((size_t) n, 0.0), prefix ((size_t) n + 1, 0.0);
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        const auto* x = b.getReadPointer (c);
        // 3rd difference: a step discontinuity stands out far above smooth or bright tonal content
        for (int i = 3; i < n; ++i)
        {
            const double d = x[i] - 3.0 * x[i - 1] + 3.0 * x[i - 2] - x[i - 3];
            d2[(size_t) i] = d * d;
        }
        for (int i = 0; i < n; ++i)
            prefix[(size_t) i + 1] = prefix[(size_t) i] + d2[(size_t) i];

        auto sum = [&] (int a, int z) { a = juce::jlimit (0, n, a); z = juce::jlimit (0, n, z); return prefix[(size_t) z] - prefix[(size_t) a]; };
        juce::int64 last = -100000;
        for (int i = 2; i < n; ++i)
        {
            if (excluded[(size_t) i])
                continue;
            const double v = d2[(size_t) i];
            if (v < 1.0e-6) // |d2| < 1e-3
                continue;
            const double outer = sum (i - W, i + W) - sum (i - inner, i + inner);
            const double count = (double) (juce::jmin (n, i + W) - juce::jmax (0, i - W) - (juce::jmin (n, i + inner) - juce::jmax (0, i - inner)));
            const double rms2 = count > 0 ? outer / count : 0.0;
            if (v > 100.0 * rms2 && i - last > 200) // > 10x local RMS
            {
                clicks.push_back (i);
                last = i;
            }
        }
    }
    std::sort (clicks.begin(), clicks.end());
    return clicks;
}

float maxAbsDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i)
            m = juce::jmax (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return m;
}

void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions {}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (w != nullptr)
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

juce::String db (float g) { return juce::String (juce::Decibels::gainToDecibels (g, -150.0f), 1) + " dBFS"; }

float rmsAt (const juce::AudioBuffer<float>& b, double from, double to)
{
    const int a = (int) (from * kRate), z = juce::jmin (b.getNumSamples(), (int) (to * kRate));
    double sum = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = a; i < z; ++i)
            sum += (double) b.getSample (c, i) * b.getSample (c, i);
    return (float) std::sqrt (sum / juce::jmax (1, 2 * (z - a)));
}

float dropDb (const juce::AudioBuffer<float>& b, double before, double after)
{
    return juce::Decibels::gainToDecibels (rmsAt (b, before - 0.08, before), -200.0f)
         - juce::Decibels::gainToDecibels (rmsAt (b, after, after + 0.08), -200.0f);
}

// Behavioural checks that need the synthetic test kit's known layout.
void functionalTests (const juce::File& sfz, Checks& ck)
{
    std::cout << "\n[functional: synthetic kit]" << std::endl;
    auto run = [&] (std::function<void (Sequence&)> fill, double seconds)
    {
        Sequence s;
        fill (s);
        s.length = (juce::int64) (seconds * kRate);
        s.finalise();
        return render (loadKit (sfz, false, 8192, (size_t) 64 << 20), s, 512, false).audio;
    };

    // Choke: open hat, then closed hat / pedal / nothing at 0.5 s
    const auto noChoke = run ([] (Sequence& s) { s.note (0.1, 46, 100); }, 1.2);
    const auto pedal = run ([] (Sequence& s) { s.note (0.1, 46, 100); s.note (0.5, 44, 100, 0.03, false); }, 1.2);
    const auto closed = run ([] (Sequence& s) { s.note (0.1, 46, 100); s.note (0.5, 42, 100); }, 1.2);
    const float dNone = dropDb (noChoke, 0.5, 0.75), dPedal = dropDb (pedal, 0.5, 0.75), dClosed = dropDb (closed, 0.5, 0.75);
    dNone < 6.0f ? ck.pass ("open hi-hat rings without choke (" + juce::String (dNone, 1) + " dB)")
                 : ck.fail ("open hi-hat decays too fast without choke");
    dPedal > 60.0f ? ck.pass ("pedal chokes open hi-hat (" + juce::String (dPedal, 1) + " dB)")
                   : ck.fail ("pedal choke too weak (" + juce::String (dPedal, 1) + " dB)");
    dClosed > 20.0f ? ck.pass ("closed hi-hat chokes open hi-hat") : ck.fail ("closed hi-hat does not choke");
    findClicks (pedal, { (juce::int64) (0.1 * kRate) }, (juce::int64) (0.015 * kRate)).empty()
        ? ck.pass ("choke fade is click-free")
        : ck.fail ("click during choke");

    // Cymbal grab (polyphonic aftertouch)
    const auto grab = run ([] (Sequence& s) { s.note (0.1, 49, 110); s.polyAt (0.5, 49, 127); }, 1.2);
    const float dGrab = dropDb (grab, 0.5, 0.75);
    dGrab > 60.0f ? ck.pass ("aftertouch chokes crash (" + juce::String (dGrab, 1) + " dB)")
                  : ck.fail ("aftertouch choke too weak (" + juce::String (dGrab, 1) + " dB)");

    // Round robin: hits 1 and 3 identical, hit 2 different
    // (4 s apart: the room-mic sample on the kick is 3 s long)
    const auto rr = run ([] (Sequence& s) { s.note (0.1, 36, 100); s.note (4.1, 36, 100); s.note (8.1, 36, 100); }, 11.5);
    auto segDiff = [&] (double a, double b2)
    {
        float m = 0.0f;
        for (int i = 0; i < (int) (0.5 * kRate); ++i)
            m = juce::jmax (m, std::abs (rr.getSample (0, (int) (a * kRate) + i) - rr.getSample (0, (int) (b2 * kRate) + i)));
        return m;
    };
    (segDiff (0.1, 8.1) < 1.0e-6f && segDiff (0.1, 4.1) > 1.0e-3f) ? ck.pass ("round robin alternates (1 = 3 != 2)")
                                                                   : ck.fail ("round robin sequence wrong (1-3 diff " + juce::String (segDiff (0.1, 8.1))
                                                                              + ", 1-2 diff " + juce::String (segDiff (0.1, 4.1)) + ")");
    for (int i = 0; i < (int) (0.5 * kRate); ++i)
        if (std::abs (rr.getSample (0, (int) (0.1 * kRate) + i) - rr.getSample (0, (int) (8.1 * kRate) + i)) > 1.0e-4f)
        {
            std::cout << "    2-3 diff " << segDiff (4.1, 8.1) << "; first difference at +" << i << " samples: " << rr.getSample (0, (int) (0.1 * kRate) + i)
                      << " vs " << rr.getSample (0, (int) (8.1 * kRate) + i) << std::endl;
            break;
        }
    writeWav (juce::File::getCurrentWorkingDirectory().getChildFile ("test-renders/rr.wav"), rr);

    // Velocity layers / curve: louder with velocity
    const auto vel = run ([] (Sequence& s) { s.note (0.1, 38, 20); s.note (1.1, 38, 64); s.note (2.1, 38, 127); }, 3.2);
    const float p1 = rmsAt (vel, 0.1, 0.3), p2 = rmsAt (vel, 1.1, 1.3), p3 = rmsAt (vel, 2.1, 2.3);
    (p1 < p2 && p2 < p3) ? ck.pass ("velocity 20 < 64 < 127 (" + db (p1) + ", " + db (p2) + ", " + db (p3) + ")")
                         : ck.fail ("velocity response not monotonic");

    // Mixer: synthetic kit has no manifest, so channels come from the note map (36 = Kick, 38 = Snare)
    auto runMix = [&] (std::function<void (DrumEngine&)> setup)
    {
        Sequence s;
        s.note (0.1, 36, 100);
        s.note (0.1, 38, 100);
        s.length = (juce::int64) (1.0 * kRate);
        s.finalise();
        return render (loadKit (sfz, false, 8192, (size_t) 64 << 20), s, 512, false, setup).audio;
    };
    const auto mixAll = runMix ({});
    const auto kickOnly = runMix ([] (DrumEngine& e) { e.setChannel (0, 1.0f, 0.0f, false, true); });
    const auto kickMuted = runMix ([] (DrumEngine& e) { e.setChannel (0, 1.0f, 0.0f, true, false); });
    const auto kickHalf = runMix ([] (DrumEngine& e) { e.setChannel (1, 1.0f, 0.0f, true, false); e.setChannel (0, 0.5f, 0.0f, false, false); });
    const auto kickLeft = runMix ([] (DrumEngine& e) { e.setChannel (0, 1.0f, -1.0f, false, true); });
    float maxErr = 0.0f, maxHalfErr = 0.0f, rightLeak = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < mixAll.getNumSamples(); ++i)
        {
            maxErr = juce::jmax (maxErr, std::abs (kickOnly.getSample (c, i) + kickMuted.getSample (c, i) - mixAll.getSample (c, i)));
            maxHalfErr = juce::jmax (maxHalfErr, std::abs (kickHalf.getSample (c, i) - 0.5f * kickOnly.getSample (c, i)));
            if (c == 1)
                rightLeak = juce::jmax (rightLeak, std::abs (kickLeft.getSample (c, i)));
        }
    (maxErr < 1.0e-5f && rmsAt (kickOnly, 0.1, 0.3) > 1.0e-3f && rmsAt (kickMuted, 0.1, 0.3) > 1.0e-3f)
        ? ck.pass ("mixer: solo(kick) + mute(kick) = full mix")
        : ck.fail ("mixer solo/mute split wrong (err " + juce::String (maxErr) + ")");
    maxHalfErr < 1.0e-5f ? ck.pass ("mixer: channel gain 0.5 halves the kick") : ck.fail ("mixer gain wrong (err " + juce::String (maxHalfErr) + ")");
    rightLeak < 1.0e-6f ? ck.pass ("mixer: hard-left pan silences the right side") : ck.fail ("pan leaks to the right (" + juce::String (rightLeak) + ")");

    const auto withRev = runMix ([] (DrumEngine& e) { e.setChannel (1, 1.0f, 0.0f, false, false, 0.6f); });
    float revDiff = 0.0f, revBad = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < mixAll.getNumSamples(); ++i)
        {
            const float d = std::abs (withRev.getSample (c, i) - mixAll.getSample (c, i));
            revDiff = juce::jmax (revDiff, d);
            if (! std::isfinite (withRev.getSample (c, i)))
                revBad = 1.0f;
        }
    (revDiff > 1.0e-3f && revBad == 0.0f) ? ck.pass ("reverb send adds a wet signal (" + db (revDiff) + ")")
                                          : ck.fail ("reverb send has no effect");

    // The click detector must catch a deliberate hard cut
    auto cut = noChoke;
    for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::clear (cut.getWritePointer (c, (int) (0.6 * kRate)), cut.getNumSamples() - (int) (0.6 * kRate));
    ! findClicks (cut, { (juce::int64) (0.1 * kRate) }, (juce::int64) (0.015 * kRate)).empty()
        ? ck.pass ("click detector catches a hard cut")
        : ck.fail ("click detector missed a hard cut");
}

// ---------------------------------------------------------------------------------------
int runTests (const juce::File& sfz, const juce::File& outDir, bool quick, bool ramCompare, juce::int64 clickExclusionMs)
{
    Checks ck;
    outDir.createDirectory();
    std::cout << "Kit: " << sfz.getFullPathName() << std::endl;

    // Parse report
    {
        auto parsed = SfzParser::parseFile (sfz);
        std::cout << "Regions: " << parsed.regions.size() << ", warnings: " << parsed.warnings.size()
                  << ", unsupported opcodes: " << parsed.unknownOpcodes.joinIntoString (", ") << std::endl;
        for (int i = 0; i < juce::jmin (10, parsed.warnings.size()); ++i)
            std::cout << "    warning: " << parsed.warnings[i] << std::endl;
        if (parsed.regions.empty())
        {
            ck.fail ("no regions parsed");
            return 1;
        }
    }

    const auto t0 = std::chrono::steady_clock::now();
    auto probe = loadKit (sfz, false, 8192, (size_t) 512 << 20);
    if (probe == nullptr)
        return 1;
    std::cout << "Load (streaming mode): " << std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()
              << " s, samples: " << probe->store->size() << ", failed: " << probe->failedSamples
              << ", preload RAM: " << (probe->store->getPreloadBytes() >> 20) << " MB" << std::endl;
    if (probe->failedSamples > 0)
        ck.fail (juce::String (probe->failedSamples) + " samples failed to load");
    probe.reset();

    const Sequence seqs[] = { velocitySweep (quick), simultaneous(), hihatAndChokes() };
    juce::AudioBuffer<float> reference[3];

    for (int si = 0; si < 3; ++si)
    {
        const auto& seq = seqs[si];
        std::cout << "\n[" << seq.name << "] " << juce::String ((double) seq.length / kRate, 1) << " s, "
                  << seq.events.size() / 2 << " notes" << std::endl;

        // Reference: streaming mode, 512-sample blocks
        auto ref = render (loadKit (sfz, false, 8192, (size_t) 512 << 20), seq, 512, false);
        reference[si] = ref.audio;
        writeWav (outDir.getChildFile (seq.name + ".wav"), ref.audio);
        const float peak = ref.audio.getMagnitude (0, ref.audio.getNumSamples());
        ck.info ("render " + juce::String (ref.seconds, 2) + " s, peak " + db (peak) + ", max voices " + juce::String (ref.maxVoices));

        const int nonFinite = countNonFinite (ref.audio);
        nonFinite == 0 ? ck.pass ("no NaN/Inf") : ck.fail (juce::String (nonFinite) + " NaN/Inf samples");
        peak > 0.0f ? ck.pass ("produces sound") : ck.fail ("silent output");
        if (peak > 4.0f)
            ck.fail ("peak above +12 dBFS");

        const auto clicks = findClicks (ref.audio, seq.soundOnsets, (juce::int64) ((double) clickExclusionMs * kRate / 1000.0));
        if (clicks.empty())
            ck.pass ("no clicks detected");
        else
        {
            juce::String where;
            for (size_t i = 0; i < juce::jmin ((size_t) 5, clicks.size()); ++i)
                where << juce::String ((double) clicks[i] / kRate, 4) << "s ";
            ck.fail (juce::String ((int) clicks.size()) + " possible clicks at " + where);
        }

        // Block-size independence
        const auto b1 = render (loadKit (sfz, false, 8192, (size_t) 512 << 20), seq, quick ? 3 : 1, false);
        const auto br = render (loadKit (sfz, false, 8192, (size_t) 512 << 20), seq, 0, false);
        const float d1 = maxAbsDiff (ref.audio, b1.audio), dr = maxAbsDiff (ref.audio, br.audio);
        (d1 < 1.0e-6f && dr < 1.0e-6f) ? ck.pass ("identical with block sizes 512 / " + juce::String (quick ? 3 : 1) + " / random")
                                       : ck.fail ("block-size dependent output (max diff " + juce::String (juce::jmax (d1, dr)) + ")");

        // Tiny preload + tiny cache (constant eviction) must match
        const auto st = render (loadKit (sfz, false, 1024, (size_t) 8 << 20), seq, 512, false);
        const float ds = maxAbsDiff (ref.audio, st.audio);
        ds < 1.0e-6f ? ck.pass ("streaming with 1k preload + 8 MB cache identical")
                     : ck.fail ("streaming differs (max diff " + juce::String (ds) + ")");

        if (ramCompare)
        {
            const auto ram = render (loadKit (sfz, true, 0, 0), seq, 512, false);
            const float dm = maxAbsDiff (ref.audio, ram.audio);
            dm < 1.0e-6f ? ck.pass ("all-in-RAM mode identical") : ck.fail ("RAM mode differs (max diff " + juce::String (dm) + ")");
        }
    }

    if (sfz.getFileName() == "test-kit.sfz")
        functionalTests (sfz, ck);

    // Real-time paced run: the streaming thread must keep up without underruns.
    {
        Sequence rt;
        rt.name = "realtime";
        double t = 0.05;
        for (int i = 0; i < 120; ++i)
        {
            rt.note (t, i % 4 == 0 ? 36 : 42, 100);
            if (i % 2 == 1)
                rt.note (t, 38, 90);
            if (i % 8 == 0)
                rt.note (t, i % 16 == 0 ? 49 : 57, 110);
            if (i % 3 == 0)
                rt.note (t, 51, 80);
            t += 0.07;
        }
        rt.length = (juce::int64) ((t + 1.0) * kRate);
        rt.finalise();
        std::cout << "\n[realtime-paced] " << juce::String ((double) rt.length / kRate, 1) << " s, 256-sample blocks, 32 MB cache" << std::endl;
        const auto r = render (loadKit (sfz, false, 8192, (size_t) 32 << 20), rt, 256, true);
        r.underruns == 0 ? ck.pass ("no streaming underruns") : ck.fail (juce::String (r.underruns) + " underruns");
    }

    std::cout << "\n" << (ck.failures == 0 ? "ALL CHECKS PASSED" : juce::String (ck.failures) + " CHECK(S) FAILED")
              << "  (renders in " << outDir.getFullPathName() << ")" << std::endl;
    return ck.failures == 0 ? 0 : 2;
}

int renderMidi (const juce::File& sfz, const juce::File& mid, const juce::File& out)
{
    juce::FileInputStream in (mid);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        std::cerr << "Cannot read MIDI file" << std::endl;
        return 1;
    }
    mf.convertTimestampTicksToSeconds();
    Sequence s;
    for (int t = 0; t < mf.getNumTracks(); ++t)
        for (const auto* e : *mf.getTrack (t))
            if (e->message.isNoteOnOrOff() || e->message.isController() || e->message.isAftertouch())
                s.events.push_back ({ (juce::int64) std::llround (e->message.getTimeStamp() * kRate), e->message });
    s.finalise();
    s.length = (s.events.empty() ? 0 : s.events.back().time) + (juce::int64) (6.0 * kRate);
    auto r = render (loadKit (sfz, false, 8192, (size_t) 512 << 20), s, 512, false);
    writeWav (out, r.audio);
    std::cout << "Rendered " << juce::String ((double) s.length / kRate, 1) << " s, peak " << db (r.audio.getMagnitude (0, r.audio.getNumSamples()))
              << ", NaN/Inf: " << countNonFinite (r.audio) << std::endl;
    return 0;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init; // message manager for JUCE internals
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (argv[i]);

    auto usage = []
    {
        std::cout << "dkd-test make-test-kit <dir>\n"
                     "dkd-test run-tests <kit.sfz> [--out <dir>] [--quick] [--no-ram-compare] [--click-exclusion-ms N]\n"
                     "dkd-test render <kit.sfz> <file.mid> <out.wav>\n";
        return 1;
    };
    if (args.isEmpty())
        return usage();

    const auto cwd = juce::File::getCurrentWorkingDirectory();
    if (args[0] == "make-test-kit" && args.size() >= 2)
    {
        juce::String err;
        if (! makeTestKit (cwd.getChildFile (args[1]), err))
        {
            std::cerr << err << std::endl;
            return 1;
        }
        std::cout << "Test kit written to " << cwd.getChildFile (args[1]).getFullPathName() << std::endl;
        return 0;
    }
    if (args[0] == "run-tests" && args.size() >= 2)
    {
        juce::File out = cwd.getChildFile ("test-renders");
        const int oi = args.indexOf ("--out");
        if (oi > 0 && oi + 1 < args.size())
            out = cwd.getChildFile (args[oi + 1]);
        juce::int64 excl = 15;
        const int ei = args.indexOf ("--click-exclusion-ms");
        if (ei > 0 && ei + 1 < args.size())
            excl = args[ei + 1].getLargeIntValue();
        return runTests (cwd.getChildFile (args[1]), out, args.contains ("--quick"), ! args.contains ("--no-ram-compare"), excl);
    }
    if (args[0] == "render" && args.size() >= 4)
        return renderMidi (cwd.getChildFile (args[1]), cwd.getChildFile (args[2]), cwd.getChildFile (args[3]));
    if (args[0] == "parse" && args.size() >= 2)
    {
        const auto p = SfzParser::parseFile (cwd.getChildFile (args[1]));
        std::array<int, 128> perKey {};
        std::set<juce::String> files;
        int missing = 0;
        for (const auto& r : p.regions)
        {
            if (r.trigger != Trigger::cc)
                for (int k = juce::jmax (0, r.lokey); k <= juce::jmin (127, r.hikey); ++k)
                    ++perKey[(size_t) k];
            if (! r.silence && files.insert (r.samplePath).second && ! juce::File (r.samplePath).existsAsFile())
                ++missing;
        }
        std::cout << "Regions: " << p.regions.size() << ", unique samples: " << files.size() << " (missing on disk: " << missing
                  << "), custom curves: " << p.customCurves.size() << "\nUnsupported opcodes: "
                  << p.unknownOpcodes.joinIntoString (", ") << "\nWarnings: " << p.warnings.size() << std::endl;
        for (int i = 0; i < juce::jmin (15, p.warnings.size()); ++i)
            std::cout << "  " << p.warnings[i] << std::endl;
        std::cout << "Regions per key:";
        for (int k = 0; k < 128; ++k)
            if (perKey[(size_t) k] > 0)
                std::cout << " " << k << ":" << perKey[(size_t) k];
        std::cout << std::endl;
        if (! p.regions.empty())
            std::cout << "First sample: " << p.regions.front().samplePath << std::endl;
        return 0;
    }
    return usage();
}
