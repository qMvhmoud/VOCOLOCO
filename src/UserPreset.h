#pragma once
#include "Presets.h"
#include <juce_core/juce_core.h>
#include <cmath>

namespace voco {
// User files contain natural-unit XML attributes. Host sessions are separate.
// Static references: 0x3df7d0, 0x3df830 and 0x3e1df4, 0x3e1f5c.
inline bool globalControl(size_t i) {
    return i == inGain || i == bypass || i == gateOn || i == gateThr ||
           i == key || i == scale || i == limOn;
}
inline juce::XmlElement userPreset(const Params& p) {
    juce::XmlElement xml("VOCOLOCO_PRESET");
    for (size_t i = 0; i < p.size(); ++i)
        if (!globalControl(i))
            xml.setAttribute(juce::String(parameters[i].id.data()), double(p[i]));
    return xml;
}
inline bool readUserPreset(const juce::XmlElement& xml, Params& p) {
    if (!xml.hasTagName("VOCOLOCO_PRESET")) return false;
    for (size_t i = 0; i < p.size(); ++i) {
        if (globalControl(i)) continue;
        const auto& spec = parameters[i];
        const juce::String id(spec.id.data());
        if (!xml.hasAttribute(id)) continue;
        const float value = float(xml.getDoubleAttribute(id, p[i]));
        if (std::isfinite(value)) p[i] = juce::jlimit(spec.minimum, spec.maximum, value);
    }
    return true;
}
} // namespace voco
