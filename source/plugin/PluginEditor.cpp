// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "PluginEditor.h"

DonKeyDrumsEditor::DonKeyDrumsEditor (DonKeyDrumsProcessor& p)
    : AudioProcessorEditor (p), panel (p)
{
    setLookAndFeel (&look);
    setOpaque (true);
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, MainPanel::designW, MainPanel::designH);

    const double ratio = (double) MainPanel::designW / MainPanel::designH;
    setResizable (true, true);
    setResizeLimits (840, juce::roundToInt (840 / ratio), 2600, juce::roundToInt (2600 / ratio));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (ratio);
    setSize (1100, juce::roundToInt (1100 / ratio));
}

DonKeyDrumsEditor::~DonKeyDrumsEditor()
{
    setLookAndFeel (nullptr);
}

void DonKeyDrumsEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) MainPanel::designW,
                                                      (float) getHeight() / (float) MainPanel::designH));
}
