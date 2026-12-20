#include "GeneratedFx.h"
#include "ChopFlipMidi.h"
#include "CategoryPrompt.h"
#include "DrumVoiceBank.h"
#include "Engine.h"
#include "FactoryDrumCharts.h"
#include "ControllerPads.h"
#include "SampleAnalysis.h"
#include <cmath>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>
#include <set>
#include <map>
#include <tuple>

int main(int argc, char** argv) {
    using namespace bgp;
    // Fixed key, tempo and style should still produce different phrases.
    for (int role : {chords,melody,bass}) {
        Settings settings;
        settings.genre=0;
        settings.key=6;
        settings.scale=1;
        settings.mask=roleBit(role);
        settings.bass808=role==bass;
        std::set<std::vector<std::pair<int,int>>> phrases;
        for (uint32_t seed=0;seed<24;++seed) {
            settings.seed=seed;
            std::vector<std::pair<int,int>> phrase;
            for (const auto& note : generate(settings,true)) {
                if (!valid(settings,note) || note.role!=role) return 250;
                const int degree=(note.pitch-settings.key+12)%12;
                const auto& scale=scales[size_t(settings.scale)];
                if (std::find(scale.begin(),scale.end(),degree)==scale.end()) return 251;
                phrase.emplace_back(note.startTick(),note.pitch);
            }
            if (phrase.empty()) return 252;
            phrases.insert(std::move(phrase));
        }
        if (phrases.size()<18) return 253;
    }
    SynthPatch source;
    source.enabled=true;
    for (uint32_t seed=0;seed<24;++seed) {
        const auto next=source.contrastingVariation(seed);
        if (!next.enabled || next.values[SynthPatch::waveA]==source.values[SynthPatch::waveA] ||
            std::abs(next.values[SynthPatch::cutoff]-source.values[SynthPatch::cutoff])<18) return 254;
        for (size_t index=0;index<next.values.size();++index)
            if (next.values[index]<SynthPatch::minimum[index] ||
                next.values[index]>SynthPatch::maximum[index]) return 255;
        source=next;
    }
    for (int profile=0;profile<int(controllerProfiles.size());++profile) {
        if (!controllerProfiles[size_t(profile)].chromaticPads) continue;
        for (const int base:{24,36,52,112}) {
            for (int pad=0;pad<16;++pad)
                if (controllerPadForNote(base+pad,profile,base,Kit::notes)!=pad) return 233;
            if (controllerPadForNote(base-1,profile,base,Kit::notes)!=-1 ||
                controllerPadForNote(base+16,profile,base,Kit::notes)!=-1) return 234;
        }
    }
    if (controllerPadForNote(82,0,36,Kit::notes)!=9) return 235;
    for (int key = 0; key < 12; ++key)
        for (int scale = 0; scale < int(scales.size()); ++scale)
            for (int bars : {4, 32}) {
                Settings s;
                s.key = key; s.scale = scale; s.bars = bars;
                auto pattern = generate(s);
                unsigned seen = 0;
                for (auto n : pattern) {
                    if (!valid(s, n)) return 1;
                    seen |= 1u << n.role;
                    if (!rhythmic(n.role)) {
                        int pitch = (n.pitch + 12 - key) % 12;
                        if (std::find(scales[scale].begin(), scales[scale].end(), pitch)
                            == scales[scale].end()) return 2;
                    }
                }
                if (seen != allRoles) return 3;
                s.mask = 1u << melody;
                for (auto n : generate(s)) if (n.role != melody) return 4;
            }
    for (int genre = 0; genre < int(genreNames.size()); ++genre) {
        Settings profile;
        profile.genre = genre;
        profile.tempo = genreTempo(genre);
        auto pattern = generate(profile);
        if (pattern.empty() || !std::all_of(pattern.begin(), pattern.end(),
                [&](auto note) { return valid(profile, note); })) return 6;
    }
    std::set<std::set<std::pair<int,int>>> regionalPatterns;
    for (const int genre:{detroitGenre,hyphyGenre}) {
        for (unsigned seed:{0u,2u}) {
            Settings settings;
            settings.genre=genre;
            settings.mask=roleBit(drums);
            settings.seed=seed;
            std::set<std::pair<int,int>> hits;
            for (const auto& note:generate(settings)) hits.emplace(note.step,note.pitch);
            if (hits.count({4,39})!=1 || hits.count({12,39})!=1
                || !regionalPatterns.insert(std::move(hits)).second) return 236;
        }
    }
    {
        Settings settings;
        settings.genre=reggaetonGenre;
        settings.mask=roleBit(drums);
        settings.bars=4;
        settings.humanize=0;
        settings.swing=50;
        auto pattern=generate(settings);
        if (genreTempo(reggaetonGenre)!=96 || pattern.empty()) return 237;
        for (const auto& n:pattern) {
            if (n.step>=3*stepsPerBar+12) continue; // Written turnaround.
            const int step=n.step%stepsPerBar;
            const unsigned mask=n.pitch==36 ? 0x1111 : n.pitch==38 ? 0x4848 : n.pitch==42 ? 0x8484
                : n.pitch==46 && n.step/stepsPerBar==3 ? 0x4000 : 0;
            if ((mask&(1u<<step))==0) return 238;
        }
    }
    for (const auto& chart:factoryDrumCharts) {
        if (chart.hits.empty() || chart.hits.size()%5!=0) return 239;
        std::set<std::pair<int,int>> hits;
        for (size_t i=0;i<chart.hits.size();i+=5) {
            const auto hit=decodeDrumChartHit(chart.hits.substr(i,5));
            if (hit.tick>=chart.bars*ticksPerBar || hit.velocity<1 ||
                std::find(Kit::notes.begin(),Kit::notes.end(),hit.pitch)==Kit::notes.end() ||
                !hits.emplace(hit.tick,hit.pitch).second) return 240;
        }
        for (int bars:{1,4,8,32}) {
            Settings settings;
            settings.bars=bars;
            settings.genre=chart.genre;
            for (bool triplets:{false,true}) {
                settings.drumTriplets=triplets;
                Pattern pattern{{0,1,60,100,melody}};
                applyFactoryDrumChart(pattern,chart,settings);
                if (pattern.size()<2 || pattern.front().role!=melody ||
                    !std::all_of(pattern.begin(),pattern.end(),[&](const auto& n) { return valid(settings,n); }))
                    return 241;
            }
        }
    }
    std::cout << std::size(factoryDrumCharts) << " factory drum MIDI options verified\n";
    {
        Settings settings;
        auto& patch=settings.synthPatch;
        patch=patch.generateResonator(4);
        const auto initial=patch.resonator;
        patch.resonator.locks=Resonator::rhythmLock|Resonator::tuningLock;
        patch=patch.generateResonator(5);
        const auto& next=patch.resonator.values;
        if (next[Resonator::material]==initial.values[Resonator::material] ||
            next[Resonator::rhythm]!=initial.values[Resonator::rhythm] ||
            next[Resonator::motion]!=initial.values[Resonator::motion] ||
            next[Resonator::tuning]!=initial.values[Resonator::tuning]) return 242;
        patch.resonator.values[Resonator::motion]=100;
        double difference=0.,peak=0.;
        for (int i=1;i<48000;i+=23) {
            const auto age=i/48000.;
            settings.tempo=96;
            const auto slow=renderVoice(settings,synth,60,age,0,.85,48000);
            settings.tempo=153;
            const auto fast=renderVoice(settings,synth,60,age,0,.85,48000);
            if (!std::isfinite(slow) || !std::isfinite(fast)) return 243;
            difference+=std::abs(slow-fast);
            peak=std::max(peak,std::abs(slow));
        }
        if (difference<1. || peak<.02 || peak>.5 ||
            renderVoice(settings,synth,60,3.,patch.tail(),.85,48000)!=0.) return 244;
    }
    {
        Settings phrasing;
        phrasing.bars=8;
        phrasing.seed=123;
        phrasing.mask=roleBit(chords)|roleBit(melody);
        const auto sustained=generate(phrasing);
        phrasing.rhythmicChords=true;
        phrasing.pluckMelody=true;
        phrasing.strumDirection=1;
        const auto articulated=generate(phrasing);
        std::set<int> chordSteps, leadSteps, pluckSteps;
        bool longLead=false, strummed=false;
        for (const auto& note : sustained) {
            if (note.role!=melody) continue;
            leadSteps.insert(note.step);
            longLead|=note.durationTicks()>ticksPerStep;
        }
        for (const auto& note : articulated) {
            if (!valid(phrasing,note)) return 252;
            if (note.role==chords) {
                chordSteps.insert(note.step);
                strummed|=note.tickOffset>0;
                if (note.durationTicks()>3*ticksPerStep) return 253;
            } else if (note.role==melody) {
                pluckSteps.insert(note.step);
                if (note.durationTicks()>ticksPerStep*3/4) return 254;
            }
        }
        if (!longLead || !strummed || chordSteps.size()!=24 || pluckSteps==leadSteps) return 255;
    }
    {
        SynthRack rack;
        rack.prepare(24000);
        SynthRackSettings settings;
        std::set<std::vector<int>> rendered;
        for (unsigned seed=0;seed<6;++seed) {
            settings.varyGranular(seed,65,true);
            rack.reset();
            rack.configure(settings);
            std::vector<int> signature;
            double difference=0;
            for (int i=0;i<12000;++i) {
                const double dry=.35*std::sin(i*.12)+.2*std::sin(i*.29);
                const auto wet=rack.process({dry,dry});
                if (!std::isfinite(wet[0]) || !std::isfinite(wet[1])) return 259;
                if (i>=7500 && i%31==0) {
                    signature.push_back(int(wet[0]*10000));
                    difference+=std::abs(wet[0]-dry);
                }
            }
            if (difference<1.) return 259;
            rendered.insert(std::move(signature));
        }
        if (rendered.size()!=6) return 257;
        settings.wet[SynthRackSettings::granular]=0;
        rack.configure(settings);
        if (rack.process({.31,-.42})!=SynthRack::Stereo{.31,-.42}) return 258;
    }
    using MusicalPattern=std::set<std::tuple<int,int,int>>;
    for (int genre=0;genre<int(genreNames.size());++genre) {
        Settings s;
        s.genre=genre;
        s.scale=genre%int(scales.size());
        s.key=genre%12;
        s.swing=65;
        s.randomness=0;
        s.humanize=0;
        s.mask=midiRoles;
        std::array<std::set<MusicalPattern>,4> heard;
        for (s.seed=1;s.seed<=16;++s.seed) {
            std::array<MusicalPattern,4> parts;
            std::array<int,4> handoff{};
            for (const auto& n : generate(s)) {
                if (!valid(s,n)) return 18;
                const auto& scale=scales[s.scale];
                if (std::find(scale.begin(),scale.end(),(n.pitch+12-s.key)%12)==scale.end()) return 19;
                if (n.role==melody || n.role==bass) {
                    if (n.step<handoff[size_t(n.role)]) return 20;
                    handoff[size_t(n.role)]=n.step+n.length;
                }
                parts[size_t(n.role)].insert({n.step,n.pitch,n.length});
            }
            for (size_t role=0;role<parts.size();++role) {
                if (parts[role].empty() || !heard[role].insert(parts[role]).second) {
                    std::cerr << "Repeated phrase for genre " << genre << ", role " << role << ", seed " << s.seed << '\n';
                    return 21;
                }
            }
        }
    }
    std::cout << "16 musically distinct phrases per MIDI part across all " << genreCount << " genres verified\n";
    {
        Settings arp;
        arp.mask=roleBit(chords);
        const auto progression=generate(arp);
        for (auto direction : {ArpDirection::up, ArpDirection::down, ArpDirection::bounce, ArpDirection::insideOut, ArpDirection::random}) {
            for (int spacing : {2*ticksPerStep, ticksPerStep, ticksPerTriplet, ticksPerStep/2, ticksPerTriplet/2, ticksPerQuarter}) {
                MusicalPattern previous;
                for (arp.seed=1;arp.seed<=16;++arp.seed) {
                    MusicalPattern current;
                    for (const auto& note : makeArpeggio(arp,progression,direction,spacing,int(arp.seed%24),true)) {
                        if (!valid(arp,note) || note.startTick()%spacing || note.role!=melody) return 91;
                        const bool inChord=std::any_of(progression.begin(),progression.end(),[&](const auto& tone) {
                            return tone.step*ticksPerStep<=note.startTick() && note.startTick()<tone.endTick()
                                && tone.pitch%12==note.pitch%12;
                        });
                        if (!inChord) return 92;
                        current.insert({note.startTick(),note.pitch,note.gateTicks});
                    }
                    if (current.empty() || current==previous) return 93;
                    previous=std::move(current);
                }
            }
        }
    }
    {
        Settings arp;
        const Pattern held{{0,64,60,100,chords},{0,64,64,100,chords},{0,64,67,100,chords}};
        const auto center=makeArpeggio(arp,held,ArpDirection::insideOut,ticksPerStep);
        const auto sync=makeArpeggio(arp,held,ArpDirection::up,ticksPerStep,0,false,ArpRhythm::syncopated);
        const auto stutter=makeArpeggio(arp,held,ArpDirection::up,ticksPerStep,0,false,ArpRhythm::stutter);
        if (center.size()!=64 || center[0].pitch!=64 || center[1].pitch!=67 || center[2].pitch!=60 ||
            sync.size()>=center.size() || stutter.size()<=center.size()) return 94;
        if (std::none_of(stutter.begin(),stutter.end(),[](const auto& n){return n.startTick()%ticksPerStep!=0;})) return 95;
    }
    for (const int role : {drums, percussion}) {
        Settings part;
        part.mask = roleBit(role);
        const auto first = generate(part);
        ++part.seed;
        const auto next = generate(part);
        auto hits = [](const Pattern& pattern) {
            std::vector<int> steps;
            for (const auto& note : pattern) steps.push_back(note.step);
            return steps;
        };
        if (first.empty() || next.empty() || hits(first) == hits(next)
            || std::any_of(next.begin(), next.end(), [role](const auto& note) { return note.role != role; }))
            return 9;
    }
    {
        Settings hats;
        hats.swing=65;
        const Sample sample{{0.3f,0.2f,0.1f},100};
        const Note closed{0,1,42,127,drums}, open{0,1,46,127,drums};
        const auto untouched=renderDrumNote(hats,open,&sample,0.01,0.1,44100);
        hats.hatSounds[0]={12,50,0,100};
        if (renderDrumNote(hats,closed,&sample,0.01,0.1,44100)>=untouched
            || renderDrumNote(hats,closed,&sample,0.027,0.1,44100)<=0
            || renderDrumNote(hats,open,&sample,0.01,0.1,44100)!=untouched) return 22;
        hats.hatSounds[0].level=0;
        if (renderDrumNote(hats,closed,&sample,0.001,0.1,44100)!=0) return 22;
        for (int v=0;v<4;++v) {
            const auto voice=HatVoice(v);
            std::set<std::set<int>> rhythms;
            for (int r=0;r<=int(HatRhythm::triplets);++r) {
                auto notes=generateHats(hats,voice,HatRhythm(r));
                std::set<int> steps,pitches;
                for (const auto& hit:notes) {
                    if (!valid(hats,hit) || hit.role!=drums || !matchesHatVoice(hit.pitch,voice)
                        || !steps.insert(hit.startTick()).second) return 22;
                    pitches.insert(hit.pitch);
                }
                if (pitches.size()!=size_t(v==3 ? 3 : 1) || !rhythms.insert(steps).second) return 23;
            }
        }
    }
    {
        Settings hats;
        hats.bars=32;
        hats.swing=74;
        std::set<std::vector<int>> contours;
        bool triplet=false,stutter=false,rest=false;
        for (uint32_t seed=1;seed<=24;++seed) {
            hats.seed=seed;
            for (int rhythm=0;rhythm<=int(HatRhythm::spaces);++rhythm)
                for (int voice=0;voice<3;++voice) {
                    const auto phrase=generateHatPhrase(hats,HatVoice(voice),HatRhythm(rhythm),true);
                    if (phrase.empty()) return 240;
                    std::set<int> velocities;
                    std::vector<int> onsets;
                    int end=-1,previous=-1;
                    for (const auto& hit:phrase) {
                        if (!valid(hats,hit) || !matchesHatVoice(hit.pitch,HatVoice(voice)) || hit.startTick()<end)
                            return 241;
                        velocities.insert(hit.velocity);
                        onsets.push_back(hit.startTick());
                        if (rhythm==int(HatRhythm::trapMix) && previous>=0) {
                            const int gap=hit.startTick()-previous;
                            triplet|=gap==ticksPerTriplet || gap==ticksPerTriplet/2;
                            stutter|=gap==ticksPerQuarter/16;
                            rest|=gap>ticksPerQuarter;
                        }
                        end=hit.endTick();
                        previous=hit.startTick();
                    }
                    if (velocities.size()<4) return 242;
                    if (voice==0 && rhythm==int(HatRhythm::trapMix)) contours.insert(onsets);
                }
        }
        if (contours.size()!=24 || !triplet || !stutter || !rest) return 243;
        // Generate, as well as Variation, must offer distinct fills and dynamics.
        std::set<std::vector<std::pair<int,int>>> variedHats;
        hats.bars=4;
        for (uint32_t seed=1;seed<=24;++seed) {
            hats.seed=seed;
            auto phrase=generateHatPhrase(hats,HatVoice::closed,HatRhythm::trapMix,false);
            pitchHatPhrase(phrase,hats);
            std::vector<std::pair<int,int>> hits;
            for (const auto& hit:phrase) hits.emplace_back(hit.startTick(),hit.hatMidiPitch);
            if (hits.empty()) return 249;
            variedHats.insert(std::move(hits));
        }
        if (variedHats.size()<20) return 249;
    }
    {
        Settings hats;
        for (int key=0;key<12;++key)
            for (int scale=0;scale<int(scales.size());++scale)
              for (uint32_t seed=1;seed<=4;++seed) {
                hats.seed=seed;
                hats.hatKey=key;
                hats.hatScale=scale;
                auto phrase=generateHatPhrase(hats,HatVoice::open,HatRhythm::trapMix,true);
                pitchHatPhrase(phrase,hats);
                std::set<int> pitches;
                for (const auto& hit:phrase) {
                    const int degree=(hit.hatMidiPitch-hatRootMidiPitch-key+12)%12;
                    if (!valid(hats,hit) || hit.pitch!=46 ||
                        std::find(scales[scale].begin(),scales[scale].end(),degree)==scales[scale].end()) return 254;
                    pitches.insert(hit.hatMidiPitch);
                }
                if (pitches.size()<2) return 255;
            }
    }
    {
        Settings hats;
        for (const auto voice:{HatVoice::closed,HatVoice::open,HatVoice::pedal,HatVoice::shaker,
                               HatVoice::cowbell,HatVoice::tambourine,HatVoice::rim}) {
            auto phrase=generateHatPhrase(hats,voice,HatRhythm::trapMix,true);
            pitchHatPhrase(phrase,hats);
            if (phrase.empty()) return 229;
            for (const auto& note:phrase)
                if (!valid(hats,note) || !matchesHatVoice(note,voice) || note.pitch!=hatVoicePitch(voice))
                    return 230;
        }
        const Note kitCowbell{0,1,56,100,drums};
        if (matchesHatVoice(kitCowbell,HatVoice::cowbell)) return 231;
    }
    {
        Settings kit;
        kit.drumTriplets=true;
        kit.swing=99;
        kit.humanize=100;
        kit.mask=roleBit(drums);
        for (int genre=0;genre<genreCount;++genre) {
            kit.genre=genre;
            for (unsigned seed=0;seed<16;++seed) {
                kit.seed=seed;
                const auto first=generate(kit);
                const auto repeated=generate(kit);
                if (first.size()!=repeated.size()) return 25;
                for (size_t i=0;i<first.size();++i)
                    if (!valid(kit,first[i]) || gmDrumNote(first[i].pitch)!=first[i].pitch ||
                        first[i].startTick()!=repeated[i].startTick() || first[i].pitch!=repeated[i].pitch ||
                        first[i].velocity!=repeated[i].velocity) return 25;
            }
        }
        std::cout << "Drum templates preserve the beat across seeds for every genre\n";
    }
    {
        Settings kit;
        const auto rolls=generateDrumLane(kit,42,HatRhythm::rolls);
        bool faster=false;
        for (size_t i=0;i<rolls.size();++i) {
            if (!valid(kit,rolls[i]) || rolls[i].pitch!=42) return 27;
            if (i && rolls[i].startTick()-rolls[i-1].startTick()==ticksPerTriplet/2) {
                if (rolls[i-1].endTick()>rolls[i].startTick()) return 28;
                faster=true;
            }
        }
        if (!faster) return 29;
        for (const auto pitch:{36,38,39,42,46,44,45,37,49}) {
            const auto lane=generateDrumLane(kit,pitch,HatRhythm::rolls);
            if (lane.empty() || std::any_of(lane.begin(),lane.end(),[&](auto n) {
                return n.pitch!=pitch || n.role!=drums || !valid(kit,n);
            })) return 30;
        }
    }
    for (int tone=1;tone<4;++tone) {
        double difference=0;
        for (int i=1;i<512;++i) {
            const double age=i/48000.0;
            difference+=std::abs(voice(drums,36,age,0,0.8,0,tone)-voice(drums,36,age,0,0.8,0,0));
        }
        if (difference<1.0) return 17;
    }
    std::cout << "Independent drum and percussion seed variation verified\n";
    for (const int shape : {SynthPatch::supersaw,SynthPatch::fm,SynthPatch::wavetable}) {
        SynthPatch patch;
        patch.enabled=true;
        patch.values[SynthPatch::waveA]=shape;
        patch.values[SynthPatch::blend]=0;
        auto plain=patch;
        plain.values[SynthPatch::waveA]=SynthPatch::sine;
        for (double rate : {44100.0,48000.0,96000.0}) {
            double energy=0,difference=0;
            for (int i=1;i<4096;++i) {
                const auto age=i/rate;
                const auto wet=patch.render(440,age,0,.85,rate);
                const auto dry=plain.render(440,age,0,.85,rate);
                const auto high=patch.render(12000,age,0,.85,rate);
                if (!std::isfinite(wet) || !std::isfinite(high) || std::abs(wet)>1 || std::abs(high)>1) return 31;
                energy+=wet*wet;
                difference+=std::abs(wet-dry);
            }
            if (energy<.01 || difference<.05) return 32;
        }
    }
    {
        Settings settings;
        settings.mask=roleBit(chords);
        settings.strumMs=45;
        settings.complexity=85;
        const auto straight=generate(settings);
        for (const int direction : {1,2}) {
            settings.strumDirection=direction;
            const auto strummed=generate(settings);
            if (strummed.size()!=straight.size()) return 47;
            for (size_t i=0;i<strummed.size();++i) {
                const auto& note=strummed[i];
                if (!valid(settings,note) || note.pitch!=straight[i].pitch || note.endTick()!=straight[i].endTick())
                    return 48;
                for (const auto& other : strummed)
                    if (note.step==other.step && note.pitch<other.pitch &&
                        (direction==1 ? note.startTick()>=other.startTick() : note.startTick()<=other.startTick()))
                        return 49;
            }
        }
    }
    std::array<int,synthCategoryNames.size()> categories{};
    for (int patch=0;patch<int(synthPresetNames.size());++patch) {
        ++categories[size_t(synthPresetCategory(patch))];
        if (patch>=recordedTubaPreset) continue;
        double energy=0, difference=0;
        for (int i=1;i<=4096;++i) {
            const auto age=i/44100.0;
            const auto base=voice(synth,48,age,0,0.8,0,patch);
            const auto variant=voice(synth,48,age,0,0.8,0,patch,1);
            if (!std::isfinite(base) || !std::isfinite(variant)) return 10;
            energy+=base*base;
            difference+=std::abs(base-variant);
        }
        if (energy<0.01 || difference<0.01) return 11;
    }
    for (size_t i=0;i<9;++i)
        if (categories[i]!=(i==5 ? 52 : i==6 ? 50 : i==3 ? 11 : i==8 ? 13 : 10)) return 12;
    if (categories[10]!=13 || categories[11]!=8 || categories[12]!=1 || categories[13]!=8 || categories[14]!=6 || categories[15]!=3) return 14;
    for (int patch=tapePresetStart;patch<beatPresetStart;++patch) {
        Settings tape;
        tape.synthSound=patch;
        const auto tail=renderVoiceTail(tape,synth,0.0625);
        if (tail<=.25) return 44;
        double energy=0.0;
        for (int i=0;i<1024;++i) {
            const auto time=.2+i/48000.0;
            const auto sample=renderVoice(tape,synth,60,.45+time,time,.8,48000);
            if (!std::isfinite(sample) || std::abs(sample)>.2) return 45;
            energy+=sample*sample;
        }
        if (energy<.0001 || renderVoice(tape,synth,60,1+tail,tail+.01,.8,48000)!=0.0) return 46;
    }
    for (int patch=106;patch<114;++patch) {
        Settings sequence;
        sequence.synthSound=patch;
        sequence.mask=roleBit(synth);
        const auto generated=generate(sequence);
        if (generated.size()<=size_t(sequence.bars*4)) return 15;
        for (const auto& note : generated)
            if (note.role!=synth || !valid(sequence,note)) return 16;
    }
    for (int genre=0;genre<int(genreNames.size());++genre)
        if (const auto preset=genreSynthPreset(genre); preset<0 || preset>=int(synthPresetNames.size())) return 13;
    std::cout << "Synth preset categories, per-genre starting patches, and audible variations verified\n";
    std::set<std::vector<double>> lowEndSignatures;
    std::set<int> forgeRevoiced;
    for (int genre=0;genre<int(genreNames.size());++genre) {
        for (bool sub : {false,true}) {
            Settings s;
            s.genre=genre;
            s.bass808=sub;
            s.bassVoicing=automaticGenreBass;
            const auto preset=bassPresetFor(s);
            std::vector<double> signature;
            for (int i=1;i<=128;++i) {
                const double age=i/440.0;
                const auto dedicated=renderVoice(s,bass,36,age,0,.83,48000);
                const auto shared=voice(bgp::synth,36,age,0,.83,genre,preset,0,nullptr,48000,-1,false);
                const auto forge=voice(bgp::synth,36,age,0,.83,genre,preset,0,nullptr,48000);
                if (std::abs(dedicated-shared*bassPresetTrim(preset))>1e-10 ||
                    !std::isfinite(dedicated) || !std::isfinite(forge)) return 33;
                if (std::abs(shared-forge)>1e-5) forgeRevoiced.insert(preset);
                signature.push_back(dedicated);
            }
            const bool unique=lowEndSignatures.insert(signature).second;
            if (genre<originalGenreCount && !unique) return 34;
            if (genre>=originalGenreCount && (unique ||
                preset!=(sub ? genre808Start : genreBassStart)+(genre==detroitGenre ? 1 : 0))) return 34;
        }
        Settings percs;
        percs.genre=genre;
        percs.mask=roleBit(percussion);
        const auto notes=generate(percs);
        if (notes.empty() || !std::all_of(notes.begin(),notes.end(),[](const auto& n) {
            return n.role==percussion && std::find(Kit::notes.begin(),Kit::notes.end(),n.pitch)!=Kit::notes.end();
        })) return 35;
    }
    if (forgeRevoiced.size()!=80) return 242;
    Settings drill;
    drill.genre=3;
    drill.bass808=true;
    drill.bassVoicing=automaticGenreBass;
    drill.mask=roleBit(bass);
    auto slidePattern=generate(drill);
    addBassSlides(drill,slidePattern);
    const auto slide=std::find_if(slidePattern.begin(),slidePattern.end(),[](const auto& n) { return n.slideFrom>=0; });
    if (slide==slidePattern.end() || !valid(drill,*slide)) return 36;
    const auto gliding=renderVoice(drill,bass,slide->pitch,.06,0,.8,48000,slide->slideFrom);
    if (gliding==renderVoice(drill,bass,slide->pitch,.06,0,.8,48000)) return 37;
    drill.bassSlideMode=2;
    if (renderVoice(drill,bass,slide->pitch,.06,0,.8,48000,slide->slideFrom)!=
        renderVoice(drill,bass,slide->pitch,.06,0,.8,48000)) return 38;
    {
        Settings metal;
        metal.mask=roleBit(drums);
        metal.genre=34;
        metal.density=100;
        metal.swing=100;
        const auto groove=generate(metal);
        const int tick=3*ticksPerBar+ticksPerDrumStep+ticksPerDrumStep*15/50;
        if (std::none_of(groove.begin(),groove.end(),[tick](const auto& hit) {
            return hit.pitch==36 && hit.startTick()==tick;
        })) return 95;
    }
    {
        Settings kit;
        kit.mask=roleBit(drums);
        kit.bars=8;
        for (const int mode:{1,2}) {
            kit.drumTimeMode=mode;
            for (const int genre:{1,2,3,4,5,8,11}) {
                kit.genre=genre;
                const auto groove=generate(kit);
                std::map<int,std::set<int>> voices;
                int anchors=0;
                for (const auto& hit:groove) {
                    voices[hit.step].insert(gmDrumNote(hit.pitch));
                    if ((hit.pitch==38 || hit.pitch==39) && hit.velocity>=105) {
                        const int step=hit.step%stepsPerBar;
                        if ((mode==1 && step!=8) || (mode==2 && step!=4 && step!=12) || hit.velocity>125)
                            return 25;
                        ++anchors;
                    }
                }
                if (anchors!=kit.bars*mode) return 25;
                for (const auto& entry:voices)
                    if (entry.second.size()>3) return 25;
            }
        }
        for (int mode=1;mode<=4;++mode) {
            kit.hatFillMode=mode;
            kit.hatFillTune=-4;
            kit.hatFillRamp=mode%2 ? 1 : 2;
            const auto hats=generateHatPhrase(kit,HatVoice::closed,HatRhythm::eighths);
            const int period=mode%2 ? 2 : 4;
            const int hits=mode>=3 ? 3 : 4;
            int tuned=0;
            int previous=-1;
            for (const auto& hit:hats) if (hit.drumTune!=0) {
                if (!valid(kit,hit) || hit.drumTune!=-4 || (hit.step/stepsPerBar+1)%period) return 25;
                if (tuned%hits!=0 && ((mode%2 && previous>=hit.velocity) || (mode%2==0 && previous<=hit.velocity)))
                    return 25;
                previous=hit.velocity;
                ++tuned;
            }
            if (tuned!=kit.bars/period*hits) return 25;
        }
    }
    {
        Settings settings;
        settings.mask=roleBit(drums);
        settings.swing=1; // straight, bypass the genre default
        for (const auto [genre,steps] : {std::pair{2,32},std::pair{1,32},std::pair{29,24},std::pair{3,32}}) {
            settings.genre=genre;
            if (drumGridStepsFor(settings)!=steps) return 25;
        }
        settings.genre=0;
        for (const int steps:{16,32,12,24}) {
            settings.drumGridSteps=steps;
            const int spacing=ticksPerBar/steps;
            const auto groove=generate(settings);
            for (const auto& hit:groove)
                if (hit.startTick()%spacing!=0 || !valid(settings,hit)) return 25;
            for (const auto bpm:{90.,140.}) {
                const auto samples=samplesPerSequencerTick(48000.,bpm);
                if (std::abs(samples*spacing*steps-48000.*240./bpm)>.01) return 25;
            }
        }
        settings.drumGridSteps=0;
        settings.bass808=true;
        const std::vector<int> kicks{24,183,960,1304};
        const Pattern original{{0,12,36,92,bass},{12,4,43,89,bass}};
        auto layered=original;
        applyKick808Lock(layered,settings,kicks,1);
        if (layered.size()!=kicks.size()) return 25;
        for (size_t i=0;i<layered.size();++i)
            if (!valid(settings,layered[i]) || layered[i].startTick()!=kicks[i] ||
                (i+1<layered.size() && layered[i].endTick()>kicks[i+1])) return 25;
        auto spaced=original;
        applyKick808Lock(spaced,settings,kicks,2);
        for (const auto& note:spaced) {
            if (!valid(settings,note)) return 25;
            for (int kick:kicks) {
                const int step=kick/ticksPerDrumStep*ticksPerDrumStep;
                if (note.startTick()<step+ticksPerDrumStep && note.endTick()>step) return 25;
            }
        }
        if (spaced.empty()) return 25;
        for (int genre=0;genre<genreCount;++genre) {
            settings.mask=roleBit(drums);
            settings.genre=genre;
            for (const auto& hit:generate(settings))
                if (hit.pitch==36 && !((hit.velocity>=105 && hit.velocity<=125)
                    || (hit.velocity>=30 && hit.velocity<=55))) return 25;
        }
    }
    {
        Settings drum;
        drum.mask=roleBit(drums);
        drum.bars=8;
        drum.genre=1;
        int fills=0;
        for (unsigned seed=0;seed<12;++seed) {
            drum.seed=seed;
            drum.density=0;
            const auto basic=generate(drum);
            drum.density=100;
            const auto ornate=generate(drum);
            fills+=int(ornate.size())-int(basic.size());
            for (const auto& anchor:basic)
                if ((anchor.pitch==36 || anchor.pitch==38) &&
                    std::none_of(ornate.begin(),ornate.end(),[&](const auto& hit) {
                        return hit.pitch==anchor.pitch && hit.startTick()==anchor.startTick();
                    })) return 25;
        }
        if (fills<=0) return 25;
        const Pattern stacked{{0,1,36,118,drums},{0,1,38,111,drums},{0,1,42,80,drums},
                               {4,1,36,118,drums},{4,1,46,75,drums}};
        drum.drumLinear=true;
        for (const int steps:{16,32,12,24}) {
            drum.drumGridSteps=steps;
            auto linear=stacked;
            applyDrumLinearMode(linear,drum);
            if (linear.size()!=2 || linear[0].pitch!=38 || linear[1].pitch!=36) return 25;
        }
    }
    {
        Settings rules;
        rules.bars=4;
        for (int key=0;key<12;++key) for (int scale:{0,1,2,7,10}) for (int complexity:{0,50,100}) {
            rules.key=key; rules.scale=scale; rules.complexity=complexity; rules.genre=17;
            const auto chords=generateChordProgression(rules);
            if (chords.empty()) return 25;
            for (const auto& note:chords) {
                const auto& active=scales[size_t(scale)];
                if (!valid(rules,note) || note.chordRoot<0 || note.pitch<48 || note.pitch>83 ||
                    std::find(active.begin(),active.end(),(note.pitch-key+12)%12)==active.end()) return 25;
            }
            const auto top=generateTopLine(rules,chords);
            const auto low=generateRootBass(rules,chords);
            for (const auto* part:{&top,&low}) {
                if (part->empty()) return 25;
                int end=0;
                for (const auto& note:*part) {
                    if (!valid(rules,note) || note.startTick()<end) return 25;
                    if ((part==&top && (note.pitch<64 || note.pitch>88)) ||
                        (part==&low && (note.pitch<28 || note.pitch>48))) return 25;
                    end=note.endTick();
                }
            }
            for (int bar=0;bar<rules.bars;++bar) {
                const auto root=std::find_if(chords.begin(),chords.end(),[bar](auto note) {
                    return note.startTick()==bar*ticksPerBar;
                })->chordRoot;
                const auto anchor=std::find_if(low.begin(),low.end(),[bar](auto note) {
                    return note.startTick()==bar*ticksPerBar;
                });
                if (anchor==low.end() || anchor->pitch%12!=root) return 25;
            }
        }
        const Pattern chord{{0,16,67,100,chords},{0,16,60,100,chords},{0,16,64,100,chords}};
        const auto order=makeArpeggio(rules,chord,ArpDirection::orderPlayed,ticksPerStep);
        if (order.size()<3 || order[0].pitch!=67 || order[1].pitch!=60 || order[2].pitch!=64 ||
            order[0].endTick()>order[1].startTick()) return 25;
        rules.genre=1; rules.bassRuleGlide=true; rules.bassRhythmDensity=2;
        const auto slides=generateRootBass(rules,chord);
        if (std::count_if(slides.begin(),slides.end(),[](auto n) { return n.slideFrom>=0; })!=2) return 25;
        std::cout << "Chord modes, root metadata, monophonic hooks, ordered arps, and bass slides verified\n";
    }
    {
        DrumVoiceBank bank;
        for (const double rate:{44100.,48000.,96000.}) {
            bank.prepare(rate);
            for (int pitch:{36,38,39,42,46}) {
                bank.reset();
                bank.trigger({pitch,120});
                double energy=0;
                for (int sample=0;sample<4096;++sample)
                    bank.render([&](int,double l,double) { energy+=l*l; });
                if (!std::isfinite(energy) || energy<.0001) return 25;
            }
            Sample open{{},rate};
            open.mono.assign(size_t(rate),.5f);
            Sample silence{{},rate};
            silence.mono.assign(size_t(rate),0.f);
            bank.reset();
            for (int i=0;i<16;++i) bank.trigger({46,127,0,100,0,0,100,&open});
            double summed=0;
            bank.render([&](int,double l,double) { summed+=l; });
            if (summed<1.9 || DrumVoiceBank::limit(summed)>1.) return 25;
            bank.trigger({42,127,0,100,0,0,100,&silence});
            for (int sample=0;sample<int(rate*.005)+2;++sample) bank.render([](int,double,double) {});
            summed=0;
            bank.render([&](int,double l,double) { summed+=l; });
            if (summed!=0) return 25;
        }
        Settings kit;
        for (int genre=0;genre<genreCount;++genre) {
            kit.genre=genre;
            std::set<std::pair<int,int>> variants;
            for (int preset=4;preset<9;++preset) {
                kit.drumSound=preset;
                const auto hit=DrumVoiceBank::fromPattern(kit,{0,1,36,110,drums},0,0,nullptr);
                variants.emplace(hit.tune,hit.decay);
            }
            if (variants.size()!=5) return 25;
        }
        std::cout << "Procedural drums, 16-voice playback, sampler choke, limiter and genre kits verified\n";
    }
    {
        using C=CategorySynth;
        const auto flute=CategoryPrompt::parse("AIRY flute");
        const auto ep=CategoryPrompt::parse("warm lo-fi electric piano");
        const auto sub=CategoryPrompt::parse("gritty distorted 808");
        const auto pad=CategoryPrompt::parse("dark dreamy");
        if (flute.kind!=C::flute || flute.modifiers!=C::airy ||
            ep.kind!=C::ep || ep.modifiers!=(C::warm|C::loFi) ||
            sub.kind!=C::bass || sub.modifiers!=C::gritty ||
            !C::make(sub.kind,sub.seed,sub.modifiers).alternate ||
            pad.kind!=C::pad || pad.modifiers!=(C::dark|C::lush)) return 25;
        const auto original=C::make(pad.kind,pad.seed,pad.modifiers);
        const auto variant=C::make(pad.kind,pad.seed,pad.modifiers,1);
        if (original.kind!=variant.kind || original.modifiers!=variant.modifiers ||
            original.cutoff!=variant.cutoff || original.spread==variant.spread ||
            std::abs(original.spread-variant.spread)>original.spread*.101) return 25;
        for (int category=0;category<C::count;++category) {
            Settings instrument;
            instrument.synthPatch=SynthPatch::categorySound(C::Kind(category),3288+unsigned(category));
            if (!valid(instrument)) return 25;
            double energy=0.;
            for (const auto rate:{44100.,48000.,96000.})
                for (int n=0;n<rate;n+=41) {
                    const auto result=renderVoice(instrument,synth,category==C::bass ? 36 : 60,
                        n/rate,0.,.85,rate);
                    if (!std::isfinite(result) || std::abs(result)>1.) return 25;
                    energy+=result*result;
                }
            if (energy<.001) return 25;
        }
        std::cout << "Offline prompt rules and all procedural synth categories verified\n";
    }
    {
        ChopBank bank;
        bank.source.rate=48000;
        bank.source.mono.resize(96000);
        for (size_t i=0;i<bank.source.mono.size();++i)
            bank.source.mono[i]=float(std::sin(i*3.141592653589793/80));
        bank.slice(ChopMode::even,32,120);
        if (bank.count!=32) return 234;
        for (int i=1;i<bank.count;++i) {
            const auto edge=bank.edges[i];
            if (bank.source.mono[edge]*bank.source.mono[edge-1]>0 || bank.at(i,0)!=0 ||
                std::abs(bank.at(i,(bank.length(i)-1)/48000.))>1e-6) return 235;
        }
        std::array<ChopVoice,4> voices{};
        startChopVoice(voices,{0,-1,0,1},false,48000);
        startChopVoice(voices,{31,-1,0,1},false,48000);
        if (voices[0].choke!=240 || voices[1].pad!=31) return 236;
        for (int frame=0;frame<240;++frame) voices[0].next(bank,48000,1);
        if (voices[0].pad!=-1) return 237;
        startChopVoice(voices,{3,-1,0,1},true,48000);
        if (voices[1].choke!=-1) return 238;
        for (int genre=0;genre<4;++genre) {
            const auto hits=makeChopFlip(bank,genre,1);
            if (hits.empty() || hits.back().tick>=7680 || hits.back().tick<5760) return 239;
            for (size_t i=1;i<hits.size();++i)
                if (hits[i-1].tick>=hits[i].tick || hits[i].pad<0 || hits[i].pad>=32) return 240;
        }
        bank.slice(ChopMode::lazy,32,120);
        if (bank.count!=16 || bank.edges[1]==6000) return 241;
        std::cout<<"32 chop pads, zero-crossing fades, 5 ms choke and four genre profiles verified\n";
    }
    {
        using Fx=GeneratedFx;
        const auto tape=Fx::parse("underwater lo-fi tape");
        const auto vocal=Fx::parse("wide stadium vocal");
        const auto punch=Fx::parse("crunchy tight drum bus");
        if (tape.values[Fx::filterHigh]>900 || tape.values[Fx::modulationType]!=2 ||
            vocal.values[Fx::room]<=85 || vocal.values[Fx::reverbMix]<=45 ||
            punch.values[Fx::ratio]<6 || punch.values[Fx::reverbMix]>10 ||
            tape.values!=Fx::parse("underwater lo-fi tape").values) return 25;
        Fx effects;
        for (const double rate:{44100.,48000.,96000.}) {
            effects.prepare(rate);
            auto bypass=Fx::preset(1);
            bypass.bypass.fill(true);
            effects.configure(bypass,120.);
            if (effects.process({.125,-.375})!=Fx::Stereo{.125,-.375}) return 25;
            for (int i=0;i<6;++i) {
                effects.configure(Fx::preset(i,3),112.+i*13.);
                double difference=0.;
                for (int frame=0;frame<20480;++frame) {
                    const double input=.55*std::sin(frame*.035)+.25*std::sin(frame*.61);
                    const auto channels=effects.process({input,input*.67});
                    for (const double output:channels)
                        if (!std::isfinite(output) || std::abs(Fx::limit(output*30.))>1.) return 25;
                    difference+=std::abs(channels[0]-input);
                }
                if (difference<.1) return 25;
            }
        }
        for (const int bpm:{90,120,150}) {
            effects.prepare(48000);
            Fx::Preset echo{Fx::defaults(),{}};
            echo.values[Fx::delayMix]=100;
            echo.values[Fx::division]=2;
            echo.values[Fx::feedback]=40;
            echo.values[Fx::pingPong]=1;
            effects.configure(echo,bpm);
            for (int frame=0;frame<48000;++frame) effects.process({});
            effects.process({1.,0.});
            const int duration=int(48000*60./bpm*.75);
            double first=0.,second=0.;
            for (int frame=1;frame<=2*duration+8;++frame) {
                const auto channels=effects.process({});
                if (std::abs(frame-duration)<=3) first=std::max(first,std::abs(channels[0]));
                if (std::abs(frame-2*duration)<=3) second=std::max(second,std::abs(channels[1]));
            }
            if (first<.65 || second<.05) return 25;
        }
        std::cout << "Six DSP modules, offline FX prompts, tempo-synced ping-pong and output limiting verified\n";
    }
    std::cout << "Verified 80 shared bass patches, percussion for all genres, and Drill glide\n";
    Sample pulse;
    pulse.mono.resize(44100*6);
    for (int onset=0;onset<int(pulse.mono.size());onset+=22050)
        for (int i=0;i<1200;++i)
            pulse.mono[onset+i]=float(std::sin(0.35*i)*(1.0-i/1200.0));
    if (std::abs(analyseSample(pulse).tempo-120)>1) return 7;
    Sample tone;
    tone.mono.resize(44100);
    for (size_t i=0;i<tone.mono.size();++i)
        tone.mono[i]=float(0.5*std::sin(6.28318530718*440*i/44100));
    if (analyseSample(tone).pitch!=69 || analyseSample(tone).tempo!=0) return 8;
    const auto checkPhrase=[](int root,bool minor) {
        constexpr int sampleRate=44100;
        constexpr int beat=sampleRate/2;
        const std::array<int,12> notes{0,7,minor ? 3 : 4,0,5,minor ? 8 : 9,7,2,0,minor ? 3 : 4,7,0};
        Sample phrase;
        phrase.mono.resize(notes.size()*beat);
        for (size_t index=0;index<notes.size();++index) {
            const auto frequency=440.0*std::exp2((60+root+notes[index]-69)/12.0);
            for (int i=0;i<beat*4/5;++i) {
                const auto ramp=std::min(1.0,std::min(i,beat*4/5-i)/220.0);
                const auto phase=6.28318530718*frequency*i/sampleRate;
                phrase.mono[index*beat+i]=float(ramp*(.42*std::sin(phase)+.16*std::sin(2*phase)+.09*std::sin(3*phase)));
            }
        }
        const auto result=analyseSample(phrase);
        return result.key==root && result.scale==int(minor) && std::abs(result.tempo-120)<=1 && result.onsets.size()==notes.size();
    };
    if (!checkPhrase(0,false) || !checkPhrase(6,true) || analyseSample(tone).key>=0) return 8;
    std::cout << "Reference tempo, rhythm, pitch and major/minor key tests passed\n";
    Settings s;
    auto pattern = generate(s);
    auto target = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path();
    for (auto role : {melody,bass,drums,percussion}) {
        auto test=drill;
        test.bassSlideMode=0;
        test.mask=roleBit(role);
        auto notes=generate(test);
        if (role==bass) addBassSlides(test,notes);
        const auto stem="genre-export-"+std::to_string(role);
        if (!exportMidi(target/(stem+".mid"),test,notes) ||
            !exportWave(target/(stem+".wav"),test,notes)) return 39;
    }
    if (!exportWave(target / "verification.wav", s, pattern)
        || !exportMidi(target / "verification.mid", s, pattern)) return 5;
    std::cout << "672 key/scale/length combinations, " << genreCount << " genre profiles, track masks, and export writes verified\n";
}
