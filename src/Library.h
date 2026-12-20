#pragma once
#include "Sampler.h"
#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace bgp {
struct LibraryKit {
    juce::String name;
    juce::File directory;
};
struct RecordedInstrument {
    struct Zone { int pitch; Sample sample; };
    std::vector<Zone> zones;
    std::array<size_t,128> nearest{};
    std::array<double,128> ratios{};
    double play(int pitch,double age,double release,double velocity) const noexcept;
};

using RecordedBank = std::array<RecordedInstrument,synthPresetNames.size()>;

class Library {
public:
    Library();
    static juce::Result installContentArchive(const juce::File& archive,const juce::File& destination);
    static juce::Result installFactoryArchive(const juce::File& archive, const juce::File& destination);
    static std::vector<LibraryKit> scan(const juce::File& root);
    static juce::Array<juce::File> kitAudioFiles(const juce::File& directory,bool includeSubfolders);
    static int padForName(const juce::String& name);
    static juce::File padFile(const juce::File& directory,int pad);
    std::unique_ptr<Kit> readKit(const juce::File& directory, juce::String& error);
    std::unique_ptr<Kit> readUserKit(const juce::File& directory, std::array<juce::File,16>& sources,
                                     juce::String& error);
    std::unique_ptr<RecordedBank> readRecordedBank(const juce::File& root);
    bool readSample(const juce::File&, Sample&, juce::String& error);
    bool readSampleWindow(const juce::File&,Sample&,juce::String& error,double startSeconds,double windowSeconds=10.);
    bool readStemWindow(const juce::File&,Sample&,juce::String& error,double startSeconds,
                        unsigned mask,unsigned& available);

private:
    juce::AudioFormatManager formats;
};
}
