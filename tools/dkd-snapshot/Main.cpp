// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// dkd-snapshot: renders the plug-in editor to PNG without a host.
//   dkd-snapshot <out-dir> [kit.sfz] [width]

#include "../../source/plugin/PluginEditor.h"

#include <iostream>

namespace
{
void pump (DonKeyDrumsProcessor& p, int ms)
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
    {
        p.processBlock (buf, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
}

bool save (juce::Component& c, const juce::File& f, float scale)
{
    const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png;
    const bool ok = os.openedOk() && png.writeImageToStream (img, os);
    std::cout << (ok ? "wrote " : "FAILED ") << f.getFullPathName() << " (" << img.getWidth() << "x" << img.getHeight() << ")" << std::endl;
    return ok;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2)
    {
        std::cout << "dkd-snapshot <out-dir> [kit.sfz] [width]" << std::endl;
        return 1;
    }
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto out = cwd.getChildFile (argv[1]);
    out.createDirectory();

    DonKeyDrumsProcessor proc;
    proc.setPlayConfigDetails (0, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    if (argc >= 3 && juce::String (argv[2]).isNotEmpty())
        proc.loadKit (cwd.getChildFile (argv[2]));

    // Wait for the kit
    for (int i = 0; i < 600; ++i)
    {
        pump (proc, 50);
        const auto st = proc.getStatus();
        if (! st.loading && (proc.getEngine().hasKit() || st.error))
            break;
    }
    const auto st = proc.getStatus();
    std::cout << "Kit: " << st.kitName << " - " << st.message << std::endl;

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    const int width = argc >= 4 ? juce::String (argv[3]).getIntValue() : 1000;
    ed->setSize (width, juce::roundToInt (width * ed->getHeight() / (double) juce::jmax (1, ed->getWidth())));
    pump (proc, 200);
    bool ok = save (*ed, out.getChildFile ("ui-idle.png"), 1.0f);

    // Hits: snare loud, hi-hat soft, crash medium, kick loud
    auto& ks = proc.getKeyboardState();
    ks.noteOn (10, 38, 1.0f);
    ks.noteOn (10, 42, 0.35f);
    ks.noteOn (10, 49, 0.75f);
    ks.noteOn (10, 36, 1.0f);
    pump (proc, 40);
    ok &= save (*ed, out.getChildFile ("ui-hits.png"), 1.0f);
    ok &= save (*ed, out.getChildFile ("ui-hits@2x.png"), 2.0f);
    for (int n : { 38, 42, 49, 36 })
        ks.noteOff (10, n, 0.0f);
    pump (proc, 600);
    ok &= save (*ed, out.getChildFile ("ui-decayed.png"), 1.0f);

    // Grooves tab while a groove plays
    if (auto* tab = dynamic_cast<juce::Button*> (ed->findChildWithID ("groovesTab")))
        tab->triggerClick();
    for (auto* c : ed->getChildren())
        if (auto* t = c->findChildWithID ("groovesTab"))
            if (auto* b = dynamic_cast<juce::Button*> (t))
                b->triggerClick();
    proc.getGroovePlayer().trigger (3, 1);
    pump (proc, 300);
    proc.getGroovePlayer().trigger (3, 4);
    pump (proc, 200);
    ok &= save (*ed, out.getChildFile ("ui-grooves.png"), 1.0f);
    proc.getGroovePlayer().stop();
    pump (proc, 100);

    ed.reset();

    // Groove player smoke test (internal clock): Rock intro -> verse -> fill -> back -> ending
    {
        auto& gp = proc.getGroovePlayer();
        const auto& lib = dkd::GrooveLibrary::get().genres();
        std::cout << "Groove library: " << lib.size() << " genres" << std::endl;
        juce::AudioBuffer<float> all (2, 48000 * 30), buf (2, 512);
        all.clear();
        juce::String log;
        int pos = 0, lastPart = -2;
        gp.trigger (0, 0);
        for (int blk = 0; pos + 512 <= all.getNumSamples(); ++blk, pos += 512)
        {
            const double t = pos / 48000.0;
            if (blk == (int) (9.0 * 48000 / 512)) gp.trigger (0, 4);  // Fill 1
            if (blk == (int) (16.0 * 48000 / 512)) gp.trigger (0, 7); // Ending
            juce::MidiBuffer midi;
            buf.clear();
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                all.copyFrom (c, pos, buf, c, 0, 512);
            if (gp.currentPart() != lastPart)
            {
                lastPart = gp.currentPart();
                log << juce::String (t, 2) << "s part " << lastPart << "  ";
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (0);
        }
        std::cout << "Groove timeline: " << log << std::endl;
        const auto wavFile = out.getChildFile ("groove-player.wav");
        wavFile.deleteFile();
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (wavFile);
        juce::WavAudioFormat wav;
        if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        std::cout << "wrote " << wavFile.getFullPathName() << ", peak " << all.getMagnitude (0, all.getNumSamples()) << std::endl;
    }
    return ok ? 0 : 1;
}
