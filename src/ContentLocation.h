#pragma once
#include <juce_core/juce_core.h>

namespace bgp {
inline juce::File contentLocationFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("HITMAKER MIDI Generator Studio").getChildFile("content-path.txt");
}
inline juce::File contentRoot() {
    const auto path=contentLocationFile().loadFileAsString().trim();
    return juce::File::isAbsolutePath(path) && juce::File(path).isDirectory() ? juce::File(path) : juce::File{};
}
inline juce::File installedContentArchive() {
   #if JUCE_MAC
    const juce::File shared("/Library/Application Support");
   #else
    const auto shared=juce::File::getSpecialLocation(juce::File::commonApplicationDataDirectory);
   #endif
    return shared.getChildFile("HITMAKER").getChildFile("HITMAKER Content.zip");
}
inline juce::File installedInstrumentFolder() {
    const auto root=contentRoot();
    if (root==juce::File{}) return {};
    const auto instruments=root.getChildFile("Sounds/Instrument Library");
    return instruments.isDirectory() ? instruments : root.getChildFile("Sounds");
}
inline juce::File userContentFolder(const char* name) {
    const auto root=contentRoot();
    if (root==juce::File{}) return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    const auto folder=root.getChildFile("User").getChildFile(name);
    return folder.createDirectory().wasOk() ? folder : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
}
}
