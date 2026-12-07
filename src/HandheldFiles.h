#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
#if JUCE_ANDROID
inline constexpr bool isAndroidStandalone=true;
#else
inline constexpr bool isAndroidStandalone=false;
#endif

#if JUCE_ANDROID
inline bool copyHandheldDocument(const juce::AndroidDocument& document, const juce::File& destination) {
    constexpr juce::int64 maxBytes=256*1024*1024;
    const auto input=document.createInputStream();
    if (!input || input->getTotalLength()>maxBytes) return false;
    bool complete=false;
    {
        juce::FileOutputStream output(destination);
        if (output.openedOk()) {
            const auto copied=output.writeFromInputStream(*input,maxBytes+1);
            output.flush();
            complete=copied>0 && copied<=maxBytes && input->isExhausted() && output.getStatus().wasOk();
        }
    }
    if (!complete) destination.deleteFile();
    return complete;
}

inline juce::File handheldImportFolder() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("files/Imports");
}
#endif

inline juce::File importedFile(const juce::FileChooser& chooser) {
   #if JUCE_ANDROID
    const auto url=chooser.getURLResult();
    if (url.getScheme()=="content") {
        const auto document=juce::AndroidDocument::fromDocument(url);
        const auto name=juce::File::createLegalFileName(document.getInfo().getName());
        if (name.isEmpty() || name=="." || name=="..") return {};
        const auto folder=handheldImportFolder().getNonexistentChildFile("Import",{},false);
        if (!folder.createDirectory().wasOk()) return {};
        const auto file=folder.getChildFile(name);
        if (copyHandheldDocument(document,file)) return file;
        folder.deleteFile();
        return {};
    }
   #endif
    return chooser.getResult();
}

#if JUCE_ANDROID
inline juce::File importedKit(const juce::FileChooser& chooser) {
    const auto root=juce::AndroidDocument::fromTree(chooser.getURLResult());
    if (!root.getInfo().isDirectory()) return {};
    auto name=juce::File::createLegalFileName(root.getInfo().getName());
    if (name.isEmpty() || name=="." || name=="..") name="Imported Kit";
    const auto folder=handheldImportFolder().getNonexistentChildFile(name,{},false);
    int count=0, scanned=0;
    for (const auto& hit : juce::AndroidDocumentIterator::makeNonRecursive(root)) {
        if (++scanned>4096 || count>=128) break;
        const auto info=hit.getInfo();
        const auto filename=juce::File::createLegalFileName(info.getName());
        const auto target=folder.getChildFile(filename);
        if (!info.isFile() || !target.hasFileExtension("wav;aif;aiff")) continue;
        if (info.getSizeInBytes()>32*1024*1024 || !folder.createDirectory().wasOk()) continue;
        if (!target.exists() && copyHandheldDocument(hit,target)) ++count;
    }
    return count>0 ? folder : juce::File{};
}
#endif

inline bool deliverHandheldFile(const juce::FileChooser& chooser, const juce::File& source) {
   #if JUCE_ANDROID
    const auto url=chooser.getURLResult();
    if (url.getScheme()=="content") {
        auto input=source.createInputStream();
        auto output=juce::AndroidDocument::fromDocument(url).createOutputStream();
        if (!input || !output) return false;
        const bool complete=output->writeFromInputStream(*input,-1)==source.getSize();
        output->flush();
        return complete;
    }
   #else
    juce::ignoreUnused(chooser,source);
   #endif
    return true;
}
}
