// Host adapter for the reconstructed engine and the 1120 x 700 editor.
// The host identity is deliberately separate from the installed product.
#include <juce_audio_utils/juce_audio_utils.h>
#include "BinaryData.h"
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
        state.copyState(); // flush any asynchronous parameter edits before grouping this change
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
                undo.clearUndoHistory();
                stateChanged = true;
            }
    }
};

#include "Palette.h"
#include "ParamCell.h"
#include "ArtistGrid.h"
#include "Washer.h"
#include "Panel.h"
#include "Canvas.h"

class Editor final : public juce::AudioProcessorEditor {
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(&p), processor(p), canvas(p) {
        setOpaque(true);
        canvas.setSize(1120, 700);
        addAndMakeVisible(canvas);
        setResizable(true, true);
        getConstrainer()->setFixedAspectRatio(1.6);
        setResizeLimits(672, 420, 2240, 1400);
        auto scale = juce::jlimit(0.6f, 2.0f, float(p.state.state.getProperty("uiScale", 1.0f)));
        if (auto* primary = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            scale = juce::jmax(0.6f, juce::jmin(scale, 0.95f * primary->userArea.getWidth() / 1120,
                                                0.95f * primary->userArea.getHeight() / 700));
        setSize(juce::roundToInt(1120 * scale), juce::roundToInt(700 * scale));
        rememberSize = true;
    }
    void resized() override {
        const auto scale = std::min(getWidth() / 1120.0f, getHeight() / 700.0f);
        if (scale <= 0) return;
        canvas.setTransform(juce::AffineTransform::scale(scale).translated(
            0.5f * (getWidth() - 1120 * scale), 0.5f * (getHeight() - 700 * scale)));
        if (rememberSize) processor.state.state.setProperty("uiScale", scale, nullptr);
    }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colours::black); }
private:
    Processor& processor;
    Canvas canvas;
    bool rememberSize = false;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor; }
