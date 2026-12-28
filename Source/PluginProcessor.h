#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "DSP/ShearEngine.h"
#include "Parameters.h"
#include "Presets.h"

class ShearProcessor : public juce::AudioProcessor,
                       private juce::AsyncUpdater
{
public:
    ShearProcessor();
    ~ShearProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // factory presets are exposed as the host's "programs"
    int getNumPrograms() override { return (int) shear::factoryPresets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // A/B comparison slots (message thread only)
    int getActiveSlot() const noexcept { return abSlot; }
    void selectSlot (int slot);

    juce::AudioProcessorValueTreeState apvts;

    shear::Analysis& getAnalysis() noexcept { return engine.getAnalysis(); }

private:
    void handleAsyncUpdate() override;
    shear::EngineParams readParams() const;

    shear::ShearEngine engine;

    juce::AudioParameterBool* bypassParam = nullptr;
    std::atomic<float>* posCeil = nullptr;  std::atomic<float>* posHard = nullptr;  std::atomic<float>* posShape = nullptr;
    std::atomic<float>* negCeil = nullptr;  std::atomic<float>* negHard = nullptr;  std::atomic<float>* negShape = nullptr;
    std::atomic<float>* skew = nullptr;     std::atomic<float>* drive = nullptr;
    std::atomic<float>* output = nullptr;   std::atomic<float>* mix = nullptr;
    std::atomic<float>* delta = nullptr;    std::atomic<float>* autoGain = nullptr; std::atomic<float>* dcFilter = nullptr;
    std::atomic<float>* loudTarget = nullptr; std::atomic<float>* targetLufs = nullptr;
    std::atomic<float>* oversampling = nullptr; std::atomic<float>* linearPhase = nullptr; std::atomic<float>* bypass = nullptr;

    int currentProgram = 0;
    int abSlot = 0;
    juce::ValueTree abState[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShearProcessor)
};
