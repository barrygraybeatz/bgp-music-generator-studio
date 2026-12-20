#pragma once
#include "ContentLocation.h"
#include "ExportDragButton.h"
#include "Pedalboard.h"
#include <numeric>
#include <random>

namespace bgp {
struct PedalLoopAudio {
    juce::AudioBuffer<float> audio;
    double rate=44100;
};

inline std::unique_ptr<PedalLoopAudio> renderPedalLoop(const PedalLoopAudio& source,const Pedalboard& chain,
    const std::vector<int>& slices,double semitones,bool reverseTail,double tempo) {
    if (source.audio.getNumSamples()==0 || slices.empty() || source.rate<=0) return {};
    auto result=std::make_unique<PedalLoopAudio>();
    result->rate=source.rate;
    const int samples=source.audio.getNumSamples(), channels=source.audio.getNumChannels();
    const int tail=reverseTail ? int(source.rate) : 0;
    result->audio.setSize(channels,samples+tail);
    Pedalboard offline;
    juce::XmlElement snapshot("LoopChain");
    chain.save(snapshot);
    offline.restore(snapshot);
    offline.prepare(source.rate);
    offline.beginBlock(tempo);
    const int count=int(slices.size());
    const double ratio=std::exp2(semitones/12);
    const auto sampleAt=[&](int channel,int frame) {
        const int slot=int((int64_t(frame+1)*count-1)/samples);
        const int start=int(int64_t(slot)*samples/count), end=int(int64_t(slot+1)*samples/count);
        const int sourceSlot=slices[size_t(slot)];
        const int first=int(int64_t(sourceSlot)*samples/count), last=int(int64_t(sourceSlot+1)*samples/count);
        if (last<=first) return 0.f;
        const int local=frame-start;
        const auto read=[&](double offset) {
            const auto position=std::clamp(first+offset,double(first),double(last-1));
            const auto i=int(position), j=std::min(i+1,last-1);
            const auto a=source.audio.getSample(channel,i);
            return a+float(position-i)*(source.audio.getSample(channel,j)-a);
        };
        float signal=read(local);
        if (ratio!=1) {
            const int grain=std::clamp(int(source.rate*.045),1,std::max(1,(last-first)/2));
            const auto phase=double(local%grain)/grain;
            const auto startGrain=local-local%grain;
            const auto fade=float((1-std::cos(phase*3.141592653589793))*.5);
            signal=read(startGrain+phase*grain*ratio)*fade
                +read(std::max(0,startGrain-grain)+(phase+1)*grain*ratio)*(1-fade);
        }
        const float edge=float(std::min(1.,std::min(local+1,end-frame)/std::max(1.,source.rate*.002)));
        return count==1 ? signal : signal*edge;
    };
    for (int i=0;i<samples+tail;++i) {
        const double left=i<samples ? sampleAt(0,i) : 0.f;
        const double right=channels>1 && i<samples ? sampleAt(1,i) : left;
        const auto signal=offline.process({left,right});
        for (int c=0;c<channels;++c)
            result->audio.setSample(c,i,float(std::clamp(signal[size_t(c)],-1.,1.)));
    }
    if (tail) for (int c=0;c<channels;++c)
        result->audio.reverse(c,samples,tail);
    return result;
}

class PedalLoopView final : public juce::Component, public juce::FileDragAndDropTarget {
public:
    using Preview=std::function<void(std::unique_ptr<PedalLoopAudio>)>;
    PedalLoopView(Pedalboard& chain,Preview preview,double bpm) : board(chain),audition(std::move(preview)),tempo(bpm) {
        using namespace juce;
        for (auto* item:std::initializer_list<Component*>{&load,&shuffle,&chainSize,&chop,&count,&keyShift,&reverse,&play,&stop,&save,&drag,&status})
            addAndMakeVisible(*item);
        for (int n:{3,4,5,6,7,8}) chainSize.addItem(String(n)+" active pedals",n);
        chainSize.setSelectedId(3);
        for (int n:{1,4,8,16,32}) count.addItem(String(n)+(n==1 ? " slice" : " slices"),n);
        count.setSelectedId(8);
        keyShift.setRange(-12,12,1); keyShift.setTextValueSuffix(" st");
        keyShift.setTextBoxStyle(Slider::TextBoxLeft,false,56,23);
        keyShift.setTitle("Transpose loop");
        keyShift.setTooltip("Transpose the loaded loop by semitones.");
        shuffle.onClick=[this] {
            board.shuffleChain(chainSize.getSelectedId(),Random::getSystemRandom());
            status.setText("New effect chain",dontSendNotification);
        };
        chop.onClick=[this] {
            if (source.audio.getNumSamples()<count.getSelectedId()) return;
            const auto previous=order;
            order.resize(size_t(count.getSelectedId()));
            std::iota(order.begin(),order.end(),0);
            std::mt19937 random(uint32_t(Random::getSystemRandom().nextInt()));
            std::shuffle(order.begin(),order.end(),random);
            if (order==previous && order.size()>1) std::rotate(order.begin(),order.begin()+1,order.end());
            repaint();
        };
        load.onClick=[this] {
            chooser=std::make_unique<FileChooser>("Load an audio loop",installedInstrumentFolder(),"*.wav;*.aif;*.aiff");
            Component::SafePointer<PedalLoopView> safe(this);
            chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
                [safe](const FileChooser& result) { if (safe && result.getResult().existsAsFile()) safe->loadFile(result.getResult()); });
        };
        play.onClick=[this] { if (audition) audition(render()); };
        stop.onClick=[this] { if (audition) audition({}); };
        save.onClick=[this] {
            if (source.audio.getNumSamples()==0) return;
            chooser=std::make_unique<FileChooser>("Save processed loop",installedInstrumentFolder().getChildFile("Tone Vault Loop.wav"),"*.wav");
            Component::SafePointer<PedalLoopView> safe(this);
            chooser->launchAsync(FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting,
                [safe](const FileChooser& dialog) {
                    if (safe && dialog.getResult()!=File{})
                        safe->reportSave(safe->write(dialog.getResult().withFileExtension(".wav")));
                });
        };
        drag.onClick=save.onClick;
        drag.exportDrag=[this] {
            auto folder=File::getSpecialLocation(File::tempDirectory).getChildFile("HITMAKER Drag Exports");
            if (folder.createDirectory().failed()) { reportSave(false); return; }
            auto file=folder.getNonexistentChildFile("HITMAKER-Tone-Vault",".wav",false);
            if (!write(file) || !DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,&drag)) {
                file.deleteFile();
                status.setText("Drag unavailable here. Use Save WAV.",dontSendNotification);
            }
        };
        status.setText("Drop a WAV or AIFF loop here",dontSendNotification);
        setSize(680,280);
    }
    ~PedalLoopView() override { if (audition) audition({}); }
    bool isInterestedInFileDrag(const juce::StringArray& items) override {
        return items.size()==1 && juce::File(items[0]).hasFileExtension("wav;aif;aiff");
    }
    void filesDropped(const juce::StringArray& items,int,int) override {
        if (isInterestedInFileDrag(items)) loadFile(juce::File(items[0]));
    }
    void resized() override {
        auto area=getLocalBounds().reduced(14);
        auto row=area.removeFromTop(33);
        distribute(row,{&load,&shuffle,&chainSize,&chop,&count});
        row=area.removeFromTop(35);
        distribute(row,{&keyShift,&reverse,&play,&stop,&save,&drag});
        status.setBounds(area.removeFromBottom(26));
        waveform=area.reduced(2,8);
    }
    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(Colour(0xff141423));
        g.setColour(Colour(0xff080811)); g.fillRect(waveform);
        const int frames=source.audio.getNumSamples();
        if (!frames) return;
        const auto* samples=source.audio.getReadPointer(0);
        for (int x=0;x<waveform.getWidth();++x) {
            const int first=int(int64_t(x)*frames/waveform.getWidth());
            const int last=std::max(first+1,int(int64_t(x+1)*frames/waveform.getWidth()));
            const auto peaks=std::minmax_element(samples+first,samples+last);
            g.setColour(Colour(0xffa897ff));
            g.drawVerticalLine(waveform.getX()+x,waveform.getCentreY()-*peaks.second*waveform.getHeight()*.43f,
                                 waveform.getCentreY()-*peaks.first*waveform.getHeight()*.43f);
        }
        for (size_t i=0;i<order.size();++i) {
            const auto x=waveform.getX()+int(i*waveform.getWidth()/order.size());
            g.setColour(Colour(0xffd9d1ff));
            g.drawVerticalLine(x,float(waveform.getY()),float(waveform.getBottom()));
            g.drawText(juce::String(order[i]+1),x+3,waveform.getY(),24,19,Justification::centredLeft);
        }
    }
private:
    Pedalboard& board;
    Preview audition;
    double tempo;
    PedalLoopAudio source;
    std::vector<int> order{0};
    juce::Rectangle<int> waveform;
    juce::TextButton load{"Load Loop"},shuffle{"Shuffle Chain"},chop{"Chop Loop"},play{"Preview"},stop{"Stop"},save{"Save WAV"};
    ExportDragButton drag{"Drag WAV"};
    juce::ComboBox chainSize,count;
    juce::Slider keyShift;
    juce::ToggleButton reverse{"Reverse Tail"};
    juce::Label status;
    std::unique_ptr<juce::FileChooser> chooser;
    static void distribute(juce::Rectangle<int> row,std::initializer_list<juce::Component*> items) {
        int left=int(items.size());
        for (auto* item:items) item->setBounds(row.removeFromLeft(row.getWidth()/left--).reduced(2));
    }
    void loadFile(const juce::File& file) {
        using namespace juce;
        AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(file));
        if (!reader || reader->sampleRate<8000 || reader->sampleRate>192000 || reader->lengthInSamples<1 ||
            reader->lengthInSamples>reader->sampleRate*60 || reader->numChannels<1 || reader->numChannels>2) {
            status.setText("Choose a mono or stereo loop up to 60 seconds.",dontSendNotification);
            return;
        }
        AudioBuffer<float> loaded(int(reader->numChannels),int(reader->lengthInSamples));
        if (!reader->read(&loaded,0,loaded.getNumSamples(),0,true,reader->numChannels==2)) {
            status.setText("Could not read this loop.",dontSendNotification); return;
        }
        source.audio=std::move(loaded);
        source.rate=reader->sampleRate;
        order={0};
        status.setText(file.getFileName(),dontSendNotification); repaint();
    }
    std::unique_ptr<PedalLoopAudio> render() {
        return renderPedalLoop(source,board,order,keyShift.getValue(),reverse.getToggleState(),tempo);
    }
    void reportSave(bool ok) {
        status.setText(ok ? "Saved processed WAV" : "Could not save processed WAV",juce::dontSendNotification);
    }
    bool write(const juce::File& file) {
        using namespace juce;
        const auto rendered=render();
        if (!rendered) return false;
        TemporaryFile temp(file);
        std::unique_ptr<OutputStream> stream=temp.getFile().createOutputStream();
        if (!stream) return false;
        WavAudioFormat format;
        auto writer=format.createWriterFor(stream,AudioFormatWriterOptions{}.withSampleRate(rendered->rate)
            .withNumChannels(rendered->audio.getNumChannels()).withBitsPerSample(24));
        if (!writer || !writer->writeFromAudioSampleBuffer(rendered->audio,0,rendered->audio.getNumSamples())) return false;
        writer.reset();
        return temp.overwriteTargetFileWithTemporary();
    }
};
}
