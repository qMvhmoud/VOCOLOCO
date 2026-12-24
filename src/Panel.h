#pragma once

namespace panel {
struct Theme final : juce::LookAndFeel_V4 {
    Theme() {
        setColour(juce::PopupMenu::backgroundColourId, fill);
        setColour(juce::PopupMenu::textColourId, cream);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, lime);
        setColour(juce::PopupMenu::highlightedTextColourId, ink);
        setColour(juce::ScrollBar::thumbColourId, lime.withAlpha(0.55f));
        setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::TextEditor::shadowColourId, juce::Colours::transparentBlack);
        setColour(juce::TextEditor::textColourId, cream);
        setColour(juce::TextEditor::highlightColourId, lime.withAlpha(0.30f));
        setColour(juce::TextEditor::highlightedTextColourId, juce::Colours::white);
        setColour(juce::CaretComponent::caretColourId, lime);
    }
    juce::Font getPopupMenuFont() override { return font(15); }
};

struct Chip final : juce::Button {
    juce::Colour accent = lime;
    Chip() : Button("") { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paintButton(juce::Graphics& g, bool hover, bool down) override {
        const bool active = getToggleState() || down;
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(active ? accent : hover ? line.brighter(0.15f) : fill);
        g.fillRoundedRectangle(r, 8);
        if (!active) {
            g.setColour(line);
            g.drawRoundedRectangle(r, 8, 1);
        }
        g.setColour(active ? ink : hover ? juce::Colours::white : cream);
        g.setFont(font(juce::jmin(14.0f, r.getHeight() * 0.56f)));
        g.drawFittedText(getButtonText(), getLocalBounds().reduced(3, 0),
                         juce::Justification::centred, 1, 0.75f);
    }
};

struct HardKey final : juce::Button {
    const juce::Image image = juce::ImageCache::getFromMemory(BinaryData::button_png,
                                                              BinaryData::button_pngSize);
    HardKey() : Button("") { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void paintButton(juce::Graphics& g, bool, bool down) override {
        const bool pressed = down || getToggleState();
        g.drawImage(image, 0, 0, 46, 34, 0, pressed ? 68 : 0, 92, 68);
        auto label = getLocalBounds().toFloat().translated(pressed ? -0.4f : -1.3f,
                                                           pressed ? 0.8f : 1.8f);
        if (getToggleState()) {
            g.setColour(coral);
            g.fillRoundedRectangle(label.getX() + 5.5f, label.getY() + 7, 35, 20, 4);
        }
        g.setColour(getToggleState() ? cream : ink);
        g.setFont(font(11));
        g.drawText(getButtonText(), label, juce::Justification::centred);
    }
};

// One switch and an equally spaced row of controls per original module.
class Module final : public juce::Component {
public:
    using Field = std::pair<int, const char*>;
    Module(State& state, int switchID, const char* label, std::initializer_list<Field> fields)
        : on(*state.getRawParameterValue(stringOf(voco::parameters[size_t(switchID)].id))),
          toggle(state, switchID, ParamCell::toggle, label) {
        setName(label);
        addAndMakeVisible(toggle);
        for (auto item : fields) {
            auto& cell = controls.emplace_back(std::make_unique<ParamCell>(
                state, item.first, ParamCell::module, item.second));
            addAndMakeVisible(*cell);
        }
        refresh();
    }
    void refresh() {
        const bool next = on.load() > 0.5f;
        if (active == int(next)) return;
        active = int(next);
        for (auto& c : controls) c->setAlpha(next ? 1.f : 0.42f);
        repaint();
    }
    void resized() override {
        auto body = getLocalBounds().reduced(3);
        toggle.setBounds(body.removeFromTop(25));
        if (controls.empty()) return;
        const float width = float(body.getWidth()) / float(controls.size());
        for (size_t i = 0; i < controls.size(); ++i)
            controls[i]->setBounds(body.getX() + int(float(i) * width), body.getY(),
                                   int(width), body.getHeight());
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(fill);
        g.fillRoundedRectangle(r, 10.f);
        g.setColour(active ? lime.withAlpha(0.45f) : line);
        g.drawRoundedRectangle(r, 10.f, 1.f);
    }
private:
    std::atomic<float>& on;
    int active = -1;
    ParamCell toggle;
    std::vector<std::unique_ptr<ParamCell>> controls;
};
} // namespace panel
