// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Generates a small synthetic drum kit (original, procedurally generated) used for
// automated engine tests. Exercises WAV + FLAC, mono + stereo, velocity layers,
// round robin, #define/#include, choke groups, CC gating and long samples (streaming).

#include "TestKit.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

namespace
{
constexpr double kRate = 44100.0; // deliberately different from the render rate (48 kHz)

bool writeAudio (const juce::File& f, const juce::AudioBuffer<float>& buf, bool flac)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    if (static_cast<juce::FileOutputStream*> (os.get())->failedToOpen())
        return false;

    std::unique_ptr<juce::AudioFormat> fmt;
    if (flac)
        fmt = std::make_unique<juce::FlacAudioFormat>();
    else
        fmt = std::make_unique<juce::WavAudioFormat>();

    const auto opts = juce::AudioFormatWriterOptions {}
                          .withSampleRate (kRate)
                          .withNumChannels (buf.getNumChannels())
                          .withBitsPerSample (24);
    auto writer = fmt->createWriterFor (os, opts);
    if (writer == nullptr)
        return false;
    return writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
}

juce::AudioBuffer<float> make (int channels, double seconds)
{
    juce::AudioBuffer<float> b (channels, (int) (seconds * kRate));
    b.clear();
    return b;
}

// Short raised-cosine fade-in at the start (2 samples) and fade-out at the end.
void finish (juce::AudioBuffer<float>& b, float peak)
{
    const int n = b.getNumSamples();
    const int fadeOut = juce::jmin (n / 4, (int) (0.01 * kRate));
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        auto* d = b.getWritePointer (c);
        for (int i = 0; i < fadeOut; ++i)
            d[n - 1 - i] *= (float) i / (float) fadeOut;
    }
    const float m = b.getMagnitude (0, n);
    if (m > 0)
        b.applyGain (peak / m);
}

juce::AudioBuffer<float> kick (float level, int variant)
{
    auto b = make (1, 0.6);
    auto* d = b.getWritePointer (0);
    double phase = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / kRate;
        const double f = 45.0 + 80.0 * std::exp (-t * 30.0) + variant * 0.7;
        phase += 2.0 * juce::MathConstants<double>::pi * f / kRate;
        d[i] = (float) (std::sin (phase) * std::exp (-t * 7.0));
    }
    finish (b, level);
    return b;
}

juce::AudioBuffer<float> snare (float level, int variant, juce::Random& rnd)
{
    auto b = make (1, 0.4);
    auto* d = b.getWritePointer (0);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / kRate;
        const double tone = std::sin (2.0 * juce::MathConstants<double>::pi * (185.0 + variant) * t) * std::exp (-t * 25.0);
        const double noise = (rnd.nextFloat() * 2.0 - 1.0) * std::exp (-t * 14.0);
        d[i] = (float) (0.6 * tone + 0.5 * noise);
    }
    finish (b, level);
    return b;
}

juce::AudioBuffer<float> tom (double freq, float level)
{
    auto b = make (1, 0.9);
    auto* d = b.getWritePointer (0);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / kRate;
        const double f = freq * (1.0 + 0.3 * std::exp (-t * 20.0));
        d[i] = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * f * t) * std::exp (-t * 4.5));
    }
    finish (b, level);
    return b;
}

// Pure tone "open hat" so that any choke click is easy to detect.
juce::AudioBuffer<float> toneHat (double seconds, double decay, float level)
{
    auto b = make (1, seconds);
    auto* d = b.getWritePointer (0);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / kRate;
        d[i] = (float) ((0.7 * std::sin (2.0 * juce::MathConstants<double>::pi * 1100.0 * t)
                         + 0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * 2970.0 * t))
                        * std::exp (-t * decay));
    }
    finish (b, level);
    return b;
}

juce::AudioBuffer<float> cymbal (double seconds, double base, float level, juce::Random& rnd)
{
    auto b = make (2, seconds);
    for (int c = 0; c < 2; ++c)
    {
        auto* d = b.getWritePointer (c);
        double lp = 0.0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / kRate;
            double s = 0.0;
            for (int k = 1; k <= 6; ++k)
                s += std::sin (2.0 * juce::MathConstants<double>::pi * base * (k * 1.37 + c * 0.01) * t) / k;
            lp = 0.7 * lp + 0.3 * (rnd.nextFloat() * 2.0 - 1.0);
            d[i] = (float) ((0.5 * s + 0.4 * lp) * std::exp (-t * 0.9));
        }
    }
    finish (b, level);
    return b;
}
} // namespace

bool makeTestKit (const juce::File& dir, juce::String& error)
{
    dir.createDirectory();
    const auto samples = dir.getChildFile ("samples");
    juce::Random rnd (1234);
    bool ok = true;

    const float layers[3] = { 0.25f, 0.55f, 0.95f };
    for (int l = 0; l < 3; ++l)
        for (int rr = 0; rr < 2; ++rr)
            ok &= writeAudio (samples.getChildFile ("kick/kick_v" + juce::String (l + 1) + "_rr" + juce::String (rr + 1) + ".flac"),
                              kick (layers[l], rr), true);
    for (int l = 0; l < 3; ++l)
        for (int rr = 0; rr < 3; ++rr)
            ok &= writeAudio (samples.getChildFile ("snare/snare_v" + juce::String (l + 1) + "_rr" + juce::String (rr + 1) + ".wav"),
                              snare (layers[l], rr, rnd), false);

    const double tomFreqs[6] = { 82.0, 98.0, 110.0, 131.0, 147.0, 165.0 };
    for (int t = 0; t < 6; ++t)
        ok &= writeAudio (samples.getChildFile ("toms/tom" + juce::String (t + 1) + ".wav"), tom (tomFreqs[t], 0.8f), false);

    ok &= writeAudio (samples.getChildFile ("hihat/closed.wav"), toneHat (0.15, 30.0, 0.5f), false);
    ok &= writeAudio (samples.getChildFile ("hihat/open.flac"), toneHat (2.5, 1.2, 0.6f), true);
    ok &= writeAudio (samples.getChildFile ("hihat/stick.wav"), snare (0.4f, 9, rnd), false);
    ok &= writeAudio (samples.getChildFile ("cymbals/crash1.flac"), cymbal (6.0, 410.0, 0.7f, rnd), true);
    ok &= writeAudio (samples.getChildFile ("cymbals/crash2.flac"), cymbal (6.0, 455.0, 0.7f, rnd), true);
    ok &= writeAudio (samples.getChildFile ("cymbals/ride.wav"), cymbal (5.0, 620.0, 0.5f, rnd), false);
    ok &= writeAudio (samples.getChildFile ("cymbals/room.flac"), cymbal (3.0, 300.0, 0.3f, rnd), true);

    if (! ok)
    {
        error = "Could not write test samples";
        return false;
    }

    const juce::String defs = R"(// Test kit definitions
#define $KICK 36
#define $SNARE 38  #define $STICK 37
#define $HH_CLOSED 42
#define $HH_OPEN 46
#define $HH_PEDAL 44
#define $CRASH 49
#define $RIDE 51
#define $ROOM_CC 100
#define $grp_hh_closed 10   #define $grp_hh_open 11
#define $grp_crash 20       #define $crash_choke 21
)";

    const juce::String cymbals = R"(// Cymbals (stereo, long: exercise disk streaming)
<group> key=$CRASH group=$grp_crash off_by=$crash_choke off_mode=time off_time=0.08 note_polyphony=4
<region> sample=cymbals/crash1.flac seq_length=2 seq_position=1
<region> sample=cymbals/crash2.flac seq_length=2 seq_position=2

// Crash choke by grabbing the cymbal (polyphonic aftertouch = 127)
<group> group=$crash_choke sample=*silence
<region> key=$CRASH on_locc130=127 on_hicc130=127

<group> key=57 note_polyphony=4
<region> sample=cymbals/crash2.flac pan=30

<group> key=$RIDE note_polyphony=4 off_mode=fast
<region> sample=cymbals/ride.wav amp_veltrack=60
)";

    const juce::String kit = R"(// Don - Key Drums synthetic test kit (generated)
#include "defs.sfz"

<control>
default_path=samples/
set_cc7=100
set_hdcc$ROOM_CC=0.5
label_cc$ROOM_CC=Room

<global>
loop_mode=one_shot
amplitude_oncc7=100
amplitude_curvecc7=4

<master>
// ---- close sounds -------------------------------------------------------
<group> key=$KICK note_polyphony=2 off_time=0.05 group=1
<region> lovel=1 hivel=42 amp_velcurve_42=1 sample=kick/kick_v1_rr1.flac seq_length=2 seq_position=1
<region> lovel=1 hivel=42 amp_velcurve_42=1 sample=kick/kick_v1_rr2.flac seq_length=2 seq_position=2
<region> lovel=43 hivel=84 amp_velcurve_84=1 sample=kick/kick_v2_rr1.flac seq_length=2 seq_position=1
<region> lovel=43 hivel=84 amp_velcurve_84=1 sample=kick/kick_v2_rr2.flac seq_length=2 seq_position=2
<region> lovel=85 hivel=127 amp_velcurve_127=1 sample=kick/kick_v3_rr1.flac seq_length=2 seq_position=1
<region> lovel=85 hivel=127 amp_velcurve_127=1 sample=kick/kick_v3_rr2.flac seq_length=2 seq_position=2

<group> key=$SNARE note_polyphony=3 off_time=0.04 group=2
<region> lovel=1 hivel=42 sample=snare/snare_v1_rr1.wav seq_length=3 seq_position=1
<region> lovel=1 hivel=42 sample=snare/snare_v1_rr2.wav seq_length=3 seq_position=2
<region> lovel=1 hivel=42 sample=snare/snare_v1_rr3.wav seq_length=3 seq_position=3
<region> lovel=43 hivel=84 sample=snare/snare_v2_rr1.wav seq_length=3 seq_position=1
<region> lovel=43 hivel=84 sample=snare/snare_v2_rr2.wav seq_length=3 seq_position=2
<region> lovel=43 hivel=84 sample=snare/snare_v2_rr3.wav seq_length=3 seq_position=3
<region> lovel=85 hivel=127 sample=snare/snare_v3_rr1.wav seq_length=3 seq_position=1
<region> lovel=85 hivel=127 sample=snare/snare_v3_rr2.wav seq_length=3 seq_position=2
<region> lovel=85 hivel=127 sample=snare/snare_v3_rr3.wav seq_length=3 seq_position=3

<group> key=$STICK
<region> sample=hihat/stick.wav tune=700

<group> note_polyphony=2 off_time=0.1
<region> key=41 sample=toms/tom1.wav
<region> key=43 sample=toms/tom2.wav
<region> key=45 sample=toms/tom3.wav
<region> key=47 sample=toms/tom4.wav
<region> key=48 sample=toms/tom5.wav
<region> key=50 sample=toms/tom6.wav

// ---- hi-hat with choke ----------------------------------------------------
<group> group=$grp_hh_closed
<region> key=$HH_CLOSED sample=hihat/closed.wav
<region> key=$HH_PEDAL sample=*silence

<group> group=$grp_hh_open off_by=$grp_hh_closed off_time=0.12 note_polyphony=2
<region> key=$HH_OPEN sample=hihat/open.flac

#include "cymbals.sfz"

// ---- room mic: gated + mixed by an extended CC (like a mixer fader) ----------
<master> locc$ROOM_CC=1 amplitude_oncc$ROOM_CC=200 pan=-20
<group> lokey=36 hikey=38 pitch_keytrack=0
<region> sample=cymbals/room.flac fil_type=lpf_2p cutoff=3000 amp_veltrack=100
)";

    ok &= dir.getChildFile ("defs.sfz").replaceWithText (defs);
    ok &= dir.getChildFile ("cymbals.sfz").replaceWithText (cymbals);
    ok &= dir.getChildFile ("test-kit.sfz").replaceWithText (kit);
    ok &= dir.getChildFile ("donkey-kit.json").replaceWithText (R"J({ "name": "Test Kit (synthetic)", "sfz": "test-kit.sfz" })J");
    if (! ok)
        error = "Could not write SFZ files";
    return ok;
}
