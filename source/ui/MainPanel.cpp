// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MainPanel.h"

#include "DonKeyDrumsData.h"

using namespace dkui::colours;

namespace
{
juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

void setupKnob (juce::Slider& s, bool bipolar = false)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    s.setPopupDisplayEnabled (true, true, nullptr);
    s.getProperties().set ("bipolar", bipolar);
}

juce::String panText (double v)
{
    const int pc = juce::roundToInt (std::abs (v) * 100.0);
    return pc == 0 ? juce::String ("C") : juce::String (pc) + (v < 0 ? " L" : " R");
}

const juce::Colour cyan { 0xff6fd8ec };
} // namespace

//==============================================================================
ChannelStrip::ChannelStrip (DonKeyDrumsProcessor& p, int index)
{
    auto& params = p.getParameters();
    setupKnob (volume);
    setupKnob (pan, true);
    setupKnob (reverb);
    volume.setDoubleClickReturnValue (true, 0.0);
    pan.setDoubleClickReturnValue (true, 0.0);
    reverb.setDoubleClickReturnValue (true, 0.0);
    volume.onValueChange = [this] { repaint(); };
    volume.setTooltip ("Volumen");
    pan.setTooltip ("Paneo");
    reverb.setTooltip (utf8 ("Envío a la reverb"));

    for (auto* b : { &mute, &solo })
        b->setClickingTogglesState (true);
    mute.setColour (juce::TextButton::buttonOnColourId, dkui::colours::mute);
    solo.setColour (juce::TextButton::buttonOnColourId, dkui::colours::solo);
    mute.setTooltip ("Silenciar");
    solo.setTooltip ("Solo");

    volumeAttachment = std::make_unique<SliderAttachment> (params, DonKeyDrumsProcessor::chParamId (index, "vol"), volume);
    panAttachment = std::make_unique<SliderAttachment> (params, DonKeyDrumsProcessor::chParamId (index, "pan"), pan);
    reverbAttachment = std::make_unique<SliderAttachment> (params, DonKeyDrumsProcessor::chParamId (index, "rev"), reverb);
    muteAttachment = std::make_unique<ButtonAttachment> (params, DonKeyDrumsProcessor::chParamId (index, "mute"), mute);
    soloAttachment = std::make_unique<ButtonAttachment> (params, DonKeyDrumsProcessor::chParamId (index, "solo"), solo);
    volume.textFromValueFunction = [] (double v) { return dkui::dbText (v); };
    pan.textFromValueFunction = [] (double v) { return panText (v); };
    reverb.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };

    for (auto* c : std::initializer_list<juce::Component*> { &meter, &volume, &pan, &reverb, &mute, &solo })
        addAndMakeVisible (c);
}

void ChannelStrip::setChannelName (const juce::String& n)
{
    if (n != channelName)
    {
        channelName = n;
        repaint();
    }
}

void ChannelStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::ColourGradient bgGrad (panelHi, 0, 0, panel, 0, r.getHeight(), false);
    g.setGradientFill (bgGrad);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.drawRoundedRectangle (r.reduced (1.5f), 5.0f, 1.0f);

    g.setColour (text);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (channelName.toUpperCase(), r.removeFromTop (26.0f), juce::Justification::centred);

    const auto vb = volume.getBounds().toFloat();
    g.setColour (text.withAlpha (0.92f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (dkui::dbText (volume.getValue()), juce::Rectangle<float> (vb.getCentreX() - 40.0f, vb.getBottom(), 80.0f, 16.0f),
                juce::Justification::centred);

    g.setColour (textDim);
    g.setFont (juce::FontOptions (10.0f));
    for (auto* k : { &pan, &reverb })
    {
        const auto kb = k->getBounds().toFloat();
        g.drawText (k == &pan ? "PAN" : "REV", juce::Rectangle<float> (kb.getX() - 6.0f, kb.getBottom(), kb.getWidth() + 12.0f, 12.0f),
                    juce::Justification::centred);
    }
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (26);
    meter.setBounds (r.getX() + 10, r.getY() + 4, 9, r.getHeight() - 12);
    const int cx = r.getX() + 19 + (r.getWidth() - 19) / 2;
    volume.setBounds (cx - 30, r.getY() + 2, 60, 60);
    pan.setBounds (cx - 40, r.getY() + 84, 30, 30);
    reverb.setBounds (cx + 10, r.getY() + 84, 30, 30);
    mute.setBounds (cx - 38, r.getY() + 136, 34, 26);
    solo.setBounds (cx + 4, r.getY() + 136, 34, 26);
}

//==============================================================================
GroovePanel::GroovePanel (DonKeyDrumsProcessor& p) : processor (p)
{
    const auto& lib = dkd::GrooveLibrary::get().genres();
    for (int i = 0; i < (int) lib.size(); ++i)
    {
        auto b = std::make_unique<juce::TextButton> (lib[(size_t) i].name.toUpperCase());
        b->setColour (juce::TextButton::buttonOnColourId, cyan);
        b->onClick = [this, i] { selectGenre (i); };
        addAndMakeVisible (*b);
        genreButtons.push_back (std::move (b));
    }
    for (int i = 0; i < 8; ++i)
    {
        tiles.push_back (std::make_unique<PartTile> (*this, i));
        addAndMakeVisible (*tiles.back());
    }
    playButton.setColour (juce::TextButton::buttonOnColourId, cyan);
    playButton.onClick = [this]
    {
        const auto& g = dkd::GrooveLibrary::get().genres();
        if (juce::isPositiveAndBelow (genre, (int) g.size()))
            processor.getGroovePlayer().trigger (genre, juce::jmin (1, (int) g[(size_t) genre].parts.size() - 1));
    };
    stopButton.onClick = [this] { processor.getGroovePlayer().stop(); };
    playButton.setTooltip (utf8 ("Reproduce el Verse A (sigue el tempo y el transporte del DAW si está en marcha)"));
    stopButton.setTooltip ("Detener");
    addAndMakeVisible (playButton);
    addAndMakeVisible (stopButton);
    selectGenre (juce::jmax (0, processor.getGroovePlayer().currentGenre()));
    startTimerHz (15);
}

void GroovePanel::selectGenre (int g)
{
    genre = g;
    for (int i = 0; i < (int) genreButtons.size(); ++i)
        genreButtons[(size_t) i]->setToggleState (i == g, juce::dontSendNotification);
    for (auto& t : tiles)
        t->repaint();
    repaint();
}

void GroovePanel::timerCallback()
{
    ++blink;
    playButton.setToggleState (processor.getGroovePlayer().isPlaying(), juce::dontSendNotification);
    for (auto& t : tiles)
        t->repaint();
    repaint (getLocalBounds().removeFromRight (230));
}

juce::File GroovePanel::exportPart (int part) const
{
    const auto& lib = dkd::GrooveLibrary::get().genres();
    if (! juce::isPositiveAndBelow (genre, (int) lib.size()) || ! juce::isPositiveAndBelow (part, (int) lib[(size_t) genre].parts.size()))
        return {};
    const auto& p = lib[(size_t) genre].parts[(size_t) part];
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Don - Key Drums Grooves");
    dir.createDirectory();
    auto f = dir.getChildFile (p.fileName);
    f.replaceWithData (p.midiFile.getData(), p.midiFile.getSize());
    return f;
}

void GroovePanel::PartTile::paint (juce::Graphics& g)
{
    const auto& lib = dkd::GrooveLibrary::get().genres();
    if (! juce::isPositiveAndBelow (owner.genre, (int) lib.size()) || ! juce::isPositiveAndBelow (index, (int) lib[(size_t) owner.genre].parts.size()))
        return;
    const auto& p = lib[(size_t) owner.genre].parts[(size_t) index];
    auto& gp = owner.processor.getGroovePlayer();
    const bool sameGenre = gp.currentGenre() == owner.genre;
    const bool playing = sameGenre && gp.isPlaying() && gp.currentPart() == index;
    const bool queued = sameGenre && gp.queuedPart() == index;

    auto r = getLocalBounds().toFloat().reduced (1.0f);
    juce::ColourGradient bgGrad (panelHi.brighter (isMouseOver() ? 0.08f : 0.0f), 0, r.getY(), panel, 0, r.getBottom(), false);
    g.setGradientFill (bgGrad);
    g.fillRoundedRectangle (r, 6.0f);
    if (playing)
    {
        g.setColour (cyan.withAlpha (0.18f));
        g.fillRoundedRectangle (r, 6.0f);
    }
    g.setColour (playing ? cyan : queued && (owner.blink / 3) % 2 == 0 ? accent : juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, playing || queued ? 2.0f : 1.0f);

    g.setColour (playing ? cyan : text);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (p.name.toUpperCase(), r.reduced (10.0f, 6.0f).removeFromTop (22.0f), juce::Justification::centredLeft);
    const char* kind = p.kind == dkd::GroovePart::Kind::loop ? "LOOP" : p.kind == dkd::GroovePart::Kind::fill ? "FILL" : "ONCE";
    g.setColour (textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (juce::String (kind) + "  -  " + juce::String (p.bars) + (p.bars == 1 ? " bar" : " bars"),
                r.reduced (10.0f, 6.0f).removeFromBottom (16.0f), juce::Justification::centredLeft);
    g.setColour (textDim.withAlpha (0.6f)); // drag handle
    for (int i = 0; i < 3; ++i)
        g.fillRect (r.getRight() - 18.0f, r.getBottom() - 22.0f + (float) i * 5.0f, 10.0f, 2.0f);
}

void GroovePanel::PartTile::mouseDown (const juce::MouseEvent&)
{
    dragging = false;
    owner.processor.getGroovePlayer().trigger (owner.genre, index);
}

void GroovePanel::PartTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 8)
        return;
    dragging = true;
    const auto f = owner.exportPart (index);
    if (f.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void GroovePanel::paint (juce::Graphics& g)
{
    g.setColour (panel.darker (0.2f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    const auto& lib = dkd::GrooveLibrary::get().genres();
    auto info = getLocalBounds().removeFromRight (220).reduced (12, 10).toFloat();
    info.removeFromTop (52.0f);
    auto& gp = processor.getGroovePlayer();
    g.setColour (text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText (juce::String (juce::roundToInt (gp.currentBpm())) + " BPM", info.removeFromTop (28.0f), juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (juce::FontOptions (11.0f));
    if (juce::isPositiveAndBelow (genre, (int) lib.size()))
    {
        const auto& gen = lib[(size_t) genre];
        g.drawText (gen.name + "  -  " + juce::String (gen.num) + "/" + juce::String (gen.den) + utf8 ("  -  sugerido ")
                        + juce::String (juce::roundToInt (gen.bpm)),
                    info.removeFromTop (16.0f), juce::Justification::centredLeft);
    }
    info.removeFromTop (6.0f);
    g.drawFittedText (utf8 ("Clic: tocar o poner en cola (entra en el siguiente compás).\nArrastra una parte a tu DAW para pegar el MIDI."),
                      info.toNearestInt(), juce::Justification::topLeft, 4);
}

void GroovePanel::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto right = r.removeFromRight (200);
    r.removeFromRight (10);
    auto genres = r.removeFromLeft (360);
    r.removeFromLeft (12);

    const int cols = 3, rows = 4;
    const int gw = (genres.getWidth() - (cols - 1) * 6) / cols, gh = (genres.getHeight() - (rows - 1) * 6) / rows;
    for (int i = 0; i < (int) genreButtons.size(); ++i)
        genreButtons[(size_t) i]->setBounds (genres.getX() + (i % cols) * (gw + 6), genres.getY() + (i / cols) * (gh + 6), gw, gh);

    const int tc = 4;
    const int tw = (r.getWidth() - (tc - 1) * 8) / tc, th = (r.getHeight() - 8) / 2;
    for (int i = 0; i < (int) tiles.size(); ++i)
        tiles[(size_t) i]->setBounds (r.getX() + (i % tc) * (tw + 8), r.getY() + (i / tc) * (th + 8), tw, th);

    auto tr = right.removeFromTop (40);
    playButton.setBounds (tr.removeFromLeft (100));
    tr.removeFromLeft (8);
    stopButton.setBounds (tr);
}

//==============================================================================
AboutPanel::AboutPanel()
    : sourceButton (utf8 ("Código fuente")), licenseButton ("Licencia AGPLv3"), closeButton ("Cerrar")
{
    sourceButton.onClick = [] { juce::URL (sourceUrl).launchInDefaultBrowser(); };
    licenseButton.onClick = [] { juce::URL (licenseUrl).launchInDefaultBrowser(); };
    closeButton.onClick = [this] { setVisible (false); };

    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setCaretVisible (false);
    body.setScrollbarsShown (true);
    body.setWantsKeyboardFocus (false);
    body.setFont (juce::FontOptions (13.0f));
    body.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    body.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    body.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    body.setColour (juce::TextEditor::textColourId, text);
    body.setText (juce::String::fromUTF8 (DonKeyDrumsData::CREDITS_txt, DonKeyDrumsData::CREDITS_txtSize), false);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &sourceButton, &licenseButton, &closeButton, &body })
        addAndMakeVisible (c);
}

juce::Rectangle<int> AboutPanel::cardBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 40, 680), juce::jmin (getHeight() - 40, 560));
}

void AboutPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    const auto card = cardBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (card, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (card, 10.0f, 1.0f);

    auto head = cardBounds().reduced (22, 18).removeFromTop (52);
    const auto icon = juce::ImageCache::getFromMemory (DonKeyDrumsData::donkeyicon256_png, DonKeyDrumsData::donkeyicon256_pngSize);
    g.drawImage (icon, head.removeFromLeft (48).toFloat(), juce::RectanglePlacement::centred);
    head.removeFromLeft (14);
    g.setColour (text);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("Don - Key Drums", head.removeFromTop (28), juce::Justification::bottomLeft, false);
    g.setColour (textDim);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (juce::String ("by Manuel Camargo") + utf8 ("  ·  v") + DKD_VERSION_STRING, head, juce::Justification::topLeft, false);
}

void AboutPanel::resized()
{
    auto card = cardBounds().reduced (22, 18);
    card.removeFromTop (66);
    auto buttons = card.removeFromBottom (32);
    closeButton.setBounds (buttons.removeFromRight (100));
    buttons.removeFromRight (8);
    licenseButton.setBounds (buttons.removeFromRight (150));
    buttons.removeFromRight (8);
    sourceButton.setBounds (buttons.removeFromRight (150));
    card.removeFromBottom (12);
    body.setBounds (card);
}

void AboutPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! cardBounds().contains (e.getPosition()))
        setVisible (false);
}

//==============================================================================
static juce::Path triangle (bool left)
{
    juce::Path p;
    if (left)
        p.addTriangle (10.0f, 0.0f, 10.0f, 12.0f, 0.0f, 6.0f);
    else
        p.addTriangle (0.0f, 0.0f, 0.0f, 12.0f, 10.0f, 6.0f);
    return p;
}

static juce::Path burger()
{
    juce::Path p;
    for (int i = 0; i < 3; ++i)
        p.addRoundedRectangle (0.0f, (float) i * 6.0f, 18.0f, 2.6f, 1.3f);
    return p;
}

static juce::Path infoIcon()
{
    juce::Path p;
    p.addEllipse (0.0f, 0.0f, 20.0f, 20.0f);
    p.addEllipse (2.0f, 2.0f, 16.0f, 16.0f);
    p.addEllipse (8.8f, 4.5f, 2.4f, 2.4f);
    p.addRoundedRectangle (9.0f, 8.5f, 2.0f, 7.0f, 1.0f);
    p.setUsingNonZeroWinding (false);
    return p;
}

MainPanel::MainPanel (DonKeyDrumsProcessor& p) : processor (p), kitView (p), groovePanel (p)
{
    setOpaque (true);
    logo = juce::ImageCache::getFromMemory (DonKeyDrumsData::donkeyicon256_png, DonKeyDrumsData::donkeyicon256_pngSize);

    prevKit.setShape (triangle (true), false, true, false);
    nextKit.setShape (triangle (false), false, true, false);
    menuButton.setShape (burger(), false, true, false);
    aboutButton.setShape (infoIcon(), false, true, false);
    prevKit.onClick = [this] { stepKit (-1); };
    nextKit.onClick = [this] { stepKit (1); };
    menuButton.onClick = [this] { showMenu(); };
    aboutButton.onClick = [this] { about.setVisible (true); about.toFront (false); };
    prevKit.setTooltip ("Kit anterior");
    nextKit.setTooltip ("Kit siguiente");
    menuButton.setTooltip ("Abrir SFZ, reescanear packs de sonido...");
    aboutButton.setTooltip ("Acerca de y licencias");

    kitBox.onChange = [this]
    {
        const int i = kitBox.getSelectedItemIndex();
        if (juce::isPositiveAndBelow (i, kits.size()) && kits[i].sfz != processor.getKitFile())
            processor.loadKit (kits[i].sfz);
    };

    for (auto* s : { &master, &reverbLevel, &reverbSize })
    {
        setupKnob (*s);
        s->setDoubleClickReturnValue (true, s == &reverbSize ? 0.55 : 0.0);
    }
    masterAttachment = std::make_unique<SliderAttachment> (p.getParameters(), "master", master);
    reverbLevelAttachment = std::make_unique<SliderAttachment> (p.getParameters(), "rev_return", reverbLevel);
    reverbSizeAttachment = std::make_unique<SliderAttachment> (p.getParameters(), "rev_size", reverbSize);
    master.textFromValueFunction = [] (double v) { return dkui::dbText (v); };
    reverbLevel.textFromValueFunction = [] (double v) { return dkui::dbText (v); };
    reverbSize.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
    master.onValueChange = [this] { repaint (designW - 300, 0, 300, topH); };
    reverbLevel.setTooltip ("Nivel de la reverb");
    reverbSize.setTooltip (utf8 ("Tamaño de la sala"));

    for (auto* t : { &mixerTab, &groovesTab })
    {
        t->setColour (juce::TextButton::buttonOnColourId, cyan);
        addAndMakeVisible (*t);
    }
    groovesTab.setComponentID ("groovesTab");
    mixerTab.onClick = [this] { showPage (false); };
    groovesTab.onClick = [this] { showPage (true); };

    for (auto* c : std::initializer_list<juce::Component*> { &kitBox, &prevKit, &nextKit, &menuButton, &aboutButton, &master,
                                                             &reverbLevel, &reverbSize, &masterL, &masterR, &kitView, &mixerPage, &groovePanel })
        addAndMakeVisible (c);

    channelNames = processor.getStatus().channelNames;
    for (int c = 0; c < dkd::DrumEngine::kMixChannels; ++c)
    {
        strips.push_back (std::make_unique<ChannelStrip> (p, c));
        strips.back()->setChannelName (channelNames[c]);
        mixerPage.addAndMakeVisible (*strips.back());
    }

    addChildComponent (about);
    showPage (false);
    refreshKits();
    lastMidiCount = processor.getMidiEventCount();
    startTimerHz (30);
}

MainPanel::~MainPanel() = default;

void MainPanel::showPage (bool grooves)
{
    mixerPage.setVisible (! grooves);
    groovePanel.setVisible (grooves);
    mixerTab.setToggleState (! grooves, juce::dontSendNotification);
    groovesTab.setToggleState (grooves, juce::dontSendNotification);
}

void MainPanel::refreshKits()
{
    kits = processor.getInstalledKits();
    kitBox.clear (juce::dontSendNotification);
    for (int i = 0; i < kits.size(); ++i)
    {
        kitBox.addItem (kits[i].name, i + 1);
        if (kits[i].sfz == processor.getKitFile())
            kitBox.setSelectedItemIndex (i, juce::dontSendNotification);
    }
    kitBox.setTextWhenNoChoicesAvailable ("No hay packs de sonido");
    kitBox.setTextWhenNothingSelected (kits.isEmpty() ? "No hay packs de sonido" : "Elige un kit");
}

void MainPanel::stepKit (int delta)
{
    if (kits.isEmpty())
        return;
    const int cur = kitBox.getSelectedItemIndex();
    const int n = kits.size();
    kitBox.setSelectedItemIndex (((cur < 0 ? 0 : cur + delta) % n + n) % n, juce::sendNotificationSync);
}

void MainPanel::showMenu()
{
    juce::PopupMenu m;
    m.addItem ("Abrir archivo SFZ...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Abrir kit SFZ", dkd::KitLocator::defaultKitsFolder(), "*.sfz");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile())
                                      processor.loadKit (f);
                              });
    });
    m.addItem ("Reescanear packs de sonido", [this] { refreshKits(); });
    m.addItem ("Mostrar carpeta de packs", []
    {
        auto dir = dkd::KitLocator::defaultKitsFolder();
        dir.createDirectory();
        dir.revealToUser();
    });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton));
}

void MainPanel::timerCallback()
{
    auto& engine = processor.getEngine();
    for (int c = 0; c < (int) strips.size(); ++c)
        strips[(size_t) c]->pushPeak (engine.takeChannelPeak (c));
    masterL.push (engine.takeMasterPeak (0));
    masterR.push (engine.takeMasterPeak (1));

    const auto st = processor.getStatus();
    if (st.channelNames != channelNames)
    {
        channelNames = st.channelNames;
        for (int c = 0; c < (int) strips.size(); ++c)
            strips[(size_t) c]->setChannelName (channelNames[c]);
    }

    const auto f = processor.getKitFile();
    for (int i = 0; i < kits.size(); ++i)
        if (kits[i].sfz == f && kitBox.getSelectedItemIndex() != i)
            kitBox.setSelectedItemIndex (i, juce::dontSendNotification);

    const auto mc = processor.getMidiEventCount();
    if (mc != lastMidiCount)
    {
        lastMidiCount = mc;
        midiLight = 5;
    }
    else if (midiLight > 0)
        --midiLight;
    cpuShown = cpuShown * 0.8 + processor.getCpuLoad() * 0.2;

    repaint (0, statusY, designW, designH - statusY);
    repaint (x0, stageY + 400, innerW, 56); // status pill over the stage
}

//==============================================================================
static void drawWood (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::ColourGradient wg (juce::Colour (0xff3b1f10), r.getX(), 0, juce::Colour (0xff2a150a), r.getRight(), 0, false);
    wg.addColour (0.45, juce::Colour (0xff6a3a1c));
    g.setGradientFill (wg);
    g.fillRect (r);
    juce::Random rng ((juce::int64) r.getX() + 7);
    for (float y = r.getY(); y < r.getBottom(); y += 3.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.05f + 0.08f * rng.nextFloat()));
        g.drawLine (r.getX(), y, r.getRight(), y + rng.nextFloat() * 2.0f, 0.7f);
    }
}

void MainPanel::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    drawWood (g, { 0.0f, 0.0f, (float) cheek, (float) designH });
    drawWood (g, { (float) (designW - cheek), 0.0f, (float) cheek, (float) designH });

    // Top bar
    const juce::Rectangle<float> top ((float) cheek, 0.0f, (float) (designW - 2 * cheek), (float) topH);
    juce::ColourGradient topGrad (juce::Colour (0xff2a2e36), 0, 0, juce::Colour (0xff15171b), 0, (float) topH, false);
    g.setGradientFill (topGrad);
    g.fillRect (top);
    g.setColour (edge);
    g.drawHorizontalLine (topH - 1, top.getX(), top.getRight());

    // Brand: Don-Key icon + name + author
    g.drawImage (logo, juce::Rectangle<float> ((float) x0, 12.0f, 48.0f, 48.0f), juce::RectanglePlacement::centred);
    g.setColour (text);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("Don - Key Drums", x0 + 58, 14, 220, 26, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("by Manuel Camargo", x0 + 59, 38, 160, 18, juce::Justification::centredLeft);

    // Reverb + master labels
    g.setColour (textDim);
    g.setFont (juce::FontOptions (10.0f));
    for (auto* s : { &reverbLevel, &reverbSize })
        g.drawText (s == &reverbLevel ? "REVERB" : "SIZE", s->getBounds().translated (0, s->getHeight() + 2).withHeight (12).expanded (12, 0),
                    juce::Justification::centred);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("MASTER LEVEL", master.getRight() + 10, 16, 110, 16, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawHorizontalLine (35, (float) master.getRight() + 10.0f, (float) master.getRight() + 110.0f);
    g.setColour (text);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText (dkui::dbText (master.getValue()), master.getRight() + 10, 38, 110, 20, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (juce::FontOptions (9.0f));
    g.drawText ("PEAK", masterL.getX() - 6, 2, masterR.getRight() - masterL.getX() + 12, 10, juce::Justification::centred);

    // Panel behind the tabs / pages
    g.setColour (juce::Colour (0xff15171b));
    g.fillRect ((float) cheek, (float) (tabsY - 4), (float) (designW - 2 * cheek), (float) (statusY - tabsY + 4));

    paintStatus (g, { cheek, statusY, designW - 2 * cheek, designH - statusY });
}

void MainPanel::paintOverChildren (juce::Graphics& g)
{
    const auto st = processor.getStatus();
    auto& engine = processor.getEngine();
    juce::String msg;
    bool bad = false;
    if (st.loading)
        msg << "Cargando " << st.kitName << "  " << juce::roundToInt (st.progress * 100.0f) << "%";
    else if (! engine.hasKit() || st.error)
    {
        msg = st.message.isNotEmpty() ? st.message : juce::String ("Sin kit");
        bad = true;
    }
    if (msg.isEmpty() || about.isVisible())
        return;
    const juce::Font f (juce::FontOptions (13.0f));
    const float w = juce::jmin ((float) innerW - 40.0f, juce::GlyphArrangement::getStringWidth (f, msg) + 30.0f);
    const juce::Rectangle<float> pill ((float) designW * 0.5f - w * 0.5f, (float) stageY + 410.0f, w, 28.0f);
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRoundedRectangle (pill, 14.0f);
    g.setColour (bad ? dkui::colours::error : text);
    g.setFont (f);
    g.drawFittedText (msg, pill.toNearestInt().reduced (12, 0), juce::Justification::centred, 1);
}

void MainPanel::paintStatus (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (juce::Colour (0xff0e0f12));
    g.fillRect (area);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (area.getY(), (float) area.getX(), (float) area.getRight());

    const auto st = processor.getStatus();
    auto& engine = processor.getEngine();
    const bool ready = engine.hasKit() && ! st.loading;
    auto r = area.reduced (24, 0);
    const int colW = r.getWidth() / 4;

    g.setFont (juce::FontOptions (13.0f));
    g.setColour (text.withAlpha (0.85f));
    g.drawText ("ROUND ROBIN: " + (ready ? juce::String (st.maxRoundRobin) + "x" : juce::String ("-")), r.removeFromLeft (colW), juce::Justification::centredLeft);
    g.drawText ("VELOCITY LAYERS: " + (ready ? juce::String (st.maxVelocityLayers) : juce::String ("-")), r.removeFromLeft (colW), juce::Justification::centred);
    {
        auto cell = r.removeFromLeft (colW);
        g.drawText ("MIDI: ALL", cell, juce::Justification::centred);
        const auto led = juce::Rectangle<float> ((float) cell.getCentreX() + 42.0f, (float) cell.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (midiLight > 0 ? dkui::colours::ledGreen : dkui::colours::ledGreen.withAlpha (0.15f));
        g.fillEllipse (led);
    }
    juce::String cpu = "CPU: " + juce::String (juce::roundToInt (cpuShown * 100.0)) + "%";
    if (engine.getUnderruns() > 0)
        cpu = "DISK " + juce::String (engine.getUnderruns()) + "   " + cpu;
    g.setColour (text.withAlpha (0.85f));
    g.drawText (cpu, r, juce::Justification::centredRight);
}

void MainPanel::resized()
{
    const int boxW = 300;
    const int cx = 540;
    kitBox.setBounds (cx - boxW / 2, 16, boxW, 40);
    prevKit.setBounds (cx - boxW / 2 - 32, 26, 20, 20);
    nextKit.setBounds (cx + boxW / 2 + 12, 26, 20, 20);
    menuButton.setBounds (cx + boxW / 2 + 46, 27, 22, 18);
    aboutButton.setBounds (x0 + 232, 26, 20, 20);

    reverbLevel.setBounds (cx + boxW / 2 + 92, 10, 36, 36);
    reverbSize.setBounds (cx + boxW / 2 + 142, 10, 36, 36);
    master.setBounds (designW - 280, 8, 56, 56);
    masterL.setBounds (designW - 74, 14, 9, 52);
    masterR.setBounds (designW - 58, 14, 9, 52);

    kitView.setBounds (x0, stageY, (int) KitView::designW, (int) KitView::designH);

    mixerTab.setBounds (x0, tabsY, 110, 26);
    groovesTab.setBounds (x0 + 116, tabsY, 110, 26);

    const juce::Rectangle<int> page (x0, pageY, innerW, pageH);
    mixerPage.setBounds (page);
    groovePanel.setBounds (page);
    const int gap = 6;
    const int stripW = (innerW - gap * 7) / 8;
    for (int c = 0; c < (int) strips.size(); ++c)
        strips[(size_t) c]->setBounds (c * (stripW + gap), 0, stripW, pageH);

    about.setBounds (getLocalBounds());
}
