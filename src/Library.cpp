#include <numeric>
#include "Library.h"
#include <cmath>

namespace bgp {
using namespace juce;

Library::Library() { formats.registerBasicFormats(); }

Result Library::installContentArchive(const File& archive,const File& destination) {
    const auto target=destination.getChildFile("HITMAKER Content");
    if (target.exists() || target.isSymbolicLink())
        return Result::fail("Choose a folder without an existing HITMAKER Content library.");
    ZipFile zip(archive);
    if (zip.getNumEntries()<3200 || zip.getNumEntries()>25000)
        return Result::fail("The HITMAKER content archive is incomplete.");
    const auto stage=destination.getNonexistentChildFile(".hitmaker-content","",false);
    if (auto result=stage.createDirectory(); result.failed()) return result;
    struct Cleanup { File file; ~Cleanup() { file.deleteRecursively(); } } cleanup{stage};
    int64 total=0;
    for (int i=0;i<zip.getNumEntries();++i) {
        const auto* entry=zip.getEntry(i);
        const auto name=entry->filename;
        auto parts=StringArray::fromTokens(name,"/",{});
        if (entry->isSymbolicLink || name.containsAnyOf("\\:") || parts.size()<2 || parts.size()>8 ||
            parts.contains({}) || parts.contains(".") || parts.contains("..") ||
            (parts[0]!="Sounds" && parts[0]!="Presets" && parts[0]!="MIDIs") ||
            entry->uncompressedSize<0 || entry->uncompressedSize>64*1024*1024 ||
            (total+=entry->uncompressedSize)>int64(4)*1024*1024*1024)
            return Result::fail("The installer contains an invalid content entry.");
        const auto output=stage.getChildFile(name);
        if (output.exists() || zip.uncompressEntry(i,stage,false).failed() ||
            !output.existsAsFile() || output.getSize()!=entry->uncompressedSize)
            return Result::fail("Could not extract "+name);
    }
    if (!stage.getChildFile("Sounds").isDirectory() || !stage.getChildFile("MIDIs").isDirectory() ||
        !stage.getChildFile("Presets").getChildFile("Factory Synthesis.json").existsAsFile() ||
        stage.getChildFile("User/Presets").createDirectory().failed() ||
        stage.getChildFile("User/MIDIs").createDirectory().failed())
        return Result::fail("The installer could not prepare all content folders.");
    if (target.exists() || !stage.moveFileTo(target))
        return Result::fail("Could not move the content into the selected folder.");
    return Result::ok();
}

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
    int drumWavCount=0, recordedWavCount=0;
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
        const bool recorded=parts[1]=="Recorded Instruments";
        const bool wav=parts.size()==4 && name.endsWithIgnoreCase(".wav");
        const bool metadata=name==folderName+"/Provenance.txt" ||
            (parts.size()==2 && parts[1].startsWith("606-") && parts[1].endsWith(".txt")) ||
            (parts.size()==2 && parts[1].startsWith("Pearl-Studio-") && parts[1].endsWith(".txt")) ||
            (recorded && parts.size()==3 && (parts[2].endsWith(".txt") || parts[2].endsWith(".tsv") || parts[2].endsWith(".md")));
        const auto limit=wav ? (recorded || parts[1]=="Live Acoustic" ? 900000 : 300000) : 150000;
        if ((!wav && !metadata) || entry->uncompressedSize<=0 || entry->uncompressedSize>limit)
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
        if (wav) ++(recorded ? recordedWavCount : drumWavCount);
    }
    const auto installed=staging.getChildFile(folderName);
    const auto kits=scan(installed);
    const bool validDrums=recordedWavCount==0 ? (kits.size()==200 || kits.size()==207) : kits.size()==211;
    if (!validDrums || size_t(drumWavCount)!=kits.size()*16)
        return Result::fail("The factory sound archive is incomplete.");
    Library library;
    String error;
    for (const auto& kit : kits)
        if (!library.readKit(kit.directory,error)) return Result::fail(error);
    if (recordedWavCount>0) {
        const auto bank=library.readRecordedBank(installed);
        int instruments=0, zones=0;
        if (bank) for (const auto& instrument:*bank) {
            if (instrument.zones.size()>=3) ++instruments;
            zones+=int(instrument.zones.size());
        }
        if (instruments!=29 || zones!=recordedWavCount)
            return Result::fail("The recorded instrument bank is incomplete or unreadable.");
    }
    if (target.exists() || target.isSymbolicLink() || !installed.moveFileTo(target))
        return Result::fail("Could not move the factory library into the selected folder.");
    return Result::ok();
}

std::vector<LibraryKit> Library::scan(const File& root) {
    std::vector<LibraryKit> kits;
    for (const auto& genre : root.findChildFiles(File::findDirectories, false)) {
        for (const auto& kit : genre.findChildFiles(File::findDirectories, false)) {
            if (kit.findChildFiles(File::findFiles, false, "01 *.wav").size() != 1) continue;
            const auto folderName=kit.getFileName();
            const auto displayName=genre.getFileName()=="29 Lo-Fi" && folderName=="Kit 0 - Beryl"
                ? String("Kit 0 - Dusty Lo-Fi") : folderName;
            kits.push_back({genre.getFileName() + " / " + displayName, kit});
        }
    }
    std::sort(kits.begin(), kits.end(), [](const auto& a, const auto& b) {
        return a.name.compareNatural(b.name) < 0;
    });
    return kits;
}

double RecordedInstrument::play(int pitch,double age,double release,double velocity) const noexcept {
    const auto& zone=zones[nearest[size_t(pitch)]];
    const auto sourceAge=age*ratios[size_t(pitch)];
    const auto remaining=double(zone.sample.mono.size())/zone.sample.rate-sourceAge;
    const auto fade=std::min({1.0,sourceAge/.004,std::max(0.0,remaining/.015),std::max(0.0,1-release/.14)});
    return .42*zone.sample.at(sourceAge)*velocity*fade;
}

std::unique_ptr<RecordedBank> Library::readRecordedBank(const File& root) {
    const auto folder=root.getChildFile("Recorded Instruments");
    if (!folder.isDirectory()) return {};
    auto bank=std::make_unique<RecordedBank>();
    for (size_t preset=0;preset<bank->size();++preset) {
        auto& instrument=(*bank)[preset];
        auto instrumentFolder=folder.getChildFile(synthPresetNames[preset]);
        if (!instrumentFolder.isDirectory()) {
            // Installed sample packs may still use their original folder names.
            constexpr const char* legacyOrgans[]{"Unitra Full Organ","Unitra Tremolo Organ","Unitra Bass Organ"};
            if (preset>=firstUnitraPreset && preset<firstUnitraPreset+std::size(legacyOrgans))
                instrumentFolder=folder.getChildFile(legacyOrgans[preset-firstUnitraPreset]);
            else if (preset==22)
                instrumentFolder=folder.getChildFile("Rhodes Velvet");
        }
        for (const auto& file:instrumentFolder.findChildFiles(File::findFiles,false,"*.wav")) {
            const auto name=file.getFileNameWithoutExtension();
            if (name.isEmpty() || !name.containsOnly("0123456789") || name.length()>3) continue;
            const int pitch=name.getIntValue();
            if (pitch>127 || instrument.zones.size()>=128) continue;
            String error;
            Sample sample;
            if (readSample(file,sample,error)) instrument.zones.push_back({pitch,std::move(sample)});
        }
        if (instrument.zones.empty()) continue;
        for (int pitch=0;pitch<128;++pitch) {
            const auto closest=std::min_element(instrument.zones.begin(),instrument.zones.end(),
                [pitch](const auto& a,const auto& b) { return std::abs(a.pitch-pitch)<std::abs(b.pitch-pitch); });
            instrument.nearest[size_t(pitch)]=size_t(closest-instrument.zones.begin());
            instrument.ratios[size_t(pitch)]=std::exp2((pitch-closest->pitch)/12.0);
        }
    }
    return bank;
}

bool Library::readSample(const File& file,Sample& sample,String& error) {
    return readSampleWindow(file,sample,error,-1.);
}

bool Library::readSampleWindow(const File& file,Sample& sample,String& error,double startSeconds,double windowSeconds) {
    std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader || !std::isfinite(reader->sampleRate) || reader->sampleRate < 8000
        || reader->sampleRate > 192000 || reader->lengthInSamples <= 0
        || !std::isfinite(startSeconds)
        || (startSeconds<0 && reader->lengthInSamples > 10 * reader->sampleRate)
        || reader->numChannels < 1 || reader->numChannels > 2) {
        error = "Unsupported or unreadable sample: " + file.getFileName();
        return false;
    }
    const auto start=juce::int64(std::clamp(startSeconds,0.,1.e7)*reader->sampleRate);
    const auto remaining=reader->lengthInSamples-start;
    if (remaining<=0) { error="No more audio in "+file.getFileName(); return false; }
    const int frames=int(std::min(remaining,juce::int64(std::clamp(windowSeconds,10.,60.)*reader->sampleRate)));
    AudioBuffer<float> audio(int(reader->numChannels), frames);
    if (!reader->read(&audio, 0, frames, start, true, reader->numChannels == 2)) {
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

bool Library::readStemWindow(const File& folder,Sample& sample,String& error,double offset,
                             unsigned mask,unsigned& available) {
    constexpr std::array<const char*,4> names{"vocals","drums","bass","music"};
    const auto files=folder.findChildFiles(File::findFiles,false,"*.wav;*.aif;*.aiff");
    Sample combined;
    unsigned found=0;
    for (const auto& file:files) {
        const auto name=file.getFileNameWithoutExtension().trim();
        auto stem=std::find_if(names.begin(),names.end(),[&](const auto* entry) { return name.equalsIgnoreCase(entry); });
        if (stem==names.end() && (name.equalsIgnoreCase("other") || name.equalsIgnoreCase("instrumental")))
            stem=names.begin()+3;
        if (stem==names.end()) continue;
        const auto bit=1u<<unsigned(stem-names.begin());
        if (found & bit) {
            error="Keep only one file per stem in the folder.";
            return false;
        }
        Sample decoded;
        if (!readSampleWindow(file,decoded,error,offset)) return false;
        if (found && (decoded.rate!=combined.rate || decoded.mono.size()!=combined.mono.size())) {
            error="Use aligned stems with the same sample rate and duration.";
            return false;
        }
        if (!found) {
            combined.rate=decoded.rate;
            combined.mono.assign(decoded.mono.size(),0.f);
        }
        found|=bit;
        if (mask & bit)
            for (size_t frame=0;frame<combined.mono.size();++frame) combined.mono[frame]+=decoded.mono[frame];
    }
    if (!found) {
        error="Name your aligned stems vocals, drums, bass and music.";
        return false;
    }
    const auto peak=std::accumulate(combined.mono.begin(),combined.mono.end(),1.f,
        [](float value,float frame) { return std::max(value,std::abs(frame)); });
    if (peak>1.f) for (auto& frame:combined.mono) frame/=peak;
    sample=std::move(combined);
    available=found;
    return true;
}

File Library::padFile(const File& directory,int pad) {
    const auto matches=directory.findChildFiles(File::findFiles,false,
        String(pad+1).paddedLeft('0',2)+" *.wav");
    return matches.size()==1 ? matches[0] : File{};
}

// Match the same pad role across factory kits while keeping the kit's accent balance.
static void levelFactoryPad(Sample& sample,size_t pad) {
    if (sample.mono.empty()) return;
    constexpr std::array<double,16> targets{
        .22,.17,.145,.075,.085,.10,.15,.14,.095,.075,.10,.10,.10,.09,.085,.19};
    const auto count=std::min(sample.mono.size(),size_t(sample.rate*.25));
    if (count==0) return;
    double peak=0,power=0;
    for (size_t i=0;i<sample.mono.size();++i) {
        const double value=sample.mono[i];
        peak=std::max(peak,std::abs(value));
        if (i<count) power+=value*value;
    }
    if (peak<.001 || power==0) return;
    const double gain=std::min(.88/peak,std::clamp(targets[pad]/std::sqrt(power/count),.25,4.));
    for (auto& frame : sample.mono) frame=float(frame*gain);
}

std::unique_ptr<Kit> Library::readKit(const File& directory, String& error) {
    if (directory.getFileName()=="Starter Kit" && directory.getParentDirectory().getFileName()=="Starter"
        && directory.getParentDirectory().getParentDirectory().getFileName()=="Sounds") {
        std::array<File,16> sources;
        return readUserKit(directory,sources,error);
    }
    auto kit = std::make_unique<Kit>();
    for (size_t i = 0; i < kit->pads.size(); ++i) {
        const auto source=padFile(directory,int(i));
        if (source==File{}) {
            error = "Expected one sample for pad " + String(int(i + 1));
            return {};
        }
        if (!readSample(source, kit->pads[i], error)) return {};
        levelFactoryPad(kit->pads[i],i);
    }
    return kit;
}

Array<File> Library::kitAudioFiles(const File& directory,bool includeSubfolders) {
    Array<File> files;
    const auto add=[&](const File& folder) {
        for (const auto& file:folder.findChildFiles(File::findFiles,false))
            if (file.hasFileExtension("wav;aif;aiff")) files.add(file);
    };
    add(directory);
    if (includeSubfolders)
        for (const auto& child:directory.findChildFiles(File::findDirectories,false))
            if (!child.isSymbolicLink()) add(child);
    return files;
}

int Library::padForName(const String& name) {
    if (name.contains("kick")) return name.contains("alt") ? 15 : 0;
    if (name.contains("snare")) return 1;
    if (name.contains("clap")) return 2;
    if (name.contains("hat")) return name.contains("open") ? 4 : 3;
    if (name.contains("crash") || name.contains("ride") || name.contains("cymbal")) return 5;
    if (name.contains("tom")) return (name.contains("high") || name.contains("hi tom")) ? 7 : 6;
    if (name.contains("rim")) return 8;
    if (name.contains("shaker")) return 9;
    if (name.contains("conga")) return 10;
    if (name.contains("bongo")) return 11;
    if (name.contains("cowbell")) return 12;
    if (name.contains("clave")) return 13;
    if (name.contains("wood")) return 14;
    if (name.contains("808")) return 15;
    return -1;
}

std::unique_ptr<Kit> Library::readUserKit(const File& directory,std::array<File,16>& sources,String& error) {
    auto files=kitAudioFiles(directory,true);
    struct NaturalOrder {
        static int compareElements(const File& a,const File& b) {
            return a.getFullPathName().compareNatural(b.getFullPathName());
        }
    } order;
    files.sort(order);
    if (files.isEmpty()) {
        error="No WAV or AIFF samples found inside the selected kit folder.";
        return {};
    }
    auto kit=std::make_unique<Kit>();
    Array<File> unnamed;
    const auto place=[&](const File& file,int pad) {
        if (!readSample(file,kit->pads[size_t(pad)],error)) return false;
        sources[size_t(pad)]=file;
        return true;
    };
    for (const auto& file:files) {
        const auto name=file.getFileNameWithoutExtension().toLowerCase();
        const auto prefix=name.substring(0,2);
        const auto slot=file.getParentDirectory()==directory && name.length()>=2 && prefix.containsOnly("0123456789")
            && (name.length()==2 || !CharacterFunctions::isDigit(name[2]))
            ? prefix.getIntValue()-1 : -1;
        if (isPositiveAndBelow(slot,int(sources.size())) && sources[size_t(slot)]==File{}) {
            if (!place(file,slot)) return {};
        } else unnamed.add(file);
    }
    for (const auto& file:unnamed) {
        int slot=padForName(file.getFileNameWithoutExtension().toLowerCase());
        const auto parent=file.getParentDirectory();
        if (slot<0 && parent!=directory) slot=padForName(parent.getFileName().toLowerCase());
        if (slot==0 && sources[0]!=File{}) slot=15;
        if (slot==6 && sources[6]!=File{}) slot=7;
        if (isPositiveAndBelow(slot,int(sources.size())) && sources[size_t(slot)]==File{}
            && !place(file,slot)) return {};
    }
    if (std::none_of(sources.begin(),sources.end(),[](const File& file) { return file.existsAsFile(); })) {
        error="Name each hit for its drum type or number it 01–16 to assign it to a pad.";
        return {};
    }
    return kit;
}

}
