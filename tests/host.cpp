// Exercises the new JUCE adapter in memory. Uses no installed plugins, devices or audio files.
#include <juce_audio_utils/juce_audio_utils.h>
#include "UserPreset.h"
#include <iostream>

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::unique_ptr<juce::AudioProcessor> processor(createPluginFilter());
    if (!processor || processor->getParameters().size() != 80) return 1;
    auto* gain = processor->getParameters()[0];
    gain->setValueNotifyingHost(.75f);
    juce::MemoryBlock state;
    processor->getStateInformation(state);
    gain->setValueNotifyingHost(.25f);
    processor->setStateInformation(state.getData(), int(state.getSize()));
    if (std::abs(gain->getValue() - .75f) > .0001f) return 2;
    auto v = voco::loadFactory(0);
    auto xml = voco::userPreset(v);
    if (xml.getNumAttributes() != 73 || xml.hasAttribute("scale")) return 3;
    auto temp = voco::defaults();
    temp[voco::key] = 4;
    auto copy = juce::parseXML(xml.toString());
    if (!copy || !voco::readUserPreset(*copy, temp) || temp[voco::key] != 4 ||
        temp[voco::retune] != v[voco::retune]) return 4;
    processor->prepareToPlay(48000, 128);
    juce::AudioBuffer<float> data(2, 128);
    data.clear();
    data.setSample(0, 0, .1f);
    juce::MidiBuffer midi;
    processor->processBlock(data, midi);
    if (!std::isfinite(data.getMagnitude(0, 128))) return 5;
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditorIfNeeded());
        if (!editor || editor->getWidth() < 1) return 6;
        // Offscreen tests can run without a Direct3D device (including under Wine).
        auto view = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f,
                                                    juce::SoftwareImageType{});
        if (!view.isValid()) return 7;
        if (const char* output = std::getenv("VOCO_TEST_SNAPSHOT")) {
            juce::FileOutputStream stream{juce::File(juce::String::fromUTF8(output))};
            if (!stream.openedOk() || !juce::PNGImageFormat().writeImageToStream(view, stream)) return 8;
        }
    }
    processor->releaseResources();
    std::cout << "JUCE parameter state, .voco XML, processing and editor snapshot passed\n";
}
