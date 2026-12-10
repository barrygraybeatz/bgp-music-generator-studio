#include "SuiteLink.h"
#include "MixerStrip.h"
#include "Library.h"
#include "Engine.h"
#include "HouseMidiBank.h"
#include "SoundPrompt.h"
#include "SampleChops.h"
#include "Granular.h"
#include "ContemporarySynthBank.h"
#include "BalancedSynthBank.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
juce::AudioProcessor* createHitmakerStudio(int workspace,const char* name);
juce::AudioProcessor* createHitmakerStudio(int workspace,const char* name);

static juce::AudioProcessorEditor* detailedEditor(juce::AudioProcessor& processor) {
    auto* editor=processor.createEditor();
    for (auto* child:editor->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Full Controls") {
            button->onClick();
            break;
        }
    // Mouse-coordinate tests use the authored dimensions, independent of screen size.
    const bool drumLayout=editor->getHeight()*100<editor->getWidth()*59;
    editor->setSize(1600,drumLayout ? 900 : 1000);
    return editor;
}

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    for (int workspace : {1,2,6,8,11,17,19,102}) {
        std::unique_ptr<juce::AudioProcessor> plugin(createHitmakerStudio(workspace,"Standalone full editor"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditor());
        editor->setBoundsConstrained({0,0,800,workspace==8 ? 450 : 500});
        if (editor->getWidth()!=800 || editor->getHeight()!=(workspace==8 ? 450 : 500)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",249);
        for (auto* child:editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child);
                button && (button->getButtonText()=="Full Controls" || button->getButtonText()=="Rack View"))
                return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",250);
    }

    {
        std::unique_ptr<juce::AudioProcessor> midi(createHitmakerStudio(2,"HITMAKER MIDI Generator"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(midi->createEditor());
        juce::TextButton* generate=nullptr;
        for (auto* child:editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="GENERATE MIDI")
                generate=button;
        if (!generate || !generate->isEnabled()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",253);
        const auto notes=[&] {
            juce::MemoryBlock bytes;
            midi->getStateInformation(bytes);
            const auto state=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
            juce::String output;
            for (const auto* child:state->getChildIterator())
                if (child->hasTagName("Note"))
                    output<<child->getIntAttribute("step")<<":"<<child->getIntAttribute("pitch")<<":"
                          <<child->getIntAttribute("length")<<":"<<child->getIntAttribute("gateTicks")<<";";
            return output;
        };
        generate->onClick();
        auto prior=notes();
        if (prior.isEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        for (int repeat=0;repeat<4;++repeat) {
            generate->onClick();
            const auto current=notes();
            if (current.isEmpty() || prior==current) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",255);
            prior=current;
        }
    }

    {
        std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"HITMAKER Synthesizer"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*synth));
        auto button=[&](const char* label) -> juce::TextButton* {
            for (auto* child:editor->getChildren())
                if (auto* control=dynamic_cast<juce::TextButton*>(child); control && control->getButtonText()==label)
                    return control;
            return nullptr;
        };
        auto* melody=button("Load Melody");
        auto* starter=button("Load Song Starter");
        auto* play=button("Play");
        auto* stop=button("Stop");
        if (!melody || !starter || !play || !stop) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",253);
        synth->prepareToPlay(44100,256);
        const auto audition=[&](juce::TextButton& load,const char* tag) {
            load.onClick();
            juce::MemoryBlock bytes;
            synth->getStateInformation(bytes);
            const auto state=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
            const auto phrase=state ? juce::parseXML(state->getStringAttribute(tag)) : nullptr;
            if (!phrase || phrase->getNumChildElements()==0) {
                std::cerr<<"Synth phrase missing: "<<tag<<'\n';
                return false;
            }
            play->onClick();
            juce::AudioBuffer<float> sound(2,256);
            juce::MidiBuffer midi;
            float peak=0;
            for (int block=0;block<180;++block) {
                synth->processBlock(sound,midi);
                peak=std::max(peak,sound.getMagnitude(0,256));
            }
            stop->onClick();
            if (peak<=.02f) std::cerr<<"Synth phrase playback peak "<<tag<<" = "<<peak<<'\n';
            return peak>.02f;
        };
        if (!audition(*melody,"customRiff") || !audition(*starter,"songStarter")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        bool output=false;
        for (auto* child:editor->getChildren())
            if (child->getName()=="Master Volume" && dynamic_cast<juce::Slider*>(child)
                && child->isVisible() && child->getHeight()>=70) output=true;
        if (!output) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",255);
    }

    {
        std::unique_ptr<juce::AudioProcessor> studio(createHitmakerStudio(-1,"HITMAKER Music Generator Suite"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(studio->createEditor());
        if (editor->getHeight()!=450) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",249);
        for (auto* child:editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Full Controls")
                button->onClick();
        if (editor->getHeight()!=1000) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",250);
        juce::Component* roll=nullptr;
        juce::TextButton* mode=nullptr;
        for (auto* child:editor->getChildren()) {
            if (child->getName()=="MIDI Piano Roll") roll=child;
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Piano Roll")
                mode=button;
        }
        if (!roll || roll->isVisible() || !mode || !mode->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",251);
        mode->setToggleState(false,juce::dontSendNotification);
        mode->onClick();
        if (!roll->isVisible() || mode->getButtonText()!="Arrangement") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",252);
    }

    {
        std::unique_ptr<juce::AudioProcessor> arp(createHitmakerStudio(11,"HITMAKER Arp Generator"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*arp));
        juce::Component* roll=nullptr;
        for (auto* child:editor->getChildren())
            if (child->getName()=="MIDI Piano Roll" && child->isVisible()) roll=child;
        if (!roll) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",244);
        auto state=[&] {
            juce::MemoryBlock data;
            arp->getStateInformation(data);
            return juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()))->toString();
        };
        const auto before=state();
        const juce::Point<float> point{float(std::max(32,roll->getWidth()/12)+2),
                                      float(std::max(17,roll->getHeight()/14)+2)};
        auto click=[&](int count) {
            const auto now=juce::Time::getCurrentTime();
            roll->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,
                juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,roll,roll,now,point,now,count,false));
        };
        click(1);
        const auto added=state();
        if (added==before) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",245);
        const float width=float(roll->getWidth()-std::max(32,roll->getWidth()/12));
        const float stepWidth=width/(4*bgp::stepsPerBar);
        const float startX=float(std::max(32,roll->getWidth()/12));
        const auto resize=[&](float from,float to) {
            const auto now=juce::Time::getCurrentTime();
            const juce::Point<float> edge{startX+from*stepWidth-2,point.y};
            const juce::Point<float> finish{edge.x+(to-from)*stepWidth,point.y};
            const auto mouse=juce::Desktop::getInstance().getMainMouseSource();
            roll->mouseDown(juce::MouseEvent(mouse,edge,juce::ModifierKeys::leftButtonModifier,
                0,0,0,0,0,roll,roll,now,edge,now,1,false));
            roll->mouseDrag(juce::MouseEvent(mouse,finish,juce::ModifierKeys::leftButtonModifier,
                0,0,0,0,0,roll,roll,now,edge,now,1,true));
        };
        resize(1.f,3.f);
        const auto stretched=state();
        if (stretched==added || !stretched.contains("length=\"3\"")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",226);
        resize(3.f,2.f);
        if (!state().contains("length=\"2\"")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",227);
        click(2);
        if (state()!=before) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",246);
        juce::ComboBox* gridSize=nullptr;
        for (auto* control:editor->getChildren())
            if (control->getName()=="MIDI Grid Size") gridSize=dynamic_cast<juce::ComboBox*>(control);
        if (!gridSize || gridSize->getNumItems()!=8) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",228);
        gridSize->setSelectedId(8,juce::sendNotificationSync);
        const auto now=juce::Time::getCurrentTime();
        const juce::Point<float> triplet{startX+stepWidth*1.5f,point.y};
        roll->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),triplet,
            juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,roll,roll,now,triplet,now,1,false));
        if (!state().contains("tickOffset=\"40\"") || !state().contains("gateTicks=\"160\"")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",229);
    }
    {
        const auto directory=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("HITMAKER MIDI Generator Studio").getChildFile("House MIDI");
        if (directory.createDirectory().failed()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",219);
        juce::TemporaryFile midi(directory.getNonexistentChildFile("house-capacity-regression",".mid"));
        const bgp::HouseGroove groove{midi.getFile().getFileNameWithoutExtension().toStdString(),2,
            {{0,36,100},{120,44,80},{bgp::ticksPerBar,38,90}}};
        const bgp::Pattern source{{0,1,36,100,bgp::drums},{1,1,44,80,bgp::drums},
                                  {bgp::stepsPerBar,1,38,90,bgp::drums}};
        bgp::Settings settings;
        if (!bgp::exportMidi(std::filesystem::u8path(midi.getFile().getFullPathName().toStdString()),settings,source))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",218);
        bgp::Pattern expected;
        bgp::applyHouseMidi(expected,groove,4);
        for (int extra : {0,1}) {
            std::unique_ptr<juce::AudioProcessor> drum(createHitmakerStudio(8,"HITMAKER Drum Machine"));
            juce::MemoryBlock data;
            drum->getStateInformation(data);
            auto state=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
            state->deleteAllChildElements();
            state->setAttribute("bars",4);
            state->setAttribute("drumSound",1);
            const int retained=2048-int(expected.size())+extra;
            for (int i=0;i<retained+1;++i) {
                auto* note=state->createNewChildElement("Note");
                note->setAttribute("step",0);
                note->setAttribute("length",1);
                note->setAttribute("pitch",i==retained ? 36 : 60);
                note->setAttribute("velocity",100);
                note->setAttribute("role",i==retained ? bgp::drums : bgp::melody);
            }
            juce::AudioProcessor::copyXmlToBinary(*state,data);
            drum->setStateInformation(data.getData(),int(data.getSize()));
            std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*drum));
            juce::ComboBox *genre=nullptr,*house=nullptr;
            juce::TextButton* generate=nullptr;
            for (auto* child:editor->getChildren()) {
                if (child->getName()=="Genre") genre=dynamic_cast<juce::ComboBox*>(child);
                if (child->getName()=="House MIDI groove") house=dynamic_cast<juce::ComboBox*>(child);
                if (auto* button=dynamic_cast<juce::TextButton*>(child);
                    button && button->getButtonText()=="GENERATE DRUMS") generate=button;
            }
            if (!genre || !house || !generate) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",220);
            const auto found=std::find_if(bgp::genreNames.begin(),bgp::genreNames.end(),
                [](const char* name) { return juce::String(name)=="House"; });
            if (found==bgp::genreNames.end()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",221);
            genre->setSelectedId(int(found-bgp::genreNames.begin())+1,juce::sendNotificationSync);
            int selected=0;
            for (int i=0;i<house->getNumItems();++i)
                if (house->getItemText(i)==juce::String(groove.name)) selected=house->getItemId(i);
            if (!selected) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",227);
            house->setSelectedId(selected,juce::sendNotificationSync);
            drum->getStateInformation(data);
            const auto before=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()))->toString();
            generate->onClick();
            drum->getStateInformation(data);
            state=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
            if (extra) {
                if (state->toString()!=before) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",222);
                bool warned=false;
                for (auto* child:editor->getChildren())
                    if (auto* label=dynamic_cast<juce::Label*>(child))
                        warned|=label->isVisible() && !label->getBounds().isEmpty()
                            && label->getText().contains("2048 note limit");
                if (!warned) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",223);
            } else {
                std::vector<std::tuple<int,int,int,int>> actual,expectedHits;
                int other=0;
                for (const auto* note:state->getChildIterator()) {
                    if (note->getIntAttribute("role")!=bgp::drums) { ++other; continue; }
                    actual.emplace_back(note->getIntAttribute("step")*bgp::ticksPerStep+note->getIntAttribute("tickOffset"),
                                        note->getIntAttribute("gateTicks"),note->getIntAttribute("pitch"),
                                        note->getIntAttribute("velocity"));
                }
                for (const auto& hit:expected)
                    expectedHits.emplace_back(hit.startTick(),hit.gateTicks,hit.pitch,hit.velocity);
                std::sort(actual.begin(),actual.end());
                std::sort(expectedHits.begin(),expectedHits.end());
                if (actual!=expectedHits || other!=retained) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",226);
            }
        }
    }
    {
        const auto directory=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("HITMAKER MIDI Generator Studio").getChildFile("House MIDI");
        if (directory.createDirectory().failed()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",210);
        juce::TemporaryFile valid(directory.getNonexistentChildFile("house-32-bar-regression",".mid"));
        juce::TemporaryFile tooLong(directory.getNonexistentChildFile("house-33-bar-regression",".mid"));
        const auto write=[&](const juce::File& file,int lastTick) {
            juce::MidiMessageSequence sequence;
            auto first=juce::MidiMessage::noteOn(10,36,juce::uint8(100));
            auto last=juce::MidiMessage::noteOn(10,38,juce::uint8(90));
            first.setTimeStamp(0);
            last.setTimeStamp(lastTick);
            sequence.addEvent(first);
            sequence.addEvent(last);
            juce::MidiFile midi;
            midi.setTicksPerQuarterNote(bgp::ticksPerQuarter);
            midi.addTrack(sequence);
            auto stream=file.createOutputStream();
            return stream && midi.writeTo(*stream);
        };
        if (!write(valid.getFile(),31*bgp::ticksPerBar) || !write(tooLong.getFile(),32*bgp::ticksPerBar)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",211);
        std::unique_ptr<juce::AudioProcessor> drum(createHitmakerStudio(8,"HITMAKER Drum Machine"));
        juce::MemoryBlock data;
        drum->getStateInformation(data);
        auto state=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        state->deleteAllChildElements();
        state->setAttribute("bars",32);
        state->setAttribute("drumSound",1);
        juce::AudioProcessor::copyXmlToBinary(*state,data);
        drum->setStateInformation(data.getData(),int(data.getSize()));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*drum));
        juce::ComboBox *genre=nullptr,*house=nullptr;
        juce::TextButton* generate=nullptr;
        for (auto* child:editor->getChildren()) {
            if (child->getName()=="Genre") genre=dynamic_cast<juce::ComboBox*>(child);
            if (child->getName()=="House MIDI groove") house=dynamic_cast<juce::ComboBox*>(child);
            if (auto* button=dynamic_cast<juce::TextButton*>(child);
                button && button->getButtonText()=="GENERATE DRUMS") generate=button;
        }
        if (!genre || !house || !generate) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",212);
        const auto found=std::find_if(bgp::genreNames.begin(),bgp::genreNames.end(),
            [](const char* name) { return juce::String(name)=="House"; });
        if (found==bgp::genreNames.end()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",213);
        genre->setSelectedId(int(found-bgp::genreNames.begin())+1,juce::sendNotificationSync);
        int selected=0;
        for (int i=0;i<house->getNumItems();++i) {
            if (house->getItemText(i)==valid.getFile().getFileNameWithoutExtension()) selected=house->getItemId(i);
            if (house->getItemText(i)==tooLong.getFile().getFileNameWithoutExtension()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",214);
        }
        if (!selected) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",215);
        house->setSelectedId(selected,juce::sendNotificationSync);
        generate->onClick();
        drum->getStateInformation(data);
        state=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        bool lateHit=false;
        for (const auto* note:state->getChildIterator())
            lateHit|=note->getIntAttribute("role")==bgp::drums
                && note->getIntAttribute("step")==31*bgp::stepsPerBar && note->getIntAttribute("pitch")==38;
        if (!lateHit) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",216);
    }
    {
        std::unique_ptr<juce::AudioProcessor> drum(createHitmakerStudio(8,"HITMAKER Drum Machine"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*drum));
        juce::Component* grid=nullptr;
        bool opened=false;
        for (auto* child:editor->getChildren()) {
            if (child->getName()=="Drum Sequencer") grid=child;
            if (auto* button=dynamic_cast<juce::TextButton*>(child);
                button && button->isVisible() && button->getButtonText()=="Hi Hat Maker") {
                button->onClick();
                opened=true;
            }
        }
        if (!opened || !grid || !grid->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",247);
        drum->prepareToPlay(48000,512);
        juce::AudioBuffer<float> incomingAudio(2,512);
        juce::MidiBuffer incomingMidi;
        incomingMidi.addEvent(juce::MidiMessage::noteOn(1,55,juce::uint8(108)),64);
        drum->processBlock(incomingAudio,incomingMidi);
        if (incomingAudio.getMagnitude(0,64)>0.00001f || incomingAudio.getMagnitude(64,448)<0.0001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",232);
        const auto state=[&] {
            juce::MemoryBlock data;
            drum->getStateInformation(data);
            return juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()))->toString();
        };
        const auto before=state();
        const juce::Point<float> point{float(grid->getWidth()-57),float(grid->getHeight()-5)};
        auto click=[&](int count) {
            const auto now=juce::Time::getCurrentTime();
            grid->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,
                juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,grid,grid,now,point,now,count,false));
        };
        click(1);
        if (state()==before) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",248);
        click(2);
        if (state()!=before) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",249);
        bgp::Settings settings;
        settings.bars=8;
        settings.seed=2026;
        settings.hatKey=7;
        settings.hatScale=1;
        auto expected=bgp::generateHatPhrase(settings,bgp::HatVoice::closed,bgp::HatRhythm::trapMix,true);
        bgp::pitchHatPhrase(expected,settings);
        juce::TemporaryFile output(".mid");
        auto path=std::filesystem::u8path(output.getFile().getFullPathName().toStdString());
        if (!bgp::exportMidi(path,settings,expected)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",250);
        auto stream=output.getFile().createInputStream();
        juce::MidiFile file;
        if (!stream || !file.readFrom(*stream)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",251);
        size_t index=0;
        for (int track=0;track<file.getNumTracks();++track)
            for (auto* event:*file.getTrack(track))
                if (event->message.isNoteOn()) {
                    if (index==expected.size() || event->message.getNoteNumber()!=expected[index].hatMidiPitch || event->message.getChannel()!=1
                        || event->message.getVelocity()!=expected[index].velocity
                        || event->message.getTimeStamp()!=expected[index].startTick()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",252);
                    ++index;
                }
        if (index!=expected.size()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",253);
        auto* drop=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
        const juce::StringArray midiDrop{output.getFile().getFullPathName()};
        if (!drop || !drop->isInterestedInFileDrag(midiDrop)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",236);
        drop->filesDropped(midiDrop,1,1);
        if (!state().contains("hatMidiPitch=")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",237);
        const auto writeHatMidi=[](const juce::File& destination,int endTick) {
            juce::MidiMessageSequence sequence;
            auto on=juce::MidiMessage::noteOn(1,60,juce::uint8(100));
            auto off=juce::MidiMessage::noteOff(1,60);
            on.setTimeStamp(31*bgp::ticksPerBar);
            off.setTimeStamp(endTick);
            sequence.addEvent(on);
            sequence.addEvent(off);
            juce::MidiFile midi;
            midi.setTicksPerQuarterNote(bgp::ticksPerQuarter);
            midi.addTrack(sequence);
            auto stream=destination.createOutputStream();
            return stream && midi.writeTo(*stream);
        };
        juce::TemporaryFile boundary(".mid"), tooLong(".mid");
        if (!writeHatMidi(boundary.getFile(),32*bgp::ticksPerBar)
            || !writeHatMidi(tooLong.getFile(),32*bgp::ticksPerBar+1)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",238);
        drop->filesDropped({boundary.getFile().getFullPathName()},1,1);
        const auto boundaryState=state();
        if (!boundaryState.contains("bars=\"32\"") || !boundaryState.contains("pitch=\"42\"")
            || !boundaryState.contains("step=\"496\"") || !boundaryState.contains("length=\"16\"")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",239);
        drop->filesDropped({tooLong.getFile().getFullPathName()},1,1);
        if (state()!=boundaryState) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",240);
        juce::TemporaryFile wave(".wav");
        {
            std::unique_ptr<juce::OutputStream> stream=wave.getFile().createOutputStream();
            juce::WavAudioFormat format;
            auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
                .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
            juce::AudioBuffer<float> waveData(1,128);
            waveData.clear();
            waveData.setSample(0,0,0.5f);
            if (!writer || !writer->writeFromAudioSampleBuffer(waveData,0,128)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",238);
        }
        const juce::StringArray waveDrop{wave.getFile().getFullPathName()};
        if (!drop->isInterestedInFileDrag(waveDrop)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",239);
        drop->filesDropped(waveDrop,1,1);
        if (!state().contains(wave.getFile().getFullPathName())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",240);
    }
    {
        std::unique_ptr<juce::AudioProcessor> drum(createHitmakerStudio(8,"HITMAKER Drum Machine"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*drum));
        auto button=[&](const char* name) -> juce::Button* {
            for (auto* child:editor->getChildren())
                if (auto* b=dynamic_cast<juce::Button*>(child); b && b->getButtonText()==name) return b;
            return nullptr;
        };
        auto combo=[&](const char* name) -> juce::ComboBox* {
            for (auto* child:editor->getChildren())
                if (child->getName()==name) return dynamic_cast<juce::ComboBox*>(child);
            return nullptr;
        };
        auto state=[&] {
            juce::MemoryBlock bytes;
            drum->getStateInformation(bytes);
            return juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        };
        auto* open=button("Hi Hat Maker");
        if (!open) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",210);
        open->onClick();
        auto* preset=combo("Hi-hat preset");
        auto* rhythm=combo("Hi-hat Rhythm");
        auto* generate=button("GENERATE HI HATS");
        if (!preset || !rhythm || !generate) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",211);
        preset->setSelectedId(2,juce::sendNotificationSync);
        juce::Slider* tune=nullptr;
        for (auto* child:editor->getChildren())
            if (child->getName()=="Tune") tune=dynamic_cast<juce::Slider*>(child);
        if (!tune) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",211);
        tune->setValue(7,juce::sendNotificationSync);
        drum->prepareToPlay(48000,512);
        generate->onClick();
        const auto first=state();
        if (!first || first->getIntAttribute("bars")!=8 || first->getIntAttribute("hatPreset")!=2 ||
            first->getIntAttribute("hatRhythm")!=int(bgp::HatRhythm::offbeats) ||
            first->getIntAttribute("hatSound0Tune")!=7) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",212);
        juce::AudioBuffer<float> audio(2,512);
        juce::MidiBuffer midi;
        float peak=0;
        for (int block=0;block<80;++block) {
            drum->processBlock(audio,midi);
            peak=std::max(peak,audio.getMagnitude(0,512));
        }
        if (peak<0.0001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",212);
        juce::String firstTiming;
        for (auto* note:first->getChildIterator())
            if (note->getIntAttribute("hatMidiPitch",-1)>=0)
                firstTiming << note->getIntAttribute("step") << ":" << note->getIntAttribute("tickOffset") << ";";
        generate->onClick();
        auto second=state();
        juce::String secondTiming;
        for (auto* note:second->getChildIterator())
            if (note->getIntAttribute("hatMidiPitch",-1)>=0)
                secondTiming << note->getIntAttribute("step") << ":" << note->getIntAttribute("tickOffset") << ";";
        if (firstTiming.isEmpty() || firstTiming==secondTiming) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",213);
        second->setAttribute("bars",12);
        auto* later=second->createNewChildElement("Note");
        later->setAttribute("step",160);
        later->setAttribute("length",1);
        later->setAttribute("pitch",42);
        later->setAttribute("velocity",100);
        later->setAttribute("role",bgp::drums);
        later->setAttribute("hatMidiPitch",48);
        juce::MemoryBlock saved;
        juce::AudioProcessor::copyXmlToBinary(*second,saved);
        editor.reset();
        drum->setStateInformation(saved.getData(),int(saved.getSize()));
        editor.reset(detailedEditor(*drum));
        open=button("Hi Hat Maker");
        if (!open) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",214);
        open->onClick();
        preset=combo("Hi-hat preset");
        rhythm=combo("Hi-hat Rhythm");
        generate=button("GENERATE HI HATS");
        if (!preset || !rhythm || !generate || preset->getSelectedId()!=2 ||
            rhythm->getSelectedId()!=int(bgp::HatRhythm::offbeats)+1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",215);
        generate->onClick();
        const auto restored=state();
        bool keptLater=false;
        for (auto* note:restored->getChildIterator())
            keptLater|=note->getIntAttribute("step")==160 && note->getIntAttribute("hatMidiPitch",-1)==48;
        if (!keptLater || restored->getIntAttribute("bars")!=12 || restored->getIntAttribute("hatPreset")!=2 ||
            restored->getIntAttribute("hatSound0Tune")!=7) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",216);
    }
    std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    plugin->prepareToPlay(48000, 256);
    juce::AudioBuffer<float> audio(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 69, juce::uint8(108)), 83);
    plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 83) != 0 || audio.getMagnitude(83, 173) < 0.001f) return 1;
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOff(1, 69), 0);
    plugin->processBlock(audio, midi);
    midi.clear();
    for (int i = 0; i < 20; ++i) plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 256) != 0) return 2;
    juce::MemoryBlock state, restored;
    plugin->getStateInformation(state);
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
    if (!xml || !xml->hasTagName("BGPProject") || xml->getNumChildElements() < 10) return 3;
    xml->setAttribute("genre", 7);
    xml->setAttribute("gain1", 81);
    juce::AudioProcessor::copyXmlToBinary(*xml, restored);
    plugin->setStateInformation(restored.getData(), int(restored.getSize()));
    plugin->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
    if (!xml || xml->getIntAttribute("genre") != 7 || xml->getIntAttribute("gain1") != 81) return 4;
    std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*plugin));
    auto click = [&](const char* label) {
        for (auto* member : editor->getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*>(member);
                button && button->getButtonText() == label) {
                button->onClick();
                return true;
            }
        return false;
    };
    if (!click("GENERATE MIDI") || !click("Play")) return 5;
    plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 256) < 0.001f) return 6;
    if (!click("Stop")) return 7;
    plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 256) != 0) return 8;
    auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getNonexistentChildFile("bgp-kit-test", "", false);
    struct Cleanup {
        juce::File directory;
        ~Cleanup() { directory.deleteRecursively(); }
    } cleanup{directory};
    auto kit = directory.getChildFile("01 Test Genre").getChildFile("Kit 1");
    if (kit.createDirectory().failed()) return 9;
    for (int i = 1; i <= 16; ++i) {
        auto name = juce::String(i).paddedLeft('0', 2) + " Test.wav";
        std::unique_ptr<juce::OutputStream> stream = kit.getChildFile(name).createOutputStream();
        juce::WavAudioFormat format;
        auto writer = format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
        if (!writer) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",10);
        juce::AudioBuffer<float> source(1, 256);
        for (int j = 0; j < 256; ++j) source.setSample(0,j,0.1f + i * 0.01f);
        if (!writer->writeFromAudioSampleBuffer(source,0,256)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",11);
    }
    {
        const auto instrument=directory.getChildFile("Recorded Instruments").getChildFile("Recorded Tuba");
        if (instrument.createDirectory().failed() ||
            !kit.getChildFile("15 Test.wav").copyFileTo(instrument.getChildFile("60.wav"))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",190);

        auto synth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"Recorded instrument test"));
        synth->prepareToPlay(48000,256);
        juce::MemoryBlock saved, stateWithBank;
        synth->getStateInformation(saved);
        auto patch=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));
        patch->setAttribute("libraryRoot",directory.getFullPathName());
        patch->setAttribute("synthSound",bgp::recordedTubaPreset);
        juce::AudioProcessor::copyXmlToBinary(*patch,stateWithBank);
        synth->setStateInformation(stateWithBank.getData(),int(stateWithBank.getSize()));

        juce::MidiBuffer notes;
        juce::AudioBuffer<float> rendered(2,256);
        notes.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(110)),0);
        synth->processBlock(rendered,notes);
        if (rendered.getMagnitude(0,256)<.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",191);

        patch->removeAttribute("libraryRoot");
        juce::AudioProcessor::copyXmlToBinary(*patch,stateWithBank);
        synth->setStateInformation(stateWithBank.getData(),int(stateWithBank.getSize()));
        notes.clear();
        notes.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(110)),0);
        synth->processBlock(rendered,notes);
        if (rendered.getMagnitude(0,256)>.00001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",192);
    }
    if (const auto* rootPath=std::getenv("HITMAKER_VERIFY_EXPANSION")) {
        const juce::File root(rootPath);
        bgp::Library expansionLibrary;
        const auto bank=expansionLibrary.readRecordedBank(root);
        if (!bank) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",193);
        for (int i=bgp::firstUnitraPreset;i<int(bgp::synthPresetNames.size());++i) {
            const auto& instrument=(*bank)[size_t(i)];
            if (instrument.zones.size()<3) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
            double peak=0;
            for (int frame=1;frame<8000;++frame)
                peak=std::max(peak,std::abs(instrument.play(60,frame/32000.,0,.8)));
            if (peak<.0001 || !std::isfinite(peak)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
        }
        const auto kits=bgp::Library::scan(root);
        if (kits.size()!=3) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",196);
        for (const auto& item:kits) {
            juce::String problem;
            auto loaded=expansionLibrary.readKit(item.directory,problem);
            if (!loaded || std::any_of(loaded->pads.begin(),loaded->pads.end(),
                [](const auto& pad) { return pad.mono.empty(); })) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",197);
        }
        std::cout << "Expansion: playable sampled synth presets and three complete drum kits verified\n";
    }
    auto found = bgp::Library::scan(directory);
    if (found.size() != 1 || found[0].directory != kit) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",12);
    bgp::Library library;
    juce::String error;
    {
        const auto stereo=directory.getChildFile("Chop stereo.wav");
        {
            std::unique_ptr<juce::OutputStream> stream=stereo.createOutputStream();
            juce::WavAudioFormat format;
            auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
                .withSampleRate(8000).withNumChannels(2).withBitsPerSample(16));
            juce::AudioBuffer<float> data(2,32000);
            for (int i=0;i<data.getNumSamples();++i) {
                data.setSample(0,i,0.5f);
                data.setSample(1,i,-0.25f);
            }
            if (!writer || !writer->writeFromAudioSampleBuffer(data,0,data.getNumSamples())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",236);
        }
        bgp::Sample sample;
        if (!library.readChopSample(stereo,sample,error) || sample.mono.size()!=32000
            || sample.right.size()!=32000 || sample.mono[100]<0.49f || sample.right[100]>-0.24f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",237);
        if (library.readChopSample(directory.getChildFile("missing.wav"),sample,error)
            || sample.mono.size()!=32000 || error.isEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",238);
        const auto longFile=directory.getChildFile("Long chop.wav");
        {
            std::unique_ptr<juce::OutputStream> stream=longFile.createOutputStream();
            juce::WavAudioFormat format;
            auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
                .withSampleRate(8000).withNumChannels(1).withBitsPerSample(16));
            juce::AudioBuffer<float> data(1,11*8000);
            data.clear();
            if (!writer || !writer->writeFromAudioSampleBuffer(data,0,data.getNumSamples())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",243);
        }
        bgp::Sample longSample;
        if (!library.readChopSample(longFile,longSample,error) || longSample.mono.size()!=11*8000
            || library.readSample(longFile,longSample,error)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",244);
        const auto tooLong=directory.getChildFile("Too long.wav");
        {
            std::unique_ptr<juce::OutputStream> stream=tooLong.createOutputStream();
            juce::WavAudioFormat format;
            auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
                .withSampleRate(8000).withNumChannels(1).withBitsPerSample(16));
            juce::AudioBuffer<float> data(1,61*8000);
            data.clear();
            if (!writer || !writer->writeFromAudioSampleBuffer(data,0,data.getNumSamples())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",245);
        }
        if (library.readChopSample(tooLong,longSample,error) || longSample.mono.size()!=11*8000
            || error.isEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",246);
        auto sampler=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(19,"Sampler state test"));
        sampler->prepareToPlay(8000,256);
        juce::MemoryBlock bytes;
        sampler->getStateInformation(bytes);
        auto project=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        project->setAttribute("chopSource",stereo.getFullPathName());
        project->setAttribute("chopStereo",true);
        project->setAttribute("sliceCount",32);
        project->setAttribute("sliceReverse",int(0x80000000u));
        for (int i=0;i<=32;++i) project->setAttribute("sliceEdge"+juce::String(i),i*1000);
        juce::AudioProcessor::copyXmlToBinary(*project,bytes);
        sampler->setStateInformation(bytes.getData(),int(bytes.getSize()));
        sampler->getStateInformation(bytes);
        const auto saved=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!saved || saved->getIntAttribute("sliceCount")!=32
            || unsigned(saved->getIntAttribute("sliceReverse"))!=0x80000000u
            || saved->getIntAttribute("sliceEdge32")!=32000) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",239);
        juce::AudioBuffer<float> rendered(2,256);
        juce::MidiBuffer notes;
        notes.addEvent(juce::MidiMessage::noteOn(1,67,juce::uint8(127)),0);
        sampler->processBlock(rendered,notes);
        if (rendered.getSample(0,100)*rendered.getSample(1,100)>=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",240);
        notes.clear();
        notes.addEvent(juce::MidiMessage::noteOn(1,68,juce::uint8(127)),0);
        for (int i=0;i<5;++i) { sampler->processBlock(rendered,notes); notes.clear(); }
        if (rendered.getMagnitude(0,256)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",241);
        project->removeAttribute("chopStereo");
        juce::AudioProcessor::copyXmlToBinary(*project,bytes);
        sampler->setStateInformation(bytes.getData(),int(bytes.getSize()));
        notes.addEvent(juce::MidiMessage::noteOn(1,36,juce::uint8(127)),0);
        sampler->processBlock(rendered,notes);
        if (std::abs(rendered.getSample(0,100)-rendered.getSample(1,100))>0.0001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",242);
    }
    auto decoded = library.readKit(kit,error);
    if (!decoded || std::abs(decoded->pads[0].at(0) - 0.11f) > 0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",13);
    auto invalid = kit.getChildFile("16 Test.wav");
    if (!invalid.deleteFile() || library.readKit(kit,error)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",14);
    // Restore the 16th pad from a valid WAV before testing processor playback.
    if (!kit.getChildFile("15 Test.wav").copyFileTo(invalid)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",15);
    {
        const auto userKit=kit.getSiblingFile("Unnumbered Drum Kit");
        const auto kick=userKit.getChildFile("Premium Kick.wav");
        const auto snare=userKit.getChildFile("Snares/Hit A.wav");
        if (!snare.getParentDirectory().createDirectory().wasOk()
            || !kit.getChildFile("01 Test.wav").copyFileTo(kick)
            || !kit.getChildFile("15 Test.wav").copyFileTo(snare)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",15);
        std::unique_ptr<juce::AudioProcessor> drums(createHitmakerStudio(8,"HITMAKER Drum Machine"));
        std::unique_ptr<juce::AudioProcessorEditor> drumEditor(drums->createEditor());
        auto* target=dynamic_cast<juce::FileDragAndDropTarget*>(drumEditor.get());
        if (!target || !target->isInterestedInFileDrag({userKit.getFullPathName()})) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",15);
        target->filesDropped({userKit.getFullPathName()},550,600);
        juce::MemoryBlock bytes;
        drums->getStateInformation(bytes);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!xml || xml->getStringAttribute("sample0")!=kick.getFullPathName()
            || xml->getStringAttribute("sample1")!=snare.getFullPathName()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",15);
        const auto single=kit.getSiblingFile("Single Hit").getChildFile("Snare.wav");
        if (!single.getParentDirectory().createDirectory().wasOk() || !kick.copyFileTo(single)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",15);
        target->filesDropped({single.getParentDirectory().getFullPathName()},550,600);
        drums->getStateInformation(bytes);
        const auto selected=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!selected || selected->getStringAttribute("sample1")!=single.getFullPathName()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",15);
    }
    xml->setAttribute("libraryRoot", directory.getFullPathName());
    xml->setAttribute("kitFolder", kit.getFullPathName());
    juce::AudioProcessor::copyXmlToBinary(*xml, restored);
    plugin->setStateInformation(restored.getData(), int(restored.getSize()));
    if (!click("DRUM MACHINE") || !click("1  Kick")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",16);
    plugin->processBlock(audio, midi);
    if (std::abs(audio.getSample(0,0) - 0.0275f) > 0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",17);
    plugin->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
    if (!xml || xml->getStringAttribute("kitFolder") != kit.getFullPathName()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",18);
    {
        const auto alternate=kit.getSiblingFile("Kit 2 - Alternate");
        if (!kit.copyDirectoryTo(alternate) || !alternate.getChildFile("01 Test.wav").deleteFile() ||
            !kit.getChildFile("15 Test.wav").copyFileTo(alternate.getChildFile("01 Test.wav"))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",18);
        auto drumModule=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(8,"Kit selection test"));
        drumModule->setStateInformation(state.getData(),int(state.getSize()));
        auto drumEditor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*drumModule));
        juce::ComboBox* kitMenu=nullptr;
        for (auto* item : drumEditor->getChildren())
            if (item->getName()=="Factory drum kit") kitMenu=dynamic_cast<juce::ComboBox*>(item);
        if (!kitMenu || kitMenu->getNumItems()!=2) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",18);
        kitMenu->setSelectedId(kitMenu->getSelectedId()==1 ? 2 : 1,juce::sendNotificationSync);
        drumModule->getStateInformation(restored);
        const auto selected=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
        if (!selected || selected->getStringAttribute("kitFolder")!=alternate.getFullPathName()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",18);
        auto drumClick=[&](const char* label) {
            for (auto* item:drumEditor->getChildren())
                if (auto* button=dynamic_cast<juce::TextButton*>(item);
                    button && button->isVisible() && button->getButtonText()==label) {
                    button->onClick();
                    return true;
                }
            return false;
        };
        drumModule->prepareToPlay(44100,256);
        const auto snapshot=[&] {
            juce::MemoryBlock data;
            drumModule->getStateInformation(data);
            return juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        };
        if (!drumClick("Generate Drum Kit")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",198);
        const auto firstKit=snapshot();
        if (!firstKit || firstKit->getStringAttribute("sample0")!=kit.getChildFile("01 Test.wav").getFullPathName())
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",199);
        for (int i=0;i<16;++i)
            if (!juce::File(firstKit->getStringAttribute("sample"+juce::String(i))).existsAsFile()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",200);
        if (!drumClick("1  Kick")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",201);
        juce::AudioBuffer<float> audition(2,256);
        juce::MidiBuffer input;
        drumModule->processBlock(audition,input);
        if (std::abs(audition.getSample(0,0)-.0275f)>.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",202);
        if (!drumClick("Generate Drum Kit")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",203);
        const auto secondKit=snapshot();
        if (!secondKit || secondKit->getStringAttribute("sample0")!=alternate.getChildFile("01 Test.wav").getFullPathName()
            || firstKit->getNumChildElements()!=secondKit->getNumChildElements()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",204);
        for (int i=0;i<firstKit->getNumChildElements();++i)
            if (!firstKit->getChildElement(i)->isEquivalentTo(secondKit->getChildElement(i),true)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",205);
        if (!drumClick("Undo") || snapshot()->getStringAttribute("sample0")!=firstKit->getStringAttribute("sample0"))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",206);
        if (!drumClick("Redo") || snapshot()->getStringAttribute("sample0")!=secondKit->getStringAttribute("sample0"))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",207);
        if (!alternate.deleteRecursively()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",18);
    }
    auto aiff = directory.getChildFile("Replacement.aiff");
    {
        std::unique_ptr<juce::OutputStream> stream = aiff.createOutputStream();
        juce::AiffAudioFormat format;
        auto writer = format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
        juce::AudioBuffer<float> source(1, 256);
        for (int j = 0; j < 256; ++j) source.setSample(0,j,-0.52f);
        if (!writer || !writer->writeFromAudioSampleBuffer(source,0,256)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",19);
    }
    {
        std::unique_ptr<juce::AudioProcessor> drums(createHitmakerStudio(8,"HITMAKER Drum Machine"));
        std::unique_ptr<juce::AudioProcessorEditor> drumEditor(detailedEditor(*drums));
        juce::TextButton* snare=nullptr;
        for (auto* child:drumEditor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="2  Snare")
                snare=button;
        auto* target=dynamic_cast<juce::FileDragAndDropTarget*>(snare);
        const juce::StringArray files{aiff.getFullPathName()};
        if (!target || !target->isInterestedInFileDrag(files)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",20);
        target->filesDropped(files,5,5);
        juce::MemoryBlock bytes;
        drums->getStateInformation(bytes);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!xml || xml->getStringAttribute("sample1")!=aiff.getFullPathName()
            || xml->getStringAttribute("sample0").isNotEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",20);
        drums->prepareToPlay(44100,256);
        snare->onClick();
        juce::AudioBuffer<float> padAudio(2,256);
        juce::MidiBuffer noMidi;
        drums->processBlock(padAudio,noMidi);
        if (std::abs(padAudio.getSample(0,0)+0.13f)>0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",22);
    }
    auto* drag = dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
    if (!drag || !drag->isInterestedInFileDrag({aiff.getFullPathName()})) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",20);
    for (auto* component : editor->getChildren())
        if (auto* button = dynamic_cast<juce::TextButton*>(component);
            button && button->getButtonText() == "1  Kick") {
            auto point = button->getBounds().getCentre();
            drag->filesDropped({aiff.getFullPathName()},point.x,point.y);
        }
    if (!click("1  Kick")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",21);
    plugin->processBlock(audio, midi);
    if (std::abs(audio.getSample(0,0) + 0.13f) > 0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",22);
    plugin->getStateInformation(state);
    auto droppedKit=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!droppedKit || droppedKit->getStringAttribute("sample0")!=aiff.getFullPathName()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",137);
    droppedKit->deleteAllChildElements();
    auto* droppedHit=droppedKit->createNewChildElement("Note");
    droppedHit->setAttribute("step",0);
    droppedHit->setAttribute("length",1);
    droppedHit->setAttribute("pitch",36);
    droppedHit->setAttribute("velocity",127);
    droppedHit->setAttribute("role",bgp::drums);
    juce::AudioProcessor::copyXmlToBinary(*droppedKit,restored);
    plugin->setStateInformation(restored.getData(),int(restored.getSize()));
    if (!click("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",138);
    plugin->processBlock(audio,midi);
    if (std::abs(audio.getSample(0,0)+0.13f/std::sqrt(2.f))>0.001f || !click("Stop")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",139);
    const auto rendered = directory.getChildFile("render.wav");
    bgp::Settings settings;
    settings.tempo = 120;
    if (!bgp::exportWave(std::filesystem::u8path(rendered.getFullPathName().toStdString()),
        settings, {{0,1,36,127,bgp::drums}}, decoded.get())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",23);
    bgp::Sample renderedSound;
    if (!library.readSample(rendered,renderedSound,error)
        || std::abs(renderedSound.at(0) - 0.0275 / std::sqrt(2.0)) > 0.001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",24);
    bgp::ChopBank chops;
    auto chopSource=std::make_shared<bgp::Sample>();
    chopSource->rate = 48000;
    chopSource->mono.resize(48000);
    std::fill_n(chopSource->mono.begin() + 12048, 480, 0.5f);
    chops.source=chopSource;
    chops.slice(bgp::ChopMode::even, 4, 120);
    if (chops.edges[1] != 12000 || chops.edges[4] != 48000) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",151);
    chops.slice(bgp::ChopMode::transients, 4, 120);
    if (std::abs(int(chops.edges[1]) - 12048) > 144 || chops.edges[1] == 12000) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",152);
    chops.slice(bgp::ChopMode::triplets, 16, 120);
    if (chops.count != 6 || chops.edges[1] != 8000 || chops.edges[6] != 48000) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",153);
    if (!click("SAMPLE CHOPS")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",154);
    drag->filesDropped({aiff.getFullPathName()},500,600);
    juce::ComboBox* chopCount = nullptr;
    juce::TextButton* firstChop = nullptr;
    juce::TextButton* fifthChop = nullptr;
    for (auto* workspace : editor->getChildren())
        if (workspace->isVisible())
            for (auto* control : workspace->getChildren()) {
                if (control->getName() == "Chop pad count") chopCount = dynamic_cast<juce::ComboBox*>(control);
                if (auto* button = dynamic_cast<juce::TextButton*>(control)) {
                    if (button->getButtonText() == "Pad 1 Slice") firstChop = button;
                    if (button->getButtonText() == "Pad 5 Slice") fifthChop = button;
                }
            }
    if (!chopCount || !firstChop || !fifthChop || !fifthChop->isEnabled()
        || firstChop->getWidth() != firstChop->getHeight() || firstChop->getY() <= fifthChop->getY()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",157);
    chopCount->setSelectedId(4, juce::dontSendNotification);
    if (!click("GENERATE CHOPS") || fifthChop->isEnabled()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",158);
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, juce::uint8(127)),83);
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,83) != 0 || audio.getSample(0,90) >= -0.01f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",155);
    midi.clear();
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256) != 0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",156);
    std::cout << "Sample Chops grid, transient detection, AIFF drop, and MIDI-triggered playback verified\n";
    if (!click("HOME") || !drag->isInterestedInFileDrag({aiff.getFullPathName()})) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",34);
    drag->filesDropped({aiff.getFullPathName()},115,925);
    juce::Slider* bpm=nullptr;
    juce::ComboBox* output=nullptr;
    for (auto* component : editor->getChildren()) {
        if (component->getName()=="Sample BPM") bpm=dynamic_cast<juce::Slider*>(component);
        if (component->getName()=="Sample output") output=dynamic_cast<juce::ComboBox*>(component);
    }
    if (!bpm || !output) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",35);
    bpm->setValue(127,juce::dontSendNotification);
    const int sampleRoles[]={bgp::melody,bgp::bass,bgp::drums};
    for (int i=0;i<3;++i) {
        output->setSelectedId(i+1,juce::dontSendNotification);
        if (!click("Generate from sample")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",36);
        plugin->getStateInformation(state);
        xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!xml || xml->getIntAttribute("tempo")!=127 || xml->getNumChildElements()==0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",37);
        int matching=0;
        for (auto* child : xml->getChildIterator())
            if (child->getIntAttribute("role")==sampleRoles[i]) ++matching;
        if (!matching || xml->getIntAttribute("mask")!=int(bgp::roleBit(sampleRoles[i]))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",38);
    }
    const auto midiReference=directory.getChildFile("Reference rhythm.mid");
    bgp::Settings referenceSettings;
    referenceSettings.tempo=132;
    const bgp::Pattern referenceNotes{{0,2,55,116,bgp::melody},{3,1,58,51,bgp::melody},{6,1,55,85,bgp::melody}};
    if (!bgp::exportMidi(std::filesystem::u8path(midiReference.getFullPathName().toStdString()),referenceSettings,referenceNotes) ||
        !drag->isInterestedInFileDrag({midiReference.getFullPathName()})) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",228);
    drag->filesDropped({midiReference.getFullPathName()},115,925);
    if (int(bpm->getValue())!=132) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",229);
    output->setSelectedId(4,juce::dontSendNotification);
    if (!click("Generate from sample")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",230);
    plugin->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || xml->getIntAttribute("mask")!=int(bgp::roleBit(bgp::percussion))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",231);
    for (const auto& suggestion : {std::pair{5,bgp::chords},std::pair{6,bgp::melody}}) {
        output->setSelectedId(suggestion.first,juce::dontSendNotification);
        if (!click("Generate from sample")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",241);
        plugin->getStateInformation(state);
        xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!xml || xml->getIntAttribute("mask")!=int(bgp::roleBit(suggestion.second))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",242);
        int notes=0;
        for (auto* child : xml->getChildIterator())
            if (child->getIntAttribute("role")==suggestion.second)
                ++notes;
        if (notes<3) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",243);
    }
    std::cout << "Sample-based chord and arpeggio suggestions verified\n";
    for (const auto* label : {"DRAG MIDI","DRAG AUDIO"}) {
        bool located=false;
        for (auto* item : editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(item); button && button->getButtonText()==label)
                located=button->isVisible() && button->getY()>editor->getHeight()*.88;
        if (!located) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",232);
    }
    std::cout << "Sample drop and BPM-driven melody, bass, and drum generation passed\n";
    if (!click("HOME")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",106);
    juce::TextButton* bellButton=nullptr;
    for (auto* child:editor->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="GENERATE MIDI")
            bellButton=button;
    if (!bellButton || !bellButton->isVisible() || !bellButton->isEnabled()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",107);
    const auto frame=bellButton->createComponentSnapshot(bellButton->getLocalBounds());
    const auto width=frame.getWidth(), height=frame.getHeight();
    const auto enamel=[](juce::Colour colour) {
        return colour.getFloatRed()>colour.getFloatGreen()*1.35f
            && colour.getFloatRed()>colour.getFloatBlue()*1.2f;
    };
    int redPixels=0;
    for (int y=height/5;y<height*4/5;++y)
        for (int x=width/5;x<width*4/5;++x)
            if (enamel(frame.getPixelAt(x,y))) ++redPixels;
    if (redPixels<width*height/8) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",108);
    std::cout << "Ringside Generate bell coverage and usability verified\n";
    if (auto screenshot=juce::SystemStats::getEnvironmentVariable("BGP_EDITOR_PREVIEW",{}); screenshot.isNotEmpty()) {
        for (auto* component : editor->getChildren()) {
            if (component->getName()=="Genre") dynamic_cast<juce::ComboBox*>(component)->setSelectedId(2,juce::sendNotificationSync);
            if (component->getName()=="Scale") dynamic_cast<juce::ComboBox*>(component)->setSelectedId(2,juce::dontSendNotification);
            if (component->getName()=="Bars") dynamic_cast<juce::Slider*>(component)->setValue(8,juce::dontSendNotification);
        }
        if (!click("HOME") || !click("GENERATE MIDI")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",39);
        output->setSelectedId(1,juce::dontSendNotification);
        const auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        auto file=juce::File(screenshot);
        if (file.existsAsFile() && !file.deleteFile()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",40);
        auto stream=file.createOutputStream();
        juce::PNGImageFormat png;
        if (!stream || !png.writeImageToStream(image,*stream)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",41);
    }
    if (auto frames=juce::SystemStats::getEnvironmentVariable("BGP_EDITOR_ANIMATION",{}); frames.isNotEmpty()) {
        juce::TextButton* generator=nullptr;
        for (auto* component : editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(component);
                button && button->getButtonText()=="GENERATE MIDI") generator=button;
        if (!generator || !click("HOME") || !click("GENERATE MIDI")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",42);
        juce::File directory(frames);
        if (directory.createDirectory().failed()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",43);
        juce::PNGImageFormat png;
        for (int n=0;n<26;++n) {
            const auto region=generator->getBounds().expanded(10,6);
            auto frame=editor->createComponentSnapshot(region);
            auto file=directory.getChildFile("frame-"+juce::String(n).paddedLeft('0',2)+".png");
            if (file.existsAsFile() && !file.deleteFile()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",44);
            auto stream=file.createOutputStream();
            if (!stream || !png.writeImageToStream(frame,*stream)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",45);
            juce::Thread::sleep(12);
        }
    }
    if (auto archive=juce::SystemStats::getEnvironmentVariable("BGP_VERIFY_FACTORY_ARCHIVE",{}); archive.isNotEmpty()) {
        const auto destination=directory.getChildFile("install-destination");
        if (destination.createDirectory().failed()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",98);
        const auto result=bgp::Library::installFactoryArchive(juce::File(archive),destination);
        if (result.failed()) {
            std::cerr << result.getErrorMessage() << '\n';
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",99);
        }
        const auto installedKits=bgp::Library::scan(destination.getChildFile("Factory Sound Library")).size();
        if ((installedKits!=200 && installedKits!=207 && installedKits!=211)
            || bgp::Library::installFactoryArchive(juce::File(archive),destination).wasOk()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",100);
        std::cout << "Official factory archive installed, decoded, and existing library protected\n";
    }
    if (auto factoryRoot = juce::SystemStats::getEnvironmentVariable("BGP_VERIFY_FACTORY_ROOT",{}); factoryRoot.isNotEmpty()) {
        auto factory = bgp::Library::scan(juce::File(factoryRoot));
        if (factory.size() != 200) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",25);
        for (const auto& entry : factory)
            if (!library.readKit(entry.directory,error)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",26);
        std::cout << "All 200 factory kits decoded through the application library reader\n";
    }
    auto routed=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    routed->prepareToPlay(48000,256);
    routed->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    xml->deleteAllChildElements();
    xml->setAttribute("key",3);
    xml->setAttribute("scale",1);
    const int pitches[]{63,66,70,39,36,64,75};
    for (int role=0;role<bgp::tracks;++role) {
        auto* note=xml->createNewChildElement("Note");
        note->setAttribute("step",0);
        note->setAttribute("length",2);
        note->setAttribute("pitch",pitches[role]);
        note->setAttribute("velocity",80);
        note->setAttribute("role",role);
    }
    juce::AudioProcessor::copyXmlToBinary(*xml,restored);
    routed->setStateInformation(restored.getData(),int(restored.getSize()));
    std::unique_ptr<juce::AudioProcessorEditor> routedEditor(detailedEditor(*routed));
    auto routeClick=[&](const char* name) {
        for (auto* member:routedEditor->getChildren())
            if (auto* b=dynamic_cast<juce::Button*>(member); b && b->getButtonText()==name && b->isVisible() && b->isEnabled()) {
                if (b->getClickingTogglesState()) b->setToggleState(!b->getToggleState(),juce::dontSendNotification);
                if (!b->onClick) return false;
                b->onClick();
                return true;
            }
        return false;
    };
    const auto mix=bgp::mixFor(bgp::Settings{});
    auto matches=[&](unsigned mask) {
        for (int i=0;i<256;++i) {
            double expected=0;
            for (int role=0;role<bgp::tracks;++role)
                if (mask & bgp::roleBit(role))
                    expected+=bgp::voice(role,pitches[role],i/48000.0,0,80.0/127,0,role==bgp::synth?0:-1)*mix[role][0];
            if (std::abs(audio.getSample(0,i)-expected)>0.00002) return false;
        }
        return true;
    };
    const char* tabs[]={"MIDI / PIANO ROLL","DRUM GEN","PERCUSSION","SYNTH"};
    const unsigned masks[]={bgp::midiRoles,bgp::roleBit(bgp::drums),bgp::roleBit(bgp::percussion),bgp::roleBit(bgp::synth)};
    for (int i=0;i<4;++i) {
        if (!routeClick(tabs[i])) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",46);
        routed->processBlock(audio,midi);
        if (!matches(0)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",47);
        if (!routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",48);
        routed->processBlock(audio,midi);
        if (!matches(masks[i])) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",49);
    }
    if (!routeClick("Stop") || routeClick("Play All") || !routeClick("LIGHT BEAT") || routeClick("Play All")
        || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",50);
    routed->processBlock(audio,midi);
    if (!matches(bgp::midiRoles) || !routeClick("ALL TOGETHER") || !routeClick("Play All")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
    routed->processBlock(audio,midi);
    if (!matches(bgp::allRoles)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",51);
    if (!routeClick("EFFECTS") || !routeClick("Enable Synth Effects") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",52);
    routed->processBlock(audio,midi);
    if (matches(bgp::roleBit(bgp::synth)) || audio.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",53);
    if (!routeClick("DRUM GEN") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",54);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",55);
    if (!routeClick("PERCUSSION") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",62);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::percussion))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",63);
    if (!routeClick("MIDI / PIANO ROLL") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",64);
    routed->processBlock(audio,midi);
    if (!matches(bgp::midiRoles)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",65);
    if (!routeClick("EFFECTS") || !routeClick("Enable Synth Effects") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",66);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::synth))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",67);
    if (!routeClick("Audition Drums")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",68);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",69);
    juce::Slider* drumDrive=nullptr;
    juce::Slider* drumTone=nullptr;
    for (auto* component:routedEditor->getChildren()) {
        if (component->getName()=="Drum drive") drumDrive=dynamic_cast<juce::Slider*>(component);
        if (component->getName()=="Drum tone") drumTone=dynamic_cast<juce::Slider*>(component);
    }
    if (!drumDrive || !drumTone) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",70);
    drumDrive->setValue(78,juce::sendNotificationSync);
    drumTone->setValue(42,juce::sendNotificationSync);
    if (!routeClick("Stop") || !routeClick("Audition Drums")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",71);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",72);
    if (!routeClick("Enable Drum Effects") || !routeClick("Stop") || !routeClick("Audition Drums")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",73);
    routed->processBlock(audio,midi);
    if (matches(bgp::roleBit(bgp::drums)) || audio.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",74);
    bgp::ChannelEffects modeledDrums;
    modeledDrums.configure(true,78,42,48000);
    for (int i=0;i<256;++i) {
        const auto dry=bgp::voice(bgp::drums,36,i/48000.0,0,80.0/127,0,-1);
        const auto wet=modeledDrums.process({dry*mix[bgp::drums][0],dry*mix[bgp::drums][1]});
        if (std::abs(audio.getSample(0,i)-wet[0])>0.00002) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",75);
    }
    if (!routeClick("PERCUSSION") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",76);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::percussion))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",77);
    if (!routeClick("EFFECTS") || !routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",78);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::synth))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",79);
    if (!routeClick("Enable Drum Effects") || !routeClick("Audition Drums")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",80);
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",81);
    std::cout << "Drum effect opt-in, Drive and Tone, and isolated output verified\n";
    if (!routeClick("SYNTH") || !routeClick("Preview Preset")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",56);
    juce::AudioBuffer<float> originalPreview(2,256), regeneratedPreview(2,256);
    juce::MidiBuffer previewMidi;
    routed->processBlock(originalPreview,previewMidi);
    if (!routeClick("Regenerate Sound")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",56);
    routed->processBlock(regeneratedPreview,previewMidi);
    if (originalPreview.getMagnitude(0,256)<0.0001f || regeneratedPreview.getMagnitude(0,256)<0.0001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",57);
    double previewDifference=0;
    for (int sample=0;sample<256;++sample)
        previewDifference+=std::abs(originalPreview.getSample(0,sample)-regeneratedPreview.getSample(0,sample));
    if (previewDifference<0.01) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",57);
    routed->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || xml->getIntAttribute("synthSound")!=0 || xml->getIntAttribute("synthVariation")!=1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",57);
    if (!routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",101);
    routed->processBlock(audio,midi);
    if (matches(bgp::roleBit(bgp::synth)) || audio.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",102);
    for (auto* note:xml->getChildIterator())
        if (note->getIntAttribute("step")!=0 || note->getIntAttribute("pitch")!=pitches[note->getIntAttribute("role")])
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",58);
    if (!routeClick("MIDI / PIANO ROLL") || !routeClick("REGEN MIDI")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",59);
    routed->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || xml->getIntAttribute("key")!=3 || xml->getIntAttribute("scale")!=1
        || xml->getIntAttribute("synthSound")!=0 || xml->getIntAttribute("synthVariation")!=1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",60);
    for (auto* note:xml->getChildIterator()) {
        const auto role=note->getIntAttribute("role");
        const auto step=(bgp::midiRoles & bgp::roleBit(role)) ? 16 : 0;
        if (note->getIntAttribute("step")!=step || note->getIntAttribute("pitch")!=pitches[role]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",61);
    }
    std::cout << "Independent MIDI, drums, percussion and synth playback, Play All, synth-only effects, and separate regeneration passed\n";
    auto arrangement=[&] {
        routed->getStateInformation(state);
        return juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    };
    auto section=[](const juce::XmlElement& pattern,unsigned mask) {
        juce::StringArray notes;
        for (auto* note : pattern.getChildIterator()) {
            const int role=note->getIntAttribute("role",-1);
            if (role>=0 && (mask & bgp::roleBit(role))) notes.add(note->toString());
        }
        notes.sort(false);
        return notes;
    };
    auto timing=[](const juce::XmlElement& pattern,unsigned mask) {
        juce::StringArray notes;
        for (auto* note : pattern.getChildIterator()) {
            const int role=note->getIntAttribute("role",-1);
            if (role>=0 && (mask & bgp::roleBit(role)))
                notes.add(juce::String(role)+":"+juce::String(note->getIntAttribute("step"))+":"
                    +juce::String(note->getIntAttribute("length"))+":"+juce::String(note->getIntAttribute("tickOffset"))
                    +":"+juce::String(note->getIntAttribute("gateTicks")));
        }
        notes.sort(false);
        return notes;
    };
    if (!routeClick("LIGHT BEAT") || routeClick("REGEN MIDI") || !routeClick("GENERATE FULL BEAT"))
        return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",81);
    auto full=arrangement();
    for (int role=0;role<bgp::tracks;++role)
        if (section(*full,bgp::roleBit(role)).isEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",82);
    if (!routeClick("REGEN FULL BEAT") || section(*full,bgp::allRoles)==section(*arrangement(),bgp::allRoles))
        return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",83);
    const char* editButtons[]={"Edit MIDI","Edit Drums","Edit Percussion","Edit Synth"};
    const char* sectionActions[]={"REGEN MIDI","REGEN DRUMS","REGEN PERCUSSION","GENERATE SYNTH"};
    for (int i=0;i<4;++i) {
        if (!routeClick("LIGHT BEAT")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",84);
        auto before=arrangement();
        if (!routeClick(editButtons[i]) || routeClick("REGEN FULL BEAT") || !routeClick(sectionActions[i]))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",85);
        auto after=arrangement();
        const unsigned others=bgp::allRoles & ~masks[i];
        if (section(*before,others)!=section(*after,others)
            || section(*after,masks[i]).isEmpty()
            || before->getIntAttribute("bars")!=after->getIntAttribute("bars")
            || before->getIntAttribute("tempo")!=after->getIntAttribute("tempo"))
        {
            std::cerr << "Light Beat section " << editButtons[i] << " replaced "
                      << section(*before,masks[i]).size() << " notes with "
                      << section(*after,masks[i]).size() << " notes. Remaining notes "
                      << section(*before,others).size() << " -> " << section(*after,others).size()
                      << ", tempo " << before->getIntAttribute("tempo") << " -> "
                      << after->getIntAttribute("tempo") << ", bars " << before->getIntAttribute("bars")
                      << " -> " << after->getIntAttribute("bars") << '\n';
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",86);
        }
    }
    std::cout << "Light Beat whole regeneration and isolated section redesign passed\n";
    const auto screenshotFolder=juce::SystemStats::getEnvironmentVariable("BGP_GENERATION_PREVIEWS",{});
    auto shot=[&](const char* filename) {
        if (screenshotFolder.isEmpty()) return true;
        auto file=juce::File(screenshotFolder).getChildFile(filename);
        file.deleteFile();
        auto stream=file.createOutputStream();
        return stream && juce::PNGImageFormat().writeImageToStream(
            routedEditor->createComponentSnapshot(routedEditor->getLocalBounds()),*stream);
    };
    if (!routeClick("DRUM GEN")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",109);
    const auto drumMask=bgp::roleBit(bgp::drums);
    const auto baselineDrums=arrangement();
    auto previous=section(*baselineDrums,drumMask);
    for (int i=0;i<5;++i) {
        if (!routeClick("GENERATE DRUMS")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",110);
        const auto updated=arrangement();
        const auto pattern=section(*updated,drumMask);
        if (pattern.isEmpty() || pattern==previous
            || section(*updated,bgp::allRoles & ~drumMask)!=section(*baselineDrums,bgp::allRoles & ~drumMask))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",111);
        previous=pattern;
    }
    juce::ComboBox* drumSound=nullptr;
    juce::Component* drumGrid=nullptr;
    for (auto* member:routedEditor->getChildren()) {
        if (member->getName()=="Drum Sound") drumSound=dynamic_cast<juce::ComboBox*>(member);
        if (member->getName()=="Drum Sequencer") drumGrid=member;
    }
    if (!drumSound || !drumGrid || !drumGrid->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",112);
    drumSound->setSelectedId(2,juce::sendNotificationSync);
    const auto soundChange=arrangement();
    if (soundChange->getIntAttribute("drumSound")!=1 || section(*soundChange,drumMask)!=previous) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",113);
    const auto time=juce::Time::getCurrentTime();
    const juce::Point<float> cell{float(drumGrid->getWidth()-65),float(drumGrid->getHeight()-6)};
    drumGrid->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),
        cell,juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,drumGrid,drumGrid,time,cell,time,1,false));
    if (section(*arrangement(),drumMask)==previous || !routeClick("Undo")
        || section(*arrangement(),drumMask)!=previous || !shot("drum-sequencer.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",114);
    if (!routeClick("DRUM MACHINE")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",115);
    juce::ComboBox* hatVoice=nullptr;
    juce::ComboBox* hatRhythm=nullptr;
    for (auto* control:routedEditor->getChildren()) {
        if (control->getName()=="Hi-hat Type") hatVoice=dynamic_cast<juce::ComboBox*>(control);
        if (control->getName()=="Hi-hat Rhythm") hatRhythm=dynamic_cast<juce::ComboBox*>(control);
    }
    if (!hatVoice || hatVoice->getNumItems()!=7 || !hatRhythm || !routeClick("Hi Hat Maker")
        || !hatVoice->isVisible() || !hatRhythm->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",116);
    bool hatMidiDrag=false,hatWavDrag=false;
    for (auto* control:routedEditor->getChildren()) {
        auto* button=dynamic_cast<juce::TextButton*>(control);
        if (!button || !button->isVisible()) continue;
        const auto label=button->getButtonText();
        if (button->getTooltip().startsWith("Play pad ") || label=="Generate Drum Kit"
            || label=="DRAG AUDIO" || label=="EXPORT WAV" || label=="Generate Hi-Hats") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",141);
        hatMidiDrag|=label=="DRAG MIDI";
        hatWavDrag|=label=="DRAG WAV";
    }
    if (!hatMidiDrag || !hatWavDrag) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",142);
    hatVoice->setSelectedId(3,juce::dontSendNotification);
    hatRhythm->setSelectedId(4,juce::dontSendNotification);
    const auto beforeHat=arrangement();
    if (!routeClick("GENERATE HI HATS") || !shot("drum-machine-hats.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",117);
    const auto afterHat=arrangement();
    int pedalHats=0;
    auto rest=[&](const juce::XmlElement& file) {
        juce::StringArray unaffected;
        for (auto* child:file.getChildIterator()) {
            if (child->getIntAttribute("role")==bgp::drums && child->getIntAttribute("pitch")==44)
                continue;
            unaffected.add(child->toString());
        }
        unaffected.sort(false);
        return unaffected;
    };
    for (auto* child:afterHat->getChildIterator())
        if (child->getIntAttribute("role")==bgp::drums && child->getIntAttribute("pitch")==44)
            ++pedalHats;
    if (pedalHats<4 || rest(*beforeHat)!=rest(*afterHat)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",118);
    if (!routeClick("DRUM GEN") || !routedEditor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) || !routeClick("Triplet Hats") || !routeClick("GENERATE DRUMS")
        || !shot("drum-gen-triplets.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",119);
    const auto tripletPattern=arrangement();
    int hats=0,kicks=0,snares=0;
    for (auto* n:tripletPattern->getChildIterator()) {
        if (n->getIntAttribute("role")!=bgp::drums) continue;
        const auto pitch=n->getIntAttribute("pitch");
        const auto tick=n->getIntAttribute("step")*bgp::ticksPerStep+n->getIntAttribute("tickOffset");
        if (pitch==42 && tick!=hats++*bgp::ticksPerTriplet) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",120);
        if (pitch==36) ++kicks;
        if (pitch==38) ++snares;
    }
    if (hats!=tripletPattern->getIntAttribute("bars")*12 || kicks==0 || snares==0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",121);
    auto clickLane=[&](const char* name) {
        for (auto* layer:routedEditor->getChildren())
            if (layer->isVisible())
                for (auto* child:layer->getChildren())
                    if (auto* button=dynamic_cast<juce::TextButton*>(child);button && button->getName()==name) {
                        button->onClick();
                        return true;
                    }
        return false;
    };
    if (!clickLane("Generate Snare")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",133);
    const auto revisedLane=arrangement();
    auto withoutSnare=[](const juce::XmlElement& state) {
        juce::StringArray other;
        for (auto* n:state.getChildIterator())
            if (n->getIntAttribute("role")!=bgp::drums || n->getIntAttribute("pitch")!=38)
                other.add(n->toString());
        other.sort(false);
        return other;
    };
    if (withoutSnare(*tripletPattern)!=withoutSnare(*revisedLane)
        || section(*tripletPattern,bgp::roleBit(bgp::drums))==section(*revisedLane,bgp::roleBit(bgp::drums))
        || !routeClick("Undo")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",134);
    if (!routeClick("DRUM MACHINE")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",122);
    const char* padLabels[]{"1  Kick","4  Closed Hat","13  Cowbell","16  808"};
    std::array<juce::Rectangle<int>,4> corners;
    int padCount=0;
    for (auto* child:routedEditor->getChildren()) {
        auto* pad=dynamic_cast<juce::TextButton*>(child);
        if (!pad || !pad->isVisible() || !pad->getTooltip().startsWith("Play pad ")) continue;
        ++padCount;
        if (pad->getWidth()!=pad->getHeight()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",135);
        for (size_t i=0;i<corners.size();++i)
            if (pad->getButtonText()==padLabels[i]) corners[i]=pad->getBounds();
    }
    if (padCount!=16 || corners[0].isEmpty() || corners[3].isEmpty()
        || corners[0].getY()!=corners[1].getY() || corners[2].getY()!=corners[3].getY()
        || corners[0].getX()!=corners[2].getX() || corners[1].getX()!=corners[3].getX()
        || corners[0].getY()<=corners[2].getY() || corners[0].getX()>=corners[1].getX()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",136);
    if (hatVoice->isVisible() || hatRhythm->isVisible() || !routeClick("Hi Hat Maker")
        || !hatVoice->isVisible() || !hatRhythm->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",123);
    hatVoice->setSelectedId(3,juce::sendNotificationSync);
    hatRhythm->setSelectedId(6,juce::sendNotificationSync);
    if (!routeClick("GENERATE HI HATS") || !shot("drum-machine-triplets.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",123);
    const auto tripletHat=arrangement();
    if (rest(*tripletPattern)!=rest(*tripletHat)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",124);
    if (!routeClick("DRUM GEN") || !routedEditor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) || !routeClick("Triplet Hats")
        || hatVoice->isVisible() || hatRhythm->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",125);
    juce::ComboBox* laneBank=nullptr;
    for (auto* member:routedEditor->getChildren())
        if (member->getName()=="Drum Lane Bank") laneBank=dynamic_cast<juce::ComboBox*>(member);
    if (!laneBank || !routeClick("16  808") || laneBank->getSelectedId()!=2
        || !clickLane("Generate 808") || !routeClick("1  Kick") || laneBank->getSelectedId()!=1
        || !clickLane("Generate Closed Hat") || !shot("drum-timeline-rolls.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",140);
    const char* generators[]{"CHORDS","MELODY","HYBRID"};
    const char* firstShots[]{"chords-first.png","melody-first.png","hybrid-first.png"};
    const char* secondShots[]{"chords-variation.png","melody-variation.png","hybrid-variation.png"};
    const unsigned generatorMasks[]{bgp::roleBit(bgp::chords),bgp::roleBit(bgp::melody),7};
    for (int i=0;i<3;++i) {
        if (!routeClick(generators[i]) || !routeClick("GENERATE MIDI") || !shot(firstShots[i])) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",87);
        auto first=arrangement();
        if (!routeClick("VARIATION") || !shot(secondShots[i])) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",88);
        auto second=arrangement();
        if (section(*first,generatorMasks[i])==section(*second,generatorMasks[i])
            || section(*first,bgp::allRoles & ~generatorMasks[i])!=section(*second,bgp::allRoles & ~generatorMasks[i])
            || timing(*first,generatorMasks[i])!=timing(*second,generatorMasks[i])
            || first->getIntAttribute("key")!=second->getIntAttribute("key")
            || first->getIntAttribute("scale")!=second->getIntAttribute("scale")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",89);
    }
    if (!routeClick("FLEX") || !routeClick("Drums")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",90);
    const unsigned flexMask=bgp::midiRoles | bgp::roleBit(bgp::drums);
    auto beforeFlex=arrangement();
    if (!routeClick("GENERATE FLEX") || !shot("flex.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",91);
    auto afterFlex=arrangement();
    if (afterFlex->getIntAttribute("flexMask")!=int(flexMask)
        || afterFlex->getIntAttribute("mask")!=int(flexMask)
        || section(*beforeFlex,bgp::allRoles & ~flexMask)!=section(*afterFlex,bgp::allRoles & ~flexMask)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",92);
    if (!routeClick("TYPE BEAT")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",93);
    for (auto* member : routedEditor->getChildren()) {
        if (member->getName()=="Primary style")
            dynamic_cast<juce::ComboBox&>(*member).setSelectedId(4,juce::sendNotificationSync);
        if (member->getName()=="Style blend")
            dynamic_cast<juce::Slider&>(*member).setValue(25,juce::sendNotificationSync);
    }
    if (!routeClick("GENERATE TYPE BEAT") || !shot("type.png")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",94);
    auto type=arrangement();
    if (type->getIntAttribute("primaryStyle")!=3 || type->getIntAttribute("styleBlend")!=25
        || type->getIntAttribute("mask")!=int(bgp::allRoles)
        || section(*type,bgp::allRoles)==section(*afterFlex,bgp::allRoles)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",95);
    if (!routeClick("SCALE & THEORY") || !shot("theory.png") || !routeClick("C")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",96);
    routed->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f
        || section(*type,bgp::allRoles)!=section(*arrangement(),bgp::allRoles)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",97);
    std::cout << "Chord, melody and hybrid variations, Flex isolation, Type Beat blending and Theory audition passed\n";
    if (!routeClick("HOME") || !routeClick("Play") || !routeClick("FX GENERATOR")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",103);
    routed->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",104);
    bool returned=false;
    for (auto* layer:routedEditor->getChildren())
        if (layer->isVisible())
            for (auto* child:layer->getChildren())
                if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Back to Studio") {
                    button->onClick();
                    returned=!layer->isVisible();
                }
    if (!returned) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",105);
    bgp::Settings midiSettings;
    midiSettings.tempo=120;
    const bgp::Pattern hits{{1,1,44,110,bgp::drums,40},{2,1,44,110,bgp::drums,80,58},{3,1,44,110,bgp::drums,40,58}};
    const auto midiFile=directory.getChildFile("triplet-timing.mid");
    if (!bgp::exportMidi(std::filesystem::u8path(midiFile.getFullPathName().toStdString()),midiSettings,hits)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",126);
    juce::MidiFile contents;
    juce::FileInputStream midiInput(midiFile);
    if (!contents.readFrom(midiInput) || contents.getTimeFormat()!=480) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",127);
    const auto* track=contents.getTrack(1+bgp::drums);
    if (!track || track->getEventTime(0)!=160 || track->getEventTime(1)!=280
        || track->getEventTime(2)!=320 || track->getEventTime(3)!=378
        || track->getEventTime(4)!=400 || track->getEventTime(5)!=458) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",128);
    if (!routeClick("DRUM GEN")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",129);
    auto isolated=arrangement();
    isolated->deleteAllChildElements();
    isolated->setAttribute("tempo",120);
    isolated->setAttribute("hostSync",false);
    isolated->setAttribute("drumSound",0);
    isolated->setAttribute("kitFolder","");
    isolated->setAttribute("muted",0);
    isolated->setAttribute("solo",0);
    auto* timed=isolated->createNewChildElement("Note");
    timed->setAttribute("step",1);
    timed->setAttribute("length",1);
    timed->setAttribute("role",bgp::drums);
    timed->setAttribute("pitch",44);
    timed->setAttribute("velocity",110);
    timed->setAttribute("tickOffset",40);
    juce::AudioProcessor::copyXmlToBinary(*isolated,restored);
    routed->setStateInformation(restored.getData(),int(restored.getSize()));
    if (!routeClick("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",130);
    for (int block=0;block<31;++block) {
        routed->processBlock(audio,midi);
        if (audio.getMagnitude(0,256)!=0.0f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",131);
    }
    routed->processBlock(audio,midi);
    if (audio.getMagnitude(0,64)!=0.0f || audio.getMagnitude(64,192)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",132);
    std::cout << "Triplet hats verified in full drum generation, editing, MIDI export and sample timing\n";
    struct PlayHead final : juce::AudioPlayHead {
        PositionInfo position;
        juce::Optional<PositionInfo> getPosition() const override { return position; }
    } head;
    auto hosted = std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    hosted->prepareToPlay(48000,256);
    hosted->setPlayHead(&head);
    hosted->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    xml->deleteAllChildElements();
    xml->setAttribute("hostSync",true);
    auto* note = xml->createNewChildElement("Note");
    note->setAttribute("step",16);
    note->setAttribute("length",1);
    note->setAttribute("pitch",69);
    note->setAttribute("velocity",110);
    note->setAttribute("role",bgp::melody);
    juce::AudioProcessor::copyXmlToBinary(*xml,restored);
    hosted->setStateInformation(restored.getData(),int(restored.getSize()));
    head.position.setBpm(120);
    head.position.setIsPlaying(true);
    head.position.setPpqPosition(4.0 - 128.0 / 24000.0);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,128) != 0 || audio.getMagnitude(128,128) < 0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",27);
    head.position.setPpqPosition(0.0);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,256) != 0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",28);
    head.position.setBpm(60);
    head.position.setPpqPosition(20.0 - 64.0 / 48000.0);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,64) != 0 || audio.getMagnitude(64,192) < 0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",29);
    head.position.setIsPlaying(false);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,256) != 0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",30);
    head.position.setIsPlaying(true);
    head.position.setPpqPosition(4.0);
    hosted->processBlock(audio,midi);
    const auto baseline = audio.getMagnitude(0,256);
    auto* master = dynamic_cast<juce::AudioParameterFloat*>(hosted->getParameters()[0]);
    if (!master || baseline < 0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",31);
    master->setValueNotifyingHost(master->convertTo0to1(-12.0f));
    for (int i = 0; i < 6; ++i) hosted->processBlock(audio,midi);
    if (std::abs(audio.getMagnitude(0,256) / baseline - 0.25119f) > 0.005f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",32);
    hosted->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || std::abs(xml->getDoubleAttribute("masterVolumeDb") + 12.0) > 0.01) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",33);
    std::cout << "Master volume automation, smoothing, and saved value verified\n";
    auto custom = std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    custom->prepareToPlay(48000,256);
    custom->getStateInformation(state);
    auto patch = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",159);
    patch->setAttribute("customSynthEnabled",true);
    patch->setAttribute("customSynth"+juce::String(bgp::SynthPatch::lfoDepth),0);
    patch->setAttribute("customSynth"+juce::String(bgp::SynthPatch::attack),1);
    juce::AudioProcessor::copyXmlToBinary(*patch,restored);
    custom->setStateInformation(restored.getData(),int(restored.getSize()));
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1,69,juce::uint8(127)),0);
    custom->processBlock(audio,midi);
    const auto customLevel = audio.getMagnitude(0,256);
    if (customLevel < 0.01f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",160);
    custom->getStateInformation(state);
    patch = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || !patch->getBoolAttribute("customSynthEnabled") ||
        patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::attack))!=1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",161);
    bgp::SynthPatch sharedPatch;
    sharedPatch.enabled = true;
    sharedPatch.values[bgp::SynthPatch::lfoDepth] = 0;
    const auto generated = bgp::voice(bgp::melody,69,0.115,0,1,0,0,0,&sharedPatch,48000);
    if (std::abs(generated-bgp::voice(bgp::synth,69,0.115,0,1,0,0,0,&sharedPatch,48000))>0.000001 ||
        std::abs(generated-bgp::voice(bgp::melody,69,0.115,0,1))<0.0001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",162);
    sharedPatch.values[bgp::SynthPatch::lfoDepth] = 100;
    if (std::abs(generated-bgp::voice(bgp::melody,69,0.115,0,1,0,0,0,&sharedPatch,48000))<0.0001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",163);
    const auto renderPatch = [](const bgp::SynthPatch& settings) {
        return settings.render(440,0.115,0,1,48000);
    };
    sharedPatch.values[bgp::SynthPatch::lfoDepth] = 0;
    const auto originalSound = renderPatch(sharedPatch);
    for (const auto control : {bgp::SynthPatch::levelC,bgp::SynthPatch::lfoDepth2,bgp::SynthPatch::lfoDepth3}) {
        auto changed = sharedPatch;
        changed.values[control] = 100;
        if (std::abs(renderPatch(changed)-originalSound)<0.0001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",164);
    }
    if (patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::levelC),-1)!=0 ||
        patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::lfoDepth2),-1)!=0 ||
        patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::lfoDepth3),-1)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",165);
    std::cout << "Custom synth playback, patch restoration, third oscillator and all three LFOs verified\n";

    const auto browserByName = [&](const juce::String& name) -> juce::ListBox* {
        for (auto* child : editor->getChildren())
            if (child->getName()==name) return dynamic_cast<juce::ListBox*>(child);
        return nullptr;
    };
    const auto tabBounds=[&](const juce::String& label) {
        for (auto* child : editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()==label)
                return button->getBounds();
        return juce::Rectangle<int>{};
    };
    const auto midiTab=tabBounds("MIDI / PIANO ROLL"), typeBeatTab=tabBounds("TYPE BEAT");
    const auto synthTab=tabBounds("SYNTH"), pedalsTab=tabBounds("FX GENERATOR"), chopsTab=tabBounds("SAMPLE CHOPS");
    if (midiTab.isEmpty() || typeBeatTab.isEmpty() || synthTab.isEmpty() || pedalsTab.isEmpty() || chopsTab.isEmpty()
        || midiTab.getY()!=typeBeatTab.getY() || synthTab.getY()!=pedalsTab.getY() || pedalsTab.getY()!=chopsTab.getY()
        || synthTab.getY()-midiTab.getBottom()>4 || synthTab.getX()>=pedalsTab.getX()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",193);
    if (!click("SYNTH")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",166);
    bool saveSynthPresetVisible=false;
    for (auto* child : editor->getChildren()) {
        auto* button=dynamic_cast<juce::TextButton*>(child);
        if (!button || !button->isVisible()) continue;
        const auto label=button->getButtonText();
        if (label=="Generate from sample" || label=="DRAG MIDI" || label=="DRAG AUDIO"
            || label=="EXPORT MIDI" || label=="EXPORT WAV") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
        if (label=="Save New Unique Preset" && button->getY()>editor->getHeight()*.88)
            saveSynthPresetVisible=true;
    }
    if (!saveSynthPresetVisible) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
    if (const auto path=juce::SystemStats::getEnvironmentVariable("BGP_SYNTH_PREVIEW",{}); path.isNotEmpty()) {
        juce::File file(path);
        file.deleteFile();
        auto stream=file.createOutputStream();
        const auto synth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"HITMAKER Synthesizer"));
        const auto synthEditor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*synth));
        if (!stream || !synthEditor || !juce::PNGImageFormat().writeImageToStream(
            synthEditor->createComponentSnapshot(synthEditor->getLocalBounds()),*stream)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
    }
    auto* presets = browserByName("Synth preset browser");
    const auto factoryBank=juce::SystemStats::getEnvironmentVariable("BGP_VERIFY_SYNTH_BANK",{});
    const int expectedFactoryPresets=factoryBank=="1" ? 1100 : factoryBank.getIntValue();
    const bool verifyFactoryBank=expectedFactoryPresets>0;
    if (!presets || presets->getListBoxModel()->getNumRows()!=int(bgp::synthPresetNames.size()+bgp::contemporarySynthBank.size()+bgp::balancedSynthBank.size())+expectedFactoryPresets) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",167);
    presets->selectRow(7);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("synthSound")!=7) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",168);
    juce::ComboBox* bankFilter=nullptr;
    for (auto* child : editor->getChildren())
        if (auto* combo=dynamic_cast<juce::ComboBox*>(child); combo && combo->getName()=="Synth preset category")
            bankFilter=combo;
    if (!bankFilter || !bankFilter->isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",248);
    const auto bank=bgp::synthPresetCategory(7);
    bankFilter->setSelectedId(bank+2,juce::sendNotificationSync);
    int bankSize=0;
    for (int i=0;i<int(bgp::synthPresetNames.size());++i)
        if (bgp::synthPresetCategory(i)==bank) ++bankSize;
    if (presets->getListBoxModel()->getNumRows()!=bankSize || !click("Preview Preset")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",249);
    juce::AudioBuffer<float> presetPreviewAudio(2,256);
    juce::MidiBuffer presetPreviewMidi;
    plugin->processBlock(presetPreviewAudio,presetPreviewMidi);
    if (presetPreviewAudio.getMagnitude(0,256)<=0.00001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",250);
    if (verifyFactoryBank) {
        bankFilter->setSelectedId(int(bgp::synthCategoryNames.size())+2,juce::sendNotificationSync);
        if (presets->getListBoxModel()->getNumRows()!=100) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",251);
        presets->selectRow(0);
        plugin->getStateInformation(state);
        const auto installedPatch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!installedPatch || !installedPatch->getBoolAttribute("customSynthEnabled") ||
            !click("Preview Preset")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",252);
        plugin->processBlock(presetPreviewAudio,presetPreviewMidi);
        if (presetPreviewAudio.getMagnitude(0,256)<=0.00001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",253);
    }
    int contemporaryId=0;
    for (juce::PopupMenu::MenuItemIterator item(*bankFilter->getRootMenu(),true); item.next();)
        if (item.getItem().text==bgp::contemporarySynthBankName) contemporaryId=item.getItem().itemID;
    if (!contemporaryId) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
    bankFilter->setSelectedId(contemporaryId,juce::sendNotificationSync);
    if (presets->getListBoxModel()->getNumRows()!=int(bgp::contemporarySynthBank.size())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
    bankFilter->setSelectedId(1,juce::sendNotificationSync);
    for (size_t i=0;i<bgp::contemporarySynthBank.size();++i) {
        presets->selectRow(int(bgp::synthPresetNames.size())+expectedFactoryPresets+int(i));
        plugin->getStateInformation(state);
        const auto saved=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!saved || !saved->getBoolAttribute("customSynthEnabled")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        for (int c=0;c<bgp::SynthPatch::size;++c)
            if (saved->getIntAttribute("customSynth"+juce::String(c),-999)!=bgp::contemporarySynthBank[i].values[size_t(c)]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        plugin->setStateInformation(state.getData(),int(state.getSize()));
        juce::MemoryBlock restored;
        plugin->getStateInformation(restored);
        const auto reloaded=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
        if (!reloaded || !reloaded->getBoolAttribute("customSynthEnabled")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        for (int c=0;c<bgp::SynthPatch::size;++c)
            if (reloaded->getIntAttribute("customSynth"+juce::String(c),-999)!=bgp::contemporarySynthBank[i].values[size_t(c)]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
    }
    const auto restoredSynth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"HITMAKER Synthesizer"));
    for (const auto* category:bgp::balancedSynthCategories) {
        int categoryId=0;
        for (juce::PopupMenu::MenuItemIterator item(*bankFilter->getRootMenu(),true); item.next();)
            if (item.getItem().text==category) categoryId=item.getItem().itemID;
        if (!categoryId) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        bankFilter->setSelectedId(categoryId,juce::sendNotificationSync);
        if (presets->getListBoxModel()->getNumRows()!=4) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        int row=0;
        for (const auto& preset:bgp::balancedSynthBank) {
            if (juce::String(preset.bank)!=category) continue;
            presets->selectRow(row++);
            plugin->getStateInformation(state);
            const auto saved=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
            if (!saved || !saved->getBoolAttribute("customSynthEnabled")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
            for (int c=0;c<bgp::SynthPatch::size;++c)
                if (saved->getIntAttribute("customSynth"+juce::String(c),-999)!=preset.values[size_t(c)]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
            restoredSynth->setStateInformation(state.getData(),int(state.getSize()));
            juce::MemoryBlock restored;
            restoredSynth->getStateInformation(restored);
            const auto reloaded=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
            if (!reloaded || !reloaded->getBoolAttribute("customSynthEnabled")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
            for (int c=0;c<bgp::SynthPatch::size;++c)
                if (reloaded->getIntAttribute("customSynth"+juce::String(c),-999)!=preset.values[size_t(c)]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
        }
    }
    bankFilter->setSelectedId(1,juce::sendNotificationSync);
    if (!click("HOME") || !browserByName("Genre browser") ||
        browserByName("Genre browser")->getModel()->getNumRows()!=int(bgp::genreNames.size())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",169);
    bgp::GranularTexture texture;
    texture.source.rate=24000;
    texture.source.mono.resize(24000);
    for (size_t i=0;i<texture.source.mono.size();++i)
        texture.source.mono[i]=float(std::sin(i*0.12));
    texture.mode=1;
    const auto phase=texture.at(0.226);
    texture.mode=2;
    const auto frozen=texture.at(0.226);
    if (std::abs(phase[0]-phase[1])<0.0001 ||
        std::abs(phase[0]-frozen[0])<0.0001 ||
        texture.at(bgp::GranularTexture::duration)[0]!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",170);
    bgp::GranularStack stack;
    stack.layers[0]=texture;
    stack.layers[1]=texture;
    stack.layers[1].pitch=12;
    stack.muted[1]=true;
    const auto mixed=stack.at(0.226);
    if (std::abs(mixed[0]-frozen[0]/3)>0.000001 ||
        std::abs(stack.at(0.226,1)[0]-frozen[0])<0.0001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",175);
    if (!click("GRANULAR") || !click("GENERATE TEXTURE")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",171);
    midi.clear();
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",172);
    drag->filesDropped({aiff.getFullPathName()},500,600);
    if (!click("GENERATE TEXTURE")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",171);
    for (int i=0;i<20;++i) plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",172);
    if (!click("Stop")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",173);
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",174);
    bool hasGranularKeyboard=false;
    for (auto* workspace : editor->getChildren())
        if (workspace->isVisible())
            for (auto* child : workspace->getChildren())
                hasGranularKeyboard |= dynamic_cast<juce::MidiKeyboardComponent*>(child)!=nullptr;
    if (!hasGranularKeyboard ||
        std::abs(stack.at(0.226,-1,12)[0]-mixed[0])<0.0001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",176);
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(112)),32);
    midi.addEvent(juce::MidiMessage::noteOn(1,67,juce::uint8(112)),64);
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,32)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",177);
    midi.clear();
    for (int i=0;i<16;++i) plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",178);
    midi.addEvent(juce::MidiMessage::noteOff(1,60),0);
    midi.addEvent(juce::MidiMessage::noteOff(1,67),0);
    plugin->processBlock(audio,midi);
    midi.clear();
    for (int i=0;i<60;++i) plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",179);
    bgp::SynthRack rack;
    rack.prepare(48000);
    for (int effect=0;effect<bgp::SynthRackSettings::size;++effect) {
        bgp::SynthRackSettings fx;
        fx.wet[effect]=100;
        fx.amount[effect]=85;
        rack.reset();
        rack.configure(fx);
        double changed=0, output=0;
        for (int i=0;i<48000;++i) {
            const double dry=i<10000 ? 0.6*std::sin(i*0.219) : 0.0;
            const auto wet=rack.process({dry,dry});
            if (!std::isfinite(wet[0]) || !std::isfinite(wet[1])) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",180);
            changed+=std::abs(wet[0]-dry);
            output+=std::abs(wet[0]);
        }
        if (changed<1 || output<1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",181);
    }
    custom->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",182);
    patch->setAttribute("synthFxWet0",75);
    patch->setAttribute("synthFxOrder0",7);
    patch->setAttribute("synthFxOrder7",0);
    juce::AudioProcessor::copyXmlToBinary(*patch,restored);
    custom->setStateInformation(restored.getData(),int(restored.getSize()));
    custom->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("synthFxWet0")!=75 ||
        patch->getIntAttribute("synthFxOrder0")!=7 || patch->getIntAttribute("synthFxOrder7")!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",183);
    auto routedLayout=plugin->getBusesLayout();
    if (routedLayout.outputBuses.size()!=17) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",184);
    routedLayout.outputBuses.set(1,juce::AudioChannelSet::stereo());
    routedLayout.outputBuses.set(2,juce::AudioChannelSet::stereo());
    if (!plugin->setBusesLayout(routedLayout)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",185);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",186);
    patch->setAttribute("drumOut0",1);
    patch->setAttribute("chopOut0",2);
    juce::AudioProcessor::copyXmlToBinary(*patch,restored);
    plugin->setStateInformation(restored.getData(),int(restored.getSize()));
    juce::AudioBuffer<float> routedAudio(6,256);
    if (!click("DRUM MACHINE") || !click("1  Kick")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",187);
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)>0.00001f ||
        routedAudio.getMagnitude(2,0,256)<0.001f ||
        routedAudio.getMagnitude(4,0,256)>0.00001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",188);
    if (!click("SAMPLE CHOPS")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",189);
    drag->filesDropped({aiff.getFullPathName()},500,600);
    midi.addEvent(juce::MidiMessage::noteOn(1,36,juce::uint8(127)),0);
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)>0.00001f ||
        routedAudio.getMagnitude(2,0,256)>0.00001f ||
        routedAudio.getMagnitude(4,0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",190);
    routedLayout.outputBuses.set(2,juce::AudioChannelSet::disabled());
    if (!plugin->setBusesLayout(routedLayout)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",191);
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1,36,juce::uint8(127)),0);
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",192);
    midi.clear();
    {
        const auto hipHopFlute=bgp::interpretSoundPrompt("hip hop flute");
        const auto keysPrompt=bgp::interpretSoundPrompt("warm electric keys");
        if (hipHopFlute.first!=bgp::concertFlutePreset || hipHopFlute.second>=0 ||
            !keysPrompt.active()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",229);
        auto flute=directory.getChildFile("Recorded Instruments").getChildFile("Concert Flute");
        if (flute.createDirectory().failed() ||
            !kit.getChildFile("15 Test.wav").copyFileTo(flute.getChildFile("60.wav"))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",230);
        const auto renderFlute=[&](bool installBank) {
            std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"Prompt flute test"));
            synth->prepareToPlay(48000,256);
            juce::MemoryBlock saved;
            synth->getStateInformation(saved);
            auto patch=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));
            patch->setAttribute("promptFirst",hipHopFlute.first);
            patch->setAttribute("promptSecond",-1);
            patch->setAttribute("libraryRoot",installBank ? directory.getFullPathName() : juce::String());
            juce::AudioProcessor::copyXmlToBinary(*patch,saved);
            synth->setStateInformation(saved.getData(),int(saved.getSize()));
            juce::AudioBuffer<float> block(2,256);
            juce::MidiBuffer notes;
            notes.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(108)),0);
            synth->processBlock(block,notes);
            return std::vector<float>(block.getReadPointer(0),block.getReadPointer(0)+256);
        };
        const auto recordedFlute=renderFlute(true);
        const auto synthFlute=renderFlute(false);
        if (recordedFlute==synthFlute ||
            std::none_of(recordedFlute.begin(),recordedFlute.end(),[](float sample){ return sample>.001f; }))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",231);
    }
    const auto requested=bgp::interpretSoundPrompt("Trap flute sound with bells!");
    if (!requested.active() || requested.second<0 ||
        juce::String(bgp::synthPresetNames[requested.first])!="Breathy Flute" ||
        juce::String(bgp::synthPresetNames[requested.second])!="Glass Bell" ||
        bgp::interpretSoundPrompt("xyzzy").active()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",196);
    if (!click("SYNTH") || !click("Sound Prompt")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",197);
    for (auto* control : editor->getChildren())
        if (control->getName()=="Sound description")
            if (auto* description=dynamic_cast<juce::TextEditor*>(control))
                if (description->isVisible() && description->getWidth()<editor->getWidth()/2)
                    description->setText("Trap flute sound with bells",false);
    if (!click("GENERATE SOUND")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",198);
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)<0.0001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",199);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("promptFirst")!=requested.first ||
        patch->getIntAttribute("promptSecond")!=requested.second) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",203);
    const int promptVariation=patch->getIntAttribute("promptVariation");
    if (!click("GENERATE SOUND")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",222);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("promptVariation")==promptVariation ||
        patch->getIntAttribute("promptFirst")!=requested.first || patch->getIntAttribute("promptSecond")!=requested.second)
        return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",223);
    if (!click("MIXER")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",204);
    juce::Viewport* console=nullptr;
    for (auto* control : editor->getChildren())
        if (auto* viewport=dynamic_cast<juce::Viewport*>(control); viewport && viewport->isVisible()) console=viewport;
    if (!console || !console->getViewedComponent()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",205);
    const auto stripCount=[&] {
        int result=0;
        for (auto* strip : console->getViewedComponent()->getChildren()) if (strip->isVisible()) ++result;
        return result;
    };
    if (stripCount()!=16 || !click("Add Channel") || stripCount()!=17) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",206);
    bgp::MixerStrip* firstStrip=nullptr;
    for (auto* control : console->getViewedComponent()->getChildren())
        if (auto* strip=dynamic_cast<bgp::MixerStrip*>(control);
            strip && strip->name.getText()=="Chords") firstStrip=strip;
    if (!firstStrip || !firstStrip->route.isVisible()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",212);
    firstStrip->route.setToggleState(true,juce::dontSendNotification);
    firstStrip->route.onClick();
    firstStrip->pan.setValue(-100,juce::sendNotificationSync);
    firstStrip->inserts[0].itemDropped({juce::var("mixer-effect:1"),nullptr,{}});
    bool passive=false;
    for (auto* control : editor->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(control);
            button && button->getButtonText()=="MIX THAT HIT") passive=!button->isEnabled();
    if (!passive || firstStrip->inserts[0].getButtonText()!="Distortion") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",213);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("mixerPadChannels")!=10) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",207);
    if (patch->getIntAttribute("mixer0_insert0")!=1 || !patch->getBoolAttribute("mixer0_group")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",214);
    bgp::Settings arpSettings;
    const bgp::Pattern chord{{0,16,60,99,bgp::chords},{0,16,64,99,bgp::chords},{0,16,67,99,bgp::chords}};
    const auto arp=bgp::makeArpeggio(arpSettings,chord,bgp::ArpDirection::bounce,bgp::ticksPerTriplet);
    if (arp.size()!=12 || !std::all_of(arp.begin(),arp.end(),[&](auto note) { return bgp::valid(arpSettings,note); }) || arp[0].pitch!=60 ||
        arp[1].pitch!=64 || arp[2].pitch!=67 || arp[3].pitch!=64 ||
        arp[1].startTick()!=bgp::ticksPerTriplet) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",208);
    if (!click("MIDI / PIANO ROLL")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",209);
    for (auto* control : editor->getChildren())
        if (control->getName()=="Arp source")
            if (auto* source=dynamic_cast<juce::ComboBox*>(control)) source->setSelectedId(2,juce::dontSendNotification);
    if (!click("GENERATE ARP")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",209);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",210);
    bool hasArp=false;
    for (auto* note : patch->getChildIterator())
        if (note->getIntAttribute("role")==bgp::melody && note->getIntAttribute("gateTicks")>0) hasArp=true;
    if (!hasArp) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",211);
    const auto arpPhrase=[](const juce::XmlElement& document) {
        std::vector<std::tuple<int,int,int,int>> notes;
        for (const auto* n : document.getChildIterator())
            if (n->getIntAttribute("role")==bgp::melody && n->getIntAttribute("gateTicks")>0)
                notes.emplace_back(n->getIntAttribute("step"),n->getIntAttribute("pitch"),
                                   n->getIntAttribute("offsetTicks"),n->getIntAttribute("gateTicks"));
        return notes;
    };
    std::unique_ptr<juce::AudioProcessor> dedicatedArp(createHitmakerStudio(11,"HITMAKER Arp Generator"));
    std::unique_ptr<juce::AudioProcessorEditor> arpEditor(detailedEditor(*dedicatedArp));
    const auto clickArp=[&](const juce::String& label) {
        for (auto* control : arpEditor->getChildren())
            if (auto* button=dynamic_cast<juce::Button*>(control);
                button && button->getButtonText()==label && button->isVisible() && button->onClick) {
                button->onClick();
                return true;
            }
        return false;
    };
    juce::MemoryBlock arpState;
    const auto readArp=[&] {
        dedicatedArp->getStateInformation(arpState);
        return juce::AudioProcessor::getXmlFromBinary(arpState.getData(),int(arpState.getSize()));
    };
    if (!clickArp("GENERATE ARP")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",218);
    auto dedicatedState=readArp();
    if (!dedicatedState) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",218);
    const auto initialArp=arpPhrase(*dedicatedState);
    const int arpKey=dedicatedState->getIntAttribute("key");
    const int arpScale=dedicatedState->getIntAttribute("scale");
    if (initialArp.empty() || !clickArp("REGEN ARP")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",219);
    dedicatedState=readArp();
    if (!dedicatedState || dedicatedState->getIntAttribute("key")!=arpKey ||
        dedicatedState->getIntAttribute("scale")!=arpScale) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",220);
    if (const auto next=arpPhrase(*dedicatedState); next.empty() || next==initialArp) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",221);
    if (!dedicatedArp->producesMidi() || !clickArp("Play")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",222);
    dedicatedArp->prepareToPlay(48000,256);
    juce::AudioBuffer<float> arpAudio(2,256);
    bool arpNote=false;
    for (int block=0;block<400 && !arpNote;++block) {
        juce::MidiBuffer output;
        dedicatedArp->processBlock(arpAudio,output);
        if (arpAudio.getMagnitude(0,256)!=0.0f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",223);
        for (const auto event:output) arpNote|=event.getMessage().isNoteOn();
    }
    if (!arpNote) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
    plugin->setStateInformation(state.getData(),int(state.getSize()));
    auto testMixer=[&](bool routed,bool muted,bool distorted) {
        std::unique_ptr<juce::AudioProcessor> test(createPluginFilter());
        test->prepareToPlay(48000,256);
        juce::MemoryBlock mixerState;
        test->getStateInformation(mixerState);
        auto config=juce::AudioProcessor::getXmlFromBinary(mixerState.getData(),int(mixerState.getSize()));
        config->setAttribute("groupMute",muted);
        config->setAttribute("groupPan",-100);
        config->setAttribute("mixer1_group",routed);
        config->setAttribute("mixer1_insert0",distorted ? 1 : 0);
        juce::AudioProcessor::copyXmlToBinary(*config,mixerState);
        test->setStateInformation(mixerState.getData(),int(mixerState.getSize()));
        juce::AudioBuffer<float> rendered(2,256);
        juce::MidiBuffer input;
        input.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(105)),0);
        test->processBlock(rendered,input);
        return std::array<float,2>{rendered.getMagnitude(0,0,256),rendered.getMagnitude(1,0,256)};
    };
    const auto dry=testMixer(false,false,false);
    const auto groupedSignal=testMixer(true,false,false);
    const auto muted=testMixer(true,true,false);
    const auto wet=testMixer(true,false,true);
    if (dry[1]<0.001f || groupedSignal[0]<0.001f || groupedSignal[1]!=0 || muted[0]!=0 ||
        muted[1]!=0 || std::abs(wet[0]-groupedSignal[0])<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",215);
    {
        std::unique_ptr<juce::AudioProcessor> chords(createHitmakerStudio(1,"HITMAKER Chords"));
        std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"HITMAKER Synthesizer"));
        std::unique_ptr<juce::AudioProcessorEditor> chordEditor(detailedEditor(*chords));
        chords->prepareToPlay(48000,256);
        synth->prepareToPlay(48000,256);
        for (auto* control : chordEditor->getChildren())
            if (auto* button=dynamic_cast<juce::Button*>(control); button && button->getButtonText()=="Play")
                button->onClick();
        juce::AudioBuffer<float> signal(2,256);
        juce::MidiBuffer output;
        chords->processBlock(signal,output);
        if (!chords->producesMidi() || output.isEmpty() || signal.getMagnitude(0,0,256)!=0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",216);
        synth->processBlock(signal,output);
        if (signal.getMagnitude(0,0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",217);
        output.clear();
        for (auto* control : chordEditor->getChildren())
            if (auto* button=dynamic_cast<juce::Button*>(control); button && button->getButtonText()=="Stop")
                button->onClick();
        chords->processBlock(signal,output);
        if (output.isEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",218);
        bgp::Settings harmony;
        harmony.key=5;
        harmony.tempo=124;
        bgp::Pattern notes{{0,16,53,96,bgp::chords},{0,16,57,96,bgp::chords}};
        const auto group=juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getNonexistentChildFile("hitmaker-suite-test",".xml");
        if (!bgp::SuiteLink::send(group,harmony,notes)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",219);
        const auto context=bgp::SuiteLink::receive(group);
        group.deleteFile();
        if (!context || context->settings.key!=5 || context->settings.tempo!=124 || context->chords.size()!=2) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",220);
        bgp::Pattern bass{{0,4,36,96,bgp::bass}};
        bgp::fitBassToChords(bass,context->chords);
        if (bass.front().pitch!=41) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",221);
        if (context->version!=2) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",143);
        bgp::Settings locked;
        locked.keyLocked=true;
        locked.key=9;
        locked.tempo=90;
        if (context->applyContext(locked) || locked.key!=9 || locked.tempo!=124) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",144);
        bgp::Settings open;
        if (!context->applyContext(open) || open.key!=5 || open.scale!=harmony.scale) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",145);
        const auto legacy=juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getNonexistentChildFile("hitmaker-suite-legacy",".xml");
        legacy.replaceWithText("<HitmakerSuiteLink key=\"7\" scale=\"1\" tempo=\"100\" genre=\"2\" bars=\"8\">"
                               "<Chord step=\"0\" length=\"8\" pitch=\"55\" velocity=\"90\" offset=\"0\" gate=\"0\"/></HitmakerSuiteLink>");
        const auto old=bgp::SuiteLink::receive(legacy);
        legacy.deleteFile();
        if (!old || old->version!=1 || old->settings.key!=7 || old->chords.size()!=1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",146);
    }
    if (const auto folder=juce::SystemStats::getEnvironmentVariable("BGP_TINT_PREVIEWS",{}); folder.isNotEmpty()) {
        struct Preview { int workspace; const char* product; const char* file; const char* tab=nullptr; };
        const Preview previews[]{
            {2,"MIDI Generator","midi"}, {102,"Melody Generator","melody-mode-melody"},
            {102,"Melody Generator","melody-mode-hybrid","HYBRID"}, {102,"Melody Generator","melody-mode-flex","FLEX"},
            {102,"Melody Generator","melody-mode-type-beat","TYPE BEAT"},
            {1,"Chords","chords-current"}, {11,"Arp","arp"}, {6,"Bassline 808","bass"},
            {8,"Drum Machine","drums"}, {19,"Sampler","sampler"}, {17,"Synthesizer","synth-current"}
        };
        for (const auto& item : previews) {
            const auto name=juce::String("HITMAKER ")+item.product;
            const auto module=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(item.workspace,name.toRawUTF8()));
            const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*module));
            if (item.tab) {
                bool opened=false;
                for (auto* child : editor->getChildren())
                    if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()==item.tab) {
                        button->onClick();
                        opened=true;
                        break;
                    }
                if (!opened) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
            }
            const auto target=juce::File(folder).getChildFile(juce::String(item.file)+".png");
            target.deleteFile();
            auto stream=target.createOutputStream();
            if (!stream || !juce::PNGImageFormat().writeImageToStream(
                editor->createComponentSnapshot(editor->getLocalBounds()),*stream)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
        }
    }
    {
        const auto synth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"Generated sound test"));
        juce::MemoryBlock oldState;
        synth->getStateInformation(oldState);
        auto oldProject=juce::AudioProcessor::getXmlFromBinary(oldState.getData(),int(oldState.getSize()));
        if (!oldProject) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",192);
        oldProject->setAttribute("polyRandom",37);
        oldProject->setAttribute("chordScale",1);
        oldProject->setAttribute("synthFxWet0",42);
        for (int i=bgp::SynthPatch::lfoShape1;i<bgp::SynthPatch::size;++i)
            oldProject->removeAttribute("customSynth"+juce::String(i));
        juce::AudioProcessor::copyXmlToBinary(*oldProject,oldState);
        synth->setStateInformation(oldState.getData(),int(oldState.getSize()));
        synth->getStateInformation(oldState);
        const auto restoredOld=juce::AudioProcessor::getXmlFromBinary(oldState.getData(),int(oldState.getSize()));
        if (!restoredOld || restoredOld->getIntAttribute("polyRandom")!=37) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",192);
        for (int i=bgp::SynthPatch::lfoShape1;i<bgp::SynthPatch::size;++i)
            if (restoredOld->getIntAttribute("customSynth"+juce::String(i),-1)!=bgp::SynthPatch::defaults[i]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",192);
        const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*synth));
        juce::ComboBox* soundGenre=nullptr;
        juce::ComboBox* soundType=nullptr;
        juce::Button* generateSound=nullptr;
        juce::Button* undoSound=nullptr;
        juce::Button* redoSound=nullptr;
        for (auto* control:editor->getChildren()) {
            if (control->getName()=="Sound generation genre") soundGenre=dynamic_cast<juce::ComboBox*>(control);
            if (control->getName()=="Sound type") soundType=dynamic_cast<juce::ComboBox*>(control);
            if (auto* button=dynamic_cast<juce::Button*>(control);
                button && button->getButtonText()=="RE-GEN SOUND") generateSound=button;
            if (auto* button=dynamic_cast<juce::Button*>(control)) {
                if (button->getButtonText()=="Undo") undoSound=button;
                if (button->getButtonText()=="Redo") redoSound=button;
            }
        }
        if (!soundGenre || !soundType || !generateSound || !generateSound->isVisible() || !undoSound || !redoSound) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",192);
        soundGenre->setSelectedId(4,juce::dontSendNotification);
        soundType->setSelectedId(bgp::SynthPatch::bassSound+1,juce::dontSendNotification);
        generateSound->onClick();
        juce::MemoryBlock firstPatch;
        synth->getStateInformation(firstPatch);
        const auto first=juce::AudioProcessor::getXmlFromBinary(firstPatch.getData(),int(firstPatch.getSize()));
        if (!first || !first->getBoolAttribute("customSynthEnabled") ||
            first->getIntAttribute("polyRandom")!=37 || first->getIntAttribute("chordScale")!=1 ||
            first->getIntAttribute("synthFxWet0")!=42 ||
            first->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::attack))>40) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",193);
        soundType->setSelectedId(bgp::SynthPatch::padSound+1,juce::dontSendNotification);
        generateSound->onClick();
        juce::MemoryBlock secondPatch;
        synth->getStateInformation(secondPatch);
        const auto second=juce::AudioProcessor::getXmlFromBinary(secondPatch.getData(),int(secondPatch.getSize()));
        if (!second || second->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::attack))<200 ||
            first->getNumChildElements()!=second->getNumChildElements()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
        generateSound->onClick();
        juce::MemoryBlock nextPatch;
        synth->getStateInformation(nextPatch);
        const auto next=juce::AudioProcessor::getXmlFromBinary(nextPatch.getData(),int(nextPatch.getSize()));
        if (!next || std::abs(next->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::cutoff))-
                             second->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::cutoff)))<24) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
        const auto recalled=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"Patch recall test"));
        recalled->setStateInformation(nextPatch.getData(),int(nextPatch.getSize()));
        juce::MemoryBlock recalledState;
        recalled->getStateInformation(recalledState);
        const auto recalledXml=juce::AudioProcessor::getXmlFromBinary(recalledState.getData(),int(recalledState.getSize()));
        if (!recalledXml || !recalledXml->getBoolAttribute("customSynthEnabled")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
        for (int i=0;i<bgp::SynthPatch::size;++i)
            if (recalledXml->getIntAttribute("customSynth"+juce::String(i))!=
                next->getIntAttribute("customSynth"+juce::String(i))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",194);
        synth->prepareToPlay(48000,256);
        juce::AudioBuffer<float> preview(2,256);
        juce::MidiBuffer events;
        double peak=0;
        for (int block=0;block<32;++block) {
            synth->processBlock(preview,events);
            peak=std::max(peak,double(preview.getMagnitude(0,256)));
        }
        if (!std::isfinite(peak) || peak<.001) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
        undoSound->onClick();
        juce::MemoryBlock undoneState;
        synth->getStateInformation(undoneState);
        const auto undone=juce::AudioProcessor::getXmlFromBinary(undoneState.getData(),int(undoneState.getSize()));
        if (!undone) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
        for (int i=0;i<bgp::SynthPatch::size;++i)
            if (undone->getIntAttribute("customSynth"+juce::String(i))!=
                second->getIntAttribute("customSynth"+juce::String(i))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
        redoSound->onClick();
        synth->getStateInformation(undoneState);
        const auto redone=juce::AudioProcessor::getXmlFromBinary(undoneState.getData(),int(undoneState.getSize()));
        if (!redone) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
        for (int i=0;i<bgp::SynthPatch::size;++i)
            if (redone->getIntAttribute("customSynth"+juce::String(i))!=
                next->getIntAttribute("customSynth"+juce::String(i))) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",195);
    }
    {
        using namespace juce;
        const auto synth=std::unique_ptr<AudioProcessor>(createHitmakerStudio(17,"Granular factory preset test"));
        const auto editor=std::unique_ptr<AudioProcessorEditor>(detailedEditor(*synth));
        const auto findButton=[](Component& component,const String& name,auto&& find) -> TextButton* {
            for (auto* item : component.getChildren()) {
                if (!item->isVisible() || item->getBounds().isEmpty()) continue;
                if (auto* button=dynamic_cast<TextButton*>(item); button && button->getButtonText()==name) return button;
                if (auto* match=find(*item,name,find)) return match;
            }
            return nullptr;
        };
        auto* granular=findButton(*editor,"Granular",findButton);
        if (!granular) { std::cerr<<"Granular mode button missing\n"; return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",260); }
        granular->onClick();
        auto* usePreset=findButton(*editor,"Use Current Preset",findButton);
        auto* generate=findButton(*editor,"GENERATE TEXTURE",findButton);
        if (!usePreset || !generate) { std::cerr<<"Granular source controls missing\n"; return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",261); }
        synth->prepareToPlay(48000,256);
        using Capture=std::array<float,4096>;
        const auto audition=[&] {
            AudioBuffer<float> block(2,256);
            MidiBuffer event;
            event.addEvent(MidiMessage::noteOn(1,60,uint8(105)),0);
            Capture audio{};
            for (size_t i=0;i<audio.size();i+=256) {
                synth->processBlock(block,event);
                event.clear();
                std::copy_n(block.getReadPointer(0),256,audio.begin()+i);
            }
            return audio;
        };
        const auto original=audition();
        if (*std::max_element(original.begin(),original.end())<.001f) { std::cerr<<"Factory preset produced no granular MIDI audio\n"; return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",262); }
        generate->onClick();
        const auto generated=audition();
        if (generated==original || *std::max_element(generated.begin(),generated.end())<.001f) {
            std::cerr<<"Granular generation failed to change factory preset audio\n"; return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",263);
        }
        auto* designer=findButton(*editor,"Designer",findButton);
        if (!designer) { std::cerr<<"Designer return missing\n"; return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",264); }
        designer->onClick();
        if (findButton(*editor,"Use Current Preset",findButton) || !findButton(*editor,"RE-GEN SOUND",findButton)) {
            std::cerr<<"Granular mode did not return to Designer\n"; return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",265);
        }
    }
    for (const int workspace : {8,17,19}) {
        const auto module=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(workspace,"Header test"));
        const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*module));
        for (auto* item : editor->getChildren()) {
            if (!item->isVisible()) continue;
            if (item->getName()=="Genre" || item->getName()=="Scale") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
            if (workspace==8)
                if (const auto* button=dynamic_cast<juce::TextButton*>(item); button &&
                    button->isVisible() && (button->getButtonText()=="DRUM GEN" || button->getButtonText()=="PERCUSSION"
                                           || button->getButtonText()=="DRUM MACHINE")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
            if (auto* button=dynamic_cast<juce::ToggleButton*>(item); button &&
                (button->getButtonText()=="Lock Key" || button->getButtonText()=="Lock Scale")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
        }
    }
    for (const auto workspace : {1,2}) {
        std::unique_ptr<juce::AudioProcessor> generator(createHitmakerStudio(workspace,"Generator test"));
        std::unique_ptr<juce::AudioProcessorEditor> interface(detailedEditor(*generator));
        juce::Button* generate=nullptr;
        juce::ToggleButton* keyLock=nullptr;
        juce::ToggleButton* scaleLock=nullptr;
        juce::ComboBox* keyMenu=nullptr;
        juce::ComboBox* scaleMenu=nullptr;
        for (auto* item : interface->getChildren()) {
            if (item->getName()=="Key") keyMenu=dynamic_cast<juce::ComboBox*>(item);
            if (item->getName()=="Scale") scaleMenu=dynamic_cast<juce::ComboBox*>(item);
            if (auto* button=dynamic_cast<juce::Button*>(item)) {
                if (button->getButtonText()==(workspace==1 ? "GENERATE CHORDS" : "GENERATE MIDI")) generate=button;
                if (button->getButtonText()=="Lock Key") keyLock=dynamic_cast<juce::ToggleButton*>(button);
                if (button->getButtonText()=="Lock Scale") scaleLock=dynamic_cast<juce::ToggleButton*>(button);
            }
        }
        if (!generate || !keyLock || !scaleLock || !scaleMenu || keyLock->getToggleState()
            || scaleLock->getToggleState() || !scaleMenu->getItemText(1).startsWith("Minor")) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
        const juce::StringArray expectedKeys{"C","C# / Db","D","D# / Eb","E","F",
                                             "F# / Gb","G","G# / Ab","A","A# / Bb","B / Cb"};
        if (!keyMenu || keyMenu->getNumItems()!=expectedKeys.size()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
        for (int pitchClass=0;pitchClass<expectedKeys.size();++pitchClass)
            if (keyMenu->getItemText(pitchClass)!=expectedKeys[pitchClass] ||
                keyMenu->getItemId(pitchClass)!=pitchClass+1) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",224);
        auto snapshot=[&] {
            juce::MemoryBlock data;
            generator->getStateInformation(data);
            return juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
        };
        auto first=snapshot();
        for (int i=0;i<4;++i) {
            generate->onClick();
            auto next=snapshot();
            if (first->getIntAttribute("key")==next->getIntAttribute("key") ||
                first->getIntAttribute("scale")==next->getIntAttribute("scale") ||
                scaleMenu->getSelectedId()!=next->getIntAttribute("scale")+1 || next->getNumChildElements()==0)
                return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",225);
            first=std::move(next);
        }
        keyLock->setToggleState(true,juce::dontSendNotification);
        keyLock->onClick();
        scaleMenu->setSelectedId(2,juce::dontSendNotification);
        scaleLock->setToggleState(true,juce::dontSendNotification);
        scaleLock->onClick();
        const auto lockedKey=snapshot()->getIntAttribute("key");
        generate->onClick();
        auto a=snapshot();
        generate->onClick();
        auto b=snapshot();
        if (!b->getBoolAttribute("keyLocked") || a->getIntAttribute("key")!=lockedKey ||
            b->getIntAttribute("key")!=lockedKey || !b->getBoolAttribute("scaleLocked") ||
            a->getIntAttribute("scale")!=1 || b->getIntAttribute("scale")!=1 || section(*a,bgp::midiRoles)==section(*b,bgp::midiRoles))
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",226);
        juce::MemoryBlock saved;
        generator->getStateInformation(saved);
        auto restored=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(workspace,"Restoration test"));
        restored->setStateInformation(saved.getData(),int(saved.getSize()));
        std::unique_ptr<juce::AudioProcessorEditor> restoredEditor(detailedEditor(*restored));
        bool restoredLock=false;
        for (auto* item : restoredEditor->getChildren())
            if (auto* control=dynamic_cast<juce::ToggleButton*>(item); control && control->getButtonText()=="Lock Key")
                restoredLock=control->getToggleState();
        if (!restoredLock) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",227);
    }
    struct MidiModule { int workspace; const char* tab; const char* command; unsigned roles; };
    const MidiModule midiModules[]{
        {102,nullptr,"GENERATE MELODY",bgp::roleBit(bgp::melody)},
        {102,"HYBRID","GENERATE HYBRID",bgp::roleBit(bgp::chords)|bgp::roleBit(bgp::melody)|bgp::roleBit(bgp::counter)},
        {102,"FLEX","GENERATE FLEX",bgp::midiRoles},
        {102,"TYPE BEAT","GENERATE TYPE BEAT",bgp::midiRoles}
    };
    for (const auto& module : midiModules) {
        std::unique_ptr<juce::AudioProcessor> generator(createHitmakerStudio(module.workspace,"MIDI module test"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*generator));
        if (module.tab!=nullptr) {
            juce::Button* mode=nullptr;
            for (auto* item : editor->getChildren())
                if (auto* button=dynamic_cast<juce::Button*>(item); button && button->isVisible() &&
                    button->getButtonText()==module.tab) mode=button;
            if (!mode || mode->getBounds().isEmpty()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",256);
            mode->onClick();
        }
        juce::Button *generate=nullptr,*play=nullptr;
        for (auto* item : editor->getChildren()) {
            if (auto* button=dynamic_cast<juce::Button*>(item); button && button->isVisible()) {
                if (button->getButtonText()==module.command) generate=button;
                if (button->getButtonText()=="Play") play=button;
                if (button->getButtonText()=="DRAG AUDIO") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",233);
            }
        }
        if (!generator->producesMidi() || !generate || !generate->isEnabled() || !play) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",234);
        generate->onClick();
        juce::MemoryBlock state;
        generator->getStateInformation(state);
        auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        unsigned roles=0;
        for (auto* note=xml->getFirstChildElement();note!=nullptr;note=note->getNextElement())
            if (note->hasTagName("Note")) roles|=bgp::roleBit(note->getIntAttribute("role"));
        const auto generatedMask=unsigned(xml->getIntAttribute("mask"));
        const auto allowed=module.tab!=nullptr ? bgp::midiRoles : module.roles;
        if ((roles & module.roles)==0 || (roles & ~allowed)!=0 || generatedMask!=module.roles) {
            std::cerr << module.command << " roles=" << roles << " mask=" << generatedMask << " expected=" << module.roles << "\n";
            return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",235);
        }
        if (module.tab==nullptr && roles!=bgp::roleBit(bgp::melody)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",236);
        generator->prepareToPlay(48000,256);
        play->onClick();
        juce::AudioBuffer<float> signal(2,256);
        bool emittedNote=false;
        for (int block=0;block<128 && !emittedNote;++block) {
            juce::MidiBuffer midi;
            generator->processBlock(signal,midi);
            if (signal.getMagnitude(0,256)!=0.0f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",237);
            for (const auto event : midi) emittedNote|=event.getMessage().isNoteOn();
        }
        if (!emittedNote) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",238);
    }
    auto renderStrum=[](int direction,std::initializer_list<int> pitches,bool cancel,bool portamento=false,int polyAmount=0) {
        std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"Synth strum test"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*synth));
        for (auto* component : editor->getChildren())
            if (auto* control=dynamic_cast<juce::ComboBox*>(component); control && control->getName()=="Strum direction")
                control->setSelectedId(direction+1,juce::sendNotificationSync);
        if (portamento)
            for (auto* component : editor->getChildren())
                if (auto* button=dynamic_cast<juce::Button*>(component); button && button->getButtonText()=="Portamento") {
                    button->setToggleState(true,juce::dontSendNotification);
                    button->onClick();
                }
        if (polyAmount>0)
            for (auto* component : editor->getChildren())
                if (auto* slider=dynamic_cast<juce::Slider*>(component); slider && slider->getName()=="Poly Randomizer")
                    slider->setValue(polyAmount,juce::sendNotificationSync);
        synth->prepareToPlay(48000,256);
        std::array<float,1536> result{};
        for (int block=0;block<6;++block) {
            juce::MidiBuffer midi;
            if (block==0)
                for (int pitch : pitches) midi.addEvent(juce::MidiMessage::noteOn(1,pitch,juce::uint8(95)),0);
            if (cancel && block==1) midi.addEvent(juce::MidiMessage::noteOff(1,72),25);
            juce::AudioBuffer<float> audio(2,256);
            synth->processBlock(audio,midi);
            std::copy_n(audio.getReadPointer(0),256,result.begin()+block*256);
        }
        return result;
    };
    bgp::PitchMotion motion;
    for (const int cents : {0,35,100,150}) {
        motion.holdCents=cents;
        for (uint32_t seed=1;seed<=64;++seed)
            for (int ms=0;ms<motion.glideMs;++ms) {
                const auto modulation=motion.offset(60,60,seed,ms*.001,0);
                if (std::abs(modulation)>std::min(cents,100)/100.0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",247);
            }
    }
    motion.holdCents=100;
    if (motion.offset(67,60,1,0,0)!=-7 ||
        motion.offset(60,60,1,.08,0)==motion.offset(67,67,2,.08,0) ||
        std::abs(motion.offset(67,60,1,.15,0))>1e-8 ||
        std::abs(motion.offset(67,60,1,.18,0))>4 ||
        motion.offset(67,60,1,.18,0)==0 ||
        motion.offset(67,60,1,.18,0)==motion.offset(60,67,2,.18,0) ||
        motion.offset(67,60,1,.18,.18)!=0 ||
        renderStrum(0,{60,67},false,true)==renderStrum(0,{60,67},false)) {
        std::cerr << "Independent pitch motion failed\n";
        return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",246);
    }
    for (auto shape : {bgp::SynthPatch::phaseDistortion,bgp::SynthPatch::additive}) {
        double maximum=0,difference=0;
        for (int i=0;i<256;++i) {
            const auto phase=i*bgp::SynthPatch::tau/256;
            const auto audio=bgp::SynthPatch::wave(shape,phase,12,100,.05,.9);
            if (!std::isfinite(audio)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",255);
            maximum=std::max(maximum,std::abs(audio));
            difference+=std::abs(audio-std::sin(phase));
        }
        if (maximum<.1 || difference<10) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",255);
    }
    const bgp::SynthPatch basePatch;
    std::array<bool,bgp::SynthPatch::size> changed{};
    for (uint32_t seed=1;seed<=64;++seed) {
        const auto patch=basePatch.randomized(seed,90);
        for (size_t i=0;i<changed.size();++i) {
            if (patch.values[i]<bgp::SynthPatch::minimum[i] || patch.values[i]>bgp::SynthPatch::maximum[i]) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",232);
            changed[i]=changed[i] || (patch.values[i]!=basePatch.values[i]);
        }
    }
    if (!std::all_of(changed.begin(),changed.end(),[](bool value){ return value; })) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",233);
    const auto variation=basePatch.randomized(41,80);
    if (basePatch.randomized(41,0).values!=basePatch.values ||
        variation.values!=basePatch.randomized(41,80).values ||
        variation.values==basePatch.randomized(42,80).values ||
        renderStrum(0,{60,67},false,false,80)==renderStrum(0,{60,67},false)) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",254);
    const auto chordAudio=renderStrum(0,{60,67,72},false);
    const auto rootOnly=renderStrum(0,{60},false);
    const auto outerNotes=renderStrum(0,{60,72},false);
    const auto lowerNotes=renderStrum(0,{60,67},false);
    if (std::equal(chordAudio.begin(),chordAudio.begin()+256,rootOnly.begin()) ||
        std::equal(chordAudio.begin(),chordAudio.begin()+256,outerNotes.begin()) ||
        std::equal(chordAudio.begin(),chordAudio.begin()+256,lowerNotes.begin())) {
        std::cerr << "Synth chord did not render distinct pitches together in the first block\n";
        return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",245);
    }
    const auto up=renderStrum(1,{72,60},false);
    const auto down=renderStrum(2,{60,72},false);
    const auto lowOnly=renderStrum(1,{60},false);
    const auto highOnly=renderStrum(2,{72},false);
    const auto canceled=renderStrum(1,{72,60},true);
    if (up==lowOnly || down==highOnly || canceled!=lowOnly ||
        !std::equal(up.begin(),up.begin()+864,lowOnly.begin()) ||
        !std::equal(down.begin(),down.begin()+864,highOnly.begin())) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",239);
    {
        std::unique_ptr<juce::AudioProcessor> demo(createHitmakerStudio(103,"HITMAKER Free Demo"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*demo));
        juce::Button* generate=nullptr;
        for (auto* component : editor->getChildren()) {
            if (auto* button=dynamic_cast<juce::Button*>(component); button && button->isVisible()) {
                const auto label=button->getButtonText();
                if (label=="GENERATE MELODY") generate=button;
                if (label.startsWith("EXPORT ") || label.startsWith("DRAG ") || label=="Generate from sample"
                    || label=="Send context" || label=="Receive context") return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",240);
            }
        }
        if (!generate || demo->producesMidi()) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",241);
        generate->onClick();
        juce::MemoryBlock state;
        demo->getStateInformation(state);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        int notes=0;
        for (auto* note=xml->getFirstChildElement();note!=nullptr;note=note->getNextElement()) {
            if (!note->hasTagName("Note")) continue;
            if (note->getIntAttribute("role")!=bgp::melody) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",242);
            ++notes;
        }
        if (notes==0) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",243);
        demo->prepareToPlay(48000,256);
        juce::AudioBuffer<float> signal(2,256);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(96)),0);
        demo->processBlock(signal,midi);
        if (signal.getMagnitude(0,256)<0.001f) return (std::cerr<<"FAILLINE "<<__LINE__<<"\n",244);
    }
    hosted->setPlayHead(nullptr);
    std::cout << "Host sync verified for sample offsets, loop phase, tempo changes, seeking and stop\n";
    std::cout << "MIDI onset, release, pattern playback, project state, kit validation, WAV/AIFF sample playback, and kit rendering passed\n";
}
