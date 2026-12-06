// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../plugin/PluginProcessor.h"

// The drawn drum kit, seen from a high three-quarter view on a wooden floor. Original vector artwork; each
// piece is clickable (velocity from the distance to the centre) and lights up with the
// velocity of every hit, from the mouse or from MIDI. The static artwork is cached in a
// buffered child, only the glow is redrawn per frame.
class KitView : public juce::Component, private juce::Timer
{
public:
    explicit KitView (DonKeyDrumsProcessor&);
    ~KitView() override;

    void resized() override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr float designW = 1152.0f, designH = 456.0f;

private:
    enum class Kind { kick, snare, rackTom, floorTom, hihat, cymbal, ride, china, splash };

    struct Piece
    {
        juce::String name;
        Kind kind;
        juce::Point<float> centre;
        float radius;
        int note = -1, altNote = -1, alt2Note = -1;
        juce::String altName, alt2Name;
        float brightness = 0.0f;
        float tilt = 0.0f;
        juce::AffineTransform local; // circle space -> design space (heads / cymbals)
        juce::Path hitShape;         // design space
    };

    struct Backdrop : juce::Component
    {
        explicit Backdrop (KitView& o) : owner (o) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        KitView& owner;
    };

    DonKeyDrumsProcessor& processor;
    Backdrop backdrop { *this };
    std::vector<Piece> pieces;
    std::array<juce::uint32, 128> lastHits {};
    juce::String layoutKitName;
    std::array<bool, 128> layoutKeys {};
    int hovered = -1;
    int heldNote = -1;

    void timerCallback() override;
    void rebuildLayout (const std::array<bool, 128>& mapped);
    juce::AffineTransform toScreen() const;
    juce::Point<float> toDesign (juce::Point<float> screen) const;
    int pieceAt (juce::Point<float> design) const;
    int velocityAt (const Piece&, juce::Point<float> design) const;
    void flashNote (int note, float velocity01);

    void paintBackdrop (juce::Graphics&) const;
    void drawFloor (juce::Graphics&) const;
    void drawThrone (juce::Graphics&) const;
    void drawMics (juce::Graphics&) const;
    void drawStand (juce::Graphics&, const Piece&) const;
    void drawShadow (juce::Graphics&, juce::Rectangle<float>, bool round) const;
    juce::Path stageShape() const;
    void drawKick (juce::Graphics&, const Piece&) const;
    void drawDrum (juce::Graphics&, const Piece&) const;
    void drawCymbal (juce::Graphics&, const Piece&) const;
    void drawGlow (juce::Graphics&, const Piece&) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KitView)
};
