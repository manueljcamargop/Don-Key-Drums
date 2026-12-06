// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "KitView.h"

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wswitch-enum", "-Wmissing-field-initializers")

namespace
{
namespace col
{
const juce::Colour woodA { 0xff4a2b18 }, woodB { 0xff2c190d }, seam { 0xff120a05 };
const juce::Colour bezel { 0xff1d2026 }, bezelHi { 0xff3a3f48 };
const juce::Colour shellLight { 0xff8e1f2b }, shellDark { 0xff2a050b }, hoopWood { 0xffb7793b };
const juce::Colour head { 0xffe9e6de }, headShade { 0xffb9b3a6 };
const juce::Colour chrome { 0xffe6eaef }, chromeDark { 0xff4c525b };
const juce::Colour brassHi { 0xfff3dc9c }, brass { 0xffc9a052 }, brassDark { 0xff6a4714 };
const juce::Colour darkHi { 0xffb89058 }, dark { 0xff6e5230 }, darkLow { 0xff2e2010 };
const juce::Colour cyan { 0xff6fd8ec };
const juce::Colour label { 0xffeae3d2 };
} // namespace col

constexpr float pi = juce::MathConstants<float>::pi;
constexpr float twoPi = juce::MathConstants<float>::twoPi;
constexpr float kHead = 0.80f; // drum head ellipse ry / rx
constexpr float kCym = 0.70f;  // cymbal ellipse ry / rx

juce::Rectangle<float> circle (juce::Point<float> c, float r) { return { c.x - r, c.y - r, 2.0f * r, 2.0f * r }; }
juce::Rectangle<float> oval (juce::Point<float> c, float rx, float ry) { return { c.x - rx, c.y - ry, 2.0f * rx, 2.0f * ry }; }

constexpr float kickW = 210.0f, kickTop = 46.0f, kickBottom = 196.0f;

float depthOf (int kindIndex, float r)
{
    switch (kindIndex)
    {
        case 1: return r * 0.42f; // snare
        case 2: return r * 0.66f; // rack
        case 3: return r * 1.00f; // floor
        default: return 0.0f;
    }
}
} // namespace

KitView::KitView (DonKeyDrumsProcessor& p) : processor (p)
{
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    backdrop.setOpaque (true);
    addAndMakeVisible (backdrop);
    for (int k = 0; k < 128; ++k)
        lastHits[(size_t) k] = processor.getEngine().getKeyHits (k);
    startTimerHz (60);
}

KitView::~KitView() = default;

void KitView::resized()
{
    backdrop.setBounds (getLocalBounds());
}

//==============================================================================
void KitView::rebuildLayout (const std::array<bool, 128>& mapped)
{
    pieces.clear();
    auto has = [&] (int n) { return n >= 0 && n < 128 && mapped[(size_t) n]; };
    auto firstOf = [&] (std::initializer_list<int> ns) { for (int n : ns) if (has (n)) return n; return -1; };

    auto add = [&] (Piece pc)
    {
        if (pc.note < 0)
            return;
        if (! has (pc.altNote)) { pc.altNote = -1; pc.altName = {}; }
        if (! has (pc.alt2Note)) { pc.alt2Note = -1; pc.alt2Name = {}; }
        pieces.push_back (std::move (pc));
    };

    // Draw order = vector order: back to front.
    add ({ "Kick", Kind::kick, { 576, 120 }, kickW * 0.5f, firstOf ({ 36, 35 }), has (36) ? 35 : -1, -1, "Kick 2" });

    std::vector<int> racks;
    for (int n : { 50, 48, 47, 45 })
        if (has (n))
            racks.push_back (n);
    struct Spot { float x, y, r; };
    static const std::vector<std::vector<Spot>> rackPos {
        {}, { { 576, 200, 62 } }, { { 482, 204, 56 }, { 670, 200, 60 } },
        { { 456, 220, 50 }, { 576, 196, 54 }, { 696, 216, 57 } },
        { { 440, 230, 44 }, { 525, 200, 47 }, { 618, 198, 50 }, { 708, 224, 53 } } };
    const auto& pos = rackPos[juce::jmin ((size_t) 4, racks.size())];
    for (size_t i = 0; i < pos.size(); ++i)
        add ({ "Tom " + juce::String ((int) i + 1), Kind::rackTom, { pos[i].x, pos[i].y }, pos[i].r, racks[i] });

    std::vector<int> floors;
    for (int n : { 43, 41 })
        if (has (n))
            floors.push_back (n);
    if (floors.size() == 1)
        add ({ "Floor tom", Kind::floorTom, { 806, 330 }, 80, floors[0] });
    else if (floors.size() == 2)
    {
        add ({ "Floor tom 1", Kind::floorTom, { 776, 318 }, 68, floors[0] });
        add ({ "Floor tom 2", Kind::floorTom, { 886, 356 }, 72, floors[1] });
    }

    add ({ "Snare", Kind::snare, { 552, 338 }, 74, firstOf ({ 38, 40 }), 37, has (38) ? 40 : -1, "Side stick", "High snare" });

    // Cymbals (back first)
    add ({ "Crash", Kind::cymbal, { 340, 104 }, 88, firstOf ({ 49 }) });
    add ({ "Crash 2", Kind::cymbal, { 836, 96 }, 90, firstOf ({ 57 }) });
    add ({ "China", Kind::china, { 1052, 108 }, 70, firstOf ({ 52 }) });
    const bool hasRide2 = has (59);
    if (hasRide2)
        add ({ "Ride 2", Kind::ride, { 168, 222 }, 92, 59, 55, -1, "Splash" });
    else
        add ({ "Splash", Kind::splash, { 190, 210 }, 62, firstOf ({ 55 }) });
    add ({ "Ride", Kind::ride, { 1046, 292 }, 88, firstOf ({ 51 }), 53, -1, "Bell" });
    add ({ "Hi-hat", Kind::hihat, { 330, 322 }, 74, firstOf ({ 42, 46 }), 46, 44, "Open", "Pedal" });

    for (auto& pc : pieces)
    {
        juce::Path s;
        const auto c = pc.centre;
        const float r = pc.radius;
        switch (pc.kind)
        {
            case Kind::kick:
                s.addRoundedRectangle (c.x - kickW * 0.5f - 2.0f, kickTop - 28.0f, kickW + 4.0f, kickBottom - kickTop + 50.0f, 10.0f);
                pc.local = {};
                break;
            case Kind::snare:
            case Kind::rackTom:
            case Kind::floorTom:
            {
                const float ry = r * kHead;
                const float d = depthOf (pc.kind == Kind::snare ? 1 : pc.kind == Kind::rackTom ? 2 : 3, r);
                s.addCentredArc (c.x, c.y, r + 3.0f, ry + 3.0f, 0.0f, -pi * 0.5f, pi * 0.5f, true);
                s.lineTo (c.x + r + 3.0f, c.y + d);
                s.addCentredArc (c.x, c.y + d, r + 3.0f, ry + 3.0f, 0.0f, pi * 0.5f, pi * 1.5f, false);
                s.closeSubPath();
                pc.local = juce::AffineTransform::scale (1.0f, kHead, c.x, c.y);
                break;
            }
            default:
            {
                pc.tilt = (c.x < 576.0f ? -0.10f : 0.10f);
                pc.local = juce::AffineTransform::scale (1.0f, kCym, c.x, c.y).rotated (pc.tilt, c.x, c.y);
                s.addEllipse (circle (c, r + 2.0f));
                s.applyTransform (pc.local);
                break;
            }
        }
        pc.hitShape = s;
    }
    backdrop.repaint();
}

//==============================================================================
juce::AffineTransform KitView::toScreen() const
{
    return juce::AffineTransform::scale ((float) getWidth() / designW, (float) getHeight() / designH);
}

juce::Point<float> KitView::toDesign (juce::Point<float> screen) const
{
    return screen.transformedBy (toScreen().inverted());
}

int KitView::pieceAt (juce::Point<float> d) const
{
    for (int i = (int) pieces.size() - 1; i >= 0; --i)
        if (pieces[(size_t) i].hitShape.contains (d))
            return i;
    return -1;
}

int KitView::velocityAt (const Piece& pc, juce::Point<float> d) const
{
    float dist;
    if (pc.kind == Kind::kick)
        dist = 0.3f + 0.7f * std::abs (d.y - (kickTop + kickBottom) * 0.5f) / ((kickBottom - kickTop) * 0.5f);
    else
        dist = d.transformedBy (pc.local.inverted()).getDistanceFrom (pc.centre) / pc.radius; // shell -> > 1 = rim
    dist = juce::jlimit (0.0f, 1.0f, dist);
    return juce::jlimit (1, 127, juce::roundToInt (127.0f - 92.0f * std::pow (dist, 1.4f)));
}

//==============================================================================
void KitView::mouseDown (const juce::MouseEvent& e)
{
    const auto d = toDesign (e.position);
    const int i = pieceAt (d);
    if (i < 0)
        return;
    const auto& pc = pieces[(size_t) i];
    int note = pc.note;
    if ((e.mods.isShiftDown() || e.mods.isPopupMenu()) && pc.altNote >= 0)
        note = pc.altNote;
    if (e.mods.isAltDown() && pc.alt2Note >= 0)
        note = pc.alt2Note;
    heldNote = note;
    processor.getKeyboardState().noteOn (10, note, (float) velocityAt (pc, d) / 127.0f);
}

void KitView::mouseUp (const juce::MouseEvent&)
{
    if (heldNote >= 0)
        processor.getKeyboardState().noteOff (10, heldNote, 0.0f);
    heldNote = -1;
}

void KitView::mouseMove (const juce::MouseEvent& e)
{
    const int i = pieceAt (toDesign (e.position));
    if (i != hovered)
    {
        hovered = i;
        setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void KitView::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void KitView::flashNote (int note, float v)
{
    for (auto& pc : pieces)
        if (pc.note == note || pc.altNote == note || pc.alt2Note == note)
            pc.brightness = juce::jmax (pc.brightness, 0.25f + 0.75f * v);
}

void KitView::timerCallback()
{
    const auto st = processor.getStatus();
    if (st.kitName != layoutKitName || st.mappedKeys != layoutKeys)
    {
        layoutKitName = st.kitName;
        layoutKeys = st.mappedKeys;
        rebuildLayout (layoutKeys);
        hovered = -1;
        repaint();
    }

    auto& engine = processor.getEngine();
    bool dirty = false;
    for (int k = 0; k < 128; ++k)
    {
        const auto h = engine.getKeyHits (k);
        if (h != lastHits[(size_t) k])
        {
            lastHits[(size_t) k] = h;
            flashNote (k, engine.getKeyActivity (k));
            dirty = true;
        }
    }
    for (auto& pc : pieces)
    {
        if (pc.brightness > 0.002f)
        {
            pc.brightness *= 0.88f;
            dirty = true;
        }
        else
            pc.brightness = 0.0f;
    }
    if (dirty)
        repaint();
}

//==============================================================================
juce::Path KitView::stageShape() const
{
    juce::Path p;
    p.addRoundedRectangle (4.0f, 4.0f, designW - 8.0f, designH - 8.0f, 150.0f);
    return p;
}

void KitView::paintOverChildren (juce::Graphics& g)
{
    {
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (toScreen());
        g.reduceClipRegion (stageShape());
        for (const auto& pc : pieces)
            drawGlow (g, pc);
        if (juce::isPositiveAndBelow (hovered, (int) pieces.size()))
        {
            g.setColour (col::cyan.withAlpha (0.95f));
            g.strokePath (pieces[(size_t) hovered].hitShape, juce::PathStrokeType (2.2f));
        }
        if (pieces.empty())
        {
            g.setColour (col::label.withAlpha (0.8f));
            g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
            g.drawText ("No kit loaded", juce::Rectangle<float> (0, 0, designW, designH), juce::Justification::centred);
        }
    }

    if (juce::isPositiveAndBelow (hovered, (int) pieces.size()))
    {
        const auto& pc = pieces[(size_t) hovered];
        juce::String t = pc.name + "  -  note " + juce::String (pc.note);
        if (pc.altNote >= 0)
            t << "   |   Shift: " << pc.altName << " (" << pc.altNote << ")";
        if (pc.alt2Note >= 0)
            t << "   |   Alt: " << pc.alt2Name << " (" << pc.alt2Note << ")";
        const juce::Font f (juce::FontOptions (13.0f));
        const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 22.0f;
        const juce::Rectangle<float> pill (((float) getWidth() - tw) * 0.5f, (float) getHeight() - 40.0f, tw, 24.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (pill, 12.0f);
        g.setColour (col::label);
        g.setFont (f);
        g.drawText (t, pill, juce::Justification::centred);
    }
}

void KitView::paintBackdrop (juce::Graphics& g) const
{
    juce::Graphics::ScopedSaveState s (g);
    g.addTransform (toScreen());

    // Bezel around the stage
    g.setColour (col::bezel);
    g.fillRect (0.0f, 0.0f, designW, designH);
    for (auto p : { juce::Point<float> (14, 14), { designW - 14, 14 }, { 14, designH - 14 }, { designW - 14, designH - 14 } })
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (circle (p, 5.0f));
        g.setColour (col::bezelHi);
        g.fillEllipse (circle (p, 3.5f));
        g.setColour (col::bezel);
        g.drawLine (p.x - 2.5f, p.y + 2.5f, p.x + 2.5f, p.y - 2.5f, 1.0f);
    }

    const auto shape = stageShape();
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (shape);
        drawFloor (g);
        drawThrone (g);

        for (const auto& pc : pieces)
            drawStand (g, pc);

        for (const auto& pc : pieces)
        {
            switch (pc.kind)
            {
                case Kind::kick: drawKick (g, pc); break;
                case Kind::snare:
                case Kind::rackTom:
                case Kind::floorTom: drawDrum (g, pc); break;
                default: drawCymbal (g, pc); break;
            }
            g.setColour (col::cyan.withAlpha (0.28f));
            g.strokePath (pc.hitShape, juce::PathStrokeType (1.3f));
        }
        drawMics (g);

        // Vignette
        juce::ColourGradient vig (juce::Colours::transparentBlack, designW * 0.5f, designH * 0.48f,
                                  juce::Colours::black.withAlpha (0.62f), 0.0f, designH * 0.5f, true);
        g.setGradientFill (vig);
        g.fillRect (0.0f, 0.0f, designW, designH);
    }

    // Rim
    juce::ColourGradient rim (col::bezelHi, 0, 0, juce::Colours::black, 0, designH, false);
    g.setGradientFill (rim);
    g.strokePath (shape, juce::PathStrokeType (3.0f));
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.strokePath (shape, juce::PathStrokeType (8.0f), juce::AffineTransform::scale (0.996f, 0.99f, designW * 0.5f, designH * 0.5f));
}

void KitView::drawFloor (juce::Graphics& g) const
{
    g.fillAll (col::woodB.darker (0.5f));
    juce::Random rng (20261203);
    const float plankL = 130.0f, plankW = 28.0f;
    const float colW = plankL * 0.7071f, step = plankW / 0.7071f;
    int column = 0;
    for (float x = -colW; x < designW + colW; x += colW, ++column)
    {
        const float dir = (column % 2 == 0) ? 1.0f : -1.0f;
        for (float y = -colW - step * (float) (column % 3); y < designH + colW; y += step)
        {
            juce::Path p;
            p.startNewSubPath (x, y);
            p.lineTo (x + colW, y + dir * colW);
            p.lineTo (x + colW, y + dir * colW + step);
            p.lineTo (x, y + step);
            p.closeSubPath();
            const auto base = col::woodA.interpolatedWith (col::woodB, rng.nextFloat())
                                  .withMultipliedBrightness (0.85f + 0.3f * rng.nextFloat());
            juce::ColourGradient grain (base.brighter (0.08f), x, y, base.darker (0.12f), x + colW, y + dir * colW, false);
            g.setGradientFill (grain);
            g.fillPath (p);
            g.setColour (juce::Colours::black.withAlpha (0.08f));
            for (int k = 1; k < 5; ++k)
            {
                const float o = step * (float) k / 5.0f + rng.nextFloat() * 2.0f;
                g.drawLine (x + 2.0f, y + o + dir * 2.0f, x + colW - 2.0f, y + dir * (colW - 2.0f) + o, 0.6f);
            }
            g.setColour (col::seam.withAlpha (0.85f));
            g.strokePath (p, juce::PathStrokeType (1.0f));
        }
    }
    // soft key light in the middle
    juce::ColourGradient light (juce::Colours::white.withAlpha (0.07f), designW * 0.5f, designH * 0.4f,
                                juce::Colours::transparentWhite, designW * 0.5f + 420.0f, designH * 0.4f, true);
    g.setGradientFill (light);
    g.fillRect (0.0f, 0.0f, designW, designH);
}

void KitView::drawShadow (juce::Graphics& g, juce::Rectangle<float> r, bool round) const
{
    for (int i = 0; i < 6; ++i)
    {
        const float grow = 10.0f - (float) i * 1.6f;
        const auto rr = r.expanded (grow).translated (6.0f, 10.0f);
        g.setColour (juce::Colours::black.withAlpha (0.08f));
        if (round)
            g.fillEllipse (rr);
        else
            g.fillRoundedRectangle (rr, 10.0f + grow);
    }
}

void KitView::drawThrone (juce::Graphics& g) const
{
    const juce::Point<float> c (576.0f, 472.0f);
    drawShadow (g, oval (c, 84.0f, 50.0f), true);
    juce::ColourGradient seat (juce::Colour (0xff3a3d44), c.x - 30.0f, c.y - 40.0f, juce::Colour (0xff0d0e11), c.x + 60.0f, c.y + 40.0f, true);
    g.setGradientFill (seat);
    g.fillEllipse (oval (c, 84.0f, 50.0f));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawEllipse (oval (c, 76.0f, 43.0f), 1.0f);
}

void KitView::drawStand (juce::Graphics& g, const Piece& pc) const
{
    const auto c = pc.centre;
    const float r = pc.radius;
    auto chromeLine = [&] (juce::Point<float> a, juce::Point<float> b, float w)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawLine (juce::Line<float> (a.translated (4, 6), b.translated (4, 6)), w + 1.0f);
        g.setColour (col::chromeDark);
        g.drawLine (juce::Line<float> (a, b), w);
        g.setColour (col::chrome.withAlpha (0.55f));
        g.drawLine (juce::Line<float> (a.translated (-w * 0.2f, 0), b.translated (-w * 0.2f, 0)), w * 0.35f);
    };
    auto tripod = [&] (juce::Point<float> base, float spread)
    {
        chromeLine (base.translated (0, -16), base.translated (-spread, 12), 3.0f);
        chromeLine (base.translated (0, -16), base.translated (spread, 12), 3.0f);
        chromeLine (base.translated (0, -16), base.translated (spread * 0.25f, 22), 3.0f);
        g.setColour (col::chromeDark.darker (0.3f));
        g.fillRoundedRectangle (base.x - 5.0f, base.y - 24.0f, 10.0f, 12.0f, 2.0f);
    };

    switch (pc.kind)
    {
        case Kind::kick:
            return;
        case Kind::rackTom:
        {
            // L-arm into the kick's tom holder
            const juce::Point<float> holder (576.0f, 118.0f);
            chromeLine ({ c.x + (c.x < 576 ? r * 0.55f : -r * 0.55f), c.y + r * kHead * 0.4f }, holder, 4.0f);
            return;
        }
        case Kind::floorTom:
        {
            const float d = depthOf (3, r);
            for (float a : { -0.75f, 0.0f, 0.8f })
                chromeLine ({ c.x + a * r, c.y + d * 0.6f }, { c.x + a * r * 1.25f, c.y + d + r * kHead + 30.0f }, 3.0f);
            return;
        }
        case Kind::snare:
        {
            const float d = depthOf (1, r);
            chromeLine ({ c.x, c.y + d }, { c.x, c.y + d + r * kHead + 26.0f }, 4.0f);
            tripod ({ c.x, c.y + d + r * kHead + 40.0f }, 46.0f);
            return;
        }
        case Kind::hihat:
        {
            const juce::Point<float> base (c.x - 8.0f, juce::jmin (designH + 4.0f, c.y + r * kCym + 92.0f));
            chromeLine (c, base, 4.0f);
            tripod (base, 40.0f);
            juce::Path pedal;
            pedal.addQuadrilateral (base.x + 6, base.y - 6, base.x + 30, base.y - 6, base.x + 36, base.y + 42, base.x + 2, base.y + 42);
            g.setColour (juce::Colour (0xff24262b));
            g.fillPath (pedal);
            g.setColour (col::chromeDark);
            g.strokePath (pedal, juce::PathStrokeType (1.0f));
            return;
        }
        default:
        {
            const float side = c.x < 576.0f ? -1.0f : 1.0f;
            const juce::Point<float> base (c.x + side * 34.0f, juce::jmin (designH - 10.0f, c.y + r * kCym + 120.0f));
            const juce::Point<float> joint (c.x + side * 22.0f, c.y + r * kCym + 30.0f);
            chromeLine (c, joint, 3.5f);   // boom
            chromeLine (joint, base, 4.5f); // upright
            tripod (base, 50.0f);
            return;
        }
    }
}

void KitView::drawKick (juce::Graphics& g, const Piece& pc) const
{
    const float cx = pc.centre.x;
    const float x0 = cx - kickW * 0.5f, x1 = cx + kickW * 0.5f;
    const float ry = 22.0f;
    drawShadow (g, { x0, kickTop, kickW, kickBottom - kickTop + ry }, false);

    // Shell: cylinder lying away from the drummer
    juce::Path shell;
    shell.startNewSubPath (x0, kickTop);
    shell.lineTo (x0, kickBottom);
    shell.addCentredArc (cx, kickBottom, kickW * 0.5f, ry, 0.0f, -pi * 0.5f, -pi * 1.5f, false);
    shell.lineTo (x1, kickTop);
    shell.closeSubPath();
    juce::ColourGradient sg (col::shellDark, x0, 0, col::shellDark, x1, 0, false);
    sg.addColour (0.28, col::shellLight);
    sg.addColour (0.40, col::shellLight.brighter (0.35f));
    sg.addColour (0.56, col::shellLight.darker (0.2f));
    g.setGradientFill (sg);
    g.fillPath (shell);
    g.setColour (juce::Colours::black.withAlpha (0.06f)); // wood figure
    for (float x = x0 + 8.0f; x < x1; x += 7.0f)
        g.drawLine (x, kickTop + 4.0f, x + 3.0f, kickBottom, 1.0f);

    // Wooden hoops (resonant at the back, batter towards us)
    auto hoop = [&] (float y, bool front)
    {
        juce::Path band;
        band.addCentredArc (cx, y, kickW * 0.5f + 2.0f, ry, 0.0f, -pi * 0.5f, pi * 0.5f, true);
        band.addCentredArc (cx, y + 14.0f, kickW * 0.5f + 2.0f, ry, 0.0f, pi * 0.5f, -pi * 0.5f, false);
        band.closeSubPath();
        if (front)
            band.applyTransform (juce::AffineTransform::verticalFlip (y * 2.0f + 14.0f));
        juce::ColourGradient wg (col::hoopWood.darker (0.5f), x0, 0, col::hoopWood.darker (0.5f), x1, 0, false);
        wg.addColour (0.35, col::hoopWood.brighter (0.25f));
        g.setGradientFill (wg);
        g.fillPath (band);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (band, juce::PathStrokeType (0.8f));
    };
    // resonant head (seen through the back hoop)
    g.setColour (col::shellDark.darker (0.3f));
    g.fillEllipse (oval ({ cx, kickTop }, kickW * 0.5f, ry));
    g.setColour (col::head.withAlpha (0.9f));
    g.fillEllipse (oval ({ cx, kickTop }, 18.0f, 6.0f)); // port hole ring
    g.setColour (col::shellDark);
    g.fillEllipse (oval ({ cx, kickTop }, 13.0f, 4.0f));
    hoop (kickTop - 6.0f, false);
    hoop (kickBottom - 8.0f, true);

    // Tension rods along both sides
    for (float y : { kickTop + 14.0f, kickBottom - 14.0f })
        for (float s : { -1.0f, 1.0f })
            for (int i = 0; i < 2; ++i)
            {
                const float x = cx + s * (kickW * 0.5f - 6.0f - (float) i * 26.0f);
                g.setColour (col::chromeDark);
                g.fillRoundedRectangle (x - 3.0f, y - 7.0f, 6.0f, 14.0f, 2.0f);
                g.setColour (col::chrome.withAlpha (0.8f));
                g.fillRect (x - 1.0f, y - 6.0f, 1.5f, 12.0f);
            }

    // Tom holder + badge
    g.setColour (col::chrome);
    g.fillRoundedRectangle (cx - 18.0f, 104.0f, 36.0f, 22.0f, 5.0f);
    g.setColour (col::chromeDark);
    g.drawRoundedRectangle (cx - 18.0f, 104.0f, 36.0f, 22.0f, 5.0f, 1.2f);
    g.setColour (col::brassHi.withAlpha (0.9f));
    g.fillRoundedRectangle (cx - 26.0f, 150.0f, 52.0f, 16.0f, 8.0f);
    g.setColour (col::shellDark);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("DON-KEY", juce::Rectangle<float> (cx - 26.0f, 150.0f, 52.0f, 16.0f), juce::Justification::centred);
}

void KitView::drawDrum (juce::Graphics& g, const Piece& pc) const
{
    const auto c = pc.centre;
    const float r = pc.radius, ry = r * kHead;
    const bool snare = pc.kind == Kind::snare;
    const float d = depthOf (snare ? 1 : pc.kind == Kind::rackTom ? 2 : 3, r);
    drawShadow (g, oval ({ c.x, c.y + d }, r, ry), true);

    // Shell
    juce::Path shell;
    shell.startNewSubPath (c.x - r, c.y);
    shell.lineTo (c.x - r, c.y + d);
    shell.addCentredArc (c.x, c.y + d, r, ry, 0.0f, -pi * 0.5f, -pi * 1.5f, false);
    shell.lineTo (c.x + r, c.y);
    shell.closeSubPath();
    const auto lightC = snare ? col::chrome.darker (0.1f) : col::shellLight;
    const auto darkC = snare ? col::chromeDark.darker (0.3f) : col::shellDark;
    juce::ColourGradient sg (darkC, c.x - r, 0, darkC, c.x + r, 0, false);
    sg.addColour (0.26, lightC);
    sg.addColour (0.38, lightC.brighter (snare ? 0.4f : 0.35f));
    sg.addColour (0.55, lightC.darker (0.2f));
    g.setGradientFill (sg);
    g.fillPath (shell);

    // Lugs on the visible (front) half, with perspective
    const int lugs = snare ? 10 : (r > 75.0f ? 8 : 6);
    for (int i = 0; i < lugs; ++i)
    {
        const float a = twoPi * ((float) i + 0.5f) / (float) lugs; // 0 = back
        const float front = -std::cos (a);                       // 1 = facing us
        if (front < 0.05f)
            continue;
        const float x = c.x + r * std::sin (a);
        const float yTop = c.y + ry * front;
        const float w = 3.0f + 4.0f * front;
        const float y0 = snare ? yTop + 2.0f : yTop + d * 0.18f;
        const float y1 = snare ? yTop + d - 2.0f : yTop + d * 0.62f;
        g.setColour (col::chromeDark);
        g.fillRoundedRectangle (x - w * 0.5f, y0, w, y1 - y0, 2.0f);
        g.setColour (col::chrome.withAlpha (0.85f));
        g.fillRect (x - w * 0.3f, y0 + 1.0f, w * 0.25f, y1 - y0 - 2.0f);
    }

    // Bottom hoop (front arc)
    juce::Path bottom;
    bottom.addCentredArc (c.x, c.y + d, r, ry, 0.0f, pi * 0.5f, pi * 1.5f, true);
    g.setColour (col::chrome.withAlpha (0.8f));
    g.strokePath (bottom, juce::PathStrokeType (3.0f));
    if (snare)
    {
        g.setColour (col::chrome);
        g.fillRoundedRectangle (c.x + r - 4.0f, c.y + d * 0.3f, 10.0f, d * 0.5f, 2.0f); // throw-off
    }

    // Top hoop
    juce::ColourGradient hg (col::chrome, c.x - r, c.y - ry, col::chromeDark, c.x + r, c.y + ry, false);
    hg.addColour (0.5, col::chrome.darker (0.25f));
    g.setGradientFill (hg);
    g.fillEllipse (oval (c, r + 2.0f, ry + 2.0f));

    // Head
    const float hr = r - 4.0f, hry = ry - 4.0f * kHead;
    juce::ColourGradient headGrad (col::head, c.x - hr * 0.3f, c.y - hry * 0.45f, col::headShade, c.x + hr, c.y + hry, true);
    g.setGradientFill (headGrad);
    g.fillEllipse (oval (c, hr, hry));
    g.setColour (juce::Colours::black.withAlpha (0.10f));
    g.drawEllipse (oval (c, hr - 3.0f, hry - 3.0f * kHead), 1.2f);
    juce::Random rng ((juce::int64) (c.x * 31.0f + c.y));
    for (int i = 0; i < 40; ++i)
    {
        const auto p = c.getPointOnCircumference (hr * 0.92f * std::sqrt (rng.nextFloat()), twoPi * rng.nextFloat());
        g.setColour (juce::Colours::black.withAlpha (0.03f));
        g.fillEllipse (p.x - 1.5f, c.y + (p.y - c.y) * kHead - 1.2f, 3.0f, 2.4f);
    }
    if (snare) // stick wear in the middle
    {
        juce::ColourGradient wear (juce::Colours::black.withAlpha (0.22f), c.x, c.y + 2.0f, juce::Colours::transparentBlack, c.x + hr * 0.36f, c.y + 2.0f, true);
        g.setGradientFill (wear);
        g.fillEllipse (oval (c.translated (0.0f, 2.0f), hr * 0.36f, hry * 0.36f));
    }
    // hoop claws
    for (int i = 0; i < lugs; ++i)
    {
        const float a = twoPi * ((float) i + 0.5f) / (float) lugs;
        const auto p = juce::Point<float> (c.x + (r + 0.5f) * std::sin (a), c.y - (ry + 0.5f) * std::cos (a));
        g.setColour (col::chromeDark);
        g.fillEllipse (circle (p, 2.2f));
    }
}

void KitView::drawCymbal (juce::Graphics& g, const Piece& pc) const
{
    const auto c = pc.centre;
    const float r = pc.radius;
    const bool hihat = pc.kind == Kind::hihat;
    const bool darkCym = pc.kind == Kind::china;

    {
        juce::Graphics::ScopedSaveState sh (g);
        g.addTransform (pc.local);
        drawShadow (g, circle (c.translated (4.0f, 26.0f), r * 0.98f), true);
    }

    auto plate = [&] (juce::Point<float> pc0, float shade)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::translation (pc0.x - c.x, pc0.y - c.y).followedBy (pc.local));
        const auto hi = darkCym ? col::darkHi : col::brassHi;
        const auto mid = darkCym ? col::dark : col::brass;
        const auto low = darkCym ? col::darkLow : col::brassDark;

        // edge thickness
        g.setColour (low.darker (0.4f));
        g.fillEllipse (circle (c.translated (0.0f, 3.5f), r));

        juce::ColourGradient bg (hi.withMultipliedBrightness (shade), c.x - r * 0.2f, c.y - r * 0.25f,
                                 low.withMultipliedBrightness (shade), c.x + r, c.y + r, true);
        bg.addColour (0.55, mid.withMultipliedBrightness (shade));
        g.setGradientFill (bg);
        g.fillEllipse (circle (c, r));

        // lathing
        for (float f = 0.24f; f < 0.99f; f += 0.028f)
        {
            g.setColour (low.withAlpha (std::fmod (f * 100.0f, 2.0f) < 1.0f ? 0.10f : 0.04f));
            g.drawEllipse (circle (c, r * f), 0.7f);
        }
        // hammering
        juce::Random rng ((juce::int64) (c.x * 7.0f + c.y * 13.0f));
        const int dents = darkCym ? 220 : 150;
        for (int i = 0; i < dents; ++i)
        {
            const auto p = c.getPointOnCircumference (r * (0.26f + 0.70f * std::sqrt (rng.nextFloat())), twoPi * rng.nextFloat());
            const float sz = (darkCym ? 3.0f : 2.0f) + rng.nextFloat() * (darkCym ? 5.0f : 3.5f);
            const bool darkDent = darkCym ? rng.nextFloat() < 0.6f : (i % 2 == 0);
            g.setColour ((darkDent ? juce::Colours::black : juce::Colours::white).withAlpha (darkCym && darkDent ? 0.30f : 0.08f));
            g.fillEllipse (p.x - sz * 0.5f, p.y - sz * 0.4f, sz, sz * 0.8f);
        }
        // sheen
        juce::Path sheen;
        const float t = -0.7f;
        sheen.addPieSegment (circle (c, r), t - 0.30f, t + 0.30f, 0.22f);
        sheen.addPieSegment (circle (c, r), t + pi - 0.30f, t + pi + 0.30f, 0.22f);
        g.setColour (juce::Colours::white.withAlpha (darkCym ? 0.07f : 0.15f));
        g.fillPath (sheen);

        // bell
        const float br = r * (pc.kind == Kind::ride ? 0.27f : 0.21f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillEllipse (circle (c.translated (2.0f, 3.0f), br));
        juce::ColourGradient bell (hi.brighter (0.25f), c.x - br * 0.5f, c.y - br * 0.5f, mid.darker (0.3f), c.x + br, c.y + br, true);
        g.setGradientFill (bell);
        g.fillEllipse (circle (c, br));
        g.setColour (low.withAlpha (0.7f));
        g.drawEllipse (circle (c, br), 1.0f);
        g.setColour (low.withAlpha (0.9f));
        g.drawEllipse (circle (c, r), 1.0f);
    };

    if (hihat)
        plate (c.translated (2.0f, 7.0f), 0.75f);
    plate (c, 1.0f);

    // felt, nut, clutch
    g.setColour (juce::Colour (0xff1e2025));
    g.fillEllipse (circle (c, hihat ? 7.0f : 5.5f));
    g.setColour (col::chrome);
    g.fillEllipse (circle (c, hihat ? 3.8f : 2.8f));
    if (hihat)
    {
        g.setColour (col::chromeDark);
        g.drawLine (c.x, c.y - 26.0f, c.x, c.y, 3.0f);
        g.setColour (col::chrome);
        g.fillRoundedRectangle (c.x - 5.0f, c.y - 30.0f, 10.0f, 7.0f, 2.0f);
    }
}

void KitView::drawMics (juce::Graphics& g) const
{
    auto mic = [&] (juce::Point<float> from, juce::Point<float> tip)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawLine (juce::Line<float> (from.translated (5, 8), tip.translated (5, 8)), 5.0f);
        g.setColour (col::chromeDark.darker (0.2f));
        g.drawLine (juce::Line<float> (from, tip), 3.5f);
        const float ang = std::atan2 (tip.y - from.y, tip.x - from.x);
        juce::Path body;
        body.addRoundedRectangle (-64.0f, -8.0f, 64.0f, 16.0f, 7.0f);
        body.applyTransform (juce::AffineTransform::rotation (ang).translated (tip));
        juce::ColourGradient mg (juce::Colour (0xff4a4e57), tip.x, tip.y - 10.0f, juce::Colour (0xff0f1013), tip.x, tip.y + 10.0f, false);
        g.setGradientFill (mg);
        g.fillPath (body);
        juce::Path grill;
        grill.addRoundedRectangle (-18.0f, -8.5f, 18.0f, 17.0f, 7.0f);
        grill.applyTransform (juce::AffineTransform::rotation (ang).translated (tip));
        g.setColour (juce::Colour (0xff8c929b));
        g.fillPath (grill);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.strokePath (grill, juce::PathStrokeType (0.8f));
    };
    mic ({ 120.0f, -10.0f }, { 250.0f, 64.0f });
    mic ({ designW - 120.0f, -10.0f }, { designW - 250.0f, 64.0f });
}

void KitView::drawGlow (juce::Graphics& g, const Piece& pc) const
{
    if (pc.brightness <= 0.002f)
        return;
    const float b = pc.brightness;
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (col::cyan.withAlpha (b * 0.14f));
        g.strokePath (pc.hitShape, juce::PathStrokeType ((float) i * 6.0f));
    }
    g.setColour (col::cyan.withAlpha (0.5f + 0.5f * b));
    g.strokePath (pc.hitShape, juce::PathStrokeType (2.0f));
    const auto bounds = pc.hitShape.getBounds();
    juce::ColourGradient fill (col::cyan.withAlpha (b * 0.30f), bounds.getCentreX(), bounds.getCentreY(),
                               col::cyan.withAlpha (b * 0.08f), bounds.getRight(), bounds.getCentreY(), true);
    g.setGradientFill (fill);
    g.fillPath (pc.hitShape);
}

JUCE_END_IGNORE_WARNINGS_GCC_LIKE
