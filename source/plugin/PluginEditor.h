// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../ui/MainPanel.h"
#include "PluginProcessor.h"

// Hosts the MainPanel (fixed design space) and scales it to any size / HiDPI factor.
class DonKeyDrumsEditor : public juce::AudioProcessorEditor
{
public:
    explicit DonKeyDrumsEditor (DonKeyDrumsProcessor&);
    ~DonKeyDrumsEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

private:
    dkui::Look look;
    juce::TooltipWindow tooltips { this, 600 };
    MainPanel panel;
};
