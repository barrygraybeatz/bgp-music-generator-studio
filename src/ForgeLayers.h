#pragma once

#include "Library.h"

namespace bgp {
struct ForgeLayer {
    enum Source { wavetable, sampler, slicer };
    enum Morph { linear, smooth, stepped };
    static constexpr int frameCount=4, partials=8, tableSize=128;
    using Frame=std::array<int,partials>;
    std::array<Frame,frameCount> frames{{
        {100,0,0,0,0,0,0,0}, {100,38,0,16,0,8,0,4},
        {100,48,32,24,19,16,13,10}, {100,0,30,0,16,0,8,0}
    }};
    using Cycle=std::array<float,tableSize>;
    std::array<std::array<Cycle,partials>,frameCount> tables{};
    bool enabled=false;
    int source=wavetable, level=70, pan=0, transpose=0, root=60;
    int position=0, motion=22, morph=linear, attack=10, release=180;
    int slice=0, slices=8;
    juce::File file;
    std::shared_ptr<const Sample> sample;

    ForgeLayer() { rebuild(); }

    bool importFrames(const std::vector<float>& audio) {
        const size_t length=audio.size()/frameCount;
        if (length<32) return false;
        constexpr double tau=6.283185307179586;
        for (int frame=0;frame<frameCount;++frame) {
            for (int harmonic=0;harmonic<partials;++harmonic) {
                double real=0,imag=0;
                for (size_t i=0;i<tableSize;++i) {
                    const double phase=tau*(harmonic+1)*i/tableSize;
                    const double value=audio[size_t(frame)*length+i*length/tableSize];
                    real+=value*std::cos(phase);
                    imag+=value*std::sin(phase);
                }
                frames[frame][harmonic]=std::clamp(int(std::round(200*std::hypot(real,imag)/tableSize)),0,100);
            }
        }
        rebuild();
        return true;
    }

    void rebuild() {
        for (int f=0;f<frameCount;++f)
            for (int i=0;i<tableSize;++i) {
                constexpr double pi=3.141592653589793;
                const double phase=2*pi*i/tableSize;
                double value=0, energy=0;
                for (int k=0;k<partials;++k) {
                    const double amount=frames[f][k]*.01;
                    value+=amount*std::sin(phase*(k+1));
                    energy+=std::abs(amount);
                    tables[f][k][i]=float(value/std::max(1.,energy));
                }
            }
    }

    bool playable() const { return enabled && level>0 && (source==wavetable || (sample && !sample->mono.empty())); }
    double cycle(double turns,double frame,int limit) const {
        const auto first=std::clamp(int(frame),0,frameCount-1);
        const auto second=std::min(first+1,frameCount-1);
        auto mix=std::clamp(frame-first,0.,1.);
        if (morph==smooth) mix=mix*mix*(3-2*mix);
        if (morph==stepped) mix=0;
        const auto phase=(turns-std::floor(turns))*tableSize;
        const auto index=std::min(int(phase),tableSize-1);
        const auto read=[&](int which) {
            const auto& table=tables[which][limit-1];
            return table[index]+(table[(index+1)%tableSize]-table[index])*(phase-index);
        };
        return read(first)+(read(second)-read(first))*mix;
    }

    double voice(int pitch,double age,double released,double phaseAge,double rate,double tempo) const {
        const auto envelope=std::min(1.,age*1000/attack)*std::max(0.,1-released*1000/release);
        if (envelope<=0) return 0;
        const auto playback=phaseAge>=0 ? phaseAge : age;
        if (source==wavetable) {
            const double hz=440*std::exp2((pitch+transpose-69)/12.);
            if (hz>=rate*.49) return 0;
            const auto frame=std::clamp(position*.01+motion*.005*(1-std::cos(age*tempo*.104719755)),0.,1.);
            return envelope*.24*cycle(playback*hz,frame*(frameCount-1),std::clamp(int(rate*.49/hz),1,partials));
        }
        const auto time=playback*std::exp2((pitch+transpose-root)/12.);
        const double duration=sample->mono.size()/double(sample->rate);
        if (source==sampler) return time<duration ? envelope*.40*sample->at(time) : 0;
        const int selected=(slice+(pitch-root)%slices+slices)%slices;
        const double window=duration/slices;
        if (window<=0 || time>=window) return 0;
        const double edge=std::min({1.,time/.002,(window-time)/.003});
        return envelope*.40*edge*sample->at(selected*window+time);
    }
};

struct ForgeLayers {
    std::array<ForgeLayer,6> layers;
    bool enabled() const {
        return std::any_of(layers.begin(),layers.end(),[](const auto& l) { return l.playable(); });
    }
    double tail() const {
        double seconds=.01;
        for (const auto& layer:layers)
            if (layer.playable()) seconds=std::max(seconds,layer.release*.001);
        return seconds;
    }
    std::array<double,2> render(int pitch,double age,double released,double velocity,
                                double phaseAge,double rate,double tempo) const {
        std::array<double,2> result{};
        int count=0;
        for (const auto& layer:layers) {
            if (!layer.playable()) continue;
            const double signal=layer.voice(pitch,age,released,phaseAge,rate,tempo)*velocity*layer.level*.01;
            const double angle=(layer.pan+100)*.007853981633974483;
            result[0]+=signal*std::cos(angle);
            result[1]+=signal*std::sin(angle);
            ++count;
        }
        const double gain=1./std::sqrt(double(std::max(1,count)));
        for (auto& channel:result) channel*=gain;
        return result;
    }
};

inline bool loadForgeSource(ForgeLayer& layer,const juce::File& file,Library& library,juce::String& error) {
    auto sample=std::make_shared<Sample>();
    if (!library.readSampleWindow(file,*sample,error,0.,30.) || sample->mono.empty() || sample->rate<=0) return false;
    layer.file=file;
    layer.sample=std::move(sample);
    return true;
}

inline void saveForgeLayers(juce::XmlElement& xml,const ForgeLayers& bank) {
    for (size_t i=0;i<bank.layers.size();++i) {
        const auto& l=bank.layers[i];
        juce::StringArray fields;
        for (int value:{int(l.enabled),l.source,l.level,l.pan,l.transpose,l.root,l.position,l.motion,l.morph,l.attack,l.release,l.slice,l.slices})
            fields.add(juce::String(value));
        for (const auto& frame:l.frames)
            for (int partial:frame) fields.add(juce::String(partial));
        xml.setAttribute("forgeLayer"+juce::String(i),fields.joinIntoString(" "));
        if (l.file!=juce::File{}) xml.setAttribute("forgeLayerFile"+juce::String(i),l.file.getFullPathName());
    }
}

inline ForgeLayers restoreForgeLayers(const juce::XmlElement& xml,Library& library,const ForgeLayers* previous) {
    ForgeLayers bank;
    for (size_t i=0;i<bank.layers.size();++i) {
        auto& l=bank.layers[i];
        const auto index=juce::String(i);
        const auto values=juce::StringArray::fromTokens(xml.getStringAttribute("forgeLayer"+index)," ","");
        if (values.size()!=13+ForgeLayer::frameCount*ForgeLayer::partials) continue;
        int cursor=0;
        const auto read=[&](int low,int high) { return juce::jlimit(low,high,values[cursor++].getIntValue()); };
        l.enabled=read(0,1)!=0;
        l.source=read(0,2); l.level=read(0,100); l.pan=read(-100,100); l.transpose=read(-36,36);
        l.root=read(0,127); l.position=read(0,100); l.motion=read(0,100); l.morph=read(0,2);
        l.attack=read(1,500); l.release=read(5,1000); l.slice=read(0,15); l.slices=read(2,16);
        for (auto& frame:l.frames)
            for (auto& partial:frame) partial=read(-100,100);
        l.rebuild();
        const auto path=xml.getStringAttribute("forgeLayerFile"+index);
        if (!juce::File::isAbsolutePath(path)) continue;
        const juce::File file(path);
        const auto* old=previous ? &previous->layers[i] : nullptr;
        if (old && old->file==file && old->sample) {
            l.file=file;
            l.sample=old->sample;
        } else {
            l.file=file;
            juce::String error;
            loadForgeSource(l,file,library,error);
        }
    }
    return bank;
}
}
