#pragma once

// Included by Plugin.cpp after JUCE and BinaryData.h. All coordinates are in
// the original 380 x 700 component's own space (Canvas constructor 0x3d7c48).
class Washer final : public juce::Component {
    using Point = juce::Point<float>;
    using Colour = juce::Colour;
    using Graphics = juce::Graphics;
    using Transform = juce::AffineTransform;
    using Image = juce::Image;
    using Rect = juce::Rectangle<float>;
    using Stroke = juce::PathStrokeType;

    struct Item {
        Point position, velocity;
        float rotation;
    };
    struct Bubble {
        Point position, velocity;
        float radius = 0, life = 0, angle = 0;
    };
    struct Reaction {
        int first, last;
        juce::uint32 colour;
        const char* a;
        const char* b;
    };

    static constexpr float cx = 154, cy = 421;
    juce::Random rng;
    std::array<Item, 5> load{{
        {{34, 30}, {}, 0}, {{9.094962f, 42}, {}, 1}, {{-29.13422f, 30}, {}, 2},
        {{-24.6817f, 42}, {}, 3}, {{15.92956f, 30}, {}, 4}
    }};
    std::array<Bubble, 48> bubbles{};
    float agitation = 0, time = 0, meter = 0, speed = 0, angle = 0;
    float blink = 2, bounce = 0, knob = 0.5f, scroll = 0, hold = 0, sinceKick = 10;
    bool ecoMode = false;
    int lastParam = -1;
    juce::uint32 lastTick = 0;
    juce::String display{"FEED ME VOCALS"};
    Colour tint{0xff2fd0ff}, target{0xff2fd0ff};
    Point cursor;
    const juce::Font font{panel::font(15.0f)};

    static Image get(const char* data, int bytes) {
        return juce::ImageCache::getFromMemory(data, bytes);
    }
    const Image body = get(BinaryData::washer_png, BinaryData::washer_pngSize);
    const Image eye = get(BinaryData::eye_png, BinaryData::eye_pngSize);
    const Image drum = get(BinaryData::drum_png, BinaryData::drum_pngSize);
    const Image glass = get(BinaryData::glass_png, BinaryData::glass_pngSize);
    const Image dial = get(BinaryData::knobL_png, BinaryData::knobL_pngSize);
    const std::array<Image, 5> icons{{
        get(BinaryData::i_sock_png, BinaryData::i_sock_pngSize),
        get(BinaryData::i_shirt_png, BinaryData::i_shirt_pngSize),
        get(BinaryData::i_mic_png, BinaryData::i_mic_pngSize),
        get(BinaryData::i_duck_png, BinaryData::i_duck_pngSize),
        get(BinaryData::i_note_png, BinaryData::i_note_pngSize)
    }};

    // 0x3cbf20. The burst emanates from the drum rim in body coordinates.
    void burst(int count) {
        if (ecoMode) return;
        for (auto& b : bubbles) {
            if (b.life > 0) continue;
            b.angle = rng.nextFloat() * 6.283f;
            float x = std::cos(b.angle), y = std::sin(b.angle);
            b.position = {cx + x * 78, cy + y * 78};
            b.velocity = {x * (40 + 90 * rng.nextFloat()), y * 60 - 50};
            b.radius = 4 + 11 * rng.nextFloat();
            b.life = 1 + 1.6f * rng.nextFloat();
            if (--count <= 0) break;
        }
    }

    // 0x3c6adc. Two short physics steps apply gravity, wall friction and
    // pairwise repulsion. The five sprites move independently of the drum.
    void tumble(float dt) {
        const float h = 0.5f * std::min(dt, 0.05f);
        for (int step = 0; step < 2; ++step) {
            for (auto& item : load) {
                auto& pos = item.position;
                auto& v = item.velocity;
                v.y += 420 * h;
                const float distance = pos.getDistanceFromOrigin();
                if (distance > 50) {
                    const Point normal = pos / distance, tangent{-normal.y, normal.x};
                    const float outgoing = v.getDotProduct(normal);
                    if (outgoing > 0) v -= normal * (1.35f * outgoing);
                    v += tangent * ((speed * 62 * 0.8f - v.getDotProduct(tangent)) * std::min(1.0f, 9 * h));
                    pos = normal * 50;
                }
                for (const auto& other : load) {
                    if (&other == &item) continue;
                    const Point diff = pos - other.position;
                    const float d = diff.getDistanceFromOrigin();
                    if (d < 27 && d > 0.01f) v += diff * ((27 - d) * 260 * h / d);
                }
                v *= (1 - 0.9f * h);
                pos += v * h;
                item.rotation += (v.x * 0.01f + speed * 0.35f) * h;
            }
        }
    }

    void cable(Graphics& g, float dx, float dy) const {
        const float wiggle = (3 + 16 * agitation) * std::sin(9 * time) * std::min(1.0f, agitation + meter);
        juce::Path path;
        path.startNewSubPath(22, 30);
        path.cubicTo(60, -8 + wiggle, 140, -6 - wiggle, 170 + dx, 150 - dy);
        g.setColour(Colour(0x50000000));
        g.strokePath(path, Stroke(12, Stroke::curved), Transform::translation(5, 7));
        g.setColour(Colour(0xff1d2024));
        g.strokePath(path, Stroke(11, Stroke::curved));
        g.setColour(Colour(0xff555c66));
        g.strokePath(path, Stroke(3, Stroke::curved), Transform::translation(-1.5f, -2));
        if (meter <= 0.01f && agitation <= 0.05f) return;
        const float r = 3 + 4 * std::min(1.0f, meter + agitation * 0.4f);
        const float length = path.getLength();
        for (int i = 0; i < 4; ++i) {
            const Point p = path.getPointAlongPath(length * std::fmod(0.7f * time + i * 0.25f, 1.0f));
            g.setColour(tint.withAlpha(0.35f));
            g.fillEllipse(p.x - 1.8f * r, p.y - 1.8f * r, 3.6f * r, 3.6f * r);
            g.setColour(tint.brighter(0.6f));
            g.fillEllipse(p.x - 0.7f * r, p.y - 0.7f * r, 1.4f * r, 1.4f * r);
        }
    }

    void paintEye(Graphics& g, bool first, float lift) const {
        const float phase = first ? 0.0f : 1.7f, base = first ? 91.0f : 231.0f;
        const float x = base + 1 + 13 * agitation * std::sin(23 * time + phase);
        const float y = 112 + 12 * agitation * std::cos(29 * time + phase) - 0.4f * lift;
        juce::Path spring;
        spring.startNewSubPath(base, 160);
        for (int i = 1; i < 7; ++i) {
            const float f = float(i) / 7;
            spring.lineTo(base + (x - base) * f + (i % 2 ? 8 : -8), 160 + (y + 24 - 160) * f);
        }
        spring.lineTo(x, y + 22);
        g.setColour(Colour(0xff3a4046));
        g.strokePath(spring, Stroke(5, Stroke::curved));
        g.setColour(Colour(0xffdfe6ea));
        g.strokePath(spring, Stroke(2.4f, Stroke::curved), Transform::translation(-0.8f, -0.8f));
        g.drawImage(eye, Rect(x - 36, y - 36, 72, 72));

        Point gaze = cursor - Point(x + 60, y);
        const float d = std::max(1.0f, gaze.getDistanceFromOrigin());
        gaze *= std::min(12.0f, d * 0.08f) / d;
        if (agitation > 0.95f)
            gaze = Point(std::cos(21 * time), std::sin(21 * time)) * 12;
        const float px = x + gaze.x, py = y + gaze.y;
        const float r = 9 + 5 * std::min(1.0f, agitation) + 3 * meter;
        g.setColour(tint.darker(0.35f));
        g.fillEllipse(px - r - 3, py - r - 3, 2 * r + 6, 2 * r + 6);
        g.setColour(Colour(0xff0b0c0e));
        g.fillEllipse(px - r, py - r, 2 * r, 2 * r);
        g.setColour(juce::Colours::white);
        g.fillEllipse(px - 0.6f * r, py - 0.7f * r, 0.65f * r, 0.65f * r);

        const float lid = blink < 0.02f ? 1.0f :
            (agitation > 0.95f ? 0.0f : std::clamp(0.34f - 0.4f * agitation - 0.2f * meter, 0.0f, 1.0f));
        if (lid <= 0.02f) return;
        Graphics::ScopedSaveState clip(g);
        juce::Path circle;
        circle.addEllipse(x - 28, y - 28, 56, 56);
        g.reduceClipRegion(circle);
        g.setGradientFill(juce::ColourGradient(Colour(0xffff7a55), x - 10, y - 28,
                                               Colour(0xffc7381c), x + 12, y + 24, false));
        g.fillEllipse(x - 44, y - 28 - 66 + lid * 56 + 8, 88, 66);
    }

    void controls(Graphics& g) const {
        {
            Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(43, 201, 136, 42);
            g.setFont(font);
            const float width = juce::GlyphArrangement::getStringBounds(font, display).getWidth();
            g.setColour(tint.interpolatedWith(Colour(0xffc8ff3d), 0.6f));
            if (width < 128) g.drawText(display, Rect(43, 201, 136, 30), juce::Justification::centred);
            else {
                const float start = 179 - std::fmod(128 + 85 * scroll, width + 150);
                g.drawText(display, Rect(start, 201, width + 10, 30), juce::Justification::centredLeft);
            }
            const float level = std::max(meter, std::min(1.0f, 0.8f * agitation));
            for (int i = 0; i < 15; ++i) {
                g.setColour(Colour(i > 11 ? 0xffff5a36 : 0xffc8ff3d).withAlpha(i / 15.0f < level ? 1.0f : 0.16f));
                g.fillRect(49.0f + i * 8.4f, 233.0f, 6.0f, 5.0f);
            }
        }
        const int frame = std::clamp(juce::roundToInt(knob * 63), 0, 63), side = dial.getWidth() / 8;
        g.drawImage(dial, 206, 193, 61, 61, frame % 8 * side, frame / 8 * side, side, side);
    }

    static void rotated(Graphics& g, const Image& sprite, float size, float rotation, Point centre) {
        if (!sprite.isValid()) return;
        const float width = float(sprite.getWidth());
        // The water is translucent, the items it flows around are opaque.
        g.setOpacity(1.0f);
        g.drawImageTransformed(sprite, Transform::translation(-0.5f * width, -0.5f * width)
            .scaled(size / width).rotated(rotation).translated(centre.x, centre.y));
    }

    void water(Graphics& g, float height, float amplitude, float frequency, float alpha) const {
        juce::Path wave;
        wave.startNewSubPath(cx - 84, cy + 84);
        const float slope = std::clamp(speed * 0.018f, -0.35f, 0.35f);
        for (int x = -84; x <= 90; x += 6)
            wave.lineTo(cx + x, cy + height + std::sin(x * 0.055f + frequency * time) * amplitude + slope * x);
        wave.lineTo(cx + 90, cy + 84);
        wave.closeSubPath();
        g.setColour(tint.withAlpha(alpha));
        g.fillPath(wave);
    }

    void paintDrum(Graphics& g) const {
        const float activity = std::min(1.0f, agitation);
        {
            Graphics::ScopedSaveState clip(g);
            juce::Path opening;
            opening.addEllipse(cx - 84, cy - 84, 168, 168);
            g.reduceClipRegion(opening);
            rotated(g, drum, 188, angle, {cx + 3, cy - 4});
            g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack, cx, cy - 4,
                                                   Colour(0xc0000000), cx, cy + 92, true));
            g.fillEllipse(cx - 84, cy - 84, 168, 168);
            const float amplitude = 2 + 9 * activity + 8 * meter;
            water(g, 16 - 14 * activity, amplitude, 5, 0.45f);
            for (std::size_t i = 0; i < load.size(); ++i)
                rotated(g, icons[i], 52, load[i].rotation, Point(cx, cy) + load[i].position);
            water(g, 30 - 16 * activity, amplitude, -6.5f, 0.42f);
            for (int i = 0; i < 9; ++i) {
                const float t = std::fmod(time * (0.35f + i * 0.05f) + i * 0.37f, 1.0f);
                const float diameter = 5.0f + 4.0f * (i % 3);
                g.setColour(juce::Colours::white.withAlpha(0.55f * (1 - t)));
                g.drawEllipse(cx - 60 + i * 15, cy + 74 - 78 * t, diameter, diameter, 1.3f);
            }
            if (agitation > 0.02f) {
                g.setColour(juce::Colours::white.withAlpha(std::min(agitation, 0.92f)));
                for (int i = 0; i < 13; ++i) {
                    const float r = 7 + 5 * std::sin(3 * time + i * 2.3f) + 3 * agitation;
                    const float y = cy + 14 - 18 * activity + 3 * std::sin(7 * time + i);
                    g.fillEllipse(cx - 84 + 14 * i - r, y - r, 2 * r, 2 * r);
                }
            }
        }
        g.drawImage(glass, Rect(cx - 88, cy - 88, 176, 176));
    }

    void effects(Graphics& g) {
        if (ecoMode) return;
        if (agitation > 1) {
            g.setColour(Colour(0xffe9ffb0));
            for (float thickness : {2.6f, 1.2f}) {
                juce::Path arc;
                arc.startNewSubPath(120, 112);
                for (int i = 1; i <= 7; ++i)
                    arc.lineTo(float(120 + i * 11), 112 + (rng.nextFloat() - 0.5f) * 44);
                arc.lineTo(206, 112);
                g.strokePath(arc, Stroke(thickness));
            }
        }
        for (const auto& b : bubbles) {
            if (b.life <= 0) continue;
            const float a = std::min(1.0f, 2 * b.life), r = b.radius;
            const float x = b.position.x, y = b.position.y;
            g.setColour(juce::Colours::white.withAlpha(0.2f * a));
            g.fillEllipse(x - r, y - r, 2 * r, 2 * r);
            g.setColour(tint.brighter(0.8f).withAlpha(0.8f * a));
            g.drawEllipse(x - r, y - r, 2 * r, 2 * r, 1.3f);
            g.setColour(juce::Colours::white.withAlpha(0.9f * a));
            g.fillEllipse(x - 0.5f * r, y - 0.6f * r, 0.42f * r, 0.42f * r);
        }
    }

    static bool nearDoor(Point p) {
        return p.getDistanceFrom(Point(cx + 60, cy)) < 118;
    }

public:
    Washer() { setMouseClickGrabsKeyboardFocus(false); }
    std::function<void()> onSpin;

    bool hitTest(int x, int y) override { return x > 64 && y > 60; }

    void mouseMove(const juce::MouseEvent& e) override {
        setMouseCursor(nearDoor(e.position) ? juce::MouseCursor::PointingHandCursor
                                          : juce::MouseCursor::NormalCursor);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (nearDoor(e.position)) {
            if (onSpin) onSpin();
            agitation = 1.7f;
            display = "LOCO SPIN!";
            burst(26);
        } else {
            agitation = std::max(0.9f, agitation);
            display = "HEY! THAT TICKLES";
        }
        scroll = 0;
        repaint();
    }

    void presetLoaded(juce::String name, juce::Colour colour) {
        target = colour;
        agitation = 1.35f;
        speed += 22;
        display = "NOW WASHING: " + name.toUpperCase();
        scroll = 0;
        burst(18);
        bounce = 1;
        lastParam = -1;
        hold = 0.6f;
        repaint();
    }

    // Canvas::timerCallback 0x3c522c, reaction table 0x6d5908.
    void kick(int parameter, float fromNormal, float toNormal) {
        const float delta = toNormal - fromNormal;
        if (parameter == 2 || std::abs(delta) <= 0.0005f) return;
        agitation = std::min(1.8f, agitation + 0.06f + 1.6f * std::abs(delta));
        knob = toNormal;
        speed += 26 * delta + (delta >= 0 ? 0.4f : -0.4f);
        sinceKick = 0;
        if (hold > 0) return;
        static constexpr Reaction reactions[] = {
            {5, 10, 0xff56c8ff, "WASHING NOTES", "SO IN TUNE!"},
            {11, 14, 0xffb98cff, "SHRINK OR GROW?", "WHO IS THAT?!"},
            {15, 20, 0xff7ff0ff, "EXTRA BRIGHT", "SPARKLING CLEAN"},
            {21, 23, 0xffffffff, "NO MORE SSSS", "SMOOTH SSSSILK"},
            {24, 28, 0xffffc93d, "SQUEEZING...", "SQUISH SQUISH"},
            {29, 32, 0xffff4a2b, "HOT WASH!", "IT'S BURNING!"},
            {33, 36, 0xffc79a55, "DIRTY LAUNDRY", "VINTAGE STAINS"},
            {37, 40, 0xff5fe6c4, "WOBBLE WOBBLE", "FABRIC SOFTENER"},
            {41, 45, 0xff3d8bff, "JET WASH!", "WHOOOOSH"},
            {46, 50, 0xffd25cff, "SWIRLY CYCLE", "DIZZY DIZZY"},
            {51, 54, 0xffff9d3d, "SHAKE SHAKE", "BRRRRRRR"},
            {55, 58, 0xffff7ab8, "DOUBLE LOAD", "TWO OF ME!"},
            {59, 64, 0xffff7ab8, "WHOLE FAMILY IN", "THICC LOAD"},
            {65, 71, 0xff2fd0ff, "RINSE... RINSE...", "AGAIN AGAIN"},
            {72, 78, 0xff8fb8ff, "BUBBLE BATH", "DEEP SOAK"},
            {3, 4, 0xffffffff, "SHHHH", "QUIET CYCLE"}
        };
        if (parameter != lastParam) {
            for (const auto& r : reactions) {
                if (r.first <= parameter && parameter <= r.last) {
                    target = Colour(r.colour);
                    display = rng.nextBool() ? r.a : r.b;
                    scroll = 0;
                    break;
                }
            }
        }
        lastParam = parameter;
        if (agitation > 0.5f) burst(2);
    }

    void tick(float level, bool eco) {
        const auto now = juce::Time::getMillisecondCounter();
        const float dt = lastTick == 0 ? 1.0f / 30 : std::clamp(float(now - lastTick) * 0.001f, 0.001f, 0.1f);
        lastTick = now;
        ecoMode = eco;
        time += dt;
        scroll += dt;
        sinceKick += dt;
        hold = std::max(0.0f, hold - dt);
        const float peak = level > 0 ? std::clamp((20 * std::log10(level) + 42) / 42, 0.0f, 1.0f) : 0.0f;
        meter += (peak - meter) * (peak > meter ? 0.5f : 0.12f);
        agitation = std::max(0.0f, agitation - dt * (agitation > 1 ? 0.75f : 0.5f));
        bounce = std::max(0.0f, bounce - 1.6f * dt);
        float desired = 13 * agitation + 2.1f * std::min(1.0f, meter * 2);
        if (speed < 0) desired = -desired;
        speed = std::clamp(speed + (desired - speed) * std::min(1.0f, dt * 2.2f), -32.0f, 32.0f);
        angle = std::fmod(angle + dt * speed, juce::MathConstants<float>::twoPi);
        tint = tint.interpolatedWith(target, std::min(1.0f, dt * 5));
        blink -= dt;
        if (blink < -0.13f) blink = 1.5f + 4 * rng.nextFloat();
        tumble(dt);
        if (agitation > 0.75f && !eco && rng.nextFloat() < agitation * 0.7f) burst(1);
        for (auto& b : bubbles) {
            if (eco) b.life = 0;
            if (b.life <= 0) continue;
            b.life -= dt;
            b.position.x += dt * (b.velocity.x + 14 * std::sin(5 * time + b.angle));
            b.position.y += dt * b.velocity.y;
            b.velocity.y -= dt * 26;
            b.velocity.x *= 1 - dt;
        }
        const auto mouse = getMouseXYRelative().toFloat();
        const bool active = agitation > 0.01f || meter > 0.01f || std::abs(speed) > 0.15f
                         || blink < 0.02f || scroll < 4 || sinceKick < 2 || cursor.getDistanceFrom(mouse) > 2;
        cursor = mouse;
        if (active || wasActive) repaint();
        wasActive = active;
    }

    void paint(Graphics& g) override {
        const float dx = agitation * (3.6f * std::sin(53 * time) + 1.4f * std::sin(31 * time));
        const float dy = 6 * agitation * std::abs(std::sin(17 * time)) + 22 * std::sin(bounce * 3.14159f);
        cable(g, dx, dy);
        const float sy = 1 + agitation * 0.01f * std::sin(17 * time) - (bounce > 0.8f ? 0.03f : 0);
        const float tilt = agitation * 0.013f * std::sin(41 * time);
        g.addTransform(Transform::translation(-155, -665).scaled(2 - sy, sy).rotated(tilt)
                       .translated(215 + dx, 665 - dy));
        g.setImageResamplingQuality(Graphics::mediumResamplingQuality);
        paintEye(g, true, dy);
        paintEye(g, false, dy);
        g.drawImage(body, Rect(0, 0, 330, 690));
        controls(g);
        paintDrum(g);
        effects(g);
    }

private:
    bool wasActive = true;
};
