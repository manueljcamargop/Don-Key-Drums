// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
class DonKeyDrumsProcessor::Loader : public juce::Thread
{
public:
    Loader (DonKeyDrumsProcessor& p, juce::File f) : juce::Thread ("Don - Key Drums kit loader"), owner (p), file (std::move (f))
    {
        for (const auto& k : owner.getInstalledKits())
            if (k.sfz == file)
                displayName = k.name;
    }
    ~Loader() override { stopThread (10000); }

    void run() override
    {
        Status st;
        st.loading = true;
        st.kitName = displayName.isNotEmpty() ? displayName : file.getFileNameWithoutExtension();
        st.message = "Loading...";
        owner.setStatus (st);

        dkd::Kit::LoadOptions opts;
        juce::String error;
        auto kit = dkd::Kit::load (
            file, opts,
            [&] (float p)
            {
                st.progress = p;
                owner.setStatus (st);
            },
            [this] { return threadShouldExit(); },
            error);

        if (threadShouldExit())
            return;

        st.loading = false;
        st.progress = 1.0f;
        if (kit == nullptr)
        {
            st.error = true;
            st.message = error;
        }
        else
        {
            st.kitName = displayName.isNotEmpty() ? displayName : kit->name;
            st.soundingKeys = kit->soundingKeys;
            st.mappedKeys = kit->mappedKeys;
            st.warnings = kit->warnings.size();
            st.channelNames = kit->channelNames;
            st.maxRoundRobin = kit->maxRoundRobin;
            st.maxVelocityLayers = kit->maxVelocityLayers;
            st.message = kit->failedSamples > 0 ? juce::String (kit->failedSamples) + " samples could not be read"
                                                : juce::String ("Ready");
            st.error = kit->failedSamples > 0;
            owner.engine.setKit (std::move (kit));
        }
        owner.setStatus (st);
    }

private:
    DonKeyDrumsProcessor& owner;
    juce::File file;
    juce::String displayName;
};

//==============================================================================
static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "master", 1 }, "Master",
        juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "rev_size", 1 }, "Reverb Size", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.55f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "rev_return", 1 }, "Reverb Level",
        juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    for (int c = 0; c < dkd::DrumEngine::kMixChannels; ++c)
    {
        const auto n = "Ch " + juce::String (c + 1) + " ";
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("ch" + juce::String (c + 1), "Channel " + juce::String (c + 1), "|");
        group->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { DonKeyDrumsProcessor::chParamId (c, "vol"), 1 }, n + "Volume",
            juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.5f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { DonKeyDrumsProcessor::chParamId (c, "pan"), 1 }, n + "Pan",
            juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));
        group->addChild (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { DonKeyDrumsProcessor::chParamId (c, "mute"), 1 }, n + "Mute", false));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { DonKeyDrumsProcessor::chParamId (c, "rev"), 1 }, n + "Reverb",
            juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f));
        group->addChild (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { DonKeyDrumsProcessor::chParamId (c, "solo"), 1 }, n + "Solo", false));
        layout.add (std::move (group));
    }
    return layout;
}

DonKeyDrumsProcessor::DonKeyDrumsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "DonKeyDrums", createLayout())
{
    masterDb = parameters.getRawParameterValue ("master");
    revSize = parameters.getRawParameterValue ("rev_size");
    revReturn = parameters.getRawParameterValue ("rev_return");
    (void) dkd::GrooveLibrary::get(); // load the groove library off the audio thread
    for (int c = 0; c < dkd::DrumEngine::kMixChannels; ++c)
    {
        auto& cp = chParams[(size_t) c];
        cp.vol = parameters.getRawParameterValue (chParamId (c, "vol"));
        cp.pan = parameters.getRawParameterValue (chParamId (c, "pan"));
        cp.mute = parameters.getRawParameterValue (chParamId (c, "mute"));
        cp.solo = parameters.getRawParameterValue (chParamId (c, "solo"));
        cp.rev = parameters.getRawParameterValue (chParamId (c, "rev"));
    }
}

DonKeyDrumsProcessor::~DonKeyDrumsProcessor()
{
    loader.reset();
}

bool DonKeyDrumsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet().isDisabled() || layouts.getMainInputChannelSet() == out;
}

void DonKeyDrumsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    currentSampleRate = sampleRate;
    loadMeasurer.reset (sampleRate, samplesPerBlock);
    if (! kitRequested)
        autoLoadDefaultKit();
}

void DonKeyDrumsProcessor::setNonRealtime (bool b) noexcept
{
    AudioProcessor::setNonRealtime (b);
    engine.setNonRealtime (b);
}

void DonKeyDrumsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, buffer.getNumSamples());
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    groovePlayer.process (midi, buffer.getNumSamples(), currentSampleRate, getPlayHead());
    for (const auto m : midi)
        if (m.getMessage().isNoteOn())
            midiEvents.fetch_add (1, std::memory_order_relaxed);
    for (int c = 0; c < dkd::DrumEngine::kMixChannels; ++c)
    {
        const auto& cp = chParams[(size_t) c];
        engine.setChannel (c, juce::Decibels::decibelsToGain (cp.vol->load(), -60.0f), cp.pan->load(),
                           cp.mute->load() > 0.5f, cp.solo->load() > 0.5f, cp.rev->load());
    }
    engine.setReverb (revSize->load(), 0.5f, juce::Decibels::decibelsToGain (revReturn->load(), -60.0f));
    engine.setMasterGain (juce::Decibels::decibelsToGain (masterDb->load(), -60.0f));
    engine.process (buffer, midi);
}

//==============================================================================
void DonKeyDrumsProcessor::loadKit (const juce::File& sfz)
{
    kitRequested = true;
    loader.reset();
    {
        const juce::ScopedLock sl (statusLock);
        kitFile = sfz;
    }
    loader = std::make_unique<Loader> (*this, sfz);
    loader->startThread (juce::Thread::Priority::normal);
}

void DonKeyDrumsProcessor::loadKitAsync (const juce::File& sfz)
{
    kitRequested = true;
    std::weak_ptr<int> token = aliveToken;
    juce::MessageManager::callAsync ([this, token, sfz]
    {
        if (token.lock() != nullptr)
            loadKit (sfz);
    });
}

juce::File DonKeyDrumsProcessor::getKitFile() const
{
    const juce::ScopedLock sl (statusLock);
    return kitFile;
}

void DonKeyDrumsProcessor::autoLoadDefaultKit()
{
    kitRequested = true;
    const auto kits = getInstalledKits();
    if (kits.isEmpty())
    {
        Status st;
        st.error = true;
        st.message = "No sound packs found in " + dkd::KitLocator::defaultKitsFolder().getFullPathName();
        setStatus (st);
        return;
    }
    loadKitAsync (kits.getFirst().sfz);
}

void DonKeyDrumsProcessor::setStatus (const Status& s)
{
    const juce::ScopedLock sl (statusLock);
    status = s;
}

DonKeyDrumsProcessor::Status DonKeyDrumsProcessor::getStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return status;
}

//==============================================================================
void DonKeyDrumsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = parameters.copyState();
    state.setProperty ("kit", getKitFile().getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void DonKeyDrumsProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr)
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid())
        return;
    parameters.replaceState (state);

    const juce::File f (state.getProperty ("kit").toString());
    kitRequested = true;
    if (f.existsAsFile())
    {
        if (f != getKitFile())
            loadKitAsync (f);
    }
    else
    {
        Status st;
        st.error = true;
        st.message = "Saved kit not found: " + f.getFullPathName();
        setStatus (st);
        kitRequested = false; // allow auto-load of an installed kit instead
    }
}

//==============================================================================
juce::AudioProcessorEditor* DonKeyDrumsProcessor::createEditor()
{
    return new DonKeyDrumsEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DonKeyDrumsProcessor();
}
