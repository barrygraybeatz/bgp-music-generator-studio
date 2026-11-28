#pragma once
#include "Sampler.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace bgp {
struct LibraryKit {
    juce::String name;
    juce::File directory;
};
class Library {
public:
    Library();
    static juce::Result installFactoryArchive(const juce::File& archive, const juce::File& destination);
    static std::vector<LibraryKit> scan(const juce::File& root);
    std::unique_ptr<Kit> readKit(const juce::File& directory, juce::String& error);
    bool readSample(const juce::File&, Sample&, juce::String& error);
private:
    juce::AudioFormatManager formats;
};
}
