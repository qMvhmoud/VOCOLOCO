#pragma once

// Included by Plugin.cpp inside its anonymous namespace. The original creates
// its viewport in Canvas. This wrapper keeps the viewport and its child together.
class ArtistGrid final : public juce::Component {
public:
    std::function<void(int)> onPick, onUserPick;
    std::function<void()> onOpenUser;

    ArtistGrid() : cards(*this) {
        addAndMakeVisible(viewport);
        viewport.setViewedComponent(&cards, false);
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollBarThickness(8);
        refresh({}, -1);
    }

    void resized() override { viewport.setBounds(getLocalBounds()); }

    void setUserPresets(juce::StringArray names) {
        userNames = std::move(names);
        if (category == mine)
            refresh(query, mine);
    }

    void refresh(juce::String search, int filter) {
        query = search.trim();
        category = filter;
        cards.rows.clear();
        if (filter == mine) {
            for (int i = 0; i < userNames.size(); ++i) {
                // User filenames use substring search, without fuzzy ranking.
                const auto name = userNames[i].toStdString();
                if (query.isNotEmpty() &&
                    voco::matchScore({0, name, {}, {}, 0.0f}, query.toStdString()) < 800)
                    continue;
                cards.rows.push_back({userNames[i], "My preset", i, mine});
            }
            // Optional wrapper action for loading .voco files from other folders.
            if (onOpenUser && query.isEmpty())
                cards.rows.push_back({"OPEN .VOCO", "Choose a preset file", -1, mine});
            cards.emptyText = "No saved presets yet. Dial a sound and press SAVE.";
        } else {
            const auto term = query.toStdString();
            std::vector<std::pair<int, int>> order;
            for (std::size_t i = 0; i < voco::factoryPresets.size(); ++i) {
                const auto& item = voco::factoryPresets[i];
                // Canvas::refresh 0x3da42c removes the category filter when typing.
                if (term.empty() && filter >= 0 && item.category != filter)
                    continue;
                const int score = voco::matchScore(item, term);
                if (score > 0)
                    order.emplace_back(-score, int(i));
            }
            // Equal scores retain the original table order.
            std::sort(order.begin(), order.end());
            for (const auto& entry : order)
                cards.rows.push_back(bank()[std::size_t(entry.second)]);
            cards.emptyText = "No artist called \"" + query
                            + "\" yet. Pick the closest one, tweak it, then press SAVE.";
        }
        cards.hover(-1);
        // 0x3db5ec..0x3db68c. Content is ten pixels narrower than its viewport.
        cards.setSize(688, std::max(90, 44 * ((int(cards.rows.size()) + 2) / 3)));
        viewport.setViewPosition(0, 0);
        cards.repaint();
    }

    void select(int index) {
        selected = index;
        selectedUser.clear();
        cards.repaint();
    }

    void selectUser(int index) {
        selected = -1;
        selectedUser = userNames[index];
        cards.repaint();
    }

    int firstResult() const {
        return category == mine || cards.rows.empty() ? -1 : cards.rows.front().index;
    }
    int firstUserResult() const {
        return category != mine || cards.rows.empty() ? -1 : cards.rows.front().index;
    }

    int resultCount() const {
        return int(cards.rows.size()) - int(category == mine && onOpenUser && query.isEmpty());
    }
    void step(int direction) {
        const int count = resultCount();
        if (count < 1) return;
        int pos = direction < 0 ? 0 : -1;
        for (int i = 0; i < count; ++i) {
            const auto& row = cards.rows[size_t(i)];
            if (category == mine ? row.name == selectedUser : row.index == selected) {
                pos = i;
                break;
            }
        }
        const int next = (pos + direction + count) % count;
        const auto box = cards.boundsFor(next);
        if (!viewport.getViewArea().contains(box))
            viewport.setViewPosition(0, box.getY() - 44);
        pick(cards.rows[size_t(next)]);
    }

private:
    static constexpr int mine = 99;
    struct Row {
        juce::String name, subtitle;
        int index, genre;
    };

public:
    // describe() 0x3f8c64 builds subtitles from the unmodified factory settings.
    static juce::String describe(const voco::Params& p) {
        auto choice = [&](voco::Param id) {
            const auto labels = stringOf(voco::parameters[id].choices);
            return juce::StringArray::fromTokens(labels, "|", "")[int(p[id])];
        };
        juce::StringArray parts;
        if (p[voco::tuneOn] > 0.5f) {
            const float speed = p[voco::retune];
            parts.add(speed >= 85 ? "Hard tune" : speed >= 55 ? "Tight tune"
                      : speed >= 20 ? "Soft tune" : "Natural");
        }
        if (p[voco::voiceOn] > 0.5f) parts.add("Voice shift");
        if (p[voco::harOn] > 0.5f)   parts.add("Harmony");
        if (p[voco::satOn] > 0.5f)   parts.add(choice(voco::satType));
        if (p[voco::lofiOn] > 0.5f)  parts.add("Lo-fi");
        if (p[voco::flaOn] > 0.5f)   parts.add("Flanger");
        if (p[voco::phaOn] > 0.5f)   parts.add("Phaser");
        if (p[voco::choOn] > 0.5f)   parts.add("Chorus");
        if (p[voco::treOn] > 0.5f)   parts.add(choice(voco::treMode));
        if (p[voco::dlyOn] > 0.5f)   parts.add(choice(voco::dlyTime) + " delay");
        if (p[voco::revOn] > 0.5f)   parts.add(choice(voco::revType));
        return parts.joinIntoString(" / ");
    }

private:
    static const std::vector<Row>& bank() {
        static const auto rows = [] {
            std::vector<Row> result;
            for (std::size_t i = 0; i < voco::factoryPresets.size(); ++i) {
                const auto& item = voco::factoryPresets[i];
                result.push_back({stringOf(item.name), describe(voco::loadFactory(i)), int(i), item.category});
            }
            return result;
        }();
        return rows;
    }

    void pick(const Row& row) {
        const int index = row.index;
        if (index < 0) {
            if (onOpenUser) onOpenUser();
        } else if (row.genre == mine) {
            selectUser(index);
            if (onUserPick) onUserPick(index);
        } else {
            select(index);
            if (onPick) onPick(index);
        }
    }

    struct Cards final : juce::Component {
        ArtistGrid& owner;
        std::vector<Row> rows;
        juce::String emptyText;
        int hovered = -1;
        explicit Cards(ArtistGrid& grid) : owner(grid) {}

        // ArtistGrid::paint 0x3cc578 and mouseUp 0x3cc478 share the same bounds.
        juce::Rectangle<int> boundsFor(int i) const {
            const int stride = getWidth() / 3;
            return {(i % 3) * stride, (i / 3) * 44, stride - 6, 40};
        }
        int hit(juce::Point<int> p) const {
            const int stride = getWidth() / 3;
            if (stride <= 6 || !getLocalBounds().contains(p))
                return -1;
            const int i = (p.y / 44) * 3 + p.x / stride;
            return i < int(rows.size()) && boundsFor(i).contains(p) ? i : -1;
        }
        void hover(int i) {
            if (hovered == i) return;
            hovered = i;
            setMouseCursor(i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
        void mouseMove(const juce::MouseEvent& e) override { hover(hit(e.getPosition())); }
        void mouseExit(const juce::MouseEvent&) override { hover(-1); }
        void mouseUp(const juce::MouseEvent& e) override {
            const int i = hit(e.getPosition());
            if (i >= 0 && e.getDistanceFromDragStart() <= 6)
                owner.pick(rows[std::size_t(i)]);
        }

        void paint(juce::Graphics& g) override {
            if (rows.empty()) {
                g.setColour(juce::Colour(0xffffeccb));
                g.setFont(panel::font(16, true));
                g.drawFittedText(emptyText, 0, 0, getWidth(), 80, juce::Justification::centred, 3);
                return;
            }
            // 0x68e1f0 is indexed by category ID, independent of chip order.
            static constexpr unsigned colours[] = {
                0xffffc93d, 0xffff7ab8, 0xff4fe0a0, 0xffff6b45, 0xffb98cff, 0xff56c8ff
            };
            const juce::Colour lime(0xffc8ff3d), ink(0xff24140f);
            const auto clip = g.getClipBounds();
            for (int i = 0; i < int(rows.size()); ++i) {
                const auto box = boundsFor(i);
                if (!box.intersects(clip)) continue;
                const auto& row = rows[std::size_t(i)];
                const bool user = row.genre == mine;
                const bool active = row.index >= 0 &&
                    (user ? row.name == owner.selectedUser : row.index == owner.selected);
                const auto dot = user ? lime : juce::Colour(colours[row.genre]);
                g.setColour(active ? lime : juce::Colour(i == hovered ? 0xff2c453f : 0xff13221f));
                g.fillRoundedRectangle(box.toFloat(), 8);
                g.setColour(active ? ink : dot);
                g.fillEllipse(float(box.getX() + 9), float(box.getY() + 9), 7, 7);
                g.setColour(active ? ink : juce::Colours::white);
                g.setFont(panel::font(15.5f, true));
                g.drawText(row.name, box.getX() + 22, box.getY() + 3, box.getWidth() - 26, 19,
                           juce::Justification::centredLeft, true);
                g.setColour(active ? ink.withAlpha(0.8f) : juce::Colour(0xff9db8ae));
                g.setFont(panel::font(11, false));
                g.drawText(row.subtitle, box.getX() + 22, box.getY() + 21, box.getWidth() - 28, 14,
                           juce::Justification::centredLeft, true);
            }
        }
    };

    int category = -1, selected = -1;
    juce::String query, selectedUser;
    juce::StringArray userNames;
    Cards cards;
    juce::Viewport viewport;
};
