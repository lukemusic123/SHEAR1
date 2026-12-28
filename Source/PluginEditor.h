#pragma once

#include "PluginProcessor.h"
#include "UI/LookAndFeel.h"

class ShearEditor : public juce::AudioProcessorEditor
{
public:
    explicit ShearEditor (ShearProcessor&);
    ~ShearEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kWidth = 1120;
    static constexpr int kHeight = 720;

private:
    struct Content;

    ShearProcessor& proc;
    shear::ui::ShearLookAndFeel lnf;
    std::unique_ptr<Content> content;
    juce::TooltipWindow tooltip { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShearEditor)
};
