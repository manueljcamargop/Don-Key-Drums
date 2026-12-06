// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "KitView.h"
#include "Theme.h"

// One mixer channel: name, LED meter, volume knob with dB readout, pan, reverb send, mute / solo.
class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (DonKeyDrumsProcessor&, int index);

    void setChannelName (const juce::String&);
    void pushPeak (float linear) { meter.push (linear); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    juce::String channelName;
    dkui::LedMeter meter;
    juce::Slider volume, pan, reverb;
    juce::TextButton mute { "M" }, solo { "S" };
    std::unique_ptr<SliderAttachment> volumeAttachment, panAttachment, reverbAttachment;
    std::unique_ptr<ButtonAttachment> muteAttachment, soloAttachment;
};

// Groove browser: genres, parts (click = play / queue, drag = MIDI file to the DAW), transport.
class GroovePanel : public juce::Component, private juce::Timer
{
public:
    explicit GroovePanel (DonKeyDrumsProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct PartTile : juce::Component
    {
        PartTile (GroovePanel& o, int i) : owner (o), index (i) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        GroovePanel& owner;
        int index;
        bool dragging = false;
    };

    DonKeyDrumsProcessor& processor;
    int genre = 0;
    int blink = 0;
    std::vector<std::unique_ptr<juce::TextButton>> genreButtons;
    std::vector<std::unique_ptr<PartTile>> tiles;
    juce::TextButton playButton { "PLAY" }, stopButton { "STOP" };

    void timerCallback() override;
    void selectGenre (int);
    juce::File exportPart (int part) const;
};

// "About and licences" overlay (same layout as the other Don-Key plug-ins).
class AboutPanel : public juce::Component
{
public:
    AboutPanel();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr const char* sourceUrl = "https://github.com/manueljcamargop/Don-Key-Drums";
    static constexpr const char* licenseUrl = "https://www.gnu.org/licenses/agpl-3.0.html";

private:
    juce::Rectangle<int> cardBounds() const;
    juce::TextButton sourceButton, licenseButton, closeButton;
    juce::TextEditor body;
};

// The whole plug-in UI, laid out in a fixed 1200 x 800 design space; the editor scales it.
class MainPanel : public juce::Component, private juce::Timer
{
public:
    explicit MainPanel (DonKeyDrumsProcessor&);
    ~MainPanel() override;

    static constexpr int designW = 1200, designH = 800;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    DonKeyDrumsProcessor& processor;
    juce::ComboBox kitBox;
    juce::ShapeButton prevKit { "Previous kit", dkui::colours::textDim, dkui::colours::text, dkui::colours::accent };
    juce::ShapeButton nextKit { "Next kit", dkui::colours::textDim, dkui::colours::text, dkui::colours::accent };
    juce::ShapeButton menuButton { "Menu", dkui::colours::textDim, dkui::colours::text, dkui::colours::accent };
    juce::ShapeButton aboutButton { "About", dkui::colours::textDim, dkui::colours::text, dkui::colours::accent };
    juce::Slider master, reverbLevel, reverbSize;
    std::unique_ptr<SliderAttachment> masterAttachment, reverbLevelAttachment, reverbSizeAttachment;
    dkui::LedMeter masterL, masterR;
    KitView kitView;
    juce::TextButton mixerTab { "MIXER" }, groovesTab { "GROOVES" };
    juce::Component mixerPage;
    GroovePanel groovePanel;
    AboutPanel about;
    std::vector<std::unique_ptr<ChannelStrip>> strips;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<dkd::KitEntry> kits;
    juce::StringArray channelNames;
    juce::Image logo;

    juce::uint32 lastMidiCount = 0;
    int midiLight = 0;
    double cpuShown = 0.0;

    static constexpr int cheek = 14, x0 = 24, innerW = 1152;
    static constexpr int topH = 72, stageY = 78, tabsY = 540, pageY = 570, pageH = 196, statusY = 772;

    void timerCallback() override;
    void refreshKits();
    void stepKit (int delta);
    void showMenu();
    void showPage (bool grooves);
    void paintStatus (juce::Graphics&, juce::Rectangle<int>);
};
