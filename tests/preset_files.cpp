// Run with the path to the exported Voco folder, or use the optional CTest preset_files test.
// Opens each XML file through the same reader as the reconstructed plugin.
#include "UserPreset.h"
#include <iostream>

int main(int argc, char** argv) {
    using namespace voco;
    if (argc != 2) return 2;
    const auto root = juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(argv[1]));
    auto files = root.findChildFiles(juce::File::findFiles, true, "*.voco");
    std::array<std::array<bool,3>,271> seen{};
    if (files.size() != 813) { std::cerr << "Expected 813 files, got " << files.size() << "\n"; return 3; }
    for (const auto& file : files) {
        const auto stem = file.getFileNameWithoutExtension();
        const int index = stem.substring(0,3).getIntValue() - 1;
        const int variant = stem.endsWith(" - Lead") ? 0 : stem.endsWith(" - Hook") ? 1 :
                            stem.endsWith(" - Adlib") ? 2 : -1;
        if (index < 0 || index >= 271 || variant < 0 || seen[index][variant]) return 4;
        seen[index][variant] = true;
        auto raw = juce::parseXML(file);
        auto p = defaults();
        p[key] = 9; p[scale] = 7; p[gateOn] = 1; p[gateThr] = -38;
        p[inGain] = -7; p[limOn] = 0; p[bypass] = 1;
        const auto expected = loadFactory(index, variant, p);
        if (!raw || raw->getNumAttributes() != 73 || !readUserPreset(*raw, p)) return 5;
        for (size_t j = 0; j < p.size(); ++j) {
            const bool stored = raw->hasAttribute(juce::String(parameters[j].id.data()));
            if (stored == globalControl(j) || p[j] != expected[j]) {
                std::cerr << stem << " " << parameters[j].id << " = " << p[j]
                          << " expected " << expected[j] << "\n";
                return 6;
            }
        }
    }
    std::cout << "JUCE verified all 813 presets, 59349 stored values and 5691 preserved controls.\n";
}
