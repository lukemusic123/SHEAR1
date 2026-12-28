#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace shear;

ShearProcessor::ShearProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createParameterLayout())
{
    auto raw = [this] (const char* pid) { return apvts.getRawParameterValue (pid); };

    posCeil = raw (id::posCeil);   posHard = raw (id::posHard);   posShape = raw (id::posShape);
    negCeil = raw (id::negCeil);   negHard = raw (id::negHard);   negShape = raw (id::negShape);
    skew = raw (id::skew);         drive = raw (id::drive);       output = raw (id::output);   mix = raw (id::mix);
    delta = raw (id::delta);       autoGain = raw (id::autoGain); dcFilter = raw (id::dcFilter);
    loudTarget = raw (id::loudTarget);   targetLufs = raw (id::targetLufs);
    oversampling = raw (id::oversampling);  linearPhase = raw (id::linearPhase);  bypass = raw (id::bypass);

    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (id::bypass));
}

ShearProcessor::~ShearProcessor()
{
    cancelPendingUpdate();
}

bool ShearProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == layouts.getMainInputChannelSet();
}

EngineParams ShearProcessor::readParams() const
{
    EngineParams p;
    p.posCeilDb = posCeil->load();   p.posHard = posHard->load();   p.posShape = posShape->load();
    p.negCeilDb = negCeil->load();   p.negHard = negHard->load();   p.negShape = negShape->load();
    p.skew = skew->load();           p.driveDb = drive->load();     p.outputDb = output->load();   p.mix = mix->load();
    p.delta = delta->load() > 0.5f;
    p.autoGain = autoGain->load() > 0.5f;
    p.dcFilter = dcFilter->load() > 0.5f;
    p.loudnessTarget = loudTarget->load() > 0.5f;
    p.targetLufs = targetLufs->load();
    p.osIndex = (int) std::lround (oversampling->load());
    p.linearPhase = linearPhase->load() > 0.5f;
    p.bypass = bypass->load() > 0.5f;
    return p;
}

void ShearProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);

    const auto p = readParams();
    engine.configure (p.osIndex, p.linearPhase);
    engine.consumeLatencyChange();
    setLatencySamples (engine.getLatencySamples());
}

void ShearProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    engine.process (buffer, readParams());

    if (engine.consumeLatencyChange())
        triggerAsyncUpdate();   // the host is told about the new latency from the message thread
}

void ShearProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Bypass is handled inside the engine (smooth fade, latency kept), so just run it as normal.
    processBlock (buffer, midi);
}

void ShearProcessor::handleAsyncUpdate()
{
    setLatencySamples (engine.getLatencySamples());
}

juce::AudioProcessorEditor* ShearProcessor::createEditor()
{
    return new ShearEditor (*this);
}

// ---------------------------------------------------------------------------------------------
// Presets, A/B and saved state
// ---------------------------------------------------------------------------------------------

const juce::String ShearProcessor::getProgramName (int index)
{
    const auto& list = factoryPresets();
    return juce::isPositiveAndBelow (index, (int) list.size()) ? list[(size_t) index].name : juce::String();
}

void ShearProcessor::setCurrentProgram (int index)
{
    const auto& list = factoryPresets();

    if (! juce::isPositiveAndBelow (index, (int) list.size()))
        return;

    currentProgram = index;
    const auto& pr = list[(size_t) index];

    auto set = [this] (const char* pid, float value)
    {
        if (auto* prm = apvts.getParameter (pid))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };

    set (id::posCeil, pr.posCeil);   set (id::posHard, pr.posHard);   set (id::posShape, pr.posShape);
    set (id::negCeil, pr.negCeil);   set (id::negHard, pr.negHard);   set (id::negShape, pr.negShape);
    set (id::skew, pr.skew);         set (id::drive, pr.drive);       set (id::output, pr.output);   set (id::mix, pr.mix);
}

void ShearProcessor::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);

    if (slot == abSlot)
        return;

    abState[abSlot] = apvts.copyState();

    if (! abState[slot].isValid())
        abState[slot] = abState[abSlot].createCopy();   // first visit: start from what you have now

    abSlot = slot;
    apvts.replaceState (abState[slot].createCopy());
}

void ShearProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ShearProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, (int) factoryPresets().size() - 1, (int) state.getProperty ("program", 0));
            apvts.replaceState (state);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShearProcessor();
}
