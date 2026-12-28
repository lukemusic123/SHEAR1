// Renders the Shear editor to PNG files, with real audio running through the plugin first
// so the scope, meters and harmonics have something to show.
//
//   ShearSnapshot <out-folder> [width]

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
void runAudio (ShearProcessor& p, double sr, int seconds, float freq, float level)
{
    const int block = 512;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    double phase = 0.0;
    const double inc = juce::MathConstants<double>::twoPi * freq / sr;

    const int blocks = (int) (sr * seconds / block);
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            // a saw-ish tone with a second partial, so there is plenty for the clipper to do
            const float s = level * (0.7f * (float) std::sin (phase) + 0.35f * (float) std::sin (2.0 * phase + 0.6) + 0.15f * (float) std::sin (3.0 * phase));
            buf.setSample (0, i, s);
            buf.setSample (1, i, s);
            phase += inc;
            if (phase > juce::MathConstants<double>::twoPi) phase -= juce::MathConstants<double>::twoPi;
        }
        p.processBlock (buf, midi);
    }
}

void snap (ShearProcessor& p, const juce::File& file, int width)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (width, juce::roundToInt ((double) width * 720.0 / 1120.0));

    // let the 30 Hz timers run so the visuals fill in
    for (int i = 0; i < 20; ++i)
    {
        runAudio (p, 48000.0, 1, 220.0f, 1.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
    }

    const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    png.writeImageToStream (image, out);
    std::cout << "wrote " << file.getFullPathName() << "  (" << image.getWidth() << "x" << image.getHeight() << ")\n";
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    const juce::File dir (argc > 1 ? argv[1] : ".");
    dir.createDirectory();
    const int width = argc > 2 ? juce::String (argv[2]).getIntValue() : 1120;

    ShearProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    snap (p, dir.getChildFile ("shear-default.png"), width);

    // a second look with the loudness target and a different preset
    p.setCurrentProgram (2);
    p.apvts.getParameter ("loudTarget")->setValueNotifyingHost (1.0f);
    snap (p, dir.getChildFile ("shear-kickslam-loudness.png"), width);
    return 0;
}
