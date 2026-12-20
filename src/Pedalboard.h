#pragma once
#include "GeneratedFx.h"
#include "StompToneTools.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace bgp {
inline constexpr std::array<const char*,12> pedalNames{
    "Valve Drive","Tone Shaper","Digital Grit","Pulse Tremolo","Twin Chorus","Tape Sway",
    "Copper Echo","Plate Space","Backspin","Loop Cut","Grain Cloud","Half-Speed"
};
inline constexpr std::array<const char*,12> pedalControlNames{
    "Drive","Cutoff","Crush","Rate","Depth","Drift","Time","Decay","Window","Length","Spread","Window"
};

inline double dawTempo(const juce::Optional<juce::AudioPlayHead::PositionInfo>& position) {
    if (position) {
        const auto bpm=position->getBpm();
        if (bpm && std::isfinite(*bpm) && *bpm>=1.0 && *bpm<=1000.0) return *bpm;
    }
    return 0.0;
}

class Pedalboard {
public:
    explicit Pedalboard(juce::AudioProcessor& owner) : Pedalboard(&owner) {}
    Pedalboard() : Pedalboard(nullptr) {}

private:
    explicit Pedalboard(juce::AudioProcessor* owner) {
        const auto add=[&](juce::AudioProcessorParameter* parameter) {
            if (owner) owner->addParameter(parameter);
            else offlineParameters.emplace_back(parameter);
        };
        for (size_t i=0;i<pedalNames.size();++i) {
            const auto key="pedal"+juce::String(int(i));
            const juce::String name=pedalNames[i];
            add(engage[i]=new juce::AudioParameterBool({key+"On",1},name+" Engage",false));
            add(amount[i]=new juce::AudioParameterFloat({key+"Amount",1},name+" "+pedalControlNames[i],
                juce::NormalisableRange<float>{0,1},0.45f));
            add(mix[i]=new juce::AudioParameterFloat({key+"Mix",1},name+" Mix",
                juce::NormalisableRange<float>{0,1},0.65f));
        }
        // Append parameters to preserve the original host automation indices.
        for (size_t i=0;i<pedalNames.size();++i)
            add(level[i]=new juce::AudioParameterFloat(
                {"pedal"+juce::String(int(i))+"WetLevel",1},juce::String(pedalNames[i])+" Wet Level",
                juce::NormalisableRange<float>{-12.0f,6.0f,0.1f},0.0f));
        add(outputLevel=new juce::AudioParameterFloat({"fxOutput",1},"Master Volume",
            juce::NormalisableRange<float>{-60.f,6.f,.1f},0.f));
        add(vocalComp=new juce::AudioParameterFloat({"vocalCompress",1},"Vocal Compression",
            juce::NormalisableRange<float>{0,1},0.f));
        add(vocalDeEss=new juce::AudioParameterFloat({"vocalDeEss",1},"Vocal De-ess",
            juce::NormalisableRange<float>{0,1},0.f));
        add(vocalGate=new juce::AudioParameterFloat({"vocalGate",1},"Vocal Gate",
            juce::NormalisableRange<float>{0,1},0.f));
        add(vocalCut=new juce::AudioParameterFloat({"vocalCut",1},"Vocal Low Cut",
            juce::NormalisableRange<float>{0,1},0.f));
        for (size_t i=0;i<toneParameters.size();++i) {
            const auto& spec=StompToneTools::parameters[i];
            add(toneParameters[i]=new juce::AudioParameterFloat(
                {"stompTone_"+juce::String(spec.id),1},spec.name,juce::NormalisableRange<float>{0.f,1.f},spec.initial));
        }
        add(chainEnabled=new juce::AudioParameterBool({"generatedFxEnabled",1},"Generated FX Chain",false));
        for (size_t i=0;i<chainValues.size();++i) {
            const auto& spec=GeneratedFx::specs[i];
            const bool discrete=i==GeneratedFx::filterMode || i==GeneratedFx::modulationType ||
                i==GeneratedFx::division || i==GeneratedFx::pingPong || i==GeneratedFx::crushBits;
            add(chainValues[i]=new juce::AudioParameterFloat({"generatedFxValue"+juce::String(int(i)),1},
                juce::String("Chain ")+spec.label,
                juce::NormalisableRange<float>{float(spec.low),float(spec.high),discrete ? 1.f : 0.f},float(spec.initial)));
        }
        for (size_t i=0;i<chainBypass.size();++i)
            add(chainBypass[i]=new juce::AudioParameterBool({"generatedFxBypass"+juce::String(int(i)),1},
                juce::String(GeneratedFx::moduleNames[i])+" Bypass",false));

    }

    std::vector<std::unique_ptr<juce::AudioProcessorParameter>> offlineParameters;

public:
    juce::AudioParameterBool& generatedChainEnabled() const { return *chainEnabled; }
    juce::AudioParameterFloat& generatedControl(GeneratedFx::Control index) const { return *chainValues[size_t(index)]; }
    juce::AudioParameterBool& generatedModuleBypass(GeneratedFx::Module index) const { return *chainBypass[size_t(index)]; }

    void loadGeneratedChain(const GeneratedFx::Preset& preset) {
        for (size_t i=0;i<chainValues.size();++i)
            chainValues[i]->setValueNotifyingHost(chainValues[i]->convertTo0to1(float(preset.values[i])));
        for (size_t i=0;i<chainBypass.size();++i)
            chainBypass[i]->setValueNotifyingHost(preset.bypass[i] ? 1.f : 0.f);
        chainEnabled->setValueNotifyingHost(1.f);
    }

    void prepare(double sampleRate) {
        rate=sampleRate;
        generatedFx.prepare(rate);
        chainBlend.reset(rate,.025);
        chainBlend.setCurrentAndTargetValue(chainEnabled->get() ? 1. : 0.);
        toneTools.prepare(sampleRate);
        vocalLow={};
        vocalCutLow={};
        vocalDetector={};
        gateGain=1.;
        vocalSplit=1.-std::exp(-6.283185307179586*5800/rate);
        vocalAttack=1.-std::exp(-1./(.004*rate));
        vocalRelease=1.-std::exp(-1./(.075*rate));
        comparison.reset(rate,0.015);
        comparison.setCurrentAndTargetValue(dryComparison.load() ? 0.0 : 1.0);
        outputGain.reset(rate,.015);
        outputGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(double(outputLevel->get())));
        presetGain.reset(rate,.015);
        presetGain.setCurrentAndTargetValue(presetTrim.load());
        for (size_t i=0;i<state.size();++i) {
            auto& slot=state[i];
            slot={};
            if (i>=4) slot.line.resize(size_t(rate*2)+4);
        }
    }

    using Order=std::array<size_t,pedalNames.size()>;
    Order order() const {
        Order result;
        const auto bits=packedOrder.load();
        for (size_t i=0;i<result.size();++i) result[i]=size_t((bits>>(i*4))&15u);
        return result;
    }
    void move(size_t from,size_t to) {
        auto updated=order();
        if (from>=updated.size() || to>=updated.size()) return;
        const auto moved=updated[from];
        if (from<to) std::move(updated.begin()+from+1,updated.begin()+to+1,updated.begin()+from);
        if (from>to) std::move_backward(updated.begin()+to,updated.begin()+from,updated.begin()+from+1);
        updated[to]=moved;
        setOrder(updated);
    }
    void swapSlots(size_t first,size_t second) {
        auto updated=order();
        if (first>=updated.size() || second>=updated.size() || first==second) return;
        std::swap(updated[first],updated[second]);
        setOrder(updated);
    }
    inline static constexpr std::array<const char*,30> presetNames{
        "Copper Room","Slow Atmosphere","Broken Signal","Reverse Tape","Clean Space",
        "Pulse Echo","Warm Tape Room","Shimmer Bed","Broken Loop","Velvet Relay",
        "Neon Undertow","Static Orchard","Chrome Afterimage","Subway Bloom","Midnight Switch",
        "Amber Feedback","Ghost Carousel","Rust Circuit","Low Orbit","Glass Tremor",
        "Tunnel Lantern","Dust Prism","Afterhours Drift","Satin Static","Ghost Platform",
        "Copper Eclipse","Sidewalk Echo","Silver Current","Tape Eclipse","Violet Decay"};

    void loadPreset(int index) {
        chainEnabled->setValueNotifyingHost(0.f);
        constexpr std::array<std::array<int,4>,presetNames.size()> combinations{{
            {{0,1,6,7}}, {{4,5,7,10}}, {{2,3,8,9}}, {{5,6,8,11}}, {{4,6,7,-1}}, {{1,3,6,-1}}, {{0,5,7,-1}}, {{1,4,10,7}}, {{2,9,11,-1}},
            {{1,5,6,-1}}, {{3,8,11,7}}, {{2,4,10,-1}}, {{5,8,6,-1}}, {{0,11,7,-1}}, {{1,3,9,10}},
            {{0,6,5,-1}}, {{8,4,7,6}}, {{2,1,5,-1}}, {{11,1,7,-1}}, {{3,4,6,-1}},
            {{9,6,7,-1}}, {{5,2,10,7}}, {{11,5,4,-1}}, {{4,2,7,-1}}, {{8,9,11,-1}},
            {{0,1,8,7}}, {{6,3,9,-1}}, {{1,4,6,10}}, {{5,11,8,-1}}, {{10,7,6,-1}}
        }};
        if (index<0 || index>=int(combinations.size())) return;
        clearVocalControls();
        resetToneTools();
        Order updated{};
        size_t cursor=0;
        for (const int pedal:combinations[size_t(index)])
            if (pedal>=0) updated[cursor++]=size_t(pedal);
        for (size_t i=0;i<engage.size();++i) {
            const auto included=std::find(combinations[size_t(index)].begin(),combinations[size_t(index)].end(),int(i))
                !=combinations[size_t(index)].end();
            if (!included) updated[cursor++]=i;
            engage[i]->setValueNotifyingHost(included ? 1.0f : 0.0f);
            amount[i]->setValueNotifyingHost(included ? float(34+7*((i+size_t(index))%5))/100.0f : 0.45f);
            level[i]->setValueNotifyingHost(level[i]->convertTo0to1(0.0f));
            mix[i]->setValueNotifyingHost(included ? float(32+6*((i+size_t(index))%5))/100.0f : 0.65f);
        }
        setOrder(updated);
        matchPresetLevel();
    }

    inline static constexpr std::array<const char*,9> vocalNames{
        "Clean Lead","Silky R&B","Rap Presence","Wide Hooks","Short Slap","Airy Ad-libs",
        "Low Growl","Cutting Scream","Wide Shout"};

    std::array<juce::AudioParameterFloat*,4> vocalParameters() const {
        return {vocalComp,vocalDeEss,vocalGate,vocalCut};
    }
    void clearVocalControls() {
        for (auto* parameter:vocalParameters()) parameter->setValueNotifyingHost(0);
    }

    void loadVocalPreset(int index) {
        chainEnabled->setValueNotifyingHost(0.f);
        struct Recipe {
            float comp,ess,gate,cut;
            std::array<int,3> pedals;
            std::array<float,3> amount,mix;
        };
        constexpr std::array<Recipe,vocalNames.size()> recipes{{
            {.38f,.36f,.12f,.29f,{7,-1,-1},{.18f,0,0},{.09f,0,0}},
            {.48f,.46f,.14f,.36f,{4,7,6},{.16f,.32f,.55f},{.12f,.22f,.12f}},
            {.62f,.42f,.23f,.47f,{0,6,-1},{.13f,.27f,0},{.16f,.09f,0}},
            {.32f,.24f,.16f,.42f,{4,7,-1},{.46f,.39f,0},{.35f,.2f,0}},
            {.44f,.26f,.22f,.36f,{6,7,-1},{.07f,.14f,0},{.29f,.10f,0}},
            {.26f,.32f,.13f,.56f,{5,6,7},{.20f,.68f,.63f},{.16f,.23f,.36f}},
            {.66f,.42f,.50f,.22f,{0,4,7},{.55f,.25f,.24f},{.39f,.22f,.11f}},
            {.73f,.57f,.42f,.48f,{0,6,7},{.64f,.16f,.27f},{.46f,.12f,.15f}},
            {.58f,.38f,.39f,.36f,{0,4,7},{.34f,.59f,.35f},{.31f,.39f,.20f}}
        }};
        if (!juce::isPositiveAndBelow(index,int(recipes.size()))) return;
        const auto& recipe=recipes[size_t(index)];
        resetToneTools();
        vocalComp->setValueNotifyingHost(recipe.comp);
        vocalDeEss->setValueNotifyingHost(recipe.ess);
        vocalGate->setValueNotifyingHost(recipe.gate);
        vocalCut->setValueNotifyingHost(recipe.cut);
        Order updated{};
        size_t next=0;
        for (int pedal:recipe.pedals)
            if (pedal>=0) updated[next++]=size_t(pedal);
        for (size_t i=0;i<engage.size();++i) {
            const auto found=std::find(recipe.pedals.begin(),recipe.pedals.end(),int(i));
            const bool enabled=found!=recipe.pedals.end();
            if (!enabled) updated[next++]=i;
            const auto slot=size_t(found-recipe.pedals.begin());
            engage[i]->setValueNotifyingHost(enabled ? 1.f : 0.f);
            amount[i]->setValueNotifyingHost(enabled ? recipe.amount[slot] : .45f);
            mix[i]->setValueNotifyingHost(enabled ? recipe.mix[slot] : .65f);
            level[i]->setValueNotifyingHost(level[i]->convertTo0to1(0.f));
        }
        setOrder(updated);
        matchPresetLevel();
    }

    void rollChain(juce::Random& random) {
        chainEnabled->setValueNotifyingHost(0.f);
        const auto previous=order();
        const std::array<size_t,3> picks{
            size_t(random.nextInt(3)),size_t(3+random.nextInt(3)),size_t(6+random.nextInt(6))};
        auto chosen=picks;
        if (std::equal(chosen.begin(),chosen.end(),previous.begin()))
            chosen.back()=6+(chosen.back()-6+1)%6;
        Order updated{};
        std::copy(chosen.begin(),chosen.end(),updated.begin());
        size_t next=chosen.size();
        for (const auto pedal : previous) {
            const bool selected=std::find(chosen.begin(),chosen.end(),pedal)!=chosen.end();
            engage[pedal]->setValueNotifyingHost(selected ? 1.0f : 0.0f);
            if (!selected) updated[next++]=pedal;
            vary(*amount[pedal],0.15f,0.85f,random);
            vary(*mix[pedal],0.15f,0.65f,random);
            vary(*level[pedal],0.17f,0.78f,random);
        }
        setOrder(updated);
        matchPresetLevel();
    }
    void shuffleChain(int slots,juce::Random& random) {
        slots=std::clamp(slots,1,8);
        auto updated=order();
        for (size_t i=updated.size()-1;i>0;--i)
            std::swap(updated[i],updated[size_t(random.nextInt(int(i+1)))]);
        if (updated==order()) std::rotate(updated.begin(),updated.begin()+1,updated.end());
        for (size_t i=0;i<updated.size();++i) {
            const auto pedal=updated[i];
            engage[pedal]->setValueNotifyingHost(int(i)<slots ? 1.f : 0.f);
            if (int(i)>=slots) continue;
            vary(*amount[pedal],.18f,.72f,random);
            vary(*mix[pedal],.18f,.58f,random);
        }
        setOrder(updated);
        matchPresetLevel();
    }

    // Measure each chain against a reference with bass, sustained midrange,
    // and short transients. Match the wet chain before the independent output knob.
    void matchPresetLevel() {
        Pedalboard reference;
        juce::XmlElement state("Measurement");
        save(state,false);
        state.removeAttribute("fxPresetTrim");
        reference.restore(state,false);
        constexpr int probeRate=24000;
        reference.prepare(probeRate);
        reference.beginBlock(120);
        double dryPower=0,wetPower=0,peak=0;
        for (int frame=0;frame<probeRate*2;++frame) {
            const double t=double(frame)/probeRate;
            const double hit=std::fmod(t,.25);
            const auto probe=[&](double offset) {
                constexpr double tau=6.283185307179586;
                return .16*std::sin(tau*73*t)*std::exp(-6*hit)
                    +.055*std::sin(tau*330*t+offset)+.039*std::sin(tau*599*t-offset)
                    +.09*std::sin(tau*2303*t+offset)*std::exp(-90*hit);
            };
            const std::array<double,2> dry{probe(.1),probe(.9)};
            const auto wet=reference.process(dry);
            dryPower+=dry[0]*dry[0]+dry[1]*dry[1];
            wetPower+=wet[0]*wet[0]+wet[1]*wet[1];
            peak=std::max({peak,std::abs(wet[0]),std::abs(wet[1])});
        }
        const double gain=wetPower>.0001 ? std::min(.8/std::max(.001,peak),
                                  std::clamp(std::sqrt(dryPower/wetPower),.5,2.)) : 1.;
        presetTrim.store(gain);
    }

    void setDryComparison(bool enabled) { dryComparison.store(enabled); }
    bool isDryComparison() const { return dryComparison.load(); }

    const auto& toneControls() const { return toneParameters; }
    StompToneTools& toneStage() { return toneTools; }
    void setTone(StompToneTools::Control control,float value) {
        toneParameters[size_t(control)]->setValueNotifyingHost(std::clamp(value,0.f,1.f));
    }
    void resetToneTools() {
        for (size_t i=0;i<toneParameters.size();++i)
            toneParameters[i]->setValueNotifyingHost(StompToneTools::parameters[i].initial);
    }
    void loadTrackingPreset() {
        chainEnabled->setValueNotifyingHost(0.f);
        loadVocalPreset(0);
        for (auto* pedal:engage) pedal->setValueNotifyingHost(0.f);
        vocalComp->setValueNotifyingHost(.29f);
        vocalDeEss->setValueNotifyingHost(.25f);
        vocalCut->setValueNotifyingHost(.28f);
        vocalGate->setValueNotifyingHost(.08f);
        matchPresetLevel();
    }

    void beginBlock(double bpm=0) {
        GeneratedFx::Preset generated;
        for (size_t i=0;i<chainValues.size();++i) generated.values[i]=chainValues[i]->get();
        for (size_t i=0;i<chainBypass.size();++i) generated.bypass[i]=chainBypass[i]->get();
        generatedFx.configure(generated,bpm);
        chainBlend.setTargetValue(chainEnabled->get() ? 1. : 0.);
        const double beat=bpm>0 ? 60.0/bpm : 0.0;
        constexpr std::array<double,6> beatDivisions{0.125,0.25,1.0/3.0,0.5,0.75,1.0};
        auto syncedSeconds=[&](double amount,double maximum) {
            auto index=size_t(std::clamp(int(amount*beatDivisions.size()),0,int(beatDivisions.size())-1));
            while (index>0 && beat*beatDivisions[index]>maximum) --index;
            return std::min(maximum,beat*beatDivisions[index]);
        };
        processingOrder=order();
        comparison.setTargetValue(dryComparison.load() ? 0.0 : 1.0);
        outputGain.setTargetValue(juce::Decibels::decibelsToGain(double(outputLevel->get())));
        compression=vocalComp->get();
        deEss=vocalDeEss->get();
        gate=vocalGate->get();
        lowCut=vocalCut->get();
        cutCoefficient=1.-std::exp(-6.283185307179586*(35.+220.*lowCut)/rate);
        vocalActive=compression>0 || deEss>0 || gate>0 || lowCut>0;
        StompToneTools::Values toneValues;
        for (size_t i=0;i<toneValues.size();++i) toneValues[i]=toneParameters[i]->get();
        toneTools.beginBlock(toneValues,bpm);
        hasWetSignal=vocalActive || toneTools.active();
        for (size_t i=0;i<state.size();++i) {
            auto& slot=state[i];
            slot.active=engage[i]->get();
            slot.amount=amount[i]->get();
            slot.wetGain=juce::Decibels::decibelsToGain(double(level[i]->get()));
            slot.mix=slot.active ? mix[i]->get() : 0.0;
            hasWetSignal|=slot.mix>0.;
            const double interval=beat>0 ? syncedSeconds(slot.amount,1e9) : 0.0;
            const double hz=interval>0 ? 1.0/interval : 0.15+slot.amount*(i==3 ? 11.0 : 1.8);
            slot.step=6.283185307179586*hz/rate;
            slot.delay=rate*(beat>0 ? syncedSeconds(slot.amount,1.99) : 0.055+slot.amount*0.67);
            slot.stereoOffset=beat>0 ? 1.0 : 1.13;
            slot.window=std::max(1u,unsigned(rate*(beat>0 ? syncedSeconds(slot.amount,0.64) : 0.075+0.36*slot.amount)));
            slot.filter=1-std::exp(-6.283185307179586*(120+slot.amount*9500)/rate);
        }
        presetGain.setTargetValue(hasWetSignal ? presetTrim.load() : 1.);
    }

    std::array<double,2> process(std::array<double,2> signal) {
        const auto input=signal;
        signal=toneTools.pre(signal);
        if (vocalActive) {
            std::array<double,2> highs{};
            for (size_t c=0;c<2;++c) {
                vocalCutLow[c]+=cutCoefficient*(signal[c]-vocalCutLow[c]);
                if (lowCut>0) signal[c]-=vocalCutLow[c]*std::min(1.,lowCut*8.);
                vocalLow[c]+=vocalSplit*(signal[c]-vocalLow[c]);
                highs[c]=signal[c]-vocalLow[c];
            }
            const auto peak=std::max(std::abs(signal[0]),std::abs(signal[1]));
            const auto sibilance=std::max(std::abs(highs[0]),std::abs(highs[1]));
            const std::array<double,2> targets{peak,sibilance};
            for (size_t q=0;q<targets.size();++q) {
                const auto coefficient=targets[q]>vocalDetector[q] ? vocalAttack : vocalRelease;
                vocalDetector[q]+=coefficient*(targets[q]-vocalDetector[q]);
            }
            const double gain=1./(1.+compression*4.*std::max(0.,vocalDetector[0]-.12));
            const double reduction=deEss*std::clamp((vocalDetector[1]-.025)*7.,0.,.9);
            const auto gateTarget=gate>0 && vocalDetector[0]<(0.003+.048*gate) ? 1.-.96*gate : 1.;
            gateGain+=(gateTarget>gateGain ? vocalAttack : vocalRelease)*(gateTarget-gateGain);
            for (size_t c=0;c<2;++c) signal[c]=(signal[c]-highs[c]*reduction)*gain*gateGain;
        }
        constexpr double tau=6.283185307179586;
        for (const auto i:processingOrder) {
            auto& slot=state[i];
            if (!slot.active || slot.mix==0) continue;
            const auto dry=signal;
            const auto a=slot.amount;
            if (i==0) {
                const auto drive=1+a*13;
                for (auto& value:signal) value=std::tanh(value*drive)/std::sqrt(drive);
            } else if (i==1) {
                for (size_t c=0;c<2;++c) {
                    slot.memory[c]+=slot.filter*(dry[c]-slot.memory[c]);
                    signal[c]=slot.memory[c];
                }
            } else if (i==2) {
                if (slot.counter++%unsigned(1+31*a)==0) {
                    const auto steps=std::exp2(14-11*a);
                    for (size_t c=0;c<2;++c) slot.memory[c]=std::round(dry[c]*steps)/steps;
                }
                signal=slot.memory;
            } else if (i==3) {
                const auto gain=0.5+0.5*std::sin(slot.phase);
                for (auto& value:signal) value*=gain;
            } else if (!slot.line.empty()) {
                const auto index=slot.index;
                const auto length=slot.line.size();
                auto read=[&](double back,size_t c) {
                    back=std::clamp(back,1.0,double(length-2));
                    const auto offset=size_t(back);
                    const auto fraction=back-double(offset);
                    const auto first=(index+length-offset)%length;
                    return slot.line[first][c]*(1-fraction)+slot.line[(first+length-1)%length][c]*fraction;
                };
                std::array<double,2> feedback{};
                for (size_t c=0;c<2;++c) {
                    if (i==4 || i==5) {
                        const auto depth=i==4 ? 0.002+a*0.007 : 0.0004+a*0.003;
                        signal[c]=read(rate*((i==4 ? 0.016 : 0.009)+depth*std::sin(slot.phase+c*1.2)),c);
                        if (i==4) signal[c]=0.58*dry[c]+0.42*signal[c];
                    } else if (i==6) {
                        signal[c]=read(slot.delay*(c==0 ? 1.0 : slot.stereoOffset),c);
                        feedback[c]=0.46*signal[c];
                    } else if (i==7) {
                        signal[c]=(read(rate*(0.029+c*0.006),c)+0.7*read(rate*(0.053+c*0.011),1-c)
                            +0.55*read(rate*0.083,c))/2.25;
                        feedback[c]=(0.22+0.57*a)*signal[c];
                    } else {
                        const auto window=slot.window;
                        const auto pos=slot.counter%window;
                        const auto fade=std::min({1.0,pos/(rate*0.006),(window-pos)/(rate*0.006)});
                        const auto back=i==8 ? 2.0*pos+1 : i==9 ? double(window*(1+(slot.counter/window)%3))
                            : i==10 ? window+pos*0.65+std::sin(slot.phase+c)*window*0.3
                                    : window+pos*0.5;
                        signal[c]=fade*read(back,c);
                    }
                    slot.line[index][c]=dry[c]+feedback[c];
                }
                slot.index=(index+1)%length;
                if (i>=8) ++slot.counter;
            }
            slot.phase+=slot.step;
            if (slot.phase>=tau) slot.phase-=tau;
            for (size_t c=0;c<2;++c) signal[c]=dry[c]+slot.mix*(slot.wetGain*signal[c]-dry[c]);
        }
        const auto wet=comparison.getNextValue();
        const auto trim=presetGain.getNextValue();
        if (hasWetSignal)
            for (auto& channel:signal) channel*=trim;
        signal=toneTools.post(signal);
        const double chain=chainBlend.getNextValue();
        if (chain>0.) {
            const auto generated=generatedFx.process(input);
            for (size_t c=0;c<signal.size();++c) signal[c]+=chain*(generated[c]-signal[c]);
        }
        for (size_t channel=0;channel<signal.size();++channel)
            signal[channel]=input[channel]+wet*(signal[channel]-input[channel]);
        return signal;
    }

    double nextOutputGain() { return outputGain.getNextValue(); }
    void publishOutputPeaks(const std::array<float,2>& peaks) noexcept {
        for (size_t i=0;i<outputPeaks.size();++i) {
            auto previous=outputPeaks[i].load(std::memory_order_relaxed);
            while (peaks[i]>previous && !outputPeaks[i].compare_exchange_weak(previous,peaks[i],std::memory_order_relaxed)) {}
        }
    }
    std::array<float,2> takeOutputPeaks() noexcept {
        return {outputPeaks[0].exchange(0.f),outputPeaks[1].exchange(0.f)};
    }

    void save(juce::XmlElement& xml,bool includeOutput=true) const {
        xml.setAttribute("fxPresetTrim",presetTrim.load());
        xml.setAttribute(chainEnabled->getParameterID(),chainEnabled->get());
        for (const auto* parameter:chainValues) xml.setAttribute(parameter->getParameterID(),double(parameter->get()));
        for (const auto* parameter:chainBypass) xml.setAttribute(parameter->getParameterID(),parameter->get());
        for (auto* parameter:vocalParameters())
            xml.setAttribute(parameter->getParameterID(),double(parameter->get()));
        for (auto* parameter:toneParameters)
            xml.setAttribute(parameter->getParameterID(),double(parameter->get()));
        if (includeOutput) xml.setAttribute("fxOutput",double(outputLevel->get()));
        xml.setAttribute("pedalOrder",juce::String(juce::int64(packedOrder.load())));
        for (size_t i=0;i<state.size();++i) {
            for (const auto* parameter : std::array<const juce::RangedAudioParameter*,4>{engage[i],amount[i],mix[i],level[i]})
                xml.setAttribute(parameter->getParameterID(),double(parameter->getValue()));
        }
    }
    void restore(const juce::XmlElement& xml,bool includeOutput=true) {
        for (size_t i=0;i<chainValues.size();++i) {
            const auto& spec=GeneratedFx::specs[i];
            const auto value=xml.getDoubleAttribute(chainValues[i]->getParameterID(),spec.initial);
            chainValues[i]->setValueNotifyingHost(chainValues[i]->convertTo0to1(
                float(std::isfinite(value) ? std::clamp(value,spec.low,spec.high) : spec.initial)));
        }
        for (auto* parameter:chainBypass)
            parameter->setValueNotifyingHost(xml.getBoolAttribute(parameter->getParameterID()) ? 1.f : 0.f);
        chainEnabled->setValueNotifyingHost(xml.getBoolAttribute(chainEnabled->getParameterID()) ? 1.f : 0.f);
        for (auto* parameter:vocalParameters()) {
            const auto value=xml.getDoubleAttribute(parameter->getParameterID(),0.);
            parameter->setValueNotifyingHost(std::isfinite(value) ? float(std::clamp(value,0.,1.)) : 0.f);
        }
        for (size_t i=0;i<toneParameters.size();++i) {
            const auto fallback=StompToneTools::parameters[i].initial;
            const auto value=xml.getDoubleAttribute(toneParameters[i]->getParameterID(),fallback);
            toneParameters[i]->setValueNotifyingHost(std::isfinite(value) ? float(std::clamp(value,0.,1.)) : fallback);
        }
        const auto trim=xml.getDoubleAttribute("fxPresetTrim",1.);
        presetTrim.store(std::isfinite(trim) ? std::clamp(trim,.01,2.) : 1.);
        if (includeOutput) {
            const auto db=xml.getDoubleAttribute("fxOutput",0.);
            outputLevel->setValueNotifyingHost(outputLevel->convertTo0to1(
                std::isfinite(db) ? float(std::clamp(db,-60.,6.)) : 0.f));
        }
        constexpr auto defaultOrder=uint64_t{0xba9876543210};
        const auto bits=uint64_t(xml.getStringAttribute("pedalOrder",juce::String(juce::int64(defaultOrder))).getLargeIntValue());
        unsigned seen=0;
        for (size_t i=0;i<state.size();++i) {
            const auto pedal=(bits>>(i*4))&15u;
            if (pedal<state.size()) seen|=1u<<pedal;
        }
        packedOrder.store(seen==0xfff ? bits : defaultOrder);
        for (size_t i=0;i<state.size();++i) {
            for (auto* parameter : std::array<juce::RangedAudioParameter*,4>{engage[i],amount[i],mix[i],level[i]}) {
                const auto value=xml.getDoubleAttribute(parameter->getParameterID(),parameter->getDefaultValue());
                parameter->setValueNotifyingHost(std::isfinite(value) ? float(std::clamp(value,0.0,1.0)) : parameter->getDefaultValue());
            }
        }
    }

    juce::AudioParameterFloat* outputLevel=nullptr;
    juce::AudioParameterFloat *vocalComp=nullptr,*vocalDeEss=nullptr,*vocalGate=nullptr,*vocalCut=nullptr;
    std::array<juce::AudioParameterBool*,12> engage{};
    std::array<juce::AudioParameterFloat*,12> amount{}, mix{}, level{};
private:
    std::array<juce::AudioParameterFloat*,StompToneTools::count> toneParameters{};
    std::array<std::atomic<float>,2> outputPeaks{};
    StompToneTools toneTools;
    GeneratedFx generatedFx;
    juce::AudioParameterBool* chainEnabled=nullptr;
    std::array<juce::AudioParameterBool*,GeneratedFx::modules> chainBypass{};
    std::array<juce::AudioParameterFloat*,GeneratedFx::count> chainValues{};
    juce::SmoothedValue<double> chainBlend{0.};
    static void vary(juce::RangedAudioParameter& parameter,float low,float high,juce::Random& random) {
        auto value=low+(high-low)*random.nextFloat();
        if (std::abs(value-parameter.getValue())<0.035f)
            value=value<(low+high)*0.5f ? high : low;
        parameter.beginChangeGesture();
        parameter.setValueNotifyingHost(value);
        parameter.endChangeGesture();
    }
    void setOrder(const Order& updated) {
        uint64_t bits=0;
        for (size_t i=0;i<updated.size();++i) bits|=uint64_t(updated[i])<<(i*4);
        packedOrder.store(bits);
    }
    std::atomic<uint64_t> packedOrder{0xba9854321760};
    Order processingOrder{};
    struct Slot {
        std::vector<std::array<double,2>> line;
        std::array<double,2> memory{};
        size_t index=0;
        unsigned counter=0,window=1;
        double delay=1,stereoOffset=1.13;
        double phase=0, step=0, amount=0, mix=0, wetGain=1, filter=0;
        bool active=false;
    };
    std::array<Slot,12> state;
    double rate=44100;
    std::atomic<bool> dryComparison{false};
    std::atomic<double> presetTrim{1.};
    bool hasWetSignal=false,vocalActive=false;
    std::array<double,2> vocalLow{},vocalCutLow{},vocalDetector{};
    double vocalSplit=0,vocalAttack=0,vocalRelease=0,compression=0,deEss=0;
    double gate=0,gateGain=1.,lowCut=0,cutCoefficient=0;
    juce::SmoothedValue<double> comparison{1.0},outputGain{1.0},presetGain{1.0};
};
}
