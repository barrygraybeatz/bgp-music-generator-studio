#include "Engine.h"
#include "ControllerPads.h"
#include "SampleAnalysis.h"
#include "SampleChops.h"
#include "ContemporarySynthBank.h"
#include "BalancedSynthBank.h"
#include <cmath>
#include <cctype>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>
#include <set>
#include <tuple>

namespace {
int verifyCoordination(const char* folder) {
    using namespace bgp;
        // Coordinated generation: melody, counter-melody and bass follow the chords in the key and scale.
        const auto chordClasses=[](const Pattern& notes,int step) {
            int latest=-1,earliest=1<<20;
            for (const auto& n:notes) if (n.role==chords) {
                earliest=std::min(earliest,n.step);
                if (n.step<=step) latest=std::max(latest,n.step);
            }
            if (latest<0) latest=earliest;
            std::set<int> classes;
            for (const auto& n:notes) if (n.role==chords && n.step==latest) classes.insert(n.pitch%12);
            return classes;
        };
        int variedGenres=0;
        for (int genre=0;genre<int(genreNames.size());++genre) {
            Settings together;
            together.genre=genre;
            together.key=(genre*5)%12;
            together.scale=genre%int(scales.size());
            together.seed=uint32_t(7+genre);
            together.mask=roleBit(chords)|roleBit(melody)|roleBit(counter)|roleBit(bass);
            auto notes=generate(together);
            coordinateWithChords(together,notes,notes,together.mask);
            for (const auto& n:notes) {
                if (!valid(together,n)) return 50;
                if (n.role==chords) continue;
                const auto classes=chordClasses(notes,n.step);
                if (classes.empty()) return 51;
                const bool downbeat=n.step%4==0 || n.durationTicks()>=3*ticksPerStep;
                if (n.role==bass && n.startTick()%(ticksPerBar)==0 && !classes.count(n.pitch%12)) return 52;
                if (n.role==melody || n.role==counter) {
                    const auto pitchClass=(n.pitch+12-together.key)%12;
                    if (std::find(scales[size_t(together.scale)].begin(),scales[size_t(together.scale)].end(),pitchClass)
                        ==scales[size_t(together.scale)].end()) return 53;
                    if (downbeat && !classes.count(n.pitch%12)) return 54;
                }
            }
            const auto before=notes;
            coordinateWithChords(together,notes,notes,together.mask);
            if (notes.size()!=before.size() || !std::equal(notes.begin(),notes.end(),before.begin(),
                    [](const Note& a,const Note& b) { return a.pitch==b.pitch && a.step==b.step; })) return 55;
            auto variation=together;
            ++variation.seed;
            auto other=generate(variation);
            coordinateWithChords(variation,other,other,variation.mask);
            const auto signature=[](const Pattern& pattern) {
                std::vector<std::tuple<int,int,int,int>> out;
                for (const auto& n:pattern) if (n.role==melody) out.emplace_back(n.step,n.length,n.pitch,n.role);
                return out;
            };
            if (signature(other)!=signature(notes)) ++variedGenres;
        }
        if (variedGenres<int(genreNames.size())*9/10) return 56;
        // Generating one part leaves the other parts and the chord progression untouched.
        Settings chordSettings;
        chordSettings.key=2;
        chordSettings.scale=1;
        chordSettings.mask=roleBit(chords);
        const auto progression=generate(chordSettings);
        Settings melodySettings=chordSettings;
        melodySettings.seed=9;
        melodySettings.mask=roleBit(melody);
        auto lead=generate(melodySettings);
        auto combined=lead;
        combined.insert(combined.end(),progression.begin(),progression.end());
        const auto chordCopy=progression;
        coordinateWithChords(melodySettings,combined,progression,melodySettings.mask);
        if (!std::equal(progression.begin(),progression.end(),chordCopy.begin(),
                [](const Note& a,const Note& b) { return a.pitch==b.pitch && a.step==b.step; })) return 57;
        for (size_t i=lead.size();i<combined.size();++i)
            if (combined[i].pitch!=progression[i-lead.size()].pitch) return 58;
        // Bass with an inverted chord still follows the chord root, and moves within chord tones.
        Pattern inverted{{0,16,57,90,chords},{0,16,60,90,chords},{0,16,65,90,chords}};
        Pattern line{{0,4,36,100,bass},{6,2,38,90,bass}};
        fitBassToChords(line,inverted);
        if (line[0].pitch%12!=5 || (line[1].pitch%12!=0 && line[1].pitch%12!=5 && line[1].pitch%12!=9)) return 59;
        // Coordinated parts export to MIDI.
        auto exported=generate(Settings{});
        coordinateWithChords(Settings{},exported,exported);
        const auto path=(*folder ? std::filesystem::path(folder) : std::filesystem::current_path())/"coordinated.mid";
        if (!exportMidi(path,Settings{},exported) || std::filesystem::file_size(path)<100) return 60;
        std::cout << "Chord-aware melody, counter-melody and bass coordination verified\n";
        return 0;
}
}

int main(int argc, char** argv) {
    using namespace bgp;
    {
        {
        ChopBank bank;
        bank.slice(ChopMode::even,32,120);
        if (bank.count || bank.at(0,0)!=0) return 260;
        auto source=std::make_shared<Sample>();
        source->rate=8000;
        source->mono.assign(3200,0.5f);
        source->right.assign(3200,-0.25f);
        bank.source=source;
        bank.slice(ChopMode::even,32,120);
        if (bank.count!=32 || bank.edges[31]!=3100 || bank.edges[32]!=3200
            || bank.at(-1,0)!=0 || bank.at(32,0)!=0 || bank.at(31,-1)!=0
            || bank.at(31,100.0/8000)!=0 || bank.at(31,0.005,0)<=0 || bank.at(31,0.005,1)>=0) return 261;
        auto original=bank;
        bank.reverse[31]=true;
        bank.edges[31]--;
        if (original.reverse[31] || original.edges[31]!=3100 || original.source!=bank.source
            || source->mono[3100]!=0.5f) return 262;
        source=std::make_shared<Sample>();
        source->rate=8000;
        source->mono.assign(7,0.5f);
        bank.source=source;
        for (auto mode : {ChopMode::even, ChopMode::transients, ChopMode::beats,
                          ChopMode::eighths, ChopMode::sixteenths, ChopMode::triplets}) {
            bank.slice(mode,32,120);
            for (int i=0;i<bank.count;++i)
                if (bank.edges[size_t(i)]>=bank.edges[size_t(i+1)] || bank.edges[size_t(i+1)]>7) return 263;
        }
        {
            ChopBank shaped;
            auto data=std::make_shared<Sample>();
            data->rate=8000;
            data->mono.assign(8000,0.5f);
            shaped.source=data;
            shaped.slice(ChopMode::even,8,120);
            const auto plain=shaped.at(2,0.05);
            shaped.pitch[2]=12;
            if (std::abs(shaped.seconds(2)*2-0.125)>1e-6 || shaped.at(2,0.07)!=0 || shaped.at(2,0.05)<=0) return 271;
            shaped.pitch[2]=0;
            shaped.levelDb[2]=-6;
            if (std::abs(shaped.at(2,0.05)/plain-0.501f)>0.01f) return 272;
            shaped.levelDb[2]=0;
            shaped.lofi=1;
            const auto crushed=shaped.at(2,0.05);
            shaped.lofi=0;
            shaped.tape=1;
            if (crushed==plain && shaped.at(2,0.05)==plain) return 273;
            auto first=shaped, second=shaped;
            first.randomize(7);
            second.randomize(7);
            bool varied=false;
            for (int i=0;i<8;++i) {
                const auto k=size_t(i);
                if (first.pitch[k]!=second.pitch[k] || first.reverse[k]!=second.reverse[k] || first.levelDb[k]!=second.levelDb[k]) return 274;
                if (std::abs(first.pitch[k])>12 || first.levelDb[k]>0 || first.levelDb[k]<-24) return 274;
                varied|=first.pitch[k]!=0 || first.reverse[k];
            }
            if (!varied) return 274;
        }
        }
        {
        std::set<std::string> names;
        std::set<std::array<int,SynthPatch::size>> settings;
        std::vector<std::vector<double>> signatures;
        for (const auto& preset:contemporarySynthBank) {
            const auto patch=preset.patch();
            if (!*preset.name || !*preset.tags || preset.lowNote<0 || preset.highNote>127 ||
                preset.lowNote>=preset.highNote || !patch.enabled || patch.values!=preset.values ||
                !names.insert(preset.name).second || !settings.insert(preset.values).second) return 236;
            for (size_t i=0;i<patch.values.size();++i)
                if (patch.values[i]<SynthPatch::minimum[i] || patch.values[i]>SynthPatch::maximum[i]) return 237;
            for (const int note:{preset.lowNote,(preset.lowNote+preset.highNote)/2,preset.highNote}) {
                const double hz=440.0*std::exp2((note-69)/12.0);
                double soft=0, loud=0;
                for (int i=1;i<=12000;++i) {
                    const double age=i/48000.0;
                    const auto a=patch.render(hz,age,0,.4,48000);
                    const auto b=patch.render(hz,age,0,.9,48000);
                    if (!std::isfinite(a) || !std::isfinite(b) || std::abs(b)>1 ||
                        b!=preset.patch().render(hz,age,0,.9,48000)) return 238;
                    soft+=a*a;
                    loud+=b*b;
                }
                if (soft<.001 || loud<=soft*1.1 ||
                    patch.render(hz,1+patch.tail(),patch.tail(),.9,48000)!=0) {
                    std::cerr << "Contemporary preset playback failed: " << preset.name << " note " << note << '\n';
                    return 239;
                }
            }
            std::vector<double> signature;
            double energy=0;
            for (int i=1;i<=4096;++i) {
                const auto sample=patch.render(261.625565,i/48000.0,0,.8,48000);
                signature.push_back(sample);
                energy+=sample*sample;
            }
            const auto norm=std::sqrt(energy);
            for (auto& sample:signature) sample/=norm;
            for (size_t previous=0;previous<signatures.size();++previous) {
                const auto& other=signatures[previous];
                double distance=0;
                for (size_t i=0;i<signature.size();++i)
                    distance+=(signature[i]-other[i])*(signature[i]-other[i]);
                if (distance<.01) {
                    std::cerr << "Contemporary presets too similar: " << preset.name << " and "
                              << contemporarySynthBank[previous].name << '\n';
                    return 240;
                }
            }
            signatures.push_back(std::move(signature));
        }
        std::cout << names.size() << " contemporary patches validated across registers and velocities\n";
        }
    }
    {
        const auto lower=[](std::string value) {
            std::transform(value.begin(),value.end(),value.begin(),
                           [](unsigned char c) { return char(std::tolower(c)); });
            return value;
        };
        std::set<std::string> names;
        for (const auto* name:synthPresetNames) names.insert(lower(name));
        for (const auto& existing:contemporarySynthBank) names.insert(lower(existing.name));
        std::set<std::array<int,SynthPatch::size>> settings;
        for (const auto& existing:contemporarySynthBank) settings.insert(existing.values);
        std::array<int,balancedSynthCategories.size()> counts{};
        std::vector<std::vector<double>> signatures;
        for (const auto& preset:balancedSynthBank) {
            const auto category=std::find_if(balancedSynthCategories.begin(),balancedSynthCategories.end(),
                [&](const char* name) { return std::string(name)==preset.bank; });
            if (category==balancedSynthCategories.end() || !*preset.name || std::string(preset.name).size()>80 ||
                !*preset.bank || std::string(preset.bank).size()>60 || !*preset.tags ||
                preset.lowNote<0 || preset.highNote>127 || preset.lowNote>=preset.highNote ||
                !names.insert(lower(preset.name)).second || !settings.insert(preset.values).second) return 266;
            ++counts[size_t(category-balancedSynthCategories.begin())];
            const auto patch=preset.patch();
            if (!patch.enabled || patch.values!=preset.values) return 267;
            for (size_t i=0;i<patch.values.size();++i)
                if (patch.values[i]<SynthPatch::minimum[i] || patch.values[i]>SynthPatch::maximum[i]) return 267;
            for (const int note:{preset.lowNote,(preset.lowNote+preset.highNote)/2,preset.highNote}) {
                const double hz=440.0*std::exp2((note-69)/12.0);
                double soft=0, loud=0;
                for (int i=1;i<=12000;++i) {
                    const double age=i/48000.0;
                    const auto a=patch.render(hz,age,0,.4,48000);
                    const auto b=patch.render(hz,age,0,.9,48000);
                    if (!std::isfinite(a) || !std::isfinite(b) || std::abs(b)>1) return 268;
                    soft+=a*a;
                    loud+=b*b;
                }
                if (soft<.001 || loud<=soft*1.1 ||
                    patch.render(hz,1+patch.tail(),patch.tail(),.9,48000)!=0) {
                    std::cerr << "Balanced preset playback failed: " << preset.name << " note " << note << '\n';
                    return 269;
                }
            }
            std::vector<double> signature;
            double energy=0;
            for (int i=1;i<=4096;++i) {
                const auto sample=patch.render(261.625565,i/48000.0,0,.8,48000);
                signature.push_back(sample);
                energy+=sample*sample;
            }
            const auto norm=std::sqrt(energy);
            if (norm==0) return 269;
            for (auto& sample:signature) sample/=norm;
            for (size_t previous=0;previous<signatures.size();++previous) {
                double distance=0;
                for (size_t i=0;i<signature.size();++i)
                    distance+=(signature[i]-signatures[previous][i])*(signature[i]-signatures[previous][i]);
                if (distance<.01) {
                    std::cerr << "Balanced presets too similar: " << preset.name << " and "
                              << balancedSynthBank[previous].name << '\n';
                    return 270;
                }
            }
            signatures.push_back(std::move(signature));
        }
        for (const auto count:counts) if (count!=4) return 266;
        std::cout << balancedSynthBank.size() << " balanced patches validated across registers and velocities\n";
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
    std::cout << "16 musically distinct phrases per MIDI part across all 40 genres verified\n";
    {
        for (int complexity : {0,100}) for (int scale=0;scale<int(scales.size());++scale) {
            Settings s;
            s.scale=scale; s.complexity=complexity; s.density=100; s.randomness=100;
            s.mask=roleBit(chords)|roleBit(melody);
            const auto notes=generate(s);
            for (const auto& n : notes) {
                if (n.role!=melody || n.step%4!=0) continue;
                bool active=false,matching=false;
                for (const auto& chord : notes) {
                    if (chord.role!=chords || chord.startTick()>n.startTick() || chord.endTick()<=n.startTick()) continue;
                    active=true;
                    matching|=chord.pitch%12==n.pitch%12;
                }
                if (active && !matching) return 106;
            }
        }
        for (int key=0;key<12;++key) for (int scale=0;scale<int(scales.size());++scale) {
            Settings s;
            s.key=key; s.scale=scale; s.octave=6; s.mask=midiRoles;
            s.randomness=100; s.keyLocked=true; s.scaleLocked=true;
            const auto source=generate(s);
            for (const auto& n : source)
                if (!valid(s,n) || std::find(scales[scale].begin(),scales[scale].end(),(n.pitch-key+120)%12)==scales[scale].end()) return 96;
            ++s.seed;
            const auto varied=varyMidi(s,source);
            const auto repeated=varyMidi(s,source);
            if (varied.size()!=source.size() || repeated.size()!=varied.size()) return 97;
            bool changed=false;
            for (size_t i=0;i<varied.size();++i) {
                const auto& n=varied[i];
                if (!valid(s,n) || std::find(scales[scale].begin(),scales[scale].end(),(n.pitch-key+120)%12)==scales[scale].end()
                    || n.startTick()!=source[i].startTick() || n.durationTicks()!=source[i].durationTicks()
                    || n.pitch!=repeated[i].pitch || n.role!=source[i].role) return 98;
                if (n.role==chords && n.pitch%12!=source[i].pitch%12) return 99;
                changed|=n.pitch!=source[i].pitch;
            }
            if (!changed) return 100;
            s.mask=roleBit(melody);
            const auto melodyVariation=varyMidi(s,source);
            if (melodyVariation.empty() || std::any_of(melodyVariation.begin(),melodyVariation.end(),
                [](const auto& n){ return n.role!=melody; })) return 101;
        }
        Settings s;
        s.mask=roleBit(melody);
        const Pattern edge{{0,1,127,80,melody},{4,2,0,90,melody},{0,1,36,100,drums}};
        const auto varied=varyMidi(s,edge);
        if (varied.size()!=2 || varied[0].pitch==127 || varied[1].pitch!=0) return 102;
        if (!exportMidi((argc>1 ? std::filesystem::path(argv[1]) : std::filesystem::path("."))/"variation.mid",s,varied)) return 103;
        s.mask=midiRoles;
        s.seed=2;
        const Pattern idea{{0,16,60,90,chords},{0,16,64,90,chords},{0,16,67,90,chords},
                           {0,2,60,90,melody},{4,2,62,90,melody},{0,4,36,90,bass},
                           {0,1,36,100,drums}};
        const auto answer=varyMidi(s,idea);
        if (answer.size()!=6 || answer[3].pitch==idea[3].pitch
            || (answer[3].pitch%12!=0 && answer[3].pitch%12!=4 && answer[3].pitch%12!=7)
            || answer[4].pitch!=idea[4].pitch || answer[5].pitch%12!=idea[5].pitch%12
            || answer[5].pitch==idea[5].pitch) return 104;
        s.mask=roleBit(chords);
        const Pattern extreme{{0,1,127,90,chords}};
        const auto inverted=varyMidi(s,extreme);
        if (inverted.size()!=1 || inverted[0].pitch!=115) return 105;
    }
    std::cout << "Scale-safe source-based MIDI variations and export verified\n";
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
    }
    {
        Settings hats;
        hats.bars=8;
        hats.hatKey=5;
        hats.hatScale=1;
        for (int rhythm=0;rhythm<=int(HatRhythm::spaces);++rhythm) {
            std::set<std::vector<int>> variations;
            for (hats.seed=1;hats.seed<=16;++hats.seed) {
                auto phrase=generateHatPhrase(hats,HatVoice::closed,HatRhythm(rhythm),true);
                pitchHatPhrase(phrase,hats);
                std::array<int,8> perBar{};
                std::vector<int> onsets;
                int end=-1;
                for (const auto& note:phrase) {
                    if (!valid(hats,note) || note.startTick()<end ||
                        std::find(scales[hats.hatScale].begin(),scales[hats.hatScale].end(),
                                  note.hatMidiPitch-hatRootMidiPitch-hats.hatKey)==scales[hats.hatScale].end()) return 256;
                    ++perBar[size_t(note.startTick()/ticksPerBar)];
                    onsets.push_back(note.startTick());
                    end=note.endTick();
                }
                if (phrase.size()<(rhythm==int(HatRhythm::spaces) ? 8u : 16u) || phrase.size()>256 ||
                    std::any_of(perBar.begin(),perBar.end(),[rhythm](int count) {
                        return (rhythm!=int(HatRhythm::spaces) && count<1) || count>32;
                    }) ||
                    !variations.insert(onsets).second) {
                    std::cerr << "Invalid eight-bar hat density or repeated timing: rhythm " << rhythm
                              << ", seed " << hats.seed << '\n';
                    return 257;
                }
            }
        }
    }
    {
        Settings hats;
        for (int key=0;key<12;++key)
            for (int scale=0;scale<int(scales.size());++scale) {
                hats.hatKey=key;
                hats.hatScale=scale;
                auto phrase=generateHatPhrase(hats,HatVoice::open,HatRhythm::trapMix,true);
                pitchHatPhrase(phrase,hats);
                std::set<int> pitches;
                for (const auto& hit:phrase) {
                    const int degree=hit.hatMidiPitch-hatRootMidiPitch-key;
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
        kit.mask=roleBit(drums);
        const auto pattern=generate(kit);
        int hats=0,kicks=0,snares=0;
        for (const auto& hit:pattern) {
            if (!valid(kit,hit)) return 24;
            if (hit.pitch==42 && hit.startTick()!=hats++*ticksPerTriplet) return 25;
            if (hit.pitch==36) ++kicks;
            if (hit.pitch==38) ++snares;
        }
        if (hats!=kit.bars*12 || kicks==0 || snares==0) return 26;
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
    for (int genre=0;genre<int(genreNames.size());++genre) {
        for (int type=0;type<SynthPatch::soundTypeCount;++type) {
            SynthPatch previous;
            for (uint32_t seed=1;seed<=12;++seed) {
                const auto patch=SynthPatch::generateSound(genre,SynthPatch::SoundType(type),seed,previous);
                if (!patch.enabled || patch.values==previous.values ||
                    (seed>1 && std::abs(patch.values[SynthPatch::cutoff]-previous.values[SynthPatch::cutoff])<24))
                    return 200;
                for (size_t i=0;i<patch.values.size();++i)
                    if (patch.values[i]<SynthPatch::minimum[i] || patch.values[i]>SynthPatch::maximum[i]) return 201;
                if ((type==SynthPatch::padSound && patch.values[SynthPatch::attack]<200) ||
                    (type==SynthPatch::bassSound && patch.values[SynthPatch::attack]>40) ||
                    (type==SynthPatch::pluckSound && patch.values[SynthPatch::sustain]>25) ||
                    patch.values[SynthPatch::lfoDepth]>26) return 202;
                double energy=0;
                for (int i=1;i<=2048;++i) {
                    const auto sample=patch.render(261.63,i/48000.0,0,.8,48000);
                    if (!std::isfinite(sample) || std::abs(sample)>.2) return 203;
                    energy+=sample*sample;
                }
                if (energy<1e-7) return 204;
                previous=patch;
            }
        }
    }
    {
        const SynthPatch previous;
        const auto warm=SynthPatch::generateSound(0,SynthPatch::bassSound,42,previous);
        const auto dark=SynthPatch::generateSound(1,SynthPatch::bassSound,42,previous);
        if (warm.values[SynthPatch::waveB]==dark.values[SynthPatch::waveB] ||
            warm.values!=SynthPatch::generateSound(0,SynthPatch::bassSound,42,previous).values) return 205;
    }
    std::cout << "Contextual playable synth regeneration verified\n";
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
                const auto synth=voice(bgp::synth,36,age,0,.83,genre,preset,0,nullptr,48000);
                if (dedicated!=synth || !std::isfinite(dedicated)) return 33;
                signature.push_back(dedicated);
            }
            if (!lowEndSignatures.insert(signature).second) return 34;
        }
        Settings percs;
        percs.genre=genre;
        percs.mask=roleBit(percussion);
        const auto notes=generate(percs);
        if (notes.empty() || !std::all_of(notes.begin(),notes.end(),[](const auto& n) {
            return n.role==percussion && std::find(Kit::notes.begin(),Kit::notes.end(),n.pitch)!=Kit::notes.end();
        })) return 35;
    }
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
        Settings hipHop;
        hipHop.mask=roleBit(drums);
        hipHop.bars=4;
        hipHop.tempo=94;
        hipHop.swing=60;
        const auto first=generate(hipHop);
        ++hipHop.seed;
        const auto second=generate(hipHop);
        const auto check=[](const Pattern& groove) {
            int snares=0,swungHats=0;
            for (const auto& hit:groove) {
                const auto pos=hit.step%stepsPerBar;
                if (hit.pitch==38) {
                    if ((pos!=4 && pos!=12) || hit.tickOffset!=0) return false;
                    ++snares;
                }
                if (hit.pitch==36 && hit.tickOffset!=0) return false;
                if (hit.pitch==42 && hit.tickOffset>0) ++swungHats;
            }
            return snares==8 && swungHats>0;
        };
        const auto kickPositions=[](const Pattern& groove) {
            std::vector<int> steps;
            for (const auto& hit:groove)
                if (hit.pitch==36) steps.push_back(hit.step);
            return steps;
        };
        if (!check(first) || !check(second) || kickPositions(first)==kickPositions(second)) return 95;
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
    if (const int failure=verifyCoordination(argc>1 ? argv[1] : "")) return failure;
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
    std::cout << "672 key/scale/length combinations, 40 genre profiles, track masks, and export writes verified\n";
}
