#pragma once

// JUCE components use the reference editor's 1120 x 700 coordinate system.
// The outer editor handles all host resizing in one transform.
class Canvas final : public juce::Component, private juce::Timer {
    struct Settings {
        voco::Params values;
        juce::String name, factory;
        int variant;
    };
    struct SavePanel final : juce::Component {
        juce::TextEditor name;
        panel::Chip save, cancel;
        juce::String title;
        SavePanel() {
            setComponentID("save-panel");
            addAndMakeVisible(name);
            addAndMakeVisible(save);
            addAndMakeVisible(cancel);
            name.setBounds(250,288,316,40);
            name.setFont(panel::font(17));
            name.setJustification(juce::Justification::centredLeft);
            name.setInputRestrictions(80);
            name.setTextToShowWhenEmpty("Preset name", panel::dim);
            save.setButtonText("SAVE");
            save.setToggleState(true, juce::dontSendNotification);
            save.setBounds(250,340,154,34);
            cancel.setButtonText("CANCEL");
            cancel.setBounds(412,340,154,34);
            cancel.onClick = name.onEscapeKey = [this] { setVisible(false); };
        }
        void show(const juce::String& text) {
            title = "Save your preset";
            name.setText(text, false);
            setVisible(true);
            toFront(true);
            if (isShowing()) name.grabKeyboardFocus();
            name.selectAll();
        }
        void paint(juce::Graphics& g) override {
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.fillRoundedRectangle(52,119,711,374,17);
            g.setColour(panel::fill);
            g.fillRoundedRectangle(220,235,376,160,14);
            g.setColour(panel::lime);
            g.drawRoundedRectangle(220,235,376,160,14,1.5f);
            g.setFont(panel::font(19));
            g.drawText(title,235,242,346,40,juce::Justification::centred);
            g.setColour(panel::glass);
            g.fillRoundedRectangle(250,288,316,40,6);
        }
    };
    Processor& proc;
    panel::Theme theme;
    const juce::Image chassis = juce::ImageCache::getFromMemory(BinaryData::chassis_jpg,
                                                               BinaryData::chassis_jpgSize);
    panel::HardKey keys[6];
    panel::Chip tabs[6], variations[3], filters[8], prev, next, lite, make;
    juce::TextEditor search;
    ArtistGrid grid;
    Washer washer;
    SavePanel dialog;
    juce::Array<juce::File> files;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<std::unique_ptr<ParamCell>> knobs;
    std::vector<std::unique_ptr<panel::Module>> pages[6];
    Settings alternate;
    voco::Params previous;
    juce::String heading, subtitle;
    int page = 0, genre = -1, selected = -1, variant = 0;
    static constexpr int genres[] = {-1,0,1,2,3,5,4,99};

    void button(juce::Button& b, const char* text, int x, int y, int w, int h,
                std::function<void()> action) {
        addAndMakeVisible(b);
        b.setName(text);
        b.setComponentID(text);
        b.setButtonText(text);
        b.setBounds(x,y,w,h);
        b.onClick = std::move(action);
    }
    void addModules() {
        using Field = panel::Module::Field;
        auto add = [this](int tab, int x, int y, int width, int id, const char* label,
                          std::initializer_list<Field> fields) {
            auto& m = pages[tab].emplace_back(std::make_unique<panel::Module>(proc.state,id,label,fields));
            addChildComponent(*m);
            m->setBounds(x,y,width,135);
        };
        // Canvas::Canvas 0x3d68b8..0x3d7110. Field numbers index _kParams.
        add(1,60,174,432,5,"TUNE",{{6,"KEY"},{7,"SCALE"},{8,"RETUNE"},{9,"AMOUNT"},{10,"HUMAN"}});
        add(1,498,174,258,11,"VOICE SHIFT",{{12,"PITCH"},{13,"THROAT"},{14,"MIX"}});
        add(1,60,315,432,59,"HARMONY",{{60,"LEFT"},{61,"RIGHT"},{62,"MIX"},{63,"THROAT"},{64,"THICK"}});
        add(1,498,315,258,55,"DOUBLER",{{56,"DETUNE"},{57,"WIDTH"},{58,"MIX"}});
        add(2,60,174,430,15,"EQ",{{16,"LOW CUT"},{17,"BODY"},{18,"MUD"},{19,"PRESENCE"},{20,"AIR"}});
        add(2,496,174,260,21,"DE-ESS",{{22,"AMOUNT"},{23,"FREQ"}});
        add(2,60,315,380,24,"COMPRESSOR",{{25,"AMOUNT"},{26,"ATTACK"},{27,"RELEASE"},{28,"MIX"}});
        add(2,446,315,150,3,"GATE",{{4,"THRESHOLD"}});
        add(2,602,315,154,79,"LIMITER",{});
        add(3,60,174,345,29,"DRIVE",{{30,"TYPE"},{31,"DRIVE"},{32,"MIX"}});
        add(3,411,174,345,33,"LO-FI",{{34,"LOW"},{35,"HIGH"},{36,"CRUSH"}});
        add(3,60,315,696,51,"TREMOLO / PAN / CHOPPER",{{52,"MODE"},{53,"RATE"},{54,"DEPTH"}});
        add(4,60,174,295,37,"CHORUS",{{38,"RATE"},{39,"DEPTH"},{40,"MIX"}});
        add(4,361,174,395,41,"FLANGER",{{42,"RATE"},{43,"DEPTH"},{44,"FEEDBACK"},{45,"MIX"}});
        add(4,60,315,696,46,"PHASER",{{47,"RATE"},{48,"DEPTH"},{49,"FEEDBACK"},{50,"MIX"}});
        add(5,60,174,696,65,"DELAY",{{66,"TIME"},{69,"PING-PONG"},{67,"FEEDBACK"},{68,"TONE"},{71,"DUCK"},{70,"MIX"}});
        add(5,60,315,696,72,"REVERB",{{73,"TYPE"},{74,"SIZE"},{75,"PRE-DELAY"},{76,"TONE"},{78,"DUCK"},{77,"MIX"}});
    }
    void showPage(int index) {
        page = index;
        for (int i = 0; i < 6; ++i) {
            tabs[i].setToggleState(i == page, juce::dontSendNotification);
            for (auto& m : pages[i]) {
                if (i == page) m->refresh();
                m->setVisible(i == page);
            }
        }
        for (auto& b : filters) b.setVisible(!page);
        search.setVisible(!page);
        grid.setVisible(!page);
        make.setVisible(!page);
        repaint();
    }
    Settings current() const {
        auto tree = proc.state.state;
        return {proc.snapshot(), tree.getProperty("presetName", "Default").toString(),
                tree["presetIndexName"].toString(), juce::jlimit(0,2,int(tree["vibe"]))};
    }
    void sync() {
        auto s = current();
        heading = s.name.isEmpty() ? "Default" : s.name;
        subtitle = ArtistGrid::describe(s.values);
        variant = s.variant;
        for (int i = 0; i < 3; ++i) variations[i].setToggleState(i == variant, juce::dontSendNotification);
        selected = -1;
        if (s.factory.isNotEmpty())
            for (size_t i = 0; i < voco::factoryPresets.size(); ++i)
                if (stringOf(voco::factoryPresets[i].name) == s.factory) { selected = int(i); break; }
        grid.select(selected);
        if (selected < 0 && genre == 99)
            for (int i = 0; i < files.size(); ++i)
                if (files[i].getFileNameWithoutExtension() == heading) grid.selectUser(i);
        keys[5].setToggleState(s.values[voco::bypass] > 0.5f, juce::dontSendNotification);
        const bool eco = proc.state.state["lite"];
        lite.setToggleState(eco, juce::dontSendNotification);
        startTimerHz(eco ? 14 : 30);
        for (auto& m : pages[page]) m->refresh();
        repaint(52,119,711,374);
    }
    void apply(const Settings& s, bool animate = true) {
        proc.apply(s.values);
        auto tree = proc.state.state;
        tree.setProperty("presetName", s.name, &proc.undo);
        tree.setProperty("presetIndexName", s.factory, &proc.undo);
        tree.setProperty("vibe", s.variant, &proc.undo);
        proc.state.copyState();
        proc.undo.beginNewTransaction();
        sync();
        if (animate)
            washer.presetLoaded(heading, selected < 0 ? panel::mint :
                panel::genres[voco::factoryPresets[size_t(selected)].category]);
    }
    void pick(int index, int vibe) {
        if (index < 0) {
            auto s = current();
            s.variant = vibe;
            apply(s, false);
            return;
        }
        const auto name = stringOf(voco::factoryPresets[size_t(index)].name);
        apply({voco::loadFactory(size_t(index), vibe, proc.snapshot()), name, name, vibe});
    }
    void undo(bool redo) {
        proc.state.copyState();
        if (redo ? proc.undo.redo() : proc.undo.undo()) sync();
        proc.undo.beginNewTransaction();
    }
    void refresh() {
        for (int i = 0; i < 8; ++i)
            filters[i].setToggleState(genres[i] == genre, juce::dontSendNotification);
        grid.refresh(search.getText(), genre);
        repaint(60,173,520,35);
    }
    static juce::File folder() {
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile("VOCOLOCO Presets");
    }
    void filter(int category) {
        genre = category;
        search.setText({}, false);
        if (genre == 99) {
            files = folder().findChildFiles(juce::File::findFiles, false, "*.voco");
            files.sort();
            juce::StringArray names;
            for (const auto& file : files) names.add(file.getFileNameWithoutExtension());
            grid.setUserPresets(names);
        }
        refresh();
        sync();
    }
    void save() {
        const auto name = juce::File::createLegalFileName(dialog.name.getText().trim());
        if (name.isEmpty() || name == "." || name == "..") {
            dialog.title = "Enter a preset name";
            dialog.repaint();
            return;
        }
        auto dir = folder();
        auto file = dir.getNonexistentChildFile(name, ".voco", true);
        auto s = current();
        if (dir.createDirectory().failed() || !voco::userPreset(s.values).writeTo(file)) {
            dialog.title = "Could not save to Documents";
            dialog.repaint();
            return;
        }
        s.name = file.getFileNameWithoutExtension();
        s.factory.clear();
        dialog.setVisible(false);
        showPage(0);
        filter(99);
        apply(s, false);
    }
    void load(const juce::File& file) {
        auto xml = juce::parseXML(file);
        auto p = proc.snapshot();
        if (xml && voco::readUserPreset(*xml, p))
            apply({p, file.getFileNameWithoutExtension(), {}, 0});
        else {
            sync();
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Cannot open preset", "Choose a VOCOLOCO .voco preset file.");
        }
    }
    void open() {
        chooser = std::make_unique<juce::FileChooser>("Open a VOCOLOCO preset",folder(),"*.voco");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<Canvas>(this)](const juce::FileChooser& fc) {
                if (safe && fc.getResult().existsAsFile()) safe->load(fc.getResult());
            });
    }
    void learn(int mode) {
        proc.command = proc.progress.load() > 0 || proc.command.load() > 0 ? -1 : mode;
    }
    void timerCallback() override {
        if (proc.stateChanged.exchange(false)) {
            alternate = current();
            keys[2].setToggleState(false, juce::dontSendNotification);
            sync();
        }
        if (proc.ready.load()) {
            const auto values = proc.learned;
            proc.ready.store(false);
            apply({values, "My Voice", {}, 0});
        }
        const float fraction = proc.progress.load();
        const bool active = fraction > 0 || proc.command.load() > 0;
        keys[4].setToggleState(active, juce::dontSendNotification);
        keys[4].setButtonText(active ? "STOP" : "LEARN");
        make.setButtonText(active ? "LISTENING   " + juce::String(int(fraction * 100)) + "%" : "MAKE MY PRESET");
        const auto values = proc.snapshot();
        if (values != previous) {
            int count = 0;
            for (size_t i = 0; i < values.size() && count < 4; ++i) {
                if (values[i] == previous[i] || i == voco::bypass) continue;
                auto* param = proc.state.getParameter(stringOf(voco::parameters[i].id));
                washer.kick(int(i), param->convertTo0to1(previous[i]), param->convertTo0to1(values[i]));
                ++count;
            }
            previous = values;
            subtitle = ArtistGrid::describe(values);
            keys[5].setToggleState(values[voco::bypass] > 0.5f, juce::dontSendNotification);
            for (auto& m : pages[page]) m->refresh();
            repaint(134,126,416,40);
        }
        washer.tick(proc.level.load(), lite.getToggleState());
    }
public:
    explicit Canvas(Processor& p) : proc(p), alternate(current()), previous(alternate.values) {
        setComponentID("canvas");
        setLookAndFeel(&theme);
        setOpaque(true);
        button(prev,"<",60,131,30,34,[this]{ grid.step(-1); });
        button(next,">",94,131,30,34,[this]{ grid.step(1); });
        const char* labels[] = {"LEAD","HOOK","ADLIB"};
        for (int i = 0; i < 3; ++i) {
            variations[i].accent = panel::coral;
            button(variations[i],labels[i],560+66*i,133,62,30,[this,i]{ pick(selected,i); });
        }
        const char* tabsText[] = {"ARTISTS","VOICE","TONE","DRIVE","MOTION","SPACE"};
        for (int i = 0; i < 6; ++i)
            button(tabs[i],tabsText[i],60+105*i,457,100,30,[this,i]{ showPage(i); });
        lite.accent = panel::mint;
        button(lite,"LITE",694,457,62,30,[this]{
            proc.state.state.setProperty("lite", !lite.getToggleState(), nullptr);
            sync();
        });
        make.accent = panel::mint;
        make.setToggleState(true, juce::dontSendNotification);
        button(make,"MAKE MY PRESET",586,173,170,35,[this]{ learn(2); });
        const char* genresText[] = {"ALL","ARABIC POP","ENGLISH POP","ARABIC RAP","ENGLISH RAP",
                                    "BACKGROUNDS","LOCO FX","MINE"};
        const int xs[] = {60,108,206,308,404,506,618,694}, widths[] = {44,94,98,92,98,108,72,58};
        for (int i = 0; i < 8; ++i)
            button(filters[i],genresText[i],xs[i],214,widths[i],26,[this,i]{ filter(genres[i]); });
        addAndMakeVisible(search);
        search.setComponentID("search");
        search.setBounds(92,175,390,32);
        search.setFont(panel::font(16,false));
        search.setJustification(juce::Justification::centredLeft);
        search.setTextToShowWhenEmpty("Search any artist...", panel::dim);
        search.onTextChange = [this] {
            if (genre != 99 && search.getText().isNotEmpty()) genre = -1;
            refresh();
        };
        search.onFocusLost = [this]{ repaint(60,173,520,35); };
        search.onEscapeKey = [this]{ search.setText({}); };
        search.onReturnKey = [this] {
            if (grid.firstResult() >= 0) pick(grid.firstResult(), variant);
            else if (grid.firstUserResult() >= 0) load(files[grid.firstUserResult()]);
        };
        addAndMakeVisible(grid);
        grid.setBounds(60,247,698,203);
        grid.onPick = [this](int i){ pick(i,variant); };
        grid.onUserPick = [this](int i){ load(files[i]); };
        grid.onOpenUser = [this]{ open(); };
        button(keys[0],"UNDO",394,58,46,34,[this]{ undo(false); });
        button(keys[1],"REDO",440,58,46,34,[this]{ undo(true); });
        button(keys[2],"A / B",486,58,46,34,[this]{
            auto s = current();
            apply(alternate);
            alternate = std::move(s);
            keys[2].setToggleState(!keys[2].getToggleState(), juce::dontSendNotification);
        });
        button(keys[3],"SAVE",532,58,46,34,[this]{ dialog.show(heading == "Default" ? "" : heading); });
        button(keys[4],"LEARN",578,58,46,34,[this]{ learn(1); });
        button(keys[5],"BYP",624,58,46,34,[this]{
            auto s = current();
            s.values[voco::bypass] = s.values[voco::bypass] > 0.5f ? 0.f : 1.f;
            apply(s,false);
        });
        const int ids[] = {8,20,25,31,58,70,77,0,1};
        const int x[] = {49,154,259,358,458,563,668,680,729};
        const char* names[] = {"TUNE","CLARITY","SQUEEZE","DRIVE","WIDTH","DELAY","REVERB","IN","OUT"};
        for (int i = 0; i < 9; ++i) {
            auto& k = knobs.emplace_back(std::make_unique<ParamCell>(
                proc.state,ids[i],i < 7 ? ParamCell::mainKnob : ParamCell::trim,names[i]));
            addAndMakeVisible(*k);
            if (i < 7) k->setBounds(x[i],533,98,120);
            else k->setBounds(x[i],55,48,52);
        }
        addModules();
        addAndMakeVisible(washer);
        washer.setBounds(740,0,380,700);
        washer.onSpin = [this]{
            pick(juce::Random::getSystemRandom().nextInt(int(voco::factoryPresets.size())), variant);
        };
        addChildComponent(dialog);
        dialog.setBounds(0,0,1120,700);
        dialog.save.onClick = dialog.name.onReturnKey = [this]{ save(); };
        showPage(0);
        refresh();
        sync();
    }
    ~Canvas() override {
        stopTimer();
        setLookAndFeel(nullptr);
    }
    void paint(juce::Graphics& g) override {
        using namespace panel;
        g.drawImage(chassis, getLocalBounds().toFloat());
        g.setColour(cream);
        g.setFont(font(12));
        g.drawFittedText("by sman",348,79,46,16,juce::Justification::centredLeft,1);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17302b),300,150,glass,620,480,false));
        g.fillRoundedRectangle(52,119,711,374,17);
        g.setColour(juce::Colours::white);
        g.setFont(panel::headingFont());
        g.drawText(heading,134,126,416,25,juce::Justification::centredLeft);
        g.setFont(font(12,false));
        g.setColour(mint);
        g.drawText(subtitle,135,150,416,15,juce::Justification::centredLeft);
        if (page) return;
        g.setColour(fill);
        g.fillRoundedRectangle(60,173,520,35,9);
        g.setColour(search.hasKeyboardFocus(true) ? lime : line);
        g.drawRoundedRectangle(60,173,520,35,9,1);
        g.setColour(lime);
        g.drawEllipse(71,183,11,11,1.8f);
        g.drawLine(80.5f,192.5f,86,198,1.8f);
        g.setColour(dim);
        g.setFont(font(12));
        g.drawText(juce::String(grid.resultCount()) + (genre == 99 ? " saved" : " presets"),
                   482,173,88,35,juce::Justification::centredRight);
    }
    void paintOverChildren(juce::Graphics& g) override {
        if (dialog.isVisible()) return;
        juce::Path sheen;
        sheen.addRoundedRectangle(54,120.5f,707,44,16,16,true,true,false,false);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0x12ffffff),54,120,
                                              juce::Colours::transparentWhite,54,164,false));
        g.fillPath(sheen);
    }
};
