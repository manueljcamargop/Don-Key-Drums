// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "Theme.h"

namespace dkui
{
using namespace colours;

Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::ComboBox::backgroundColourId, panel);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, edge);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDim);
    setColour (juce::PopupMenu::highlightedTextColourId, text);
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::textColourOffId, textDim);
    setColour (juce::TextButton::textColourOnId, bg);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, text);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                             float a0, float a1, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float R = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    const auto c = bounds.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const bool bipolar = (bool) s.getProperties()["bipolar"];
    const float arcW = juce::jmax (2.5f, R * 0.09f);

    // Scale ticks around the knob (no value arc, like a hardware console)
    juce::ignoreUnused (bipolar, arcW);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    const int ticks = R > 22.0f ? 11 : 7;
    for (int t = 0; t < ticks; ++t)
    {
        const float a = a0 + (a1 - a0) * (float) t / (float) (ticks - 1);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (R * 0.84f, a), c.getPointOnCircumference (R, a)), R > 22.0f ? 1.3f : 1.0f);
    }

    // Body: machined cap with knurled edge
    const float kr = R * 0.70f;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - kr, c.y - kr + kr * 0.10f, kr * 2.0f, kr * 2.0f);
    juce::ColourGradient body (juce::Colour (0xff50545e), c.x - kr * 0.5f, c.y - kr * 0.7f,
                               juce::Colour (0xff17191e), c.x + kr * 0.6f, c.y + kr, true);
    g.setGradientFill (body);
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    for (int i = 0; i < 28; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 28.0f;
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (kr * 0.86f, a), c.getPointOnCircumference (kr * 0.98f, a)), 0.8f);
    }
    const float tr = kr * 0.70f;
    juce::ColourGradient top (juce::Colour (0xff3d414a), c.x, c.y - tr, juce::Colour (0xff22252b), c.x, c.y + tr, false);
    g.setGradientFill (top);
    g.fillEllipse (c.x - tr, c.y - tr, tr * 2.0f, tr * 2.0f);
    g.setColour (edge.withAlpha (0.9f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

    // Pointer
    g.setColour (text);
    g.drawLine (juce::Line<float> (c.getPointOnCircumference (tr * 0.25f, ang), c.getPointOnCircumference (kr * 0.92f, ang)),
                juce::jmax (1.6f, R * 0.07f));
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto onC = b.findColour (juce::TextButton::buttonOnColourId);
    auto c = juce::Colour (0xff2b2f37);
    if (over)
        c = c.brighter (0.10f);
    if (down)
        c = c.darker (0.15f);
    g.setColour (edge);
    g.fillRoundedRectangle (r.translated (0.0f, 1.0f), 4.0f);
    juce::ColourGradient grad (c.brighter (0.12f), r.getX(), r.getY(), c.darker (0.25f), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 4.0f);
    if (on)
    {
        g.setColour (onC.withAlpha (0.10f));
        g.fillRoundedRectangle (r, 4.0f);
    }
    g.setColour (on ? onC.withAlpha (0.55f) : juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    const auto onC = b.findColour (juce::TextButton::buttonOnColourId);
    const auto font = juce::FontOptions (juce::jmin (14.0f, (float) b.getHeight() * 0.55f), juce::Font::bold);
    g.setFont (font);
    if (on) // glow
    {
        g.setColour (onC.withAlpha (0.35f));
        for (auto d : { -1, 1 })
            g.drawText (b.getButtonText(), b.getLocalBounds().translated (d, 0), juce::Justification::centred);
    }
    g.setColour (on ? onC : text.withAlpha (b.isEnabled() ? 0.85f : 0.4f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
    g.setColour (edge);
    g.fillRoundedRectangle (r, 6.0f);
    juce::ColourGradient grad (panelHi, 0, 0, panel, 0, (float) h, false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r.reduced (1.0f), 5.0f);
    g.setColour (box.hasKeyboardFocus (true) ? accent.withAlpha (0.6f) : juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 1.0f);

    juce::Path arrow;
    const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 5.0f, ay - 2.5f, ax + 5.0f, ay - 2.5f, ax, ay + 3.5f);
    g.setColour (accent);
    g.fillPath (arrow);
}

juce::Font Look::getComboBoxFont (juce::ComboBox& box)
{
    return juce::FontOptions (juce::jmin (17.0f, (float) box.getHeight() * 0.5f), juce::Font::bold);
}

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (28, 1, box.getWidth() - 56, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centred);
}

juce::Label* Look::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (juce::FontOptions (12.0f));
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::textColourId, text.withAlpha (0.85f));
    return l;
}
} // namespace dkui
