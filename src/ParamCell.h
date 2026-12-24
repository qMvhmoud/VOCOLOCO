#pragma once

// ParamCell::paint 0x3bf65c and Toggle::paint 0x3c1ddc, VST3 arm64.
// Paint in the original canvas units. The editor scales its entire canvas.
class ParamCell final : public juce::Component {
public:
    enum Style { toggle = -1, mainKnob = 0, module = 1, trim = 2 };

    ParamCell(State& state, int id, int style, juce::String label)
        : parameterID(id), kind(style), caption(std::move(label)),
          spec(voco::parameters[size_t(id)]), parameter(*state.getParameter(stringOf(spec.id))),
          link(parameter, [this](float) { repaint(); }, state.undoManager) {
        setName(stringOf(spec.name));
        setComponentID(stringOf(spec.id));
        setMouseClickGrabsKeyboardFocus(false);
        setMouseCursor(kind == toggle || isChoice() ? juce::MouseCursor::PointingHandCursor
                                                    : juce::MouseCursor::UpDownResizeCursor);
        if (kind == mainKnob) {
            const int enabledID = moduleSwitch(id);
            if (enabledID >= 0) {
                enabled = state.getParameter(stringOf(voco::parameters[size_t(enabledID)].id));
                enabledLink = std::make_unique<juce::ParameterAttachment>(*enabled,
                    [this](float) { repaint(); });
            }
        }
        if (kind != toggle && !isChoice()) {
            sheet = kind == mainKnob
                ? juce::ImageCache::getFromMemory(BinaryData::knobL_png, BinaryData::knobL_pngSize)
                : juce::ImageCache::getFromMemory(BinaryData::knobS_png, BinaryData::knobS_pngSize);
        }
        link.sendInitialUpdate();
    }

    ~ParamCell() override { endDrag(); }

    void paint(juce::Graphics& g) override {
        const auto hot = dragging || isMouseOver();
        const float fraction = parameter.getValue();
        const float centre = float(getWidth()) * 0.5f;
        if (kind == toggle) {
            paintSwitch(g, fraction > 0.5f);
        } else if (kind == mainKnob) {
            paintMain(g, fraction, centre, hot);
        } else if (kind == trim) {
            drawKnob(g, fraction, juce::roundToInt(centre - 19.916666f), 1, 38);
            g.setColour(cream);
            g.setFont(panel::font(11));
            g.drawText(hot ? valueText() : caption, getLocalBounds().removeFromBottom(13),
                       juce::Justification::centred);
        } else {
            paintModule(g, fraction, centre, hot);
        }
    }

    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

    // Mouse events at 0x3be84c–0x3bf658. Choices use a popup. The main
    // controls start a new drag at neutral when their section is off.
    void mouseDown(const juce::MouseEvent& e) override {
        if (kind == toggle || dragging) return;
        if (isChoice()) {
            showChoices();
            return;
        }
        dragFraction = moduleOff() ? parameter.convertTo0to1(juce::jmax(0.0f, spec.minimum))
                                   : parameter.getValue();
        last = e.position;
        dragging = true;
        link.beginGesture();
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (!dragging) return;
        enableModule();
        const auto delta = e.position - last;
        last = e.position;
        const float speed = e.mods.isShiftDown() ? 0.0008f : 0.0055f;
        dragFraction = juce::jlimit(0.0f, 1.0f, dragFraction + (delta.x - delta.y) * speed);
        link.setValueAsPartOfGesture(parameter.convertFrom0to1(dragFraction));
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (kind == toggle)
            link.setValueAsCompleteGesture(parameter.getValue() > 0.5f ? 0.0f : 1.0f);
        endDrag();
    }

    void mouseDoubleClick(const juce::MouseEvent&) override {
        if (isChoice() || kind == toggle) return;
        endDrag();
        link.setValueAsCompleteGesture(spec.initial);
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        if (kind == toggle || wheel.deltaY == 0) {
            juce::Component::mouseWheelMove(e, wheel);
            return;
        }
        if (dragging) return;
        if (isChoice()) {
            const float step = wheel.deltaY > 0 ? -1.0f : 1.0f;
            link.setValueAsCompleteGesture(juce::jlimit(spec.minimum, spec.maximum, value() + step));
        } else {
            link.beginGesture();
            enableModule();
            const auto v = juce::jlimit(0.0f, 1.0f, parameter.getValue() + wheel.deltaY * 0.12f);
            link.setValueAsPartOfGesture(parameter.convertFrom0to1(v));
            link.endGesture();
        }
    }

private:
    // Palette from the look namespace initializers at 0x4086c4–0x408928.
    inline static const juce::Colour lime{0xffc8ff3d}, coral{0xffff5a36}, cream{0xffffeccb},
        ink{0xff24140f}, line{0xff2c453f}, dim{0xff9db8ae};

    static int moduleSwitch(int id) {
        switch (id) {
            case voco::retune: return voco::tuneOn;
            case voco::air:    return voco::eqOn;
            case voco::comp:   return voco::compOn;
            case voco::drive:  return voco::satOn;
            case voco::dblMix: return voco::dblOn;
            case voco::dlyMix: return voco::dlyOn;
            case voco::revMix: return voco::revOn;
            default:           return -1;
        }
    }

    bool moduleOff() const { return enabled != nullptr && enabled->getValue() < 0.5f; }

    void enableModule() {
        if (!moduleOff()) return;
        enabled->beginChangeGesture();
        enabled->setValueNotifyingHost(1.0f);
        enabled->endChangeGesture();
    }

    void endDrag() {
        if (!dragging) return;
        dragging = false;
        link.endGesture();
        repaint();
    }

    bool isChoice() const { return !spec.choices.empty(); }
    float value() const { return parameter.convertFrom0to1(parameter.getValue()); }

    // layout() value formatter at 0x3f6770 plus the suffixes in ParamCell::paint.
    juce::String valueText() const {
        if (isChoice()) return parameter.getCurrentValueAsText();
        const float x = value();
        if (spec.unit == "%") return juce::String(juce::roundToInt(x)) + "%";
        if (spec.unit == "Hz") {
            if (x >= 1000.0f) return juce::String(x / 1000.0f, 1) + "kHz";
            return juce::String(x, x < 10.0f ? 2 : 0) + " Hz";
        }
        auto text = juce::String(x, std::abs(x) < 100.0f ? 1 : 0);
        if (!spec.unit.empty()) text << " " << stringOf(spec.unit);
        return text;
    }

    void showChoices() {
        juce::PopupMenu menu;
        menu.setLookAndFeel(&getLookAndFeel());
        const auto names = juce::StringArray::fromTokens(stringOf(spec.choices), "|", "");
        const int selected = juce::roundToInt(value());
        for (int i = 0; i < names.size(); ++i) {
            if (parameterID == voco::scale && i == 6) menu.addSectionHeader("MAQAMAT");
            menu.addItem(i + 1, names[i], true, i == selected);
        }
        auto options = juce::PopupMenu::Options().withTargetComponent(this)
                                                 .withParentComponent(getTopLevelComponent())
                                                 .withDeletionCheck(*this);
        menu.showMenuAsync(options, [self = juce::Component::SafePointer<ParamCell>(this)](int id) {
            if (self && id > 0) self->link.setValueAsCompleteGesture(float(id - 1));
        });
    }

    void drawKnob(juce::Graphics& g, float fraction, int x, int y, int size) const {
        const int frame = juce::jlimit(0, 63, juce::roundToInt(fraction * 63.0f));
        const int tile = sheet.getWidth() / 8;
        g.setOpacity(1.0f);
        g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        g.drawImage(sheet, x, y, size, size, (frame % 8) * tile, (frame / 8) * tile, tile, tile);
    }

    void paintSwitch(juce::Graphics& g, bool on) const {
        g.setColour(on ? lime : line);
        g.fillRoundedRectangle(6.0f, 5.0f, 28.0f, 15.0f, 7.5f);
        g.setColour(on ? ink : dim);
        g.fillEllipse(on ? 21.0f : 8.0f, 7.0f, 11.0f, 11.0f);
        g.setColour(on ? lime : dim);
        g.setFont(panel::font(15));
        g.drawText(caption, getLocalBounds().withTrimmedLeft(41), juce::Justification::centredLeft);
    }

    void paintMain(juce::Graphics& g, float fraction, float cx, bool hot) const {
        const bool off = moduleOff();
        if (off && spec.minimum >= 0) fraction = 0;
        drawKnob(g, fraction, juce::roundToInt(cx - 47.8f), 4, 92);
        for (int i = 0; i <= 24; ++i) {
            const float angle = juce::degreesToRadians(135.0f + 270.0f * float(i) / 24.0f);
            const bool lit = !off && float(i) / 24.0f <= fraction + 0.001f;
            g.setColour(lit ? coral : juce::Colour(0x40603020));
            g.fillEllipse(cx + 47.0f * std::cos(angle) - 1.8f,
                          48.5f + 47.0f * std::sin(angle) - 1.8f, 3.6f, 3.6f);
        }
        g.setColour(hot ? coral.darker(0.2f) : ink);
        g.setFont(panel::font(15));
        const auto text = hot ? (off ? juce::String("OFF") : valueText()) : caption;
        g.drawText(text, getLocalBounds().removeFromBottom(18), juce::Justification::centred);
    }

    void paintModule(juce::Graphics& g, float fraction, float cx, bool hot) const {
        const float cy = 0.4f * float(getHeight());
        if (isChoice()) {
            const float width = juce::jmin(float(getWidth()) - 4.0f, 74.0f);
            const juce::Rectangle<float> box(cx - width * 0.5f, cy - 14.0f, width, 28.0f);
            g.setColour(hot ? line.brighter(0.2f) : line);
            g.fillRoundedRectangle(box, 7.0f);
            g.setColour(lime);
            g.setFont(panel::font(13.5f));
            g.drawFittedText(valueText(), box.toNearestInt().reduced(3, 0),
                             juce::Justification::centred, 1, 0.75f);
        } else {
            constexpr float start = 2.356f, sweep = 4.712f;
            const bool bipolar = spec.minimum < 0 && spec.maximum > 0 && spec.unit != "%";
            const float neutral = start + sweep * (bipolar ? parameter.convertTo0to1(0.0f) : 0.0f);
            const float angle = start + sweep * fraction;
            const auto arc = [&](float from, float to, juce::Colour colour) {
                juce::Path path;
                path.addCentredArc(cx, cy, 26.0f, 26.0f, 1.5708f, from, to, true);
                g.setColour(colour);
                g.strokePath(path, juce::PathStrokeType(3.2f));
            };
            arc(start, 7.068f, line);
            arc(juce::jmin(neutral, angle), juce::jmax(neutral, angle) + 0.001f, lime);
            drawKnob(g, fraction, juce::roundToInt(cx - 25.812f), juce::roundToInt(cy - 23.6736f), 50);
        }
        g.setFont(panel::font(12));
        g.setColour(cream);
        g.drawFittedText(caption, 0, juce::roundToInt(cy + 30.0f), getWidth(), 14,
                         juce::Justification::centred, 1, 0.8f);
        if (!isChoice()) {
            g.setFont(panel::font(12, false));
            g.setColour(hot ? lime : dim);
            g.drawText(valueText(), juce::Rectangle<float>(0, cy + 43.0f, float(getWidth()), 14),
                       juce::Justification::centred);
        }
    }

    const int parameterID, kind;
    const juce::String caption;
    const voco::Parameter& spec;
    juce::RangedAudioParameter& parameter;
    juce::RangedAudioParameter* enabled = nullptr;
    juce::Image sheet;
    bool dragging = false;
    float dragFraction = 0;
    juce::Point<float> last;
    juce::ParameterAttachment link;
    std::unique_ptr<juce::ParameterAttachment> enabledLink;
};
