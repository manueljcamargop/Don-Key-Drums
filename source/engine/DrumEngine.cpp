// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "DrumEngine.h"

#include <chrono>
#include <cmath>
#include <thread>

namespace dkd
{
namespace
{
constexpr float kMinRelease = 0.002f;   // seconds; shortest fade used anywhere (anti-click)
constexpr float kFastOff = 0.006f;      // off_mode=fast
constexpr float kStealRelease = 0.005f; // voice-limit stealing
constexpr int kEndFade = 64;            // frames faded at the very end of a sample

inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
{
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}
} // namespace

//==============================================================================
struct DrumEngine::Voice
{
    enum class Stage { attack, hold, decay, sustain, release };

    bool active = false;
    int mix = 0; // mixer channel
    const Region* region = nullptr;
    int sampleIndex = -1;
    bool pinned = false;
    int key = 0, velocity = 0;
    juce::uint32 eventId = 0;
    juce::uint64 order = 0;

    double pos = 0.0, step = 1.0;
    juce::int64 endFrame = 0;
    bool loopAllowed = false, loopSustainOnly = false, oneShot = false;
    juce::int64 loopStart = 0, loopEnd = 0; // loopEnd inclusive
    int delayLeft = 0;
    bool noteHeld = true;

    Stage stage = Stage::attack;
    float env = 1.0f, attackInc = 0.0f, decayCoeff = 0.0f, sustain = 1.0f;
    int holdLeft = 0;
    bool releasing = false;
    float relStart = 0.0f, relPower = 1.0f;
    int relTotal = 1, relPos = 0;

    float velGain = 1.0f;
    float gainL = 0.0f, gainR = 0.0f;
    bool gainsInit = false;
    bool stereo = false;

    // Filter
    enum class Filt { none, lp1, hp1, biquad } filt = Filt::none;
    float a1p = 0.0f;
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};

    // Starvation (realtime underrun) fade
    bool starved = false;
    int starveLeft = 0;
    float lastL = 0.0f, lastR = 0.0f;

    bool isPlaying() const noexcept { return active && ! releasing; }

    void beginRelease (double sr, float seconds, float shape) noexcept
    {
        const int n = juce::jmax (1, (int) (juce::jmax (kMinRelease, seconds) * sr));
        if (releasing && (relTotal - relPos) <= n)
            return; // already fading faster
        relStart = env;
        relTotal = n;
        relPos = 0;
        relPower = shape < 0.0f ? 1.0f - shape : 1.0f / (1.0f + shape);
        releasing = true;
        stage = Stage::release;
    }

    // Returns the envelope value for this sample; deactivates when the release ends.
    inline float advanceEnvelope() noexcept
    {
        switch (stage)
        {
            case Stage::attack:
                env += attackInc;
                if (env >= 1.0f)
                {
                    env = 1.0f;
                    stage = holdLeft > 0 ? Stage::hold : Stage::decay;
                }
                break;
            case Stage::hold:
                if (--holdLeft <= 0)
                    stage = Stage::decay;
                break;
            case Stage::decay:
                env = sustain + (env - sustain) * decayCoeff;
                if (std::abs (env - sustain) < 1.0e-5f)
                {
                    env = sustain;
                    stage = Stage::sustain;
                }
                break;
            case Stage::sustain:
                break;
            case Stage::release:
            {
                const float t = (float) relPos / (float) relTotal;
                env = relStart * std::pow (1.0f - t, relPower);
                if (++relPos >= relTotal)
                {
                    env = 0.0f;
                    active = false;
                }
                break;
            }
        }
        return env;
    }

    inline float filter (int ch, float x) noexcept
    {
        switch (filt)
        {
            case Filt::none: return x;
            case Filt::lp1:
                z1[ch] = x * (1.0f - a1p) + z1[ch] * a1p;
                return z1[ch];
            case Filt::hp1:
                z1[ch] = x * (1.0f - a1p) + z1[ch] * a1p;
                return x - z1[ch];
            case Filt::biquad:
            {
                const float y = b0 * x + z1[ch];
                z1[ch] = b1 * x - a1 * y + z2[ch];
                z2[ch] = b2 * x - a2 * y;
                return y;
            }
        }
        return x;
    }
};

//==============================================================================
class DrumEngine::StreamThread : public juce::Thread
{
public:
    explicit StreamThread (DrumEngine& e) : juce::Thread ("Don - Key Drums streaming"), engine (e) {}

    void run() override
    {
        while (! threadShouldExit())
        {
            engine.deleteRetired();
            bool didWork = false;
            if (auto* k = engine.streamKit.load (std::memory_order_acquire))
                didWork = k->store->service();
            if (! didWork)
                wait (1);
        }
    }

private:
    DrumEngine& engine;
};

//==============================================================================
DrumEngine::DrumEngine()
{
    for (int i = 0; i < kMaxVoices; ++i)
        voices.push_back (std::make_unique<Voice>());
    for (int c = 0; c < kMixChannels; ++c)
    {
        chGain[(size_t) c].store (1.0f);
        chCurL[(size_t) c] = chCurR[(size_t) c] = 1.0f;
    }
    for (int i = 0; i < 128; ++i)
        noteRemap[(size_t) i] = i;
    cc.fill (0.0f);
    polyAt.fill (0.0f);
    lastVelocity.fill (100);

    streamThread = std::make_unique<StreamThread> (*this);
    streamThread->startThread (juce::Thread::Priority::high);
}

DrumEngine::~DrumEngine()
{
    streamThread->stopThread (4000);
    killAllVoices();
    deleteRetired();
    delete pendingKit.exchange (nullptr);
    delete currentKit;
    currentKit = nullptr;
}

void DrumEngine::prepare (double sr, int)
{
    sampleRate = sr > 0 ? sr : 44100.0;
    reverb.setSampleRate (sampleRate);
    reverb.reset();
}

void DrumEngine::setKit (std::unique_ptr<Kit> kit)
{
    delete pendingKit.exchange (kit.release(), std::memory_order_acq_rel);
}

void DrumEngine::retire (Kit* k)
{
    const auto scope = retiredFifo.write (1);
    if (scope.blockSize1 > 0)
        retired[(size_t) scope.startIndex1] = k;
    else if (scope.blockSize2 > 0)
        retired[(size_t) scope.startIndex2] = k;
    else
        jassertfalse; // leaked; cannot happen with sane kit-switch rates
}

void DrumEngine::deleteRetired()
{
    const int n = retiredFifo.getNumReady();
    if (n <= 0)
        return;
    const auto scope = retiredFifo.read (n);
    for (int i = 0; i < scope.blockSize1; ++i)
        delete retired[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i)
        delete retired[(size_t) (scope.startIndex2 + i)];
}

void DrumEngine::killAllVoices()
{
    for (auto& vp : voices)
    {
        auto& v = *vp;
        if (v.active && v.pinned && currentKit != nullptr)
            currentKit->store->unpin (v.sampleIndex);
        v.active = false;
        v.pinned = false;
    }
}

void DrumEngine::swapInPendingKit()
{
    Kit* k = pendingKit.exchange (nullptr, std::memory_order_acq_rel);
    if (k == nullptr)
        return;

    killAllVoices();
    if (currentKit != nullptr)
        retire (currentKit);
    currentKit = k;
    for (auto& r : currentKit->regions)
        r.seqCounter = 0;
    cc = currentKit->ccDefaults;
    polyAt.fill (0.0f);
    streamKit.store (k, std::memory_order_release);
    kitActive.store (true);
}

//==============================================================================
void DrumEngine::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi)
{
    swapInPendingKit();

    const auto seed = pendingSeed.exchange (-1);
    if (seed >= 0)
        rng.setSeed (seed);

    out.clear();
    const int numSamples = out.getNumSamples();

    if (currentKit == nullptr)
        return;

    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, numSamples, meta.samplePosition);
        if (at > pos)
        {
            renderSegment (out, pos, at - pos);
            pos = at;
        }
        handleMidi (meta.getMessage());
    }
    if (pos < numSamples)
        renderSegment (out, pos, numSamples - pos);

    const float g = masterGain.load();
    if (! juce::exactlyEqual (g, 1.0f))
        out.applyGain (g);

    for (int c = 0; c < juce::jmin (2, out.getNumChannels()); ++c)
    {
        const float pk = out.getMagnitude (c, 0, numSamples);
        if (pk > masterPeak[(size_t) c].load (std::memory_order_relaxed))
            masterPeak[(size_t) c].store (pk, std::memory_order_relaxed);
    }

    int count = 0;
    for (auto& v : voices)
        count += v->active ? 1 : 0;
    activeVoiceCount.store (count);
}

void DrumEngine::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
    else if (m.isController())
    {
        const int n = m.getControllerNumber();
        if (n == 120) // all sound off
        {
            for (auto& v : voices)
                if (v->active)
                    v->beginRelease (sampleRate, kStealRelease, 0.0f);
        }
        else if (n == 123) // all notes off
        {
            for (int k = 0; k < 128; ++k)
                noteOff (k);
        }
        else if (n == 121) // reset controllers
        {
            cc = currentKit->ccDefaults;
            polyAt.fill (0.0f);
        }
        else
            controller (n, (float) m.getControllerValue() / 127.0f, -1);
    }
    else if (m.isAftertouch())
        controller (kCcPolyAftertouch, (float) m.getAfterTouchValue() / 127.0f, m.getNoteNumber());
    else if (m.isChannelPressure())
        cc[129] = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isPitchWheel())
        cc[128] = (float) m.getPitchWheelValue() / 16383.0f;
}

float DrumEngine::ccValue (int number, int key) const noexcept
{
    if (number == kCcPolyAftertouch && key >= 0 && key < 128)
        return polyAt[(size_t) key];
    if (number >= 0 && number < kNumCCs)
        return cc[(size_t) number];
    return 0.0f;
}

bool DrumEngine::conditionsMet (const Region& r, int key) const noexcept
{
    for (const auto& c : r.conditions)
    {
        const float v = ccValue (c.cc, key) * 127.0f;
        if (v < c.lo - 1.0e-4f || v >= c.hi + 1.0f)
            return false;
    }
    return true;
}

void DrumEngine::noteOn (int key, int velocity)
{
    key = noteRemap[(size_t) (key & 127)];
    velocity = juce::jlimit (1, 127, velocity);
    lastVelocity[(size_t) key] = velocity;
    keyVelocity[(size_t) key].store ((float) velocity / 127.0f);
    keyHits[(size_t) key].fetch_add (1);

    const juce::uint32 eventId = ++eventCounter;
    const float rnd = rng.nextFloat();

    for (const int idx : currentKit->attackByKey[(size_t) key])
    {
        auto& r = currentKit->regions[(size_t) idx];
        if (velocity < r.lovel || velocity > r.hivel)
            continue;
        const bool seqOk = (int) (r.seqCounter++ % (juce::uint32) r.seqLength) + 1 == r.seqPosition;
        if (! seqOk)
            continue;
        if (rnd < r.lorand || (rnd >= r.hirand && r.hirand < 1.0f))
            continue;
        if (! conditionsMet (r, key))
            continue;
        startRegion (idx, key, velocity, eventId);
    }
}

void DrumEngine::noteOff (int key)
{
    key = noteRemap[(size_t) (key & 127)];

    for (auto& vp : voices)
    {
        auto& v = *vp;
        if (! v.active || v.key != key || ! v.noteHeld)
            continue;
        v.noteHeld = false;
        if (! v.oneShot && ! v.releasing)
            v.beginRelease (sampleRate, v.region->ampegRelease, 0.0f);
    }

    const auto& rel = currentKit->releaseByKey[(size_t) key];
    if (rel.empty())
        return;
    const int velocity = lastVelocity[(size_t) key];
    const juce::uint32 eventId = ++eventCounter;
    const float rnd = rng.nextFloat();
    for (const int idx : rel)
    {
        auto& r = currentKit->regions[(size_t) idx];
        if (velocity < r.lovel || velocity > r.hivel)
            continue;
        const bool seqOk = (int) (r.seqCounter++ % (juce::uint32) r.seqLength) + 1 == r.seqPosition;
        if (! seqOk || rnd < r.lorand || (rnd >= r.hirand && r.hirand < 1.0f) || ! conditionsMet (r, key))
            continue;
        startRegion (idx, key, velocity, eventId);
    }
}

void DrumEngine::controller (int number, float value, int key)
{
    if (number < 0 || number >= kNumCCs)
        return;

    float prev;
    if (number == kCcPolyAftertouch && key >= 0)
    {
        prev = polyAt[(size_t) key];
        polyAt[(size_t) key] = value;
    }
    else
    {
        prev = cc[(size_t) number];
        cc[(size_t) number] = value;
    }

    if (currentKit->ccTriggered.empty())
        return;

    const float now127 = value * 127.0f, prev127 = prev * 127.0f;
    for (const int idx : currentKit->ccTriggered)
    {
        const auto& r = currentKit->regions[(size_t) idx];
        for (const auto& t : r.onCc)
        {
            if (t.cc != number)
                continue;
            if (number == kCcPolyAftertouch && (key < r.lokey || key > r.hikey))
                continue;
            const bool inNow = now127 >= t.lo - 1.0e-4f && now127 < t.hi + 1.0f;
            const bool inPrev = prev127 >= t.lo - 1.0e-4f && prev127 < t.hi + 1.0f;
            const int k = key >= 0 ? key : r.pitchKeycenter;
            if (inNow && ! inPrev && conditionsMet (r, k))
                startRegion (idx, k, juce::jlimit (1, 127, (int) std::lround (now127)), ++eventCounter);
        }
    }
}

void DrumEngine::startRegion (int regionIndex, int key, int velocity, juce::uint32 eventId)
{
    const auto& r = currentKit->regions[(size_t) regionIndex];
    auto& store = *currentKit->store;

    auto releaseOff = [this] (Voice& v)
    {
        const auto& vr = *v.region;
        float t = kFastOff;
        if (vr.offMode == OffMode::normal)
            t = vr.ampegRelease;
        else if (vr.offMode == OffMode::time)
            t = vr.offTime;
        v.beginRelease (sampleRate, t, vr.offShape);
    };

    // Choke: voices whose off_by matches this region's group
    for (auto& vp : voices)
    {
        auto& v = *vp;
        if (v.isPlaying() && v.eventId != eventId && v.region->offBy != kUnset && v.region->offBy == r.group)
            releaseOff (v);
    }

    // Limit polyphony within a scope; releases the oldest voices first.
    auto limit = [&] (int maxCount, auto&& matches)
    {
        if (maxCount <= 0)
            return;
        for (;;)
        {
            int count = 0;
            Voice* oldest = nullptr;
            for (auto& vp : voices)
            {
                auto& v = *vp;
                if (v.isPlaying() && v.eventId != eventId && matches (v))
                {
                    ++count;
                    if (oldest == nullptr || v.order < oldest->order)
                        oldest = &v;
                }
            }
            if (count < maxCount || oldest == nullptr)
                return;
            releaseOff (*oldest);
        }
    };

    limit (r.notePolyphony, [&] (const Voice& v) { return v.key == key && v.region->scopeId == r.scopeId; });
    if (r.group != 0)
        limit (r.polyphony, [&] (const Voice& v) { return v.region->group == r.group; });
    else
        limit (r.polyphony, [&] (const Voice& v) { return v.region->scopeId == r.scopeId; });

    if (r.silence || r.sampleIndex < 0)
        return;

    // Global voice limit
    {
        int playing = 0;
        Voice* oldest = nullptr;
        for (auto& vp : voices)
        {
            auto& v = *vp;
            if (v.isPlaying())
            {
                ++playing;
                if (oldest == nullptr || v.order < oldest->order)
                    oldest = &v;
            }
        }
        if (playing >= maxVoices.load() && oldest != nullptr)
            oldest->beginRelease (sampleRate, kStealRelease, 0.0f);
    }

    // Allocate a slot
    Voice* slot = nullptr;
    for (auto& vp : voices)
        if (! vp->active)
        {
            slot = vp.get();
            break;
        }
    if (slot == nullptr)
    {
        // Pool exhausted: take the quietest releasing voice, else the oldest.
        for (auto& vp : voices)
            if (vp->releasing && (slot == nullptr || vp->env < slot->env))
                slot = vp.get();
        if (slot == nullptr)
            for (auto& vp : voices)
                if (slot == nullptr || vp->order < slot->order)
                    slot = vp.get();
        if (slot->pinned)
            store.unpin (slot->sampleIndex);
        slot->active = false;
    }

    auto& v = *slot;
    const auto& s = store.get (r.sampleIndex);
    const auto& curves = *currentKit;

    v = Voice {};
    v.active = true;
    v.region = &r;
    v.sampleIndex = r.sampleIndex;
    v.pinned = store.pin (r.sampleIndex);
    v.key = key;
    v.velocity = velocity;
    v.eventId = eventId;
    v.order = ++startCounter;
    v.mix = juce::jlimit (0, kMixChannels - 1, r.channel);
    v.stereo = s.numChannels > 1;

    // Velocity
    if (r.hasVelCurve)
        v.velGain = r.velCurve[(size_t) velocity];
    else
    {
        const float x = (float) velocity / 127.0f;
        v.velGain = 1.0f - (r.ampVeltrack / 100.0f) * (1.0f - x * x);
    }

    // Offset / end
    double offset = (double) r.offset;
    for (const auto& m : r.offsetCc)
        offset += curves.curve (m.curve).eval (ccValue (m.cc, key)) * m.depth;
    v.endFrame = s.length;
    if (r.end > 0)
        v.endFrame = juce::jmin (s.length, r.end + 1);
    v.pos = juce::jlimit (0.0, (double) juce::jmax ((juce::int64) 0, v.endFrame - 1), offset);

    // Delay
    float delay = r.delay;
    for (const auto& m : r.delayCc)
        delay += curves.curve (m.curve).eval (ccValue (m.cc, key)) * m.depth;
    v.delayLeft = juce::jmax (0, (int) std::lround (delay * sampleRate));

    // Pitch
    float cents = r.tune + 100.0f * (float) r.transpose + r.pitchKeytrack * (float) (key - r.pitchKeycenter);
    for (const auto& m : r.tuneCc)
        cents += curves.curve (m.curve).eval (ccValue (m.cc, key)) * m.depth;
    v.step = std::pow (2.0, (double) cents / 1200.0) * s.sampleRate / sampleRate;
    if (std::abs (v.step - 1.0) < 1.0e-9)
        v.step = 1.0;

    // Looping
    LoopMode mode = r.loopModeSet ? r.loopMode : (s.loopStart >= 0 ? LoopMode::loopContinuous : LoopMode::noLoop);
    v.oneShot = mode == LoopMode::oneShot;
    const auto ls = r.loopStart >= 0 ? r.loopStart : s.loopStart;
    const auto le = r.loopEnd >= 0 ? r.loopEnd : s.loopEnd;
    if ((mode == LoopMode::loopContinuous || mode == LoopMode::loopSustain) && ls >= 0 && le > ls && le < v.endFrame)
    {
        v.loopAllowed = true;
        v.loopSustainOnly = mode == LoopMode::loopSustain;
        v.loopStart = ls;
        v.loopEnd = le;
    }

    // Envelope
    const int attack = (int) (r.ampegAttack * sampleRate);
    v.sustain = juce::jlimit (0.0f, 1.0f, r.ampegSustain / 100.0f);
    v.holdLeft = (int) (r.ampegHold * sampleRate);
    const float decaySamples = r.ampegDecay * (float) sampleRate;
    v.decayCoeff = decaySamples > 1.0f ? std::exp (-6.9f / decaySamples) : 0.0f;
    if (attack > 0)
    {
        v.env = 0.0f;
        v.attackInc = 1.0f / (float) attack;
        v.stage = Voice::Stage::attack;
    }
    else
    {
        v.env = 1.0f;
        v.stage = v.holdLeft > 0 ? Voice::Stage::hold : Voice::Stage::decay;
    }

    // Filter
    if (r.filType != FilterType::none && r.cutoff > 0.0f)
    {
        float cutCents = 0.0f;
        for (const auto& m : r.cutoffCc)
            cutCents += curves.curve (m.curve).eval (ccValue (m.cc, key)) * m.depth;
        const double fc = juce::jlimit (10.0, sampleRate * 0.45, (double) r.cutoff * std::pow (2.0, cutCents / 1200.0));
        if (r.filType == FilterType::lpf1p || r.filType == FilterType::hpf1p)
        {
            v.filt = r.filType == FilterType::lpf1p ? Voice::Filt::lp1 : Voice::Filt::hp1;
            v.a1p = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * fc / sampleRate);
        }
        else
        {
            const double q = 0.70710678 * std::pow (10.0, (double) r.resonance / 20.0);
            const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / sampleRate;
            const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
            double nb0, nb1, nb2;
            if (r.filType == FilterType::hpf2p)
            {
                nb0 = (1 + cw) / 2;
                nb1 = -(1 + cw);
                nb2 = (1 + cw) / 2;
            }
            else if (r.filType == FilterType::bpf2p)
            {
                nb0 = alpha;
                nb1 = 0;
                nb2 = -alpha;
            }
            else
            {
                nb0 = (1 - cw) / 2;
                nb1 = 1 - cw;
                nb2 = (1 - cw) / 2;
            }
            const double a0 = 1 + alpha;
            v.filt = Voice::Filt::biquad;
            v.b0 = (float) (nb0 / a0);
            v.b1 = (float) (nb1 / a0);
            v.b2 = (float) (nb2 / a0);
            v.a1 = (float) (-2 * cw / a0);
            v.a2 = (float) ((1 - alpha) / a0);
        }
    }
}

void DrumEngine::computeGains (const Voice& v, float& left, float& right) const noexcept
{
    const auto& r = *v.region;
    const auto& k = *currentKit;
    float amp = r.amplitude / 100.0f * v.velGain;
    for (const auto& m : r.amplitudeCc)
        amp *= k.curve (m.curve).eval (ccValue (m.cc, v.key)) * m.depth / 100.0f;
    float vol = r.volume;
    for (const auto& m : r.volumeCc)
        vol += k.curve (m.curve).eval (ccValue (m.cc, v.key)) * m.depth;
    amp *= juce::Decibels::decibelsToGain (vol, -144.0f);
    if (r.phaseInvert)
        amp = -amp;

    float pan = r.pan;
    for (const auto& m : r.panCc)
        pan += k.curve (m.curve).eval (ccValue (m.cc, v.key)) * m.depth;
    pan = juce::jlimit (-100.0f, 100.0f, pan);

    if (v.stereo)
    {
        left = amp * juce::jmin (1.0f, (100.0f - pan) / 100.0f);
        right = amp * juce::jmin (1.0f, (100.0f + pan) / 100.0f);
    }
    else
    {
        const float theta = (pan + 100.0f) / 200.0f * juce::MathConstants<float>::halfPi;
        left = amp * std::cos (theta);
        right = amp * std::sin (theta);
    }
}

void DrumEngine::setReverb (float roomSize, float damping, float returnGain) noexcept
{
    revSize.store (juce::jlimit (0.0f, 1.0f, roomSize));
    revDamp.store (juce::jlimit (0.0f, 1.0f, damping));
    revReturn.store (juce::jmax (0.0f, returnGain));
}

void DrumEngine::setChannel (int ch, float gain, float pan, bool mute, bool solo, float reverbSend) noexcept
{
    if (! juce::isPositiveAndBelow (ch, kMixChannels))
        return;
    chSend[(size_t) ch].store (juce::jlimit (0.0f, 1.0f, reverbSend));
    chGain[(size_t) ch].store (gain);
    chPan[(size_t) ch].store (juce::jlimit (-1.0f, 1.0f, pan));
    chMute[(size_t) ch].store (mute);
    chSolo[(size_t) ch].store (solo);
}

float DrumEngine::takeChannelPeak (int ch) noexcept
{
    return juce::isPositiveAndBelow (ch, kMixChannels) ? chPeak[(size_t) ch].exchange (0.0f) : 0.0f;
}

float DrumEngine::takeMasterPeak (int side) noexcept
{
    return masterPeak[(size_t) (side & 1)].exchange (0.0f);
}

// Renders voices into the per-channel bus and mixes the channels into `out`.
void DrumEngine::renderSegment (juce::AudioBuffer<float>& out, int start, int num)
{
    // Reverb parameters (only touched when they change: setParameters recomputes filters)
    if (! juce::exactlyEqual (revSize.load(), revSizeCur) || ! juce::exactlyEqual (revDamp.load(), revDampCur))
    {
        revSizeCur = revSize.load();
        revDampCur = revDamp.load();
        juce::Reverb::Parameters rp;
        rp.roomSize = revSizeCur;
        rp.damping = revDampCur;
        rp.wetLevel = 1.0f;
        rp.dryLevel = 0.0f;
        rp.width = 1.0f;
        reverb.setParameters (rp);
    }
    const float revGain = revReturn.load();

    bool anySolo = false;
    for (int c = 0; c < kMixChannels; ++c)
        anySolo = anySolo || chSolo[(size_t) c].load();

    while (num > 0)
    {
        const int n = juce::jmin (num, kMixChunk);
        mixBus.clear (0, n);
        reverbBus.clear (0, n);
        bool anySend = false;
        renderVoices (n);
        float* rL = reverbBus.getWritePointer (0);
        float* rR = reverbBus.getWritePointer (1);

        float* oL = out.getWritePointer (0, start);
        float* oR = out.getNumChannels() > 1 ? out.getWritePointer (1, start) : nullptr;
        for (int c = 0; c < kMixChannels; ++c)
        {
            const bool audible = anySolo ? chSolo[(size_t) c].load() : ! chMute[(size_t) c].load();
            const float target = audible ? chGain[(size_t) c].load() : 0.0f;
            const float pan = chPan[(size_t) c].load();
            const float tL = target * juce::jmin (1.0f, 1.0f - pan), tR = target * juce::jmin (1.0f, 1.0f + pan);
            float gL = chCurL[(size_t) c], gR = chCurR[(size_t) c];
            const float dL = (tL - gL) / (float) n, dR = (tR - gR) / (float) n;
            const float* bL = mixBus.getReadPointer (2 * c);
            const float* bR = mixBus.getReadPointer (2 * c + 1);
            float peak = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                gL += dL;
                gR += dR;
                const float l = bL[i] * gL, r = bR[i] * gR;
                peak = juce::jmax (peak, std::abs (l), std::abs (r));
                if (oR != nullptr)
                {
                    oL[i] += l;
                    oR[i] += r;
                }
                else
                    oL[i] += 0.5f * (l + r);
            }
            chCurL[(size_t) c] = tL;
            chCurR[(size_t) c] = tR;

            // Post-fader reverb send
            const float sendT = chSend[(size_t) c].load();
            float sc = chSendCur[(size_t) c];
            if (sendT > 0.0f || sc > 0.0f)
            {
                anySend = true;
                const float dS = (sendT - sc) / (float) n;
                float gL2 = chCurL[(size_t) c] - dL * (float) n, gR2 = chCurR[(size_t) c] - dR * (float) n;
                for (int i = 0; i < n; ++i)
                {
                    sc += dS;
                    gL2 += dL;
                    gR2 += dR;
                    rL[i] += bL[i] * gL2 * sc;
                    rR[i] += bR[i] * gR2 * sc;
                }
            }
            chSendCur[(size_t) c] = sendT;
            if (peak > chPeak[(size_t) c].load (std::memory_order_relaxed))
                chPeak[(size_t) c].store (peak, std::memory_order_relaxed);
        }
        if (anySend || revTail > 0)
        {
            revTail = anySend ? (int) (sampleRate * 12.0) : revTail - n;
            reverb.processStereo (rL, rR, n);
            for (int i = 0; i < n; ++i)
            {
                const float l = rL[i] * revGain, r = rR[i] * revGain;
                if (oR != nullptr)
                {
                    oL[i] += l;
                    oR[i] += r;
                }
                else
                    oL[i] += 0.5f * (l + r);
            }
        }
        start += n;
        num -= n;
    }
}

void DrumEngine::renderVoices (int num)
{
    if (num <= 0)
        return;

    auto& store = *currentKit->store;
    const bool offline = nonRealtime.load();

    for (auto& vp : voices)
    {
        auto& v = *vp;
        if (! v.active)
            continue;

        float* outL = mixBus.getWritePointer (2 * v.mix);
        float* outR = mixBus.getWritePointer (2 * v.mix + 1);

        float tL, tR;
        computeGains (v, tL, tR);
        if (! v.gainsInit)
        {
            v.gainL = tL;
            v.gainR = tR;
            v.gainsInit = true;
        }
        const float dL = (tL - v.gainL) / (float) num;
        const float dR = (tR - v.gainR) / (float) num;

        const auto& sd = store.get (v.sampleIndex);
        SampleView view = store.view (v.sampleIndex, v.pinned);

        for (int i = 0; i < num && v.active; ++i)
        {
            v.gainL += dL;
            v.gainR += dR;

            if (v.starved)
            {
                const float f = (float) v.starveLeft / 32.0f;
                outL[i] += v.lastL * f;
                outR[i] += v.lastR * f;
                if (--v.starveLeft <= 0)
                    v.active = false;
                continue;
            }

            if (v.delayLeft > 0)
            {
                --v.delayLeft;
                continue;
            }

            const auto idx = (juce::int64) v.pos;
            const float frac = (float) (v.pos - (double) idx);
            const auto need = juce::jmin (idx + 3, v.endFrame);

            if (need > view.available)
            {
                view = store.view (v.sampleIndex, v.pinned);
                if (need > view.available && offline)
                {
                    const auto t0 = juce::Time::getMillisecondCounterHiRes();
                    while (need > view.available && juce::Time::getMillisecondCounterHiRes() - t0 < 10000.0)
                    {
                        if (! v.pinned)
                            v.pinned = store.pin (v.sampleIndex);
                        std::this_thread::sleep_for (std::chrono::microseconds (50));
                        view = store.view (v.sampleIndex, v.pinned);
                    }
                }
                if (need > view.available)
                {
                    underruns.fetch_add (1);
                    v.starved = true;
                    v.starveLeft = 32;
                    --i; // render this sample from the fade branch
                    continue;
                }
            }

            auto fr = [&] (int ch, juce::int64 j) noexcept -> float
            {
                if (j < 0 || j >= v.endFrame)
                    return 0.0f;
                return view.ch[ch][j];
            };

            float yL, yR;
            if (juce::exactlyEqual (frac, 0.0f))
            {
                yL = fr (0, idx);
                yR = v.stereo ? fr (1, idx) : yL;
            }
            else
            {
                yL = hermite (fr (0, idx - 1), fr (0, idx), fr (0, idx + 1), fr (0, idx + 2), frac);
                yR = v.stereo ? hermite (fr (1, idx - 1), fr (1, idx), fr (1, idx + 1), fr (1, idx + 2), frac) : yL;
            }

            float g = v.advanceEnvelope();
            const bool looping = v.loopAllowed && (! v.loopSustainOnly || v.noteHeld);
            if (! looping)
            {
                const double remaining = (double) v.endFrame - v.pos;
                if (remaining < (double) kEndFade)
                    g *= (float) juce::jmax (0.0, remaining / (double) kEndFade);
            }

            yL = v.filter (0, yL) * g;
            yR = v.stereo ? v.filter (1, yR) * g : yL;
            if (! v.stereo && v.filt != Voice::Filt::none)
                yR = yL;

            const float l = yL * v.gainL, r = yR * v.gainR;
            v.lastL = l;
            v.lastR = r;
            outL[i] += l;
            outR[i] += r;

            v.pos += v.step;
            if (looping && v.pos > (double) v.loopEnd)
                v.pos -= (double) (v.loopEnd - v.loopStart + 1);
            else if (v.pos >= (double) v.endFrame)
                v.active = false;
        }

        if (! v.active)
        {
            if (v.pinned)
                store.unpin (v.sampleIndex);
            v.pinned = false;
        }
        juce::ignoreUnused (sd);
    }
}

} // namespace dkd
