// New host adapter and compact editor for the reconstructed C++ engine.
// The host identity is deliberately separate from the installed product.
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "UserPreset.h"

namespace {
using State = juce::AudioProcessorValueTreeState;
juce::String stringOf(std::string_view s) {
    return juce::String::fromUTF8(s.data(), static_cast<int>(s.size()));
}

State::ParameterLayout layout() {
    State::ParameterLayout controls;
    for (const auto& spec : voco::parameters) {
        const juce::ParameterID id(stringOf(spec.id), 1);
        const auto label = stringOf(spec.name);
        if (!spec.choices.empty()) {
            auto options = juce::StringArray::fromTokens(stringOf(spec.choices), "|", "");
            controls.add(std::make_unique<juce::AudioParameterChoice>(id, label, options, int(spec.initial)));
        } else {
            juce::NormalisableRange<float> range(spec.minimum, spec.maximum);
            if (spec.minimum > 0 && (spec.unit == "Hz" || (spec.unit == "ms" && spec.maximum > 40)))
                range.setSkewForCentre(std::sqrt(spec.minimum * spec.maximum));
            const int digits = spec.unit == "Hz" && spec.maximum > 100 ? 0 :
                               spec.unit == "Hz" || spec.unit == "st" ? 2 : 1;
            const auto attributes = juce::AudioParameterFloatAttributes().withLabel(stringOf(spec.unit))
                .withStringFromValueFunction([digits](float x, int) { return juce::String(x, digits); });
            controls.add(std::make_unique<juce::AudioParameterFloat>(id, label, range, spec.initial, attributes));
        }
    }
    return controls;
}

class Processor final : public juce::AudioProcessor {
public:
    juce::UndoManager undo;
    State state{*this, &undo, "VOCOLOCO", layout()};
    std::array<std::atomic<float>*, 80> raw{};
    std::atomic<float> level{0}, hz{0}, progress{0};
    std::atomic<int> command{0}; // 1 adapt, 2 make preset, -1 cancel
    std::atomic<bool> ready{false}, stateChanged{false};
    voco::Params learned{};
    int learningMode = 0;
    voco::Engine engine;

    Processor() : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                                 .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
        for (size_t j = 0; j < raw.size(); ++j)
            raw[j] = state.getRawParameterValue(stringOf(voco::parameters[j].id));
    }
    const juce::String getName() const override { return "VOCOLOCO Study"; }
    double getTailLengthSeconds() const override { return 8; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    juce::AudioProcessorParameter* getBypassParameter() const override {
        return state.getParameter("bypass");
    }
    bool isBusesLayoutSupported(const BusesLayout& buses) const override {
        const auto in = buses.getMainInputChannelSet(), out = buses.getMainOutputChannelSet();
        return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) &&
               (in == out || out == juce::AudioChannelSet::stereo());
    }
    void prepareToPlay(double rate, int) override { engine.prepare(rate); learningMode = 0; progress = 0; }
    void releaseResources() override {}
    void reset() override { engine.reset(); learningMode = 0; progress = 0; }
    voco::Params snapshot() const {
        voco::Params p;
        for (size_t i = 0; i < p.size(); ++i) p[i] = raw[i]->load(std::memory_order_relaxed);
        return p;
    }
    void apply(const voco::Params& p) {
        undo.beginNewTransaction();
        for (size_t j = 0; j < p.size(); ++j) {
            auto* control = state.getParameter(stringOf(voco::parameters[j].id));
            const float norm = control->convertTo0to1(p[j]);
            if (std::abs(control->getValue() - norm) < 1.e-6f) continue;
            control->beginChangeGesture();
            control->setValueNotifyingHost(norm);
            control->endChangeGesture();
        }
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (!buffer.getNumChannels() || !buffer.getNumSamples()) return;
        float bpm = 0;
        if (auto* playHead = getPlayHead())
            if (auto pos = playHead->getPosition())
                if (auto v = pos->getBpm()) bpm = float(*v);
        const int request = command.exchange(0);
        if (request < 0) { engine.learn.cancel(); learningMode = 0; progress = 0; }
        if (request > 0 && !ready.load()) {
            engine.learn.start();
            learningMode = request;
        }
        const auto p = snapshot();
        const int frames = buffer.getNumSamples();
        if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1)
            buffer.copyFrom(1, 0, buffer, 0, 0, frames);
        engine.process(buffer.getWritePointer(0),
                       buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr,
                       frames, p, bpm);
        if (learningMode > 0) {
            progress = engine.learn.progress + .00001f;
            if (engine.learn.complete) {
                learned = engine.learn.result.adapt(p, learningMode == 2);
                learningMode = 0;
                ready.store(true);
                progress = 0;
            }
        }
        hz = engine.meters().frequency;
        level = engine.meters().output;
    }
    void getStateInformation(juce::MemoryBlock& block) override {
        auto tree = state.copyState();
        if (auto xml = tree.createXml()) copyXmlToBinary(*xml, block);
    }
    void setStateInformation(const void* data, int bytes) override {
        if (auto xml = getXmlFromBinary(data, bytes))
            if (xml->hasTagName("VOCOLOCO")) {
                state.replaceState(juce::ValueTree::fromXml(*xml));
                stateChanged = true;
            }
    }
};

class Control final : public juce::Component {
    juce::Label label;
    juce::ComboBox choices;
    juce::Slider slider;
    std::unique_ptr<State::ComboBoxAttachment> menuLink;
    std::unique_ptr<State::SliderAttachment> sliderLink;
public:
    Control(State& state, const voco::Parameter& spec) {
        label.setText(stringOf(spec.name), juce::dontSendNotification);
        label.setFont(juce::FontOptions(14.f, juce::Font::bold));
        addAndMakeVisible(label);
        if (spec.choices.empty()) {
            slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 78, 22);
            slider.setDoubleClickReturnValue(true, spec.initial);
            addAndMakeVisible(slider);
            sliderLink = std::make_unique<State::SliderAttachment>(state, stringOf(spec.id), slider);
            slider.setTextValueSuffix(" " + stringOf(spec.unit));
        } else {
            choices.addItemList(juce::StringArray::fromTokens(stringOf(spec.choices), "|", ""), 1);
            addAndMakeVisible(choices);
            menuLink = std::make_unique<State::ComboBoxAttachment>(state, stringOf(spec.id), choices);
        }
    }
    void resized() override {
        auto b = getLocalBounds().reduced(6, 3);
        label.setBounds(b.removeFromTop(20));
        choices.setBounds(b.reduced(3, 5));
        slider.setBounds(b);
    }
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer {
    Processor& processor;
    juce::LookAndFeel_V4 theme;
    juce::Label title, status;
    juce::TextEditor query;
    juce::ComboBox bank, vibe;
    juce::TextButton learn{"Learn"}, make{"Make preset"}, undo{"Undo"}, redo{"Redo"}, compare{"A / B"};
    juce::TextButton openFile{"Open"}, saveFile{"Save"};
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton tabs[5];
    std::array<std::unique_ptr<Control>, 80> controls;
    voco::Params alternate;
    juce::String alternateName, alternateFactory;
    int alternateVibe = 0;
    bool comparing = false;
    int page = 0;
    static constexpr int pageOf(int id) {
        if (id <= 2 || id == 79) return -1;
        if (id <= 4) return 1;
        if (id <= 14 || (id >= 55 && id <= 64)) return 0;
        if (id <= 28) return 1;
        if (id <= 36) return 2;
        if (id <= 54) return 3;
        return 4;
    }
    void chooseFile(bool save) {
        using Flags = juce::FileBrowserComponent;
        auto initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
        if (save) initial = initial.getChildFile("My Voice.voco");
        chooser = std::make_unique<juce::FileChooser>(save ? "Save preset" : "Open preset", initial, "*.voco");
        int flags = Flags::canSelectFiles | (save ? Flags::saveMode | Flags::warnAboutOverwriting
                                                 : Flags::openMode);
        chooser->launchAsync(flags, [self = juce::Component::SafePointer<Editor>(this), save](auto& dialog) {
            if (!self) return;
            auto file = dialog.getResult();
            if (file == juce::File{}) return;
            auto& proc = self->processor;
            bool ok = false;
            if (save) {
                if (!file.hasFileExtension(".voco"))
                    file = file.getParentDirectory().getChildFile(file.getFileName() + ".voco").getNonexistentSibling();
                ok = voco::userPreset(proc.snapshot()).writeTo(file);
            } else if (auto xml = juce::parseXML(file)) {
                auto p = proc.snapshot();
                ok = voco::readUserPreset(*xml, p);
                if (ok) {
                    proc.apply(p);
                    proc.state.state.setProperty("presetName", file.getFileNameWithoutExtension(), &proc.undo);
                    proc.state.state.setProperty("presetIndexName", "", &proc.undo);
                    self->updateBank();
                }
            }
            if (!ok) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Preset error", save ? "Could not write this file." : "Could not read this VOCOLOCO preset.");
        });
    }
    void populate() {
        const auto text = query.getText().toStdString();
        const int before = bank.getSelectedId();
        bank.clear(juce::dontSendNotification);
        std::vector<std::pair<int,int>> items;
        for (int i = 0; i < int(voco::factoryPresets.size()); ++i) {
            int score = voco::matchScore(voco::factoryPresets[size_t(i)], text);
            if (score > 0) items.emplace_back(-score, i);
        }
        std::sort(items.begin(), items.end());
        int category = -1;
        for (auto entry : items) {
            const auto& item = voco::factoryPresets[size_t(entry.second)];
            if (text.empty() && category != item.category) {
                category = item.category;
                bank.addSectionHeading(stringOf(voco::categories[size_t(category)]));
            }
            bank.addItem(stringOf(item.name), entry.second + 1);
        }
        bank.setSelectedId(before, juce::dontSendNotification);
        bank.setTextWhenNothingSelected(items.empty() ? "No matches" : "Choose a preset");
    }
    void pick() {
        const int index = bank.getSelectedId() - 1;
        if (index < 0) return;
        const int v = vibe.getSelectedId() - 1;
        processor.apply(voco::loadFactory(size_t(index), v, processor.snapshot()));
        const auto name = stringOf(voco::factoryPresets[size_t(index)].name);
        auto& tree = processor.state.state;
        tree.setProperty("presetName", name, &processor.undo);
        tree.setProperty("presetIndexName", name, &processor.undo);
        tree.setProperty("vibe", v, &processor.undo);
    }
    void updateBank() {
        auto& tree = processor.state.state;
        int idx = 0;
        auto name = tree["presetIndexName"].toString();
        if (!name.isEmpty()) {
            for (size_t i = 0; i < voco::factoryPresets.size(); ++i)
                if (name == stringOf(voco::factoryPresets[i].name)) { idx = int(i) + 1; break; }
        }
        bank.setSelectedId(idx, juce::dontSendNotification);
        const auto display = tree["presetName"].toString();
        bank.setTextWhenNothingSelected(!idx && display.isNotEmpty() ? display : "Choose a preset");
        vibe.setSelectedId(1 + juce::jlimit(0, 2, int(tree["vibe"])), juce::dontSendNotification);
    }
    void timerCallback() override {
        if (processor.stateChanged.exchange(false)) updateBank();
        if (processor.ready.load()) {
            const auto values = processor.learned;
            processor.ready.store(false);
            processor.apply(values);
            auto& tree = processor.state.state;
            tree.setProperty("presetName", "My Voice", &processor.undo);
            tree.setProperty("presetIndexName", "", &processor.undo);
            updateBank();
        }
        const float fraction = processor.progress.load();
        const float hz = processor.hz.load(), peak = processor.level.load();
        status.setText(fraction > 0 ? "Learning   " + juce::String(int(fraction * 100)) + "%"
                   : (hz > 0 ? juce::String(hz, 1) + " Hz" : juce::String("Unvoiced")) +
                     "    /    " + juce::String(juce::Decibels::gainToDecibels(peak), 1) + " dBFS",
                       juce::dontSendNotification);
        learn.setButtonText(fraction > 0 ? "Cancel" : "Learn");
        make.setEnabled(fraction <= 0);
        undo.setEnabled(processor.undo.canUndo());
        redo.setEnabled(processor.undo.canRedo());
    }
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(&p), processor(p), alternate(p.snapshot()) {
        theme.setColour(juce::Slider::trackColourId, juce::Colour(0xff69dfbe));
        theme.setColour(juce::Slider::thumbColourId, juce::Colour(0xffd0fff2));
        theme.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff236857));
        setLookAndFeel(&theme);
        title.setText("VOCOLOCO   /   STUDY", juce::dontSendNotification);
        title.setFont(juce::FontOptions(23.f, juce::Font::bold));
        title.setColour(juce::Label::textColourId, juce::Colour(0xff8be5cd));
        status.setJustificationType(juce::Justification::centredRight);
        for (juce::Component* c : std::initializer_list<juce::Component*>{
            &title, &status, &query, &bank, &vibe, &learn, &make, &undo, &redo, &compare, &openFile, &saveFile})
            addAndMakeVisible(c);
        query.setTextToShowWhenEmpty("Search artists", juce::Colours::lightgrey);
        query.onTextChange = [this] { populate(); };
        query.onReturnKey = [this] { if (bank.getNumItems()) bank.setSelectedItemIndex(0); };
        vibe.addItemList({"Lead", "Hook", "Adlib"}, 1);
        populate();
        alternateName = p.state.state["presetName"].toString();
        alternateFactory = p.state.state["presetIndexName"].toString();
        alternateVibe = p.state.state["vibe"];
        updateBank();
        bank.onChange = vibe.onChange = [this] { pick(); };
        openFile.onClick = [this] { chooseFile(false); };
        saveFile.onClick = [this] { chooseFile(true); };
        learn.onClick = [this] { processor.command = processor.progress.load() > 0 ? -1 : 1; };
        make.onClick = [this] { processor.command = 2; };
        undo.onClick = [this] { processor.undo.undo(); updateBank(); };
        redo.onClick = [this] { processor.undo.redo(); updateBank(); };
        compare.onClick = [this] {
            auto values = processor.snapshot();
            auto& tree = processor.state.state;
            auto name = tree["presetName"].toString();
            auto factoryName = tree["presetIndexName"].toString();
            int variant = tree["vibe"];
            processor.apply(alternate);
            alternate = values;
            tree.setProperty("presetName", alternateName, &processor.undo);
            tree.setProperty("presetIndexName", alternateFactory, &processor.undo);
            tree.setProperty("vibe", alternateVibe, &processor.undo);
            alternateName = name;
            alternateFactory = factoryName;
            alternateVibe = variant;
            comparing = !comparing;
            compare.setButtonText(comparing ? "B / A" : "A / B");
            updateBank();
        };
        const char* names[] = {"Pitch & layers", "Tone & dynamics", "Drive & lo-fi", "Motion", "Space"};
        for (int i = 0; i < 5; ++i) {
            tabs[i].setButtonText(names[i]);
            tabs[i].onClick = [this,i] { page = i; resized(); repaint(); };
            addAndMakeVisible(tabs[i]);
        }
        for (size_t i = 0; i < controls.size(); ++i) {
            controls[i] = std::make_unique<Control>(processor.state, voco::parameters[i]);
            addChildComponent(*controls[i]);
        }
        setSize(900, 628);
        timerCallback();
        startTimerHz(15);
    }
    ~Editor() override { stopTimer(); setLookAndFeel(nullptr); }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff131922));
        g.setColour(juce::Colour(0xff202936));
        g.fillRoundedRectangle(15, 98, 870, 70, 7);
        g.fillRoundedRectangle(15, 225, 870, 388, 7);
    }
    void resized() override {
        title.setBounds(15, 7, 300, 41);
        openFile.setBounds(316, 12, 72, 28);
        saveFile.setBounds(395, 12, 72, 28);
        status.setBounds(498, 7, 386, 41);
        query.setBounds(16, 55, 152, 30);
        bank.setBounds(174, 55, 208, 30);
        vibe.setBounds(388, 55, 94, 30);
        learn.setBounds(498, 55, 68, 30);
        make.setBounds(572, 55, 105, 30);
        undo.setBounds(694, 55, 57, 30);
        redo.setBounds(757, 55, 57, 30);
        compare.setBounds(820, 55, 64, 30);
        for (int i = 0; i < 5; ++i) {
            tabs[i].setBounds(16 + i * 175, 181, 168, 31);
            tabs[i].setToggleState(page == i, juce::dontSendNotification);
        }
        int global = 0, local = 0;
        for (int i = 0; i < int(controls.size()); ++i) {
            const int where = pageOf(i);
            auto& c = controls[size_t(i)];
            c->setVisible(where < 0 || where == page);
            if (where < 0) c->setBounds(18 + global++ * 216, 102, 210, 62);
            if (where == page) {
                c->setBounds(18 + (local % 4) * 216, 227 + (local / 4) * 64, 210, 62);
                ++local;
            }
        }
    }
};
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor; }
