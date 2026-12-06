// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

// Original Don - Key look: charcoal console, amber accents, vector-drawn knobs.
namespace dkui
{
namespace colours
{
const juce::Colour bg { 0xff121317 }, panel { 0xff1b1d23 }, panelHi { 0xff262931 }, edge { 0xff07080a };
const juce::Colour accent { 0xffe8b04a }, accentDim { 0xff7a5c26 };
const juce::Colour text { 0xffe9e4d8 }, textDim { 0xff8e8a82 };
const juce::Colour mute { 0xffe8603c }, solo { 0xffe8cf4a }, error { 0xffff6b5b };
const juce::Colour ledGreen { 0xff4cc46a }, ledYellow { 0xffe8c44a }, ledRed { 0xffe8503c };
} // namespace colours

class Look : public juce::LookAndFeel_V4
{
public:
    Look();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

// Vertical LED peak meter (segments, peak hold). Feed it linear peaks from a timer.
class LedMeter : public juce::Component
{
public:
    void push (float linearPeak)
    {
        const float db = juce::Decibels::gainToDecibels (linearPeak, -60.0f);
        const float newLevel = juce::jmax (db, level - 1.8f);
        if (db >= hold)
        {
            hold = db;
            holdFrames = 40;
        }
        else if (--holdFrames < 0)
            hold = juce::jmax (newLevel, hold - 1.2f);
        if (std::abs (newLevel - level) > 0.05f || holdFrames == 0 || holdFrames == 39)
            repaint();
        level = newLevel;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::edge);
        g.fillRoundedRectangle (r, 2.5f);
        r = r.reduced (2.0f);
        const int n = juce::jmax (4, (int) (r.getHeight() / 7.0f));
        const float segH = r.getHeight() / (float) n;
        const int holdSeg = juce::roundToInt (juce::jmap (hold, kMinDb, kMaxDb, 0.0f, (float) n) - 0.5f);
        for (int i = 0; i < n; ++i)
        {
            const float segDb = juce::jmap ((float) i + 0.5f, 0.0f, (float) n, kMinDb, kMaxDb);
            const auto c = segDb < -12.0f ? colours::ledGreen : segDb < -3.0f ? colours::ledYellow : colours::ledRed;
            const bool lit = level >= segDb || (i == holdSeg && hold > kMinDb + 1.0f);
            g.setColour (lit ? c : c.withAlpha (0.14f).interpolatedWith (juce::Colour (0xff3a2a20), 0.4f));
            g.fillRect (r.getX(), r.getBottom() - (float) (i + 1) * segH + 1.0f, r.getWidth(), segH - 1.6f);
        }
    }

private:
    static constexpr float kMinDb = -48.0f, kMaxDb = 6.0f;
    float level = -100.0f, hold = -100.0f;
    int holdFrames = 0;
};

inline juce::String dbText (double db)
{
    if (db <= -59.95)
        return "-inf dB";
    return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB";
}
} // namespace dkui
