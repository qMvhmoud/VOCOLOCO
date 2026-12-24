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
    gain->setValueNotifyingHost(gain->getDefaultValue());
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
        editor->setSize(1120,700);
        auto* canvas = editor->findChildWithID("canvas");
        if (!canvas || canvas->getWidth() != 1120 || canvas->getHeight() != 700) return 7;
        auto button = [canvas](const char* id) {
            return dynamic_cast<juce::Button*>(canvas->findChildWithID(id));
        };
        auto click = [&](const char* id) {
            auto* b = button(id);
            if (!b || !b->isVisible() || !b->onClick) return false;
            b->onClick();
            return true;
        };
        // Offscreen tests can run without a Direct3D device (including under Wine).
        auto render = [&](const juce::String& name) {
            auto view = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f,
                                                        juce::SoftwareImageType{});
            if (!view.isValid() || view.getWidth() != editor->getWidth()) return false;
            if (const char* output = std::getenv("VOCO_TEST_SNAPSHOT")) {
                juce::File file(juce::String::fromUTF8(output));
                if (name.isNotEmpty())
                    file = file.getSiblingFile(file.getFileNameWithoutExtension() + "-" + name + ".png");
                juce::FileOutputStream stream{file};
                if (!stream.openedOk() || !stream.setPosition(0) || stream.truncate().failed() ||
                    !juce::PNGImageFormat().writeImageToStream(view, stream)) return false;
            }
            return true;
        };
        if (!render({})) return 8;
        auto* search = dynamic_cast<juce::TextEditor*>(canvas->findChildWithID("search"));
        if (!search || !click("ENGLISH RAP")) return 9;
        search->setText(juce::String::fromUTF8("عمرو دياب"), false);
        search->onTextChange();
        search->onReturnKey();
        auto matchesPreset = [&](int row, int vibe) {
            const auto expected = voco::loadFactory(size_t(row), vibe);
            for (size_t i = 0; i < expected.size(); ++i) {
                if (voco::globalControl(i)) continue;
                auto* param = dynamic_cast<juce::RangedAudioParameter*>(processor->getParameters()[int(i)]);
                if (!param || std::abs(param->getValue() - param->convertTo0to1(expected[i])) > 1.e-5f)
                    return false;
            }
            return true;
        };
        if (!matchesPreset(0,0) || !click("HOOK") || !matchesPreset(0,1)) return 10;
        if (!click("UNDO") || !matchesPreset(0,0) || !click("REDO") || !matchesPreset(0,1)) return 11;
        if (!click("A / B") || !click("A / B") || !matchesPreset(0,1)) return 12;
        if (!click("ALL") || !click(">") || !matchesPreset(1,1) || !click("<") || !matchesPreset(0,1)) return 13;
        if (!click("ADLIB") || !matchesPreset(0,2) || !click("LEAD") || !matchesPreset(0,0)) return 14;
        if (!click("BYP") || processor->getBypassParameter()->getValue() < 0.5f || !click("BYP")) return 15;
        if (!click("LITE") || !button("LITE")->getToggleState() || !click("LITE")) return 16;
        if (!render("selected")) return 17;
        // Every parameter except the hardware bypass button has at least one
        // visible control on the front panel or one of the five effects pages.
        juce::StringArray seen;
        std::function<void(juce::Component&)> scan = [&](juce::Component& c) {
            for (auto* child : c.getChildren()) {
                if (!child->isVisible()) continue;
                seen.addIfNotAlreadyThere(child->getComponentID());
                scan(*child);
            }
        };
        for (auto tab : {"VOICE", "TONE", "DRIVE", "MOTION", "SPACE"}) {
            if (!click(tab) || !button(tab)->getToggleState() || search->isVisible() || !render(tab)) return 18;
            scan(*canvas);
        }
        for (size_t i = 0; i < voco::parameters.size(); ++i)
            if (i != voco::bypass && !seen.contains(juce::String(voco::parameters[i].id.data()))) return 23;
        auto* knob = canvas->getComponentAt(405,581);
        if (!knob || knob->getComponentID() != "drive") return 24;
        auto* drive = processor->getParameters()[voco::drive];
        const juce::Point<float> centre(47,48);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(), centre,
            juce::ModifierKeys::leftButtonModifier, 0,0,0,0,0, knob, knob, now, centre, now, 1, false);
        const auto before = drive->getValue();
        knob->mouseDown(event);
        knob->mouseDrag(event.withNewPosition(centre.translated(0,-20)));
        knob->mouseUp(event);
        if (drive->getValue() <= before) return 25;
        knob->mouseDoubleClick(event);
        if (std::abs(drive->getValue() - drive->getDefaultValue()) > 1.e-5f) return 26;
        if (!click("ARTISTS") || !search->isVisible() || !click("SAVE")) return 19;
        auto* dialog = canvas->findChildWithID("save-panel");
        if (!dialog || !dialog->isVisible() || !render("save")) return 20;
        editor->setSize(896,560);
        if (!render("scaled")) return 21;
        processor->getStateInformation(state);
    }
    processor->setStateInformation(state.getData(), int(state.getSize()));
    {
        std::unique_ptr<juce::AudioProcessorEditor> restored(processor->createEditorIfNeeded());
        if (!restored || restored->getWidth() > 896 || restored->getHeight() > 560) return 22;
    }
    processor->releaseResources();
    std::cout << "JUCE parameter state, .voco XML, processing, preset navigation and six editor pages passed\n";
}
