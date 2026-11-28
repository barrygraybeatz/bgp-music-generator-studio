#include "Library.h"
#include <cmath>

namespace bgp {
using namespace juce;

Library::Library() { formats.registerBasicFormats(); }

std::vector<LibraryKit> Library::scan(const File& root) {
    std::vector<LibraryKit> kits;
    for (const auto& genre : root.findChildFiles(File::findDirectories, false)) {
        for (const auto& kit : genre.findChildFiles(File::findDirectories, false)) {
            if (kit.findChildFiles(File::findFiles, false, "01 *.wav").size() == 1)
                kits.push_back({genre.getFileName() + " / " + kit.getFileName(), kit});
        }
    }
    std::sort(kits.begin(), kits.end(), [](const auto& a, const auto& b) {
        return a.name.compareNatural(b.name) < 0;
    });
    return kits;
}

bool Library::readSample(const File& file, Sample& sample, String& error) {
    std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader || !std::isfinite(reader->sampleRate) || reader->sampleRate < 8000
        || reader->sampleRate > 192000 || reader->lengthInSamples <= 0
        || reader->lengthInSamples > 10 * reader->sampleRate
        || reader->numChannels < 1 || reader->numChannels > 2) {
        error = "Unsupported or unreadable sample: " + file.getFileName();
        return false;
    }
    const int frames = int(reader->lengthInSamples);
    AudioBuffer<float> audio(int(reader->numChannels), frames);
    if (!reader->read(&audio, 0, frames, 0, true, reader->numChannels == 2)) {
        error = "Could not decode " + file.getFileName();
        return false;
    }
    Sample decoded;
    decoded.rate = reader->sampleRate;
    decoded.mono.resize(size_t(frames));
    const float* left = audio.getReadPointer(0);
    const float* right = audio.getReadPointer(audio.getNumChannels() - 1);
    for (int i = 0; i < frames; ++i) {
        if (!std::isfinite(left[i]) || !std::isfinite(right[i])) {
            error = "Invalid samples in " + file.getFileName();
            return false;
        }
        decoded.mono[size_t(i)] = (left[i] + right[i]) * 0.5f;
    }
    sample = std::move(decoded);
    return true;
}

std::unique_ptr<Kit> Library::readKit(const File& directory, String& error) {
    auto kit = std::make_unique<Kit>();
    for (size_t i = 0; i < kit->pads.size(); ++i) {
        auto matches = directory.findChildFiles(File::findFiles, false,
            String(int(i + 1)).paddedLeft('0', 2) + " *.wav");
        if (matches.size() != 1) {
            error = "Expected one sample for pad " + String(int(i + 1));
            return {};
        }
        if (!readSample(matches[0], kit->pads[i], error)) return {};
    }
    return kit;
}
}
