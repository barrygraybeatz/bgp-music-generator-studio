#pragma once
#include "StemIsolator.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>

namespace bgp {
struct StemJob {
    std::array<juce::AudioBuffer<float>,4> audio;
    std::array<juce::File,4> files;
    juce::File folder;
    double rate=0;
    juce::String error;
    std::atomic<int> progress{0};
    std::atomic<bool> done{false}, cancelled{false};

    void run(const juce::File& source,double offset,int frames) {
        try { separate(source,offset,frames); }
        catch (const std::exception&) { error="Could not finish stem isolation."; }
        if (error.isNotEmpty() || cancelled.load()) {
            for (const auto& file:files) if (file.existsAsFile()) file.deleteFile();
            if (folder.isDirectory()) folder.deleteFile();
        }
        done.store(true,std::memory_order_release);
    }

private:
    void separate(const juce::File& source,double offset,int frames) {
        using namespace juce;
        ScopedNoDenormals noDenormals;
        AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(source));
        if (!reader || reader->numChannels<1 || reader->numChannels>2 ||
            !std::isfinite(reader->sampleRate) || reader->sampleRate<8000 || reader->sampleRate>192000) {
            error="Could not read the stereo source for stem isolation.";
            return;
        }
        rate=reader->sampleRate;
        const auto first=int64(offset*rate);
        frames=int(std::min<int64>(frames,reader->lengthInSamples-first));
        if (frames<=0) { error="No audio in the current sample window."; return; }
        if (cancelled.load()) return;
        for (auto& stem:audio) stem.setSize(2,frames);
        AudioBuffer<float> input(2,4096);
        StemIsolator dsp(rate);
        for (int start=0;start<frames;start+=input.getNumSamples()) {
            if (cancelled.load()) return;
            const int length=std::min(input.getNumSamples(),frames-start);
            if (!reader->read(&input,0,length,first+start,true,reader->numChannels==2)) {
                error="Could not decode the sample during stem isolation.";
                return;
            }
            for (int i=0;i<length;++i) {
                const auto left=input.getSample(0,i),right=input.getSample(reader->numChannels==2 ? 1 : 0,i);
                if (!std::isfinite(left) || !std::isfinite(right)) { error="Invalid sample data."; return; }
                const auto result=dsp.next(left,right);
                for (size_t stem=0;stem<audio.size();++stem)
                    for (int channel=0;channel<2;++channel)
                        audio[stem].setSample(channel,start+i,result[stem][channel]);
            }
            progress.store(start*90/frames,std::memory_order_relaxed);
        }
        if (cancelled.load()) return;
        if (folder.createDirectory().failed()) { error="Could not create the stem folder."; return; }
        for (size_t stem=0;stem<audio.size();++stem) {
            if (cancelled.load()) return;
            WavAudioFormat wav;
            files[stem]=folder.getChildFile(String(stemNames[stem])+".wav");
            std::unique_ptr<OutputStream> stream=files[stem].createOutputStream();
            if (!stream) { error="Could not open a stem WAV."; return; }
            auto writer=wav.createWriterFor(stream,AudioFormatWriterOptions{}
                .withSampleRate(rate).withNumChannels(2).withBitsPerSample(32));
            if (!writer || !writer->writeFromAudioSampleBuffer(audio[stem],0,frames)) {
                error="Could not write a stem WAV.";
                return;
            }
            progress.store(91+int(stem)*2,std::memory_order_relaxed);
        }
    }
};

class StemWorker final : public juce::Thread {
public:
    StemWorker(std::shared_ptr<StemJob> job,juce::File file,double offset,int frames)
        : Thread("Chop Deck Stem Isolation"), task(std::move(job)), source(std::move(file)),
          start(offset), length(frames) {}
    ~StemWorker() override {
        task->cancelled.store(true);
        stopThread(-1);
    }
    void run() override { task->run(source,start,length); }

private:
    std::shared_ptr<StemJob> task;
    juce::File source;
    double start;
    int length;
};
}
