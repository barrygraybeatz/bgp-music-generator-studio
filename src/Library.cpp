#include "Library.h"
#include <cmath>

namespace bgp {
using namespace juce;

Library::Library() { formats.registerBasicFormats(); }

Result Library::installFactoryArchive(const File& archive,const File& destination) {
    const String folderName("Factory Sound Library");
    const auto target=destination.getChildFile(folderName);
    if (!destination.isDirectory() || target.exists() || target.isSymbolicLink())
        return Result::fail("Choose a writable folder without an existing Factory Sound Library.");
    ZipFile zip(archive);
    if (zip.getNumEntries()<3200 || zip.getNumEntries()>4000)
        return Result::fail("Choose the official HITMAKER Factory Sound Library ZIP.");
    const auto staging=destination.getNonexistentChildFile(".hitmaker-install","",false);
    if (auto result=staging.createDirectory(); result.failed()) return result;
    struct Cleanup { File path; ~Cleanup() { path.deleteRecursively(); } } cleanup{staging};
    std::array<char,16384> block{};
    int wavCount=0;
    for (int index=0;index<zip.getNumEntries();++index) {
        const auto* entry=zip.getEntry(index);
        const auto& name=entry->filename;
        const bool directory=name.endsWithChar('/');
        const auto relative=directory ? name.dropLastCharacters(1) : name;
        auto parts=StringArray::fromTokens(relative,"/",{});
        if (!name.startsWith(folderName+"/") || name.containsAnyOf("\\:") || entry->isSymbolicLink
            || parts.size()>4 || parts.contains({}) || parts.contains(".") || parts.contains("..")
            || !std::all_of(parts.begin(),parts.end(),[](const auto& part) { return File::createLegalFileName(part)==part; }))
            return Result::fail("The archive contains an invalid path.");
        if (directory) continue;
        const bool wav=parts.size()==4 && name.endsWithIgnoreCase(".wav");
        if ((!wav && name!=folderName+"/Provenance.txt") || entry->uncompressedSize<=0 || entry->uncompressedSize>(wav ? 300000 : 150000))
            return Result::fail("The archive contains unexpected files.");
        auto file=staging.getChildFile(relative);
        if (file.exists() || file.getParentDirectory().createDirectory().failed())
            return Result::fail("Could not create the library files.");
        std::unique_ptr<InputStream> input(zip.createStreamForEntry(*entry));
        auto output=file.createOutputStream();
        if (!input || !output) return Result::fail("Could not read or write the sound archive.");
        for (auto remaining=entry->uncompressedSize;remaining>0;) {
            const int count=input->read(block.data(),int(jmin<int64>(remaining,int64(block.size()))));
            if (count<=0 || !output->write(block.data(),size_t(count)))
                return Result::fail("A factory sound could not be extracted.");
            remaining-=count;
        }
        output->flush();
        if (output->getStatus().failed() || input->read(block.data(),1)!=0)
            return Result::fail("A factory sound has an invalid length.");
        if (wav) ++wavCount;
    }
    const auto installed=staging.getChildFile(folderName);
    const auto kits=scan(installed);
    if ((kits.size()!=200 && kits.size()!=207) || size_t(wavCount)!=kits.size()*16)
        return Result::fail("The factory sound archive is incomplete.");
    Library library;
    String error;
    for (const auto& kit : kits)
        if (!library.readKit(kit.directory,error)) return Result::fail(error);
    if (target.exists() || target.isSymbolicLink() || !installed.moveFileTo(target))
        return Result::fail("Could not move the factory library into the selected folder.");
    return Result::ok();
}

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
