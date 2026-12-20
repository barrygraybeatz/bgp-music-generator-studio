#pragma once
#include "Library.h"

namespace bgp {
struct LayeredDrums {
    Kit kit;
    std::array<juce::File,16> files;
};

inline LayeredDrums renderDrumLayers(const juce::File& folder,const juce::File& destination,
                                    const std::array<juce::File,16>& leads,unsigned locked,
                                    int limit,float blend,bool keepLead) {
    using namespace juce;
    constexpr double rate=48000.;
    std::array<Array<File>,16> pools;
    for (const auto& hit:RangedDirectoryIterator(folder,true,"*.wav;*.aif;*.aiff",File::findFiles,
                                               File::FollowSymlinks::no)) {
        const auto file=hit.getFile();
        int pad=Library::padForName(file.getFileNameWithoutExtension().toLowerCase());
        if (pad<0) pad=Library::padForName(file.getParentDirectory().getFileName().toLowerCase());
        if (isPositiveAndBelow(pad,int(pools.size()))) pools[size_t(pad)].add(file);
    }

    Library library;
    Random random;
    WavAudioFormat wav;
    LayeredDrums result;
    for (size_t pad=0;pad<pools.size();++pad) {
        auto& pool=pools[pad];
        if ((locked & (1u<<pad))!=0 || pool.isEmpty()) continue;
        auto& mixed=result.kit.pads[pad];
        mixed.rate=rate;
        int layers=0;
        while (layers<limit && !pool.isEmpty()) {
            const bool useLead=layers==0 && keepLead && leads[pad].existsAsFile();
            const auto pick=useLead ? leads[pad] : pool[random.nextInt(pool.size())];
            pool.removeFirstMatchingValue(pick);
            Sample sample;
            String error;
            if (!library.readSampleWindow(pick,sample,error,0.,3.)) {
                if (useLead) break;
                continue;
            }
            const auto frames=size_t(std::ceil(double(sample.mono.size())*rate/sample.rate));
            mixed.mono.resize(std::max(mixed.mono.size(),frames),0.f);
            const float gain=layers==0 ? 1.f : blend/std::sqrt(float(limit-1));
            for (size_t frame=0;frame<frames;++frame) mixed.mono[frame]+=sample.at(double(frame)/rate)*gain;
            ++layers;
        }
        if (mixed.mono.empty()) continue;
        float peak=0.f;
        for (auto value:mixed.mono) peak=std::max(peak,std::abs(value));
        if (peak>1.f) for (auto& value:mixed.mono) value/=peak;
        const auto file=destination.getChildFile(String(int(pad+1)).paddedLeft('0',2)+" Layered.wav");
        std::unique_ptr<OutputStream> stream=file.createOutputStream();
        auto writer=stream ? wav.createWriterFor(stream,AudioFormatWriterOptions{}
            .withSampleRate(rate).withNumChannels(1).withBitsPerSample(24)) : nullptr;
        AudioBuffer<float> audio(1,int(mixed.mono.size()));
        audio.copyFrom(0,0,mixed.mono.data(),audio.getNumSamples());
        if (!writer || !writer->writeFromAudioSampleBuffer(audio,0,audio.getNumSamples())) {
            writer.reset();
            file.deleteFile();
            mixed.mono.clear();
            continue;
        }
        result.files[pad]=file;
    }
    return result;
}
}
