#pragma once

// Colours from look::* and the two button states in button.png.
namespace panel {
inline const juce::Colour lime{0xffc8ff3d}, coral{0xffff5a36}, cream{0xffffeccb},
    ink{0xff24140f}, mint{0xff5fe6c4}, glass{0xff0a1514}, fill{0xff13221f},
    line{0xff2c453f}, dim{0xff9db8ae};
inline const juce::Colour genres[] = { juce::Colour(0xffffc93d), juce::Colour(0xffff7ab8),
    juce::Colour(0xff4fe0a0), juce::Colour(0xffff6b45), juce::Colour(0xffb98cff),
    juce::Colour(0xff56c8ff) };

inline juce::Font font(float height, bool bold = true) {
    const auto style = bold ? juce::Font::bold : juce::Font::plain;
   #if JUCE_MAC
    return juce::Font(juce::FontOptions("DIN Alternate", height, style));
   #elif JUCE_WINDOWS
    // A native Windows face with both Latin and Arabic glyphs.
    return juce::Font(juce::FontOptions("Arial", height, style));
   #else
    return juce::Font(juce::FontOptions(height, style));
   #endif
}
inline juce::Font headingFont() {
   #if JUCE_MAC
    return juce::Font(juce::FontOptions("Arial Black", 21, 0));
   #else
    return font(20);
   #endif
}
} // namespace panel
