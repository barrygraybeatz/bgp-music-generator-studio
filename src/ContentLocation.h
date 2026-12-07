#pragma once
#include <juce_core/juce_core.h>

namespace bgp {
inline juce::File contentLocationFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("HITMAKER MIDI Generator Studio").getChildFile("content-path.txt");
}
inline juce::File sharedContentFolder() {
   #if JUCE_MAC
    const juce::File shared("/Library/Application Support");
   #else
    const auto shared=juce::File::getSpecialLocation(juce::File::commonApplicationDataDirectory);
   #endif
    return shared.getChildFile("HITMAKER");
}
inline juce::File contentRoot() {
    const auto path=contentLocationFile().loadFileAsString().trim();
    if (juce::File::isAbsolutePath(path) && juce::File(path).getChildFile("Sounds").isDirectory())
        return juce::File(path);
   #if JUCE_ANDROID
    const auto bundled=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("files/Factory Content");
    if (bundled.getChildFile(".complete").existsAsFile() && bundled.getChildFile("Sounds").isDirectory())
        return bundled;
   #endif
    const auto shared=sharedContentFolder();
    const auto registered=shared.getChildFile("factory-location.txt").loadFileAsString().trim();
    if (juce::File::isAbsolutePath(registered) && juce::File(registered).getChildFile("Sounds").isDirectory())
        return juce::File(registered);
    const auto installed=shared.getChildFile("Factory Content");
    return installed.getChildFile("Sounds").isDirectory() ? installed : juce::File{};
}
inline juce::File installedContentArchive() {
    return sharedContentFolder().getChildFile("HITMAKER Content.zip");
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
    const auto userRoot=root.isAChildOf(sharedContentFolder())
        ? contentLocationFile().getParentDirectory().getChildFile("User")
        : root.getChildFile("User");
    const auto folder=userRoot.getChildFile(name);
    return folder.createDirectory().wasOk() ? folder : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
}
}
