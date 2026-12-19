#pragma once
#include "LoopFlipView.h"

namespace bgp {
class BeatHeadView final : public juce::Component {
public:
    enum Move { reverse, chop, stutter, pitch, tape, drums, moves };
    using Moves=std::array<bool,moves>;
    std::function<void(Sample)> audition;
    std::function<void()> requestSource;

    BeatHeadView() {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&title,&sourceName,&load,&roll,&play,&stop,&save,&drag,&length,&space,&tempo})
            addAndMakeVisible(*c);
        title.setText("BEAT HEAD",dontSendNotification);
        title.setFont(FontOptions(23.f,Font::bold));
        constexpr std::array<const char*,moves> labels{"Reverse","Chop","Stutter","Pitch Down","Tape Stop","Drum Accents"};
        for (size_t i=0;i<toggles.size();++i) {
            addAndMakeVisible(toggles[i]);
            toggles[i].setButtonText(labels[i]);
        }
        for (int i : {1,2,4}) length.addItem(String(i)+(i==1 ? " bar" : " bars"),i);
        length.setSelectedId(1);
        constexpr std::array<const char*,8> rooms{"Reverb Off","Tight Room","Plate","Dark Hall","Chamber","Cloud","Bloom","Infinite Hall"};
        for (size_t i=0;i<rooms.size();++i) space.addItem(rooms[i],int(i)+1);
        space.setSelectedId(1);
        tempo.setRange(40,240,0.1);
        tempo.setValue(120);
        tempo.setTextValueSuffix(" source BPM");
        tempo.setSliderStyle(Slider::LinearHorizontal);
        tempo.setTextBoxStyle(Slider::TextBoxLeft,false,112,22);
        load.onClick=[this] { if (requestSource) requestSource(); };
        roll.onClick=[this] { generate(); };
        play.onClick=[this] { if (source) playPreview(); };
        stop.onClick=[this] { stopPreview(); };
        save.onClick=[this] {
            if (!source) return;
            using namespace juce;
            chooser=std::make_unique<FileChooser>("Save Beat Head WAV",File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("HITMAKER Beat Head.wav"),"*.wav");
            const SafePointer<BeatHeadView> safe(this);
            chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                [safe](const FileChooser& dialog) {
                    if (safe && dialog.getResult()!=File{} && !safe->write(dialog.getResult().withFileExtension(".wav")))
                        safe->sourceName.setText("Could not save WAV",dontSendNotification);
                });
        };
        drag.exportDrag=[this] {
            using namespace juce;
            if (!source) return;
            const auto folder=File::getSpecialLocation(File::tempDirectory).getChildFile("HITMAKER Drag Exports");
            if (folder.createDirectory().failed()) return;
            const auto file=folder.getNonexistentChildFile("HITMAKER-Beat Head",".wav",false);
            if (write(file) && DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,&drag)) return;
            file.deleteFile();
            sourceName.setText("Drag unavailable. Use Save WAV.",dontSendNotification);
        };
        drag.onClick=save.onClick;
        setSource(nullptr,120,{});
    }

    void setSource(const Sample* sample,double sourceBpm,const juce::String& name) {
        stopPreview();
        source=sample && !sample->mono.empty() ? sample : nullptr;
        if (sourceBpm>=40 && sourceBpm<=240) tempo.setValue(sourceBpm,juce::dontSendNotification);
        sourceName.setText(source ? name : "Drop the audio before your beat drop here",juce::dontSendNotification);
        for (auto* button : std::initializer_list<juce::Button*>{&roll,&play,&save,&drag}) button->setEnabled(source!=nullptr);
        repaint();
    }
    void setTempo(double bpm) { targetBpm=std::clamp(bpm,40.,240.); }
    void generate() {
        if (!source) return;
        auto& random=juce::Random::getSystemRandom();
        take=(take+1+random.nextInt(11))%12;
        const int primary=take%moves;
        const int secondary=(primary+1+take/3)%moves;
        for (int i=0;i<moves;++i) toggles[size_t(i)].setToggleState(i==primary || i==secondary,juce::dontSendNotification);
        space.setSelectedId(take%4 ? 2+take%7 : 1,juce::dontSendNotification);
    }
    void playPreview() { if (audition && source) audition(renderAudio()); }
    void stopPreview() { if (audition) audition({}); }
    Sample renderAudio() const {
        if (!source) return {};
        Moves enabled{};
        for (size_t i=0;i<enabled.size();++i) enabled[i]=toggles[i].getToggleState();
        return render(*source,tempo.getValue(),targetBpm,length.getSelectedId(),enabled,space.getSelectedId()-1,take);
    }

    static Sample render(const Sample& input,double sourceBpm,double bpm,int bars,const Moves& enabled,int room,int seed) {
        Sample result;
        if (input.mono.empty() || input.rate<=0 || sourceBpm<=0 || bpm<=0 || bars<=0) return result;
        result.rate=input.rate;
        const double beat=60./bpm;
        const double sourceBeat=60./sourceBpm;
        const double sourceEnd=input.mono.size()/input.rate;
        const double start=std::max(0.,sourceEnd-bars*4*sourceBeat);
        const double duration=bars*4*beat;
        const double sourceSpan=sourceEnd-start;
        std::array<double,3> onset{};
        if (enabled[drums]) {
            std::array<double,3> best{};
            double low=0, mid=0, previous=0;
            for (double t=start;t<sourceEnd;t+=.004) {
                std::array<double,3> envelope{};
                for (int n=0;n<32;++n) {
                    const auto x=input.at(t+n/input.rate);
                    low+=(x-low)*.025;
                    mid+=(x-mid)*.18;
                    envelope[0]+=std::abs(low);
                    envelope[1]+=std::abs(mid-low);
                    envelope[2]+=std::abs(x-previous);
                    previous=x;
                }
                for (size_t band=0;band<best.size();++band)
                    if (envelope[band]>best[band]) { best[band]=envelope[band]; onset[band]=t; }
            }
        }
        result.mono.resize(size_t(std::llround(result.rate*duration)));
        constexpr std::array<double,7> delays{.019,.032,.047,.067,.084,.11,.139};
        const auto echo=room>0 ? size_t(std::max(1.,input.rate*delays[size_t(std::clamp(room-1,0,6))])) : 0;
        for (size_t i=0;i<result.mono.size();++i) {
            const double time=i/result.rate;
            const double step=time/(beat*.5);
            const int slot=int(step);
            const double phase=step-slot;
            double position=time;
            if (enabled[chop] && (slot%4)==1) position=(slot-1+phase)*beat*.5;
            if (enabled[stutter] && time>=duration-beat) position=duration-beat+std::fmod(time,beat/(seed%2 ? 6 : 4));
            if (enabled[pitch] && time>=duration-beat*2) position=duration-beat*2+(position-duration+beat*2)*.7071;
            if (enabled[tape] && time>=duration-beat) {
                const auto x=std::clamp((time-duration+beat)/beat,0.,1.);
                position-=beat*x*x*.49;
            }
            const double mapped=std::clamp(position/duration,0.,1.)*sourceSpan;
            const double read=start+(enabled[reverse] ? sourceSpan-mapped-1/input.rate : mapped);
            double value=input.at(std::max(start,read));
            if (enabled[chop] || enabled[stutter])
                value*=std::min(1.,std::min(phase,1.-phase)*beat/.008);
            if (enabled[drums] && time>=duration-beat*2) {
                const auto subdivision=beat*.25;
                const auto accent=int((time-duration+beat*2)/subdivision);
                const double elapsed=std::fmod(time-duration+beat*2,subdivision);
                if (accent%2==0) value=.65*value+.45*input.at(onset[size_t(accent/2)%onset.size()]+elapsed)*std::exp(-elapsed*28.);
            }
            if (echo && i>=echo) value=.82*value+(.32+.054*room)*result.mono[i-echo];
            const auto fade=std::min(1.,std::min(time,duration-time)*180.);
            result.mono[i]=float(std::clamp(value*fade,-1.,1.));
        }
        return result;
    }

    void resized() override {
        auto area=getLocalBounds().reduced(16,10);
        title.setBounds(area.removeFromTop(29));
        sourceName.setBounds(area.removeFromTop(24));
        auto transport=area.removeFromTop(32);
        for (auto* c : std::initializer_list<juce::Component*>{&load,&roll,&play,&stop,&length,&tempo})
            c->setBounds(transport.removeFromLeft(c==&tempo ? transport.getWidth() : std::min(110,getWidth()/7)).reduced(2));
        area.removeFromTop(4);
        auto settings=area.removeFromTop(32);
        for (auto& button:toggles) button.setBounds(settings.removeFromLeft(std::min(115,getWidth()/8)).reduced(2));
        space.setBounds(settings.reduced(2));
        auto exports=area.removeFromBottom(32);
        save.setBounds(exports.removeFromLeft(130).reduced(2));
        drag.setBounds(exports.removeFromLeft(130).reduced(2));
        wave=area.reduced(2,5);
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(Colour(0xff111714));
        g.setColour(Colour(0xff20362a));
        g.fillRoundedRectangle(wave.toFloat(),6.f);
        if (!source || wave.isEmpty()) return;
        g.setColour(Colour(0xff79dfa1));
        for (int x=0;x<wave.getWidth();++x) {
            const auto from=source->mono.size()*size_t(x)/size_t(wave.getWidth());
            const auto to=source->mono.size()*size_t(x+1)/size_t(wave.getWidth());
            float peak=0;
            for (auto i=from;i<to;++i) peak=std::max(peak,std::abs(source->mono[i]));
            const auto height=std::min(1.f,peak)*wave.getHeight()*.49f;
            g.drawVerticalLine(wave.getX()+x,wave.getCentreY()-height,wave.getCentreY()+height);
        }
    }

private:
    const Sample* source=nullptr;
    double targetBpm=120;
    int take=0;
    juce::Label title,sourceName;
    juce::TextButton load{"Load Audio"},roll{"Roll"},play{"Play"},stop{"Stop"},save{"Save WAV"};
    ExportDragButton drag{"Drag WAV"};
    juce::ComboBox length,space;
    juce::Slider tempo;
    std::array<juce::ToggleButton,moves> toggles;
    juce::Rectangle<int> wave;
    std::unique_ptr<juce::FileChooser> chooser;

    bool write(const juce::File& file) {
        using namespace juce;
        const auto audio=renderAudio();
        if (audio.mono.empty()) return false;
        TemporaryFile temporary(file);
        std::unique_ptr<OutputStream> stream=temporary.getFile().createOutputStream();
        if (!stream) return false;
        WavAudioFormat format;
        auto writer=format.createWriterFor(stream,AudioFormatWriterOptions{}
            .withSampleRate(audio.rate).withNumChannels(1).withBitsPerSample(24));
        if (!writer) return false;
        const float* channels[]{audio.mono.data()};
        if (!writer->writeFromFloatArrays(channels,1,int(audio.mono.size()))) return false;
        writer.reset();
        return temporary.overwriteTargetFileWithTemporary();
    }
};
}
