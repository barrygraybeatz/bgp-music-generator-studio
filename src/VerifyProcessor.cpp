#include "SuiteLink.h"
#include "MixerStrip.h"
#include "Library.h"
#include "Engine.h"
#include "SoundPrompt.h"
#include "AiSynth.h"
#include "ForgeLayersView.h"
#include "SampleChops.h"
#include "MidiFeedbackKeyboard.h"
#include "ControllerPads.h"
#include "Granular.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
juce::AudioProcessor* createHitmakerStudio(int workspace,const char* name);
void syncHitmakerMidiDisplayForTest(juce::AudioProcessorEditor&);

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

static int verifyProcessor() {
    juce::ScopedJuceInitialiser_GUI init;
    {
        auto plugin=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"Forge MIDI display"));
        auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*plugin));
        juce::MidiKeyboardComponent* keyboard=nullptr;
        juce::ComboBox* skins=nullptr;
        juce::TextButton* down=nullptr;
        juce::TextButton* up=nullptr;
        for (auto* child:editor->getChildren()) {
            const auto name=child->getName();
            if (name=="Forge piano keyboard") keyboard=dynamic_cast<juce::MidiKeyboardComponent*>(child);
            if (name=="FORGE skin") skins=dynamic_cast<juce::ComboBox*>(child);
            if (name=="Keyboard octave down") down=dynamic_cast<juce::TextButton*>(child);
            if (name=="Keyboard octave up") up=dynamic_cast<juce::TextButton*>(child);
        }
        if (!keyboard || !skins || !down || !up || !keyboard->isVisible()) return 341;
        const int prior=skins->getSelectedId();
        std::set<juce::String> positions;
        for (int id:{1,6,7,8,9,10}) {
            skins->setSelectedId(id,juce::sendNotificationSync);
            const auto bounds=keyboard->getBounds();
            if (bounds.isEmpty() || !editor->getLocalBounds().contains(bounds)) return 342;
            positions.insert(bounds.toString());
        }
        if (positions.size()!=6) return 343;
        skins->setSelectedId(prior,juce::sendNotificationSync);
        const int first=keyboard->getRangeStart();
        up->onClick();
        if (keyboard->getRangeStart()!=first+12) return 344;
        down->onClick();
        if (keyboard->getRangeStart()!=first) return 345;
        plugin->prepareToPlay(48000,128);
        juce::AudioBuffer<float> audio(2,128);
        juce::MidiBuffer midi;
        auto* feedback=dynamic_cast<bgp::MidiFeedbackKeyboard*>(keyboard);
        if (!feedback || feedback->isIncomingKeyDown(60)) return 346;
        midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
        plugin->processBlock(audio,midi);
        syncHitmakerMidiDisplayForTest(*editor);
        if (!feedback->isIncomingKeyDown(60)) return 346;
        midi.clear();
        midi.addEvent(juce::MidiMessage::noteOff(1,60),0);
        plugin->processBlock(audio,midi);
        for (int n=0;n<4;++n) syncHitmakerMidiDisplayForTest(*editor);
        if (feedback->isIncomingKeyDown(60)) return 347;
    }
    {
        auto response=std::make_unique<juce::DynamicObject>();
        juce::Array<juce::var> controls;
        for (int value:bgp::SynthPatch::defaults) controls.add(value);
        response->setProperty("oscillatorPatch",controls);
        response->setProperty("grainMix",28);
        response->setProperty("grainAmount",59);
        const juce::var recipe(response.release());
        const auto parsed=bgp::parseAiSynth(recipe);
        if (!parsed.patch.enabled || parsed.patch.values!=bgp::SynthPatch::defaults ||
            parsed.rack.wet[bgp::SynthRackSettings::granular]!=28) return 326;
        recipe.getDynamicObject()->setProperty("grainMix",99);
        if (bgp::parseAiSynth(recipe).error.isEmpty()) return 327;
    }

    {
        std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"Forge layers"));
        auto editor=std::unique_ptr<juce::AudioProcessorEditor>(synth->createEditorIfNeeded());
        const auto layerState=[&] {
            juce::MemoryBlock state;
            synth->getStateInformation(state);
            return state;
        };
        juce::TextButton* layersButton=nullptr;
        bgp::ForgeLayersView* layersView=nullptr;
        for (auto* child:editor->getChildren()) {
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Sound Layers")
                layersButton=button;
            if (auto* view=dynamic_cast<bgp::ForgeLayersView*>(child)) layersView=view;
        }
        if (!layersButton || !layersView) return 332;
        layersButton->onClick();
        if (!layersView->isVisible() || layersView->getBounds().isEmpty()) return 333;
        bgp::ForgeLayers bank;
        juce::TemporaryFile source(".wav");
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream=source.getFile().createOutputStream();
            if (!stream) return 334;
            auto writer=wav.createWriterFor(stream,juce::AudioFormatWriterOptions{}
                .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
            if (!writer) return 335;
            juce::AudioBuffer<float> block(1,2048);
            for (int i=0;i<2048;++i) block.setSample(0,i,float(.4*std::sin(2.*3.14159265*i/128)));
            if (!writer->writeFromAudioSampleBuffer(block,0,2048)) return 336;
        }
        bgp::Library library;
        for (size_t i=0;i<bank.layers.size();++i) {
            auto& layer=bank.layers[i];
            layer.enabled=true;
            layer.source=int(i%3);
            layer.pan=-100;
            layer.transpose=int(i)*2;
            if (layer.source!=bgp::ForgeLayer::wavetable) {
                juce::String error;
                if (!bgp::loadForgeSource(layer,source.getFile(),library,error)) return 337;
            }
        }
        const auto before=layerState();
        auto xml=juce::AudioProcessor::getXmlFromBinary(before.getData(),int(before.getSize()));
        bgp::saveForgeLayers(*xml,bank);
        juce::MemoryBlock saved;
        juce::AudioProcessor::copyXmlToBinary(*xml,saved);
        synth->setStateInformation(saved.getData(),int(saved.getSize()));
        synth->prepareToPlay(44100,256);
        juce::AudioBuffer<float> output(2,256);
        juce::MidiBuffer notes;
        notes.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
        synth->processBlock(output,notes);
        if (output.getMagnitude(0,0,256)<.01f || output.getMagnitude(1,0,256)>1.e-6f) return 338;
        const auto after=layerState();
        const auto recalled=juce::AudioProcessor::getXmlFromBinary(after.getData(),int(after.getSize()));
        for (int i=0;i<6;++i)
            if (xml->getStringAttribute("forgeLayer"+juce::String(i))!=recalled->getStringAttribute("forgeLayer"+juce::String(i)))
                return 339;
        auto wave=bank.layers[0];
        std::vector<float> table(512);
        for (size_t i=0;i<table.size();++i)
            table[i]=float(std::sin(2.*3.14159265*i/128));
        if (!wave.importFrames(table) || wave.frames.front()[0]<99 || wave.frames.front()[1]!=0) return 340;
    }
    for (int repeat=0;repeat<3;++repeat) {
        for (const int module : {1,2,8,17,19}) {
            std::unique_ptr<juce::AudioProcessor> plugin(createHitmakerStudio(module,"Removal regression"));
            auto editor=std::unique_ptr<juce::AudioProcessorEditor>(plugin->createEditorIfNeeded());
            plugin->prepareToPlay(48000,128);
            juce::AudioBuffer<float> stereo(2,128), mono(1,128), noChannels(0,128), empty(2,0);
            juce::MidiBuffer events;
            events.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
            plugin->processBlock(stereo,events);
            editor.reset();
            events.clear();
            plugin->processBlock(empty,events);
            plugin->processBlock(noChannels,events);
            plugin->processBlock(mono,events);
            plugin->releaseResources();
            plugin.reset();
            juce::Timer::callPendingTimersSynchronously();
        }
    }
    for (int workspace : {1,2,6,8,11,17,19,102}) {
        std::unique_ptr<juce::AudioProcessor> plugin(createHitmakerStudio(workspace,"Standalone full editor"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditor());
        editor->setBoundsConstrained({0,0,800,workspace==8 ? 450 : 500});
        if (editor->getWidth()!=800 || editor->getHeight()!=(workspace==8 ? 450 : 500)) return 249;
        bool masterVisible=false;
        for (auto* child:editor->getChildren()) {
            if (auto* button=dynamic_cast<juce::TextButton*>(child);
                button && (button->getButtonText()=="Full Controls" || button->getButtonText()=="Rack View"))
                return 250;
            if (auto* knob=dynamic_cast<juce::Slider*>(child); knob && knob->getName()=="Master Volume" &&
                knob->isVisible() && !knob->getBounds().isEmpty()) masterVisible=true;
        }
        if (!masterVisible) return 284;
    }

    {
        std::unique_ptr<juce::AudioProcessor> midi(createHitmakerStudio(2,"HITMAKER MIDI Generator"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(midi->createEditor());
        juce::TextButton* generate=nullptr;
        for (auto* child:editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="GENERATE MIDI")
                generate=button;
        if (!generate || !generate->isEnabled()) return 253;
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
        if (prior.isEmpty()) return 254;
        for (int repeat=0;repeat<4;++repeat) {
            generate->onClick();
            const auto current=notes();
            if (current.isEmpty() || prior==current) return 255;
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
        auto* beatStarters=button("Beat Starters");
        auto* synthPage=button("Synth");
        if (!melody || !starter || !play || !stop || !beatStarters || !synthPage || melody->isVisible()) return 253;
        synth->prepareToPlay(44100,256);
        juce::AudioBuffer<float> startup(2,256);
        juce::MidiBuffer silent;
        synth->processBlock(startup,silent);
        if (startup.getMagnitude(0,256)>1.e-6f) return 325;
        beatStarters->onClick();
        if (!beatStarters->getToggleState() || !melody->isVisible() || !starter->isVisible()) return 318;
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
        if (!audition(*melody,"customRiff") || !audition(*starter,"songStarter")) return 254;
        juce::ComboBox* length=nullptr;
        juce::ComboBox* transpose=nullptr;
        for (auto* child:editor->getChildren()) {
            if (child->getName()=="Starter length") length=dynamic_cast<juce::ComboBox*>(child);
            if (child->getName()=="Starter transpose") transpose=dynamic_cast<juce::ComboBox*>(child);
        }
        auto* variation=button("GENERATE MIDI");
        const auto savedStarter=[&] {
            juce::MemoryBlock bytes;
            synth->getStateInformation(bytes);
            auto saved=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
            return juce::parseXML(saved->getStringAttribute("songStarter"));
        };
        if (!length || !transpose || !variation || !length->isVisible() || !transpose->isVisible()) return 321;
        const auto initial=savedStarter();
        length->setSelectedId(8,juce::sendNotificationSync);
        const auto extended=savedStarter();
        if (!extended || extended->getIntAttribute("bars")!=8 ||
            extended->getNumChildElements()!=initial->getNumChildElements()*2) return 322;
        transpose->setSelectedId(25,juce::sendNotificationSync);
        const auto shifted=savedStarter();
        if (shifted->getFirstChildElement()->getIntAttribute("pitch")!=
            initial->getFirstChildElement()->getIntAttribute("pitch")+12) return 323;
        variation->onClick();
        const auto generated=savedStarter();
        if (!generated || generated->toString()==shifted->toString()) return 324;
        const auto rhythm=[](const juce::XmlElement& phrase) {
            std::vector<int> ticks;
            for (const auto* note:phrase.getChildIterator()) ticks.push_back(note->getIntAttribute("tick"));
            return ticks;
        };
        if (rhythm(*generated)==rhythm(*shifted)) return 324;
        int onset=-1,groupEnd=0;
        for (const auto* note:generated->getChildIterator()) {
            const int tick=note->getIntAttribute("tick"), gate=note->getIntAttribute("gate");
            if (tick%bgp::ticksPerStep!=0 || gate<1 || (onset!=tick && groupEnd>tick)) return 348;
            onset=tick;
            groupEnd=std::max(groupEnd,tick+gate);
        }
        juce::MemoryBlock session;
        synth->getStateInformation(session);
        auto reopened=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"Forge restored session"));
        reopened->setStateInformation(session.getData(),int(session.getSize()));
        auto reopenedEditor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*reopened));
        for (auto* child:reopenedEditor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child);
                button && button->getButtonText()=="Beat Starters" && button->getToggleState()) return 349;

        bool output=false;
        for (auto* child:editor->getChildren())
            if (child->getName()=="Master Volume" && dynamic_cast<juce::Slider*>(child)
                && child->isVisible() && child->getHeight()>=70) output=true;
        if (!output) return 255;
        synthPage->onClick();
        if (beatStarters->getToggleState() || melody->isVisible() || starter->isVisible()) return 319;
        auto* generateSound=button("GENERATE SOUND");
        if (!generateSound || length->isVisible() || transpose->isVisible()) return 328;
        const auto synthState=[&] {
            juce::MemoryBlock bytes;
            synth->getStateInformation(bytes);
            return juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        };
        generateSound->onClick();
        const auto firstSound=synthState();
        generateSound->onClick();
        const auto nextSound=synthState();
        if (!firstSound->getBoolAttribute("customSynthEnabled") ||
            !nextSound->getBoolAttribute("customSynthEnabled")) return 329;
        for (int control=0;control<bgp::SynthPatch::size;++control) {
            const auto name="customSynth"+juce::String(control);
            if (firstSound->getIntAttribute(name)==nextSound->getIntAttribute(name)) return 330;
        }
        const auto granular="synthFxWet"+juce::String(bgp::SynthRackSettings::granular);
        if (firstSound->getIntAttribute(granular)!=0 || nextSound->getIntAttribute(granular)!=0) return 331;
        auto* grainSwitch=button("Granular");
        if (!grainSwitch || !grainSwitch->isVisible()) return 331;
        grainSwitch->onClick();
        generateSound->onClick();
        const auto withGrain=synthState();
        if (withGrain->getIntAttribute(granular)<=0) return 331;
        for (int effect=0;effect<bgp::SynthRackSettings::granular;++effect)
            if (withGrain->getIntAttribute("synthFxWet"+juce::String(effect))!=0) return 331;

        auto* target=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
        juce::Component* waveform=nullptr;
        for (auto* item:editor->getChildren())
            if (item->getName()=="Synth source waveform") waveform=item;
        juce::TemporaryFile source(".flac");
        juce::FlacAudioFormat format;
        auto stream=source.getFile().createOutputStream();
        std::unique_ptr<juce::OutputStream> outputStream=std::move(stream);
        auto writer=format.createWriterFor(outputStream,juce::AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
        if (!target || !waveform || !waveform->isVisible() || !writer) return 320;
        juce::AudioBuffer<float> signal(1,4096);
        for (int i=0;i<signal.getNumSamples();++i) signal.setSample(0,i,.4f*std::sin(i*.08f));
        if (!writer->writeFromAudioSampleBuffer(signal,0,signal.getNumSamples())) return 321;
        writer.reset();
        const juce::StringArray paths{source.getFile().getFullPathName()};
        if (!target->isInterestedInFileDrag(paths)) return 322;
        target->filesDropped(paths,waveform->getBounds().getCentreX(),waveform->getBounds().getCentreY());
        juce::MemoryBlock samplePreset;
        synth->getStateInformation(samplePreset);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(samplePreset.getData(),int(samplePreset.getSize()));
        if (!xml || xml->getStringAttribute("synthOneShotFile")!=paths[0]) return 323;
        std::unique_ptr<juce::AudioProcessor> recalled(createHitmakerStudio(17,"Forge sample source recall"));
        recalled->setStateInformation(samplePreset.getData(),int(samplePreset.getSize()));
        recalled->prepareToPlay(44100,512);
        juce::AudioBuffer<float> rendered(2,512);
        juce::MidiBuffer key;
        key.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(110)),17);
        recalled->processBlock(rendered,key);
        if (rendered.getMagnitude(0,17)>0.f || rendered.getMagnitude(17,495)<.02f) return 324;
    }

    {
        std::unique_ptr<juce::AudioProcessor> studio(createHitmakerStudio(-1,"HITMAKER Music Generator Suite"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(studio->createEditor());
        if (editor->getHeight()!=450) return 249;
        for (auto* child:editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Full Controls")
                button->onClick();
        if (editor->getHeight()!=1000) return 250;
        juce::Component* roll=nullptr;
        juce::TextButton* mode=nullptr;
        for (auto* child:editor->getChildren()) {
            if (child->getName()=="MIDI Piano Roll") roll=child;
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Piano Roll")
                mode=button;
        }
        if (!roll || roll->isVisible() || !mode || !mode->isVisible()) return 251;
        mode->setToggleState(false,juce::dontSendNotification);
        mode->onClick();
        if (!roll->isVisible() || mode->getButtonText()!="Arrangement") return 252;
    }

    {
        std::unique_ptr<juce::AudioProcessor> arp(createHitmakerStudio(11,"HITMAKER Arp Generator"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*arp));
        juce::Component* roll=nullptr;
        for (auto* child:editor->getChildren())
            if (child->getName()=="MIDI Piano Roll" && child->isVisible()) roll=child;
        if (!roll) return 244;
        auto state=[&] {
            juce::MemoryBlock data;
            arp->getStateInformation(data);
            return juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()))->toString();
        };
        const auto before=state();
        const juce::Point<float> point{float(std::max(32,roll->getWidth()/12)+2),
                                      float(std::max(27,roll->getHeight()/10)+2)};
        auto click=[&](int count) {
            const auto now=juce::Time::getCurrentTime();
            roll->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,
                juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,roll,roll,now,point,now,count,false));
        };
        click(1);
        const auto added=state();
        if (added==before) return 245;
        const float width=float(roll->getWidth()-std::max(32,roll->getWidth()/12));
        const float stepWidth=width/(4*bgp::stepsPerBar);
        const float startX=float(std::max(32,roll->getWidth()/12));
        {
            const auto now=juce::Time::getCurrentTime();
            const auto mouse=juce::Desktop::getInstance().getMainMouseSource();
            const juce::Point<float> from{startX+2,float(roll->getHeight()-4)};
            const juce::Point<float> to{from.x,float(roll->getHeight()-std::max(22,roll->getHeight()/8))};
            roll->mouseDown(juce::MouseEvent(mouse,from,juce::ModifierKeys::leftButtonModifier,
                0,0,0,0,0,roll,roll,now,from,now,1,false));
            roll->mouseDrag(juce::MouseEvent(mouse,to,juce::ModifierKeys::leftButtonModifier,
                0,0,0,0,0,roll,roll,now,from,now,1,true));
            if (!state().contains("velocity=\"127\"")) return 325;
            roll->mouseUp(juce::MouseEvent(mouse,to,juce::ModifierKeys{},0,0,0,0,0,roll,roll,now,from,now,1,true));
        }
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
        if (stretched==added || !stretched.contains("length=\"3\"")) return 226;
        resize(3.f,2.f);
        if (!state().contains("length=\"2\"")) return 227;
        click(2);
        if (state()!=before) return 246;
        juce::ComboBox* gridSize=nullptr;
        for (auto* control:editor->getChildren())
            if (control->getName()=="MIDI Grid Size") gridSize=dynamic_cast<juce::ComboBox*>(control);
        if (!gridSize || gridSize->getNumItems()!=8) return 228;
        gridSize->setSelectedId(8,juce::sendNotificationSync);
        const auto now=juce::Time::getCurrentTime();
        const juce::Point<float> triplet{startX+stepWidth*1.5f,point.y};
        roll->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),triplet,
            juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,roll,roll,now,triplet,now,1,false));
        if (!state().contains("tickOffset=\"40\"") || !state().contains("gateTicks=\"160\"")) return 229;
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
        if (!opened || !grid || !grid->isVisible()) return 247;
        drum->prepareToPlay(48000,512);
        juce::AudioBuffer<float> incomingAudio(2,512);
        juce::MidiBuffer incomingMidi;
        incomingMidi.addEvent(juce::MidiMessage::noteOn(1,55,juce::uint8(108)),64);
        drum->processBlock(incomingAudio,incomingMidi);
        if (incomingAudio.getMagnitude(0,64)>0.00001f || incomingAudio.getMagnitude(64,448)<0.0001f) return 232;
        const auto state=[&] {
            juce::MemoryBlock data;
            drum->getStateInformation(data);
            return juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()))->toString();
        };
        const auto before=state();
        const juce::Point<float> point{float(grid->getWidth()-57),float(grid->getHeight()-std::max(18,grid->getHeight()/9)-5)};
        auto click=[&](int count) {
            const auto now=juce::Time::getCurrentTime();
            grid->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,
                juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,grid,grid,now,point,now,count,false));
        };
        click(1);
        if (state()==before) return 248;
        click(2);
        if (state()!=before) return 249;
        bgp::Settings settings;
        settings.seed=2026;
        settings.hatKey=7;
        settings.hatScale=1;
        auto expected=bgp::generateHatPhrase(settings,bgp::HatVoice::closed,bgp::HatRhythm::trapMix,true);
        bgp::pitchHatPhrase(expected,settings);
        juce::TemporaryFile output(".mid");
        auto path=std::filesystem::u8path(output.getFile().getFullPathName().toStdString());
        if (!bgp::exportMidi(path,settings,expected)) return 250;
        auto stream=output.getFile().createInputStream();
        juce::MidiFile file;
        if (!stream || !file.readFrom(*stream)) return 251;
        size_t index=0;
        for (int track=0;track<file.getNumTracks();++track)
            for (auto* event:*file.getTrack(track))
                if (event->message.isNoteOn()) {
                    if (index==expected.size() || event->message.getNoteNumber()!=expected[index].hatMidiPitch || event->message.getChannel()!=1
                        || event->message.getVelocity()!=expected[index].velocity
                        || event->message.getTimeStamp()!=expected[index].startTick()) return 252;
                    ++index;
                }
        if (index!=expected.size()) return 253;
        auto* drop=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
        const juce::StringArray midiDrop{output.getFile().getFullPathName()};
        if (!drop || !drop->isInterestedInFileDrag(midiDrop)) return 236;
        drop->filesDropped(midiDrop,1,1);
        if (!state().contains("hatMidiPitch=")) return 237;
        juce::TemporaryFile wave(".wav");
        {
            std::unique_ptr<juce::OutputStream> stream=wave.getFile().createOutputStream();
            juce::WavAudioFormat format;
            auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
                .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
            juce::AudioBuffer<float> waveData(1,128);
            waveData.clear();
            waveData.setSample(0,0,0.5f);
            if (!writer || !writer->writeFromAudioSampleBuffer(waveData,0,128)) return 238;
        }
        const juce::StringArray waveDrop{wave.getFile().getFullPathName()};
        if (!drop->isInterestedInFileDrag(waveDrop)) return 239;
        drop->filesDropped(waveDrop,1,1);
        if (!state().contains(wave.getFile().getFullPathName())) return 240;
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
        if (!writer) return 10;
        juce::AudioBuffer<float> source(1, 256);
        for (int j = 0; j < 256; ++j) source.setSample(0,j,0.1f + i * 0.01f);
        if (!writer->writeFromAudioSampleBuffer(source,0,256)) return 11;
    }
    {
        const auto instrument=directory.getChildFile("Recorded Instruments").getChildFile("Recorded Tuba");
        if (instrument.createDirectory().failed() ||
            !kit.getChildFile("15 Test.wav").copyFileTo(instrument.getChildFile("60.wav"))) return 190;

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
        if (rendered.getMagnitude(0,256)<.001f) return 191;

        patch->removeAttribute("libraryRoot");
        juce::AudioProcessor::copyXmlToBinary(*patch,stateWithBank);
        synth->setStateInformation(stateWithBank.getData(),int(stateWithBank.getSize()));
        notes.clear();
        notes.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(110)),0);
        synth->processBlock(rendered,notes);
        if (rendered.getMagnitude(0,256)>.00001f) return 192;
    }
    if (const auto* rootPath=std::getenv("HITMAKER_VERIFY_EXPANSION")) {
        const juce::File root(rootPath);
        bgp::Library expansionLibrary;
        const auto bank=expansionLibrary.readRecordedBank(root);
        if (!bank) return 193;
        for (int i=bgp::firstUnitraPreset;i<int(bgp::synthPresetNames.size());++i) {
            const auto& instrument=(*bank)[size_t(i)];
            if (instrument.zones.size()<3) return 194;
            double peak=0;
            for (int frame=1;frame<8000;++frame)
                peak=std::max(peak,std::abs(instrument.play(60,frame/32000.,0,.8)));
            if (peak<.0001 || !std::isfinite(peak)) return 195;
        }
        const auto kits=bgp::Library::scan(root);
        if (kits.size()!=3) return 196;
        for (const auto& item:kits) {
            juce::String problem;
            auto loaded=expansionLibrary.readKit(item.directory,problem);
            if (!loaded || std::any_of(loaded->pads.begin(),loaded->pads.end(),
                [](const auto& pad) { return pad.mono.empty(); })) return 197;
        }
        std::cout << "Expansion: playable sampled synth presets and three complete drum kits verified\n";
    }
    auto found = bgp::Library::scan(directory);
    if (found.size() != 1 || found[0].directory != kit) return 12;
    bgp::Library library;
    juce::String error;
    auto decoded = library.readKit(kit,error);
    bgp::Sample originalPad;
    if (!decoded || !library.readSample(kit.getChildFile("01 Test.wav"),originalPad,error) ||
        std::abs(originalPad.at(0)-.11f)>.001f ||
        !std::isfinite(decoded->pads[0].at(0)) || decoded->pads[0].at(0)<=originalPad.at(0))
        return 13;
    auto invalid = kit.getChildFile("16 Test.wav");
    if (!invalid.deleteFile() || library.readKit(kit,error)) return 14;
    // Restore the 16th pad from a valid WAV before testing processor playback.
    if (!kit.getChildFile("15 Test.wav").copyFileTo(invalid)) return 15;
    {
        const auto userKit=kit.getSiblingFile("Unnumbered Drum Kit");
        const auto kick=userKit.getChildFile("Premium Kick.wav");
        const auto snare=userKit.getChildFile("Snares/Hit A.wav");
        if (!snare.getParentDirectory().createDirectory().wasOk()
            || !kit.getChildFile("01 Test.wav").copyFileTo(kick)
            || !kit.getChildFile("15 Test.wav").copyFileTo(snare)) return 15;
        std::unique_ptr<juce::AudioProcessor> drums(createHitmakerStudio(8,"HITMAKER Drum Machine"));
        std::unique_ptr<juce::AudioProcessorEditor> drumEditor(drums->createEditor());
        auto* target=dynamic_cast<juce::FileDragAndDropTarget*>(drumEditor.get());
        if (!target || !target->isInterestedInFileDrag({userKit.getFullPathName()})) return 15;
        target->filesDropped({userKit.getFullPathName()},550,600);
        juce::MemoryBlock bytes;
        drums->getStateInformation(bytes);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!xml || xml->getStringAttribute("sample0")!=kick.getFullPathName()
            || xml->getStringAttribute("sample1")!=snare.getFullPathName()) return 15;
        const auto single=kit.getSiblingFile("Single Hit").getChildFile("Snare.wav");
        if (!single.getParentDirectory().createDirectory().wasOk() || !kick.copyFileTo(single)) return 15;
        target->filesDropped({single.getParentDirectory().getFullPathName()},550,600);
        drums->getStateInformation(bytes);
        const auto selected=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!selected || selected->getStringAttribute("sample1")!=single.getFullPathName()) return 15;
    }
    xml->setAttribute("libraryRoot", directory.getFullPathName());
    xml->setAttribute("kitFolder", kit.getFullPathName());
    juce::AudioProcessor::copyXmlToBinary(*xml, restored);
    plugin->setStateInformation(restored.getData(), int(restored.getSize()));
    if (!click("DRUM MACHINE") || !click("1  Kick")) return 16;
    plugin->processBlock(audio, midi);
    if (std::abs(audio.getSample(0,0) - decoded->pads[0].at(0)*.25f) > 0.001f) return 17;
    plugin->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
    if (!xml || xml->getStringAttribute("kitFolder") != kit.getFullPathName()) return 18;
    {
        const auto alternate=kit.getSiblingFile("Kit 2 - Alternate");
        if (!kit.copyDirectoryTo(alternate) || !alternate.getChildFile("01 Test.wav").deleteFile() ||
            !kit.getChildFile("15 Test.wav").copyFileTo(alternate.getChildFile("01 Test.wav"))) return 18;
        auto drumModule=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(8,"Kit selection test"));
        drumModule->setStateInformation(state.getData(),int(state.getSize()));
        auto drumEditor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*drumModule));
        juce::ComboBox* kitMenu=nullptr;
        for (auto* item : drumEditor->getChildren())
            if (item->getName()=="Factory drum kit") kitMenu=dynamic_cast<juce::ComboBox*>(item);
        if (!kitMenu || kitMenu->getNumItems()!=2) return 18;
        kitMenu->setSelectedId(kitMenu->getSelectedId()==1 ? 2 : 1,juce::sendNotificationSync);
        drumModule->getStateInformation(restored);
        const auto selected=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
        if (!selected || selected->getStringAttribute("kitFolder")!=alternate.getFullPathName()) return 18;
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
        if (!drumClick("Generate Drum Kit")) return 198;
        const auto firstKit=snapshot();
        if (!firstKit || firstKit->getStringAttribute("sample0")!=kit.getChildFile("01 Test.wav").getFullPathName())
            return 199;
        for (int i=0;i<16;++i)
            if (!juce::File(firstKit->getStringAttribute("sample"+juce::String(i))).existsAsFile()) return 200;
        if (!drumClick("1  Kick")) return 201;
        juce::AudioBuffer<float> audition(2,256);
        juce::MidiBuffer input;
        drumModule->processBlock(audition,input);
        if (std::abs(audition.getSample(0,0)-.0275f)>.001f) return 202;
        if (!drumClick("Generate Drum Kit")) return 203;
        const auto secondKit=snapshot();
        if (!secondKit || secondKit->getStringAttribute("sample0")!=alternate.getChildFile("01 Test.wav").getFullPathName()
            || firstKit->getNumChildElements()!=secondKit->getNumChildElements()) return 204;
        for (int i=0;i<firstKit->getNumChildElements();++i)
            if (!firstKit->getChildElement(i)->isEquivalentTo(secondKit->getChildElement(i),true)) return 205;
        if (!drumClick("Undo") || snapshot()->getStringAttribute("sample0")!=firstKit->getStringAttribute("sample0"))
            return 206;
        if (!drumClick("Redo") || snapshot()->getStringAttribute("sample0")!=secondKit->getStringAttribute("sample0"))
            return 207;
        if (!alternate.deleteRecursively()) return 18;
    }
    auto aiff = directory.getChildFile("Replacement.aiff");
    {
        std::unique_ptr<juce::OutputStream> stream = aiff.createOutputStream();
        juce::AiffAudioFormat format;
        auto writer = format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
        juce::AudioBuffer<float> source(1, 256);
        for (int j = 0; j < 256; ++j) source.setSample(0,j,-0.52f);
        if (!writer || !writer->writeFromAudioSampleBuffer(source,0,256)) return 19;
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
        if (!target || !target->isInterestedInFileDrag(files)) return 20;
        target->filesDropped(files,5,5);
        juce::MemoryBlock bytes;
        drums->getStateInformation(bytes);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        if (!xml || xml->getStringAttribute("sample1")!=aiff.getFullPathName()
            || xml->getStringAttribute("sample0").isNotEmpty()) return 20;
        drums->prepareToPlay(44100,256);
        snare->onClick();
        juce::AudioBuffer<float> padAudio(2,256);
        juce::MidiBuffer noMidi;
        drums->processBlock(padAudio,noMidi);
        if (std::abs(padAudio.getSample(0,0)+0.13f)>0.001f) return 22;
    }
    auto* drag = dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
    if (!drag || !drag->isInterestedInFileDrag({aiff.getFullPathName()})) return 20;
    for (auto* component : editor->getChildren())
        if (auto* button = dynamic_cast<juce::TextButton*>(component);
            button && button->getButtonText() == "1  Kick") {
            auto point = button->getBounds().getCentre();
            drag->filesDropped({aiff.getFullPathName()},point.x,point.y);
        }
    if (!click("1  Kick")) return 21;
    plugin->processBlock(audio, midi);
    if (std::abs(audio.getSample(0,0) + 0.13f) > 0.001f) return 22;
    plugin->getStateInformation(state);
    auto droppedKit=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!droppedKit || droppedKit->getStringAttribute("sample0")!=aiff.getFullPathName()) return 137;
    droppedKit->deleteAllChildElements();
    auto* droppedHit=droppedKit->createNewChildElement("Note");
    droppedHit->setAttribute("step",0);
    droppedHit->setAttribute("length",1);
    droppedHit->setAttribute("pitch",36);
    droppedHit->setAttribute("velocity",127);
    droppedHit->setAttribute("role",bgp::drums);
    juce::AudioProcessor::copyXmlToBinary(*droppedKit,restored);
    plugin->setStateInformation(restored.getData(),int(restored.getSize()));
    if (!click("Play")) return 138;
    plugin->processBlock(audio,midi);
    if (std::abs(audio.getSample(0,0)+0.13f/std::sqrt(2.f))>0.001f || !click("Stop")) return 139;
    const auto rendered = directory.getChildFile("render.wav");
    bgp::Settings settings;
    settings.tempo = 120;
    if (!bgp::exportWave(std::filesystem::u8path(rendered.getFullPathName().toStdString()),
        settings, {{0,1,36,127,bgp::drums}}, decoded.get())) return 23;
    bgp::Sample renderedSound;
    if (!library.readSample(rendered,renderedSound,error)
        || std::abs(renderedSound.at(0) - decoded->pads[0].at(0)*.25 / std::sqrt(2.0)) > 0.001) return 24;
    bgp::ChopBank chops;
    chops.source.rate = 48000;
    chops.source.mono.resize(48000);
    std::fill_n(chops.source.mono.begin() + 12048, 480, 0.5f);
    chops.slice(bgp::ChopMode::even, 4, 120);
    if (chops.edges[1] != 12000 || chops.edges[4] != 48000) return 151;
    chops.slice(bgp::ChopMode::transients, 4, 120);
    if (std::abs(int(chops.edges[1]) - 12048) > 144 || chops.edges[1] == 12000) return 152;
    chops.slice(bgp::ChopMode::triplets, 16, 120);
    if (chops.count != 6 || chops.edges[1] != 8000 || chops.edges[6] != 48000) return 153;
    {
        bgp::ChopBank manual;
        manual.source.rate=44100;
        manual.source.mono.resize(44100);
        manual.slice(bgp::ChopMode::quarterTriplets,16,117.);
        const double step=44100.*60./117./1.5;
        if (manual.edges[2]!=size_t(std::llround(step*2)) || manual.edges[size_t(manual.count)]!=44100)
            return 292;
        manual.slice(bgp::ChopMode::even,4,120.);
        manual.reverse[2]=true;
        if (!manual.setTake(2,4000,5000) || !manual.splitAt(5000) || manual.count!=5 ||
            manual.edges[1]!=5000 || !manual.reverse[3] || manual.start(3)!=4000 ||
            manual.padAt(5000)!=1) return 293;
        if (!manual.removeMarker(1) || manual.count!=4 || manual.edges[1]!=11025 ||
            !manual.reverse[2] || manual.start(2)!=4000 || manual.removeMarker(0)) return 294;
        manual.pitchSemitones=12;
        manual.slice(bgp::ChopMode::sixteenths,16,120.);
        if (manual.pitchRatio()!=2. || manual.edges[1]!=11025) return 304;
        manual.pitchSemitones=0;
        manual.source.mono.assign(44100*10,0.);
        manual.slice(bgp::ChopMode::twoBar,16,120.);
        if (manual.count!=3 || manual.edges[1]!=44100*4) return 305;
        manual.source.mono.assign(44100,0.);
        for (const int start:{4410,22050})
            for (int i=0;i<4410;++i) manual.source.mono[size_t(start+i)]=.7f*std::exp(-i/1200.f);
        manual.slice(bgp::ChopMode::oneShots,8,120.);
        if (manual.count!=2 || manual.start(0)<4000 || manual.start(1)<21000 ||
            manual.padAt(18000)!=-1) return 306;
        const auto attack=manual.start(0);
        manual.slice(bgp::ChopMode::tails,8,120.);
        if (manual.count!=2 || manual.start(0)<=attack || manual.end(0)>=22050) return 307;

    }
    if (!click("SAMPLE CHOPS")) return 154;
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
        || firstChop->getWidth() != firstChop->getHeight() || firstChop->getY() <= fifthChop->getY()) return 157;
    chopCount->setSelectedId(4, juce::dontSendNotification);
    if (!click("GENERATE CHOPS") || fifthChop->isEnabled()) return 158;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, juce::uint8(127)),83);
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,83) != 0 || audio.getSample(0,90) >= -0.01f) return 155;
    midi.clear();
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256) != 0) return 156;
    std::cout << "Sample Chops grid, transient detection, AIFF drop, and MIDI-triggered playback verified\n";
    {
        using namespace juce;
        auto sampler=std::unique_ptr<AudioProcessor>(createHitmakerStudio(19,"Chop Deck slicing test"));
        std::unique_ptr<AudioProcessorEditor> window(detailedEditor(*sampler));
        auto* target=dynamic_cast<FileDragAndDropTarget*>(window.get());
        if (!target) return 295;
        target->filesDropped({aiff.getFullPathName()},500,600);
        Component* slicer=nullptr;
        for (auto* component:window->getChildren())
            if (component->getName()=="Sample slicer") slicer=component;
        if (!slicer || !slicer->isVisible()) return 296;
        ComboBox* method=nullptr;
        Button* undo=nullptr;
        Button* merge=nullptr;
        Button* match=nullptr;
        Button* autoChop=nullptr;
        Slider* sourceTempo=nullptr;
        for (auto* control:slicer->getChildren()) {
            if (control->getName()=="Slice method") method=dynamic_cast<ComboBox*>(control);
            if (control->getName()=="Source tempo") sourceTempo=dynamic_cast<Slider*>(control);
            if (auto* button=dynamic_cast<Button*>(control)) {
                if (button->getButtonText()=="Undo Slice Edit") undo=button;
                if (button->getButtonText()=="Merge Left") merge=button;
                if (button->getButtonText()=="Match BPM") match=button;
                if (button->getButtonText()=="Auto Chop") autoChop=button;
            }
        }
        if (!method || !undo || !merge || !match || !autoChop || !sourceTempo || method->getNumItems()!=15) return 297;
        const auto snapshot=[&] {
            MemoryBlock bytes;
            sampler->getStateInformation(bytes);
            return AudioProcessor::getXmlFromBinary(bytes.getData(),int(bytes.getSize()));
        };
        if (snapshot()->getIntAttribute("sliceCount")!=8) return 298;
        window->setBoundsConstrained({0,0,800,500});
        const Point<float> position{float(slicer->getWidth())*.19f,float(slicer->getHeight())*.55f};
        const auto now=Time::getCurrentTime();
        const MouseEvent doubleClick(Desktop::getInstance().getMainMouseSource(),position,
            ModifierKeys::leftButtonModifier,0,0,0,0,0,slicer,slicer,now,position,now,2,false);
        slicer->mouseDoubleClick(doubleClick);
        const auto split=snapshot();
        if (split->getIntAttribute("sliceCount")!=9 || split->getIntAttribute("sliceMode")!=int(bgp::ChopMode::manual) ||
            !undo->isEnabled() || !merge->isEnabled()) return 299;
        undo->onClick();
        if (snapshot()->getIntAttribute("sliceCount")!=8) return 300;
        slicer->mouseDoubleClick(doubleClick);
        merge->onClick();
        if (snapshot()->getIntAttribute("sliceCount")!=8) return 301;
        sourceTempo->setValue(91,sendNotificationSync);
        match->setToggleState(true,sendNotificationSync);
        method->setSelectedId(int(bgp::ChopMode::beats)+1,sendNotificationSync);
        autoChop->onClick();
        const auto matched=snapshot();
        if (matched->getIntAttribute("sliceSourceBpm")!=91 ||
            matched->getDoubleAttribute("sliceGridBpm")!=91.) return 303;
        MemoryBlock saved;
        AudioProcessor::copyXmlToBinary(*split,saved);
        auto reopened=std::unique_ptr<AudioProcessor>(createHitmakerStudio(19,"Chop Deck slice recall"));
        reopened->setStateInformation(saved.getData(),int(saved.getSize()));
        MemoryBlock recalled;
        reopened->getStateInformation(recalled);
        const auto state=AudioProcessor::getXmlFromBinary(recalled.getData(),int(recalled.getSize()));
        if (!state || state->getIntAttribute("sliceCount")!=9 ||
            state->getIntAttribute("sliceEdge2")!=split->getIntAttribute("sliceEdge2") ||
            state->getIntAttribute("sliceRequested")!=8) return 302;
        TemporaryFile flipSource(".wav");
        std::unique_ptr<OutputStream> flipStream=flipSource.getFile().createOutputStream();
        WavAudioFormat format;
        auto flipWriter=format.createWriterFor(flipStream,AudioFormatWriterOptions{}
            .withSampleRate(48000).withNumChannels(1).withBitsPerSample(16));
        if (!flipWriter) return 308;
        AudioBuffer<float> source(1,48000);
        for (int i=0;i<source.getNumSamples();++i)
            source.setSample(0,i,.3f*std::sin(i*(i<24000 ? .051f : .077f)));
        if (!flipWriter->writeFromAudioSampleBuffer(source,0,source.getNumSamples())) return 309;
        flipWriter.reset();
        target->filesDropped({flipSource.getFile().getFullPathName()},500,600);
        const auto find=[](auto&& self,Component& parent,const String& name) -> Button* {
            for (auto* child:parent.getChildren()) {
                if (!child->isVisible() || child->getBounds().isEmpty()) continue;
                if (auto* button=dynamic_cast<Button*>(child); button && button->getButtonText()==name) return button;
                if (auto* nested=self(self,*child,name)) return nested;
            }
            return nullptr;
        };
        auto* flipTab=find(find,*window,"LOOP FLIP");
        auto* deckGenerate=find(find,*window,"GENERATE CHOPS");
        auto* deckPlay=find(find,*window,"Play");
        auto* deckStop=find(find,*window,"Stop");
        if (!flipTab || !deckGenerate || !deckPlay || !deckStop) return 310;
        flipTab->onClick();
        if (deckGenerate->getButtonText()!="GENERATE FLIP" || method->isVisible()) return 315;
        auto* playFlip=find(find,*slicer,"Play Flip");
        if (!playFlip) return 311;
        sampler->prepareToPlay(48000,512);
        deckGenerate->onClick();
        AudioBuffer<float> preview(2,512);
        MidiBuffer noMidi;
        sampler->processBlock(preview,noMidi);
        if (preview.getMagnitude(0,512)>0.f) return 312;
        const auto playbackPeak=[&] {
            float peak=0;
            for (int block=0;block<188;++block) {
                sampler->processBlock(preview,noMidi);
                peak=std::max(peak,preview.getMagnitude(0,512));
            }
            return peak;
        };
        deckPlay->onClick();
        const auto deckPeak=playbackPeak();
        playFlip->onClick();
        const auto flipPeak=playbackPeak();
        if (deckPeak<.02f || std::abs(deckPeak-flipPeak)>1.e-6f) {
            std::cerr<<"Loop Flip preview mismatch: deck="<<deckPeak<<" tab="<<flipPeak<<'\n';
            return 313;
        }
        playFlip->onClick();
        deckStop->onClick();
        sampler->processBlock(preview,noMidi);
        if (preview.getMagnitude(0,512)>0.f) return 314;
        auto* samplerTab=find(find,*window,"SAMPLE CHOPS");
        if (!samplerTab) return 316;
        samplerTab->onClick();
        if (!method->isVisible() || playFlip->isShowing() || deckGenerate->getButtonText()!="GENERATE CHOPS") return 317;
        const auto controllerState=snapshot();
        controllerState->setAttribute("controllerProfile",bgp::kompleteKontrolProfile);
        controllerState->setAttribute("controllerFirstPad",60);
        MemoryBlock controllerData;
        AudioProcessor::copyXmlToBinary(*controllerState,controllerData);
        sampler->setStateInformation(controllerData.getData(),int(controllerData.getSize()));
        noMidi.addEvent(MidiMessage::noteOn(1,60,uint8(110)),23);
        sampler->processBlock(preview,noMidi);
        if (preview.getMagnitude(0,23)>0.f || preview.getMagnitude(23,489)<.02f) return 326;

    }

    const auto findButton=[](juce::Component& parent,const juce::String& label) -> juce::Button* {
        const auto search=[&](auto&& self,juce::Component& component) -> juce::Button* {
            if (!component.isVisible()) return nullptr;
            if (auto* button=dynamic_cast<juce::Button*>(&component); button && button->getButtonText()==label)
                return button;
            for (auto* child:component.getChildren())
                if (auto* found=self(self,*child)) return found;
            return nullptr;
        };
        for (auto* child:parent.getChildren())
            if (auto* found=search(search,*child)) return found;
        return nullptr;
    };
    const auto flipFixture=directory.getChildFile("Loop Flip reference.wav");
    {
        std::unique_ptr<juce::OutputStream> stream=flipFixture.createOutputStream();
        juce::WavAudioFormat format;
        auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(1).withBitsPerSample(16));
        juce::AudioBuffer<float> loop(1,88200);
        for (int i=0;i<loop.getNumSamples();++i) {
            const auto decay=std::exp(-4.0*(i%5512)/5512);
            loop.setSample(0,i,float(.65*decay*std::sin(i*.031)));
        }
        if (!writer || !writer->writeFromAudioSampleBuffer(loop,0,loop.getNumSamples())) return 211;
    }
    drag->filesDropped({flipFixture.getFullPathName()},500,600);
    auto* openFlip=findButton(*editor,"Loop Flip");
    if (!openFlip || !openFlip->isEnabled()) return 211;
    openFlip->onClick();
    auto* playFlip=findButton(*editor,"Play Flip");
    auto* stopFlip=findButton(*editor,"Stop");
    auto* closeFlip=findButton(*editor,"Sampler");
    if (!playFlip || !stopFlip || !closeFlip) return 212;
    playFlip->onClick();
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<.001f) return 213;
    closeFlip->onClick();
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return 214;

    if (!click("HOME") || !drag->isInterestedInFileDrag({aiff.getFullPathName()})) return 34;
    drag->filesDropped({aiff.getFullPathName()},115,925);
    juce::Slider* bpm=nullptr;
    juce::ComboBox* output=nullptr;
    for (auto* component : editor->getChildren()) {
        if (component->getName()=="Sample BPM") bpm=dynamic_cast<juce::Slider*>(component);
        if (component->getName()=="Sample output") output=dynamic_cast<juce::ComboBox*>(component);
    }
    if (!bpm || !output) return 35;
    bpm->setValue(127,juce::dontSendNotification);
    const int sampleRoles[]={bgp::melody,bgp::bass,bgp::drums};
    for (int i=0;i<3;++i) {
        output->setSelectedId(i+1,juce::dontSendNotification);
        if (!click("Generate from sample")) return 36;
        plugin->getStateInformation(state);
        xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!xml || xml->getIntAttribute("tempo")!=127 || xml->getNumChildElements()==0) return 37;
        int matching=0;
        for (auto* child : xml->getChildIterator())
            if (child->getIntAttribute("role")==sampleRoles[i]) ++matching;
        if (!matching || xml->getIntAttribute("mask")!=int(bgp::roleBit(sampleRoles[i]))) return 38;
    }
    const auto midiReference=directory.getChildFile("Reference rhythm.mid");
    bgp::Settings referenceSettings;
    referenceSettings.tempo=132;
    const bgp::Pattern referenceNotes{{0,2,55,116,bgp::melody},{3,1,58,51,bgp::melody},{6,1,55,85,bgp::melody}};
    if (!bgp::exportMidi(std::filesystem::u8path(midiReference.getFullPathName().toStdString()),referenceSettings,referenceNotes) ||
        !drag->isInterestedInFileDrag({midiReference.getFullPathName()})) return 228;
    {
        auto bass=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(6,"HITMAKER UnderTone"));
        auto bassEditor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*bass));
        auto* dropTarget=dynamic_cast<juce::FileDragAndDropTarget*>(bassEditor.get());
        juce::ComboBox* referenceMode=nullptr;
        for (auto* child:bassEditor->getChildren())
            if (child->getName()=="Bass from reference mode") referenceMode=dynamic_cast<juce::ComboBox*>(child);
        if (!dropTarget || !referenceMode) return 216;
        referenceMode->setSelectedId(1,juce::dontSendNotification);
        dropTarget->filesDropped({midiReference.getFullPathName()},115,925);
        juce::MemoryBlock bassState;
        bass->getStateInformation(bassState);
        const auto patch=juce::AudioProcessor::getXmlFromBinary(bassState.getData(),int(bassState.getSize()));
        if (!patch || patch->getIntAttribute("tempo")!=132) return 217;
        auto* first=patch->getFirstChildElement();
        if (!first || first->getIntAttribute("role")!=bgp::bass || first->getIntAttribute("pitch")!=31) return 218;
    }
    drag->filesDropped({midiReference.getFullPathName()},115,925);
    if (int(bpm->getValue())!=132) return 229;
    output->setSelectedId(4,juce::dontSendNotification);
    if (!click("Generate from sample")) return 230;
    plugin->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || xml->getIntAttribute("mask")!=int(bgp::roleBit(bgp::percussion))) return 231;
    for (const auto& suggestion : {std::pair{5,bgp::chords},std::pair{6,bgp::melody}}) {
        output->setSelectedId(suggestion.first,juce::dontSendNotification);
        if (!click("Generate from sample")) return 241;
        plugin->getStateInformation(state);
        xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!xml || xml->getIntAttribute("mask")!=int(bgp::roleBit(suggestion.second))) return 242;
        int notes=0;
        for (auto* child : xml->getChildIterator())
            if (child->getIntAttribute("role")==suggestion.second)
                ++notes;
        if (notes<3) return 243;
    }
    std::cout << "Sample-based chord and arpeggio suggestions verified\n";
    for (const auto* label : {"DRAG MIDI","DRAG AUDIO"}) {
        bool located=false;
        for (auto* item : editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(item); button && button->getButtonText()==label)
                located=button->isVisible() && button->getY()>editor->getHeight()*.88;
        if (!located) return 232;
    }
    std::cout << "Sample drop and BPM-driven melody, bass, and drum generation passed\n";
    if (!click("HOME")) return 106;
    juce::TextButton* bellButton=nullptr;
    for (auto* child:editor->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="GENERATE MIDI")
            bellButton=button;
    if (!bellButton || !bellButton->isVisible() || !bellButton->isEnabled()) return 107;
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
    if (redPixels<width*height/8) return 108;
    std::cout << "Ringside Generate bell coverage and usability verified\n";
    if (auto screenshot=juce::SystemStats::getEnvironmentVariable("BGP_EDITOR_PREVIEW",{}); screenshot.isNotEmpty()) {
        for (auto* component : editor->getChildren()) {
            if (component->getName()=="Genre") dynamic_cast<juce::ComboBox*>(component)->setSelectedId(2,juce::sendNotificationSync);
            if (component->getName()=="Scale") dynamic_cast<juce::ComboBox*>(component)->setSelectedId(2,juce::dontSendNotification);
            if (component->getName()=="Bars") dynamic_cast<juce::Slider*>(component)->setValue(8,juce::dontSendNotification);
        }
        if (!click("HOME") || !click("GENERATE MIDI")) return 39;
        output->setSelectedId(1,juce::dontSendNotification);
        const auto image=editor->createComponentSnapshot(editor->getLocalBounds());
        auto file=juce::File(screenshot);
        if (file.existsAsFile() && !file.deleteFile()) return 40;
        auto stream=file.createOutputStream();
        juce::PNGImageFormat png;
        if (!stream || !png.writeImageToStream(image,*stream)) return 41;
    }
    if (auto frames=juce::SystemStats::getEnvironmentVariable("BGP_EDITOR_ANIMATION",{}); frames.isNotEmpty()) {
        juce::TextButton* generator=nullptr;
        for (auto* component : editor->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(component);
                button && button->getButtonText()=="GENERATE MIDI") generator=button;
        if (!generator || !click("HOME") || !click("GENERATE MIDI")) return 42;
        juce::File directory(frames);
        if (directory.createDirectory().failed()) return 43;
        juce::PNGImageFormat png;
        for (int n=0;n<26;++n) {
            const auto region=generator->getBounds().expanded(10,6);
            auto frame=editor->createComponentSnapshot(region);
            auto file=directory.getChildFile("frame-"+juce::String(n).paddedLeft('0',2)+".png");
            if (file.existsAsFile() && !file.deleteFile()) return 44;
            auto stream=file.createOutputStream();
            if (!stream || !png.writeImageToStream(frame,*stream)) return 45;
            juce::Thread::sleep(12);
        }
    }
    if (auto archive=juce::SystemStats::getEnvironmentVariable("BGP_VERIFY_FACTORY_ARCHIVE",{}); archive.isNotEmpty()) {
        const auto destination=directory.getChildFile("install-destination");
        if (destination.createDirectory().failed()) return 98;
        const auto result=bgp::Library::installFactoryArchive(juce::File(archive),destination);
        if (result.failed()) {
            std::cerr << result.getErrorMessage() << '\n';
            return 99;
        }
        const auto installedKits=bgp::Library::scan(destination.getChildFile("Factory Sound Library")).size();
        if ((installedKits!=200 && installedKits!=207 && installedKits!=211)
            || bgp::Library::installFactoryArchive(juce::File(archive),destination).wasOk()) return 100;
        std::cout << "Official factory archive installed, decoded, and existing library protected\n";
    }
    if (auto factoryRoot = juce::SystemStats::getEnvironmentVariable("BGP_VERIFY_FACTORY_ROOT",{}); factoryRoot.isNotEmpty()) {
        auto factory = bgp::Library::scan(juce::File(factoryRoot));
        if (factory.size() != 200) return 25;
        for (const auto& entry : factory)
            if (!library.readKit(entry.directory,error)) return 26;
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
    const bgp::Settings playbackSettings;
    const auto mix=bgp::mixFor(playbackSettings);
    auto matches=[&](unsigned mask) {
        for (int i=0;i<256;++i) {
            double expected=0;
            for (int role=0;role<bgp::tracks;++role)
                if (mask & bgp::roleBit(role))
                    expected+=bgp::renderVoice(playbackSettings,role,pitches[role],i/48000.0,0,80.0/127,48000)*mix[role][0];
            if (std::abs(audio.getSample(0,i)-expected)>0.00002) return false;
        }
        return true;
    };
    const char* tabs[]={"MIDI / PIANO ROLL","DRUM GEN","PERCUSSION","SYNTH"};
    const unsigned masks[]={bgp::midiRoles,bgp::roleBit(bgp::drums),bgp::roleBit(bgp::percussion),bgp::roleBit(bgp::synth)};
    for (int i=0;i<4;++i) {
        if (!routeClick(tabs[i])) return 46;
        routed->processBlock(audio,midi);
        if (!matches(0)) return 47;
        if (!routeClick("Play")) return 48;
        routed->processBlock(audio,midi);
        if (!matches(masks[i])) return 49;
    }
    if (!routeClick("Stop") || routeClick("Play All") || !routeClick("LIGHT BEAT") || routeClick("Play All")
        || !routeClick("Play")) return 50;
    routed->processBlock(audio,midi);
    if (!matches(bgp::midiRoles) || !routeClick("ALL TOGETHER") || !routeClick("Play All")) return 195;
    routed->processBlock(audio,midi);
    if (!matches(bgp::allRoles)) return 51;
    if (!routeClick("EFFECTS") || !routeClick("Enable Synth Effects") || !routeClick("Play")) return 52;
    routed->processBlock(audio,midi);
    if (matches(bgp::roleBit(bgp::synth)) || audio.getMagnitude(0,256)<0.001f) return 53;
    if (!routeClick("DRUM GEN") || !routeClick("Play")) return 54;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return 55;
    if (!routeClick("PERCUSSION") || !routeClick("Play")) return 62;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::percussion))) return 63;
    if (!routeClick("MIDI / PIANO ROLL") || !routeClick("Play")) return 64;
    routed->processBlock(audio,midi);
    if (!matches(bgp::midiRoles)) return 65;
    if (!routeClick("EFFECTS") || !routeClick("Enable Synth Effects") || !routeClick("Play")) return 66;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::synth))) return 67;
    if (!routeClick("Audition Drums")) return 68;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return 69;
    juce::Slider* drumDrive=nullptr;
    juce::Slider* drumTone=nullptr;
    for (auto* component:routedEditor->getChildren()) {
        if (component->getName()=="Drum drive") drumDrive=dynamic_cast<juce::Slider*>(component);
        if (component->getName()=="Drum tone") drumTone=dynamic_cast<juce::Slider*>(component);
    }
    if (!drumDrive || !drumTone) return 70;
    drumDrive->setValue(78,juce::sendNotificationSync);
    drumTone->setValue(42,juce::sendNotificationSync);
    if (!routeClick("Stop") || !routeClick("Audition Drums")) return 71;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return 72;
    if (!routeClick("Enable Drum Effects") || !routeClick("Stop") || !routeClick("Audition Drums")) return 73;
    routed->processBlock(audio,midi);
    if (matches(bgp::roleBit(bgp::drums)) || audio.getMagnitude(0,256)<0.001f) return 74;
    bgp::ChannelEffects modeledDrums;
    modeledDrums.configure(true,78,42,48000);
    for (int i=0;i<256;++i) {
        const auto dry=bgp::voice(bgp::drums,36,i/48000.0,0,80.0/127,0,-1);
        const auto wet=modeledDrums.process({dry*mix[bgp::drums][0],dry*mix[bgp::drums][1]});
        if (std::abs(audio.getSample(0,i)-wet[0])>0.00002) return 75;
    }
    if (!routeClick("PERCUSSION") || !routeClick("Play")) return 76;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::percussion))) return 77;
    if (!routeClick("EFFECTS") || !routeClick("Play")) return 78;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::synth))) return 79;
    if (!routeClick("Enable Drum Effects") || !routeClick("Audition Drums")) return 80;
    routed->processBlock(audio,midi);
    if (!matches(bgp::roleBit(bgp::drums))) return 81;
    std::cout << "Drum effect opt-in, Drive and Tone, and isolated output verified\n";
    if (!routeClick("SYNTH") || !routeClick("Preview Preset")) return 56;
    juce::AudioBuffer<float> originalPreview(2,256), regeneratedPreview(2,256);
    juce::MidiBuffer previewMidi;
    routed->processBlock(originalPreview,previewMidi);
    if (!routeClick("Regenerate Sound")) return 56;
    routed->processBlock(regeneratedPreview,previewMidi);
    if (originalPreview.getMagnitude(0,256)<0.0001f || regeneratedPreview.getMagnitude(0,256)<0.0001f) return 57;
    double previewDifference=0;
    for (int sample=0;sample<256;++sample)
        previewDifference+=std::abs(originalPreview.getSample(0,sample)-regeneratedPreview.getSample(0,sample));
    if (previewDifference<0.01) return 57;
    routed->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || xml->getIntAttribute("synthSound")!=0 || xml->getIntAttribute("synthVariation")!=1) return 57;
    if (!routeClick("Play")) return 101;
    routed->processBlock(audio,midi);
    if (matches(bgp::roleBit(bgp::synth)) || audio.getMagnitude(0,256)<0.001f) return 102;
    for (auto* note:xml->getChildIterator())
        if (note->getIntAttribute("step")!=0 || note->getIntAttribute("pitch")!=pitches[note->getIntAttribute("role")])
            return 58;
    if (!routeClick("MIDI / PIANO ROLL") || !routeClick("REGEN MIDI")) return 59;
    routed->getStateInformation(state);
    xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || xml->getIntAttribute("key")!=3 || xml->getIntAttribute("scale")!=1
        || xml->getIntAttribute("synthSound")!=0 || xml->getIntAttribute("synthVariation")!=1) return 60;
    for (auto* note:xml->getChildIterator()) {
        const auto role=note->getIntAttribute("role");
        const auto step=(bgp::midiRoles & bgp::roleBit(role)) ? 16 : 0;
        if (note->getIntAttribute("step")!=step || note->getIntAttribute("pitch")!=pitches[role]) return 61;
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
    if (!routeClick("LIGHT BEAT") || routeClick("REGEN MIDI") || !routeClick("GENERATE FULL BEAT"))
        return 81;
    auto full=arrangement();
    for (int role=0;role<bgp::tracks;++role)
        if (section(*full,bgp::roleBit(role)).isEmpty()) return 82;
    if (!routeClick("REGEN FULL BEAT") || section(*full,bgp::allRoles)==section(*arrangement(),bgp::allRoles))
        return 83;
    const char* editButtons[]={"Edit MIDI","Edit Drums","Edit Percussion","Edit Synth"};
    const char* sectionActions[]={"REGEN MIDI","REGEN DRUMS","REGEN PERCUSSION","GENERATE SYNTH"};
    for (int i=0;i<4;++i) {
        if (!routeClick("LIGHT BEAT")) return 84;
        auto before=arrangement();
        if (!routeClick(editButtons[i]) || routeClick("REGEN FULL BEAT") || !routeClick(sectionActions[i]))
            return 85;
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
            return 86;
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
    if (!routeClick("DRUM GEN")) return 109;
    const auto drumMask=bgp::roleBit(bgp::drums);
    const auto baselineDrums=arrangement();
    auto previous=section(*baselineDrums,drumMask);
    for (int i=0;i<5;++i) {
        if (!routeClick("GENERATE DRUMS")) return 110;
        const auto updated=arrangement();
        const auto pattern=section(*updated,drumMask);
        if (pattern.isEmpty() || pattern==previous
            || section(*updated,bgp::allRoles & ~drumMask)!=section(*baselineDrums,bgp::allRoles & ~drumMask))
            return 111;
        previous=pattern;
    }
    juce::ComboBox* drumSound=nullptr;
    juce::Component* drumGrid=nullptr;
    for (auto* member:routedEditor->getChildren()) {
        if (member->getName()=="Drum Sound") drumSound=dynamic_cast<juce::ComboBox*>(member);
        if (member->getName()=="Drum Sequencer") drumGrid=member;
    }
    if (!drumSound || !drumGrid || !drumGrid->isVisible()) return 112;
    drumSound->setSelectedId(2,juce::sendNotificationSync);
    const auto soundChange=arrangement();
    if (soundChange->getIntAttribute("drumSound")!=1 || section(*soundChange,drumMask)!=previous) return 113;
    const auto time=juce::Time::getCurrentTime();
    const juce::Point<float> cell{float(drumGrid->getWidth()-65),float(drumGrid->getHeight()-6)};
    drumGrid->mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),
        cell,juce::ModifierKeys::leftButtonModifier,0,0,0,0,0,drumGrid,drumGrid,time,cell,time,1,false));
    if (section(*arrangement(),drumMask)==previous || !routeClick("Undo")
        || section(*arrangement(),drumMask)!=previous || !shot("drum-sequencer.png")) return 114;
    if (!routeClick("DRUM MACHINE")) return 115;
    juce::ComboBox* hatVoice=nullptr;
    juce::ComboBox* hatRhythm=nullptr;
    for (auto* control:routedEditor->getChildren()) {
        if (control->getName()=="Hi-hat Type") hatVoice=dynamic_cast<juce::ComboBox*>(control);
        if (control->getName()=="Hi-hat Rhythm") hatRhythm=dynamic_cast<juce::ComboBox*>(control);
    }
    if (!hatVoice || hatVoice->getNumItems()!=11 || !hatRhythm || !routeClick("Hi Hat Maker")
        || !hatVoice->isVisible() || !hatRhythm->isVisible()) return 116;
    bool hatMidiDrag=false,hatWavDrag=false;
    for (auto* control:routedEditor->getChildren()) {
        auto* button=dynamic_cast<juce::TextButton*>(control);
        if (!button || !button->isVisible()) continue;
        const auto label=button->getButtonText();
        if (button->getTooltip().startsWith("Play pad ") || label=="Generate Drum Kit"
            || label=="DRAG AUDIO" || label=="EXPORT WAV" || label=="Generate Hi-Hats") return 141;
        hatMidiDrag|=label=="DRAG MIDI";
        hatWavDrag|=label=="DRAG WAV";
    }
    if (!hatMidiDrag || !hatWavDrag) return 142;
    hatVoice->setSelectedId(3,juce::dontSendNotification);
    hatRhythm->setSelectedId(4,juce::dontSendNotification);
    const auto beforeHat=arrangement();
    if (!routeClick("GENERATE HI HATS") || !shot("drum-machine-hats.png")) return 117;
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
    if (pedalHats<4 || rest(*beforeHat)!=rest(*afterHat)) return 118;
    if (!routeClick("DRUM GEN") || !routeClick("Drums") || routeClick("Triplet Hats") || !routeClick("GENERATE DRUMS")
        || !shot("drum-gen-triplets.png")) return 119;
    const auto tripletPattern=arrangement();
    int hats=0,kicks=0,snares=0;
    for (auto* n:tripletPattern->getChildIterator()) {
        if (n->getIntAttribute("role")!=bgp::drums) continue;
        const auto pitch=n->getIntAttribute("pitch");
        if (pitch==42) ++hats;
        if (pitch==36) ++kicks;
        if (pitch==38) ++snares;
    }
    if (hats==0 || kicks==0 || snares==0) return 121;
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
    if (!clickLane("Generate Snare")) return 133;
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
        || !routeClick("Undo")) return 134;
    if (!routeClick("DRUM MACHINE")) return 122;
    const char* padLabels[]{"1  Kick","4  Closed Hat","13  Cowbell","16  808"};
    std::array<juce::Rectangle<int>,4> corners;
    int padCount=0;
    for (auto* child:routedEditor->getChildren()) {
        auto* pad=dynamic_cast<juce::TextButton*>(child);
        if (!pad || !pad->isVisible() || !pad->getTooltip().startsWith("Play pad ")) continue;
        ++padCount;
        if (pad->getWidth()!=pad->getHeight()) return 135;
        for (size_t i=0;i<corners.size();++i)
            if (pad->getButtonText()==padLabels[i]) corners[i]=pad->getBounds();
    }
    if (padCount!=16 || corners[0].isEmpty() || corners[3].isEmpty()
        || corners[0].getY()!=corners[1].getY() || corners[2].getY()!=corners[3].getY()
        || corners[0].getX()!=corners[2].getX() || corners[1].getX()!=corners[3].getX()
        || corners[0].getY()<=corners[2].getY() || corners[0].getX()>=corners[1].getX()) return 136;
    if (hatVoice->isVisible() || hatRhythm->isVisible() || !routeClick("Hi Hat Maker")
        || !hatVoice->isVisible() || !hatRhythm->isVisible()) return 123;
    hatVoice->setSelectedId(3,juce::sendNotificationSync);
    hatRhythm->setSelectedId(6,juce::sendNotificationSync);
    if (!routeClick("GENERATE HI HATS") || !shot("drum-machine-triplets.png")) return 123;
    const auto tripletHat=arrangement();
    if (rest(*tripletPattern)!=rest(*tripletHat)) return 124;
    if (!routeClick("DRUM GEN") || !routeClick("Drums") || routeClick("Triplet Hats")
        || hatVoice->isVisible() || hatRhythm->isVisible()) return 125;
    juce::ComboBox* laneBank=nullptr;
    for (auto* member:routedEditor->getChildren())
        if (member->getName()=="Drum Lane Bank") laneBank=dynamic_cast<juce::ComboBox*>(member);
    if (!laneBank || !routeClick("16  808") || laneBank->getSelectedId()!=2
        || !clickLane("Generate 808") || !routeClick("1  Kick") || laneBank->getSelectedId()!=1
        || !clickLane("Generate Closed Hat") || !shot("drum-timeline-rolls.png")) return 140;
    const char* generators[]{"CHORDS","MELODY","HYBRID"};
    const char* firstShots[]{"chords-first.png","melody-first.png","hybrid-first.png"};
    const char* secondShots[]{"chords-variation.png","melody-variation.png","hybrid-variation.png"};
    const unsigned generatorMasks[]{bgp::roleBit(bgp::chords),bgp::roleBit(bgp::melody),7};
    for (int i=0;i<3;++i) {
        if (!routeClick(generators[i]) || !routeClick("GENERATE MIDI") || !shot(firstShots[i])) return 87;
        auto first=arrangement();
        if (!routeClick("VARIATION") || !shot(secondShots[i])) return 88;
        auto second=arrangement();
        if (section(*first,generatorMasks[i])==section(*second,generatorMasks[i])
            || section(*first,bgp::allRoles & ~generatorMasks[i])!=section(*second,bgp::allRoles & ~generatorMasks[i])
            || first->getIntAttribute("key")!=second->getIntAttribute("key")
            || first->getIntAttribute("scale")!=second->getIntAttribute("scale")) return 89;
    }
    if (!routeClick("FLEX") || !routeClick("Drums")) return 90;
    const unsigned flexMask=bgp::midiRoles | bgp::roleBit(bgp::drums);
    auto beforeFlex=arrangement();
    if (!routeClick("GENERATE FLEX") || !shot("flex.png")) return 91;
    auto afterFlex=arrangement();
    if (afterFlex->getIntAttribute("flexMask")!=int(flexMask)
        || afterFlex->getIntAttribute("mask")!=int(flexMask)
        || section(*beforeFlex,bgp::allRoles & ~flexMask)!=section(*afterFlex,bgp::allRoles & ~flexMask)) return 92;
    if (!routeClick("TYPE BEAT")) return 93;
    for (auto* member : routedEditor->getChildren()) {
        if (member->getName()=="Primary style")
            dynamic_cast<juce::ComboBox&>(*member).setSelectedId(4,juce::sendNotificationSync);
        if (member->getName()=="Style blend")
            dynamic_cast<juce::Slider&>(*member).setValue(25,juce::sendNotificationSync);
    }
    if (!routeClick("GENERATE TYPE BEAT") || !shot("type.png")) return 94;
    auto type=arrangement();
    if (type->getIntAttribute("primaryStyle")!=3 || type->getIntAttribute("styleBlend")!=25
        || type->getIntAttribute("mask")!=int(bgp::allRoles)
        || section(*type,bgp::allRoles)==section(*afterFlex,bgp::allRoles)) return 95;
    if (!routeClick("SCALE & THEORY") || !shot("theory.png") || !routeClick("C")) return 96;
    routed->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f
        || section(*type,bgp::allRoles)!=section(*arrangement(),bgp::allRoles)) return 97;
    std::cout << "Chord, melody and hybrid variations, Flex isolation, Type Beat blending and Theory audition passed\n";
    if (!routeClick("HOME") || !routeClick("Play") || !routeClick("FX GENERATOR")) return 103;
    routed->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f) return 104;
    bool returned=false;
    for (auto* layer:routedEditor->getChildren())
        if (layer->isVisible())
            for (auto* child:layer->getChildren())
                if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()=="Back to Studio") {
                    button->onClick();
                    returned=!layer->isVisible();
                }
    if (!returned) return 105;
    bgp::Settings timing;
    timing.tempo=120;
    const bgp::Pattern hits{{1,1,44,110,bgp::drums,40},{2,1,44,110,bgp::drums,80,58},{3,1,44,110,bgp::drums,40,58}};
    const auto midiFile=directory.getChildFile("triplet-timing.mid");
    if (!bgp::exportMidi(std::filesystem::u8path(midiFile.getFullPathName().toStdString()),timing,hits)) return 126;
    juce::MidiFile contents;
    juce::FileInputStream midiInput(midiFile);
    if (!contents.readFrom(midiInput) || contents.getTimeFormat()!=480) return 127;
    const auto* track=contents.getTrack(1+bgp::drums);
    if (!track || track->getEventTime(0)!=160 || track->getEventTime(1)!=280
        || track->getEventTime(2)!=320 || track->getEventTime(3)!=378
        || track->getEventTime(4)!=400 || track->getEventTime(5)!=458) return 128;
    if (!routeClick("DRUM GEN")) return 129;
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
    if (!routeClick("Play")) return 130;
    for (int block=0;block<31;++block) {
        routed->processBlock(audio,midi);
        if (audio.getMagnitude(0,256)!=0.0f) return 131;
    }
    routed->processBlock(audio,midi);
    if (audio.getMagnitude(0,64)!=0.0f || audio.getMagnitude(64,192)<0.001f) return 132;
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
    if (audio.getMagnitude(0,128) != 0 || audio.getMagnitude(128,128) < 0.001f) return 27;
    head.position.setPpqPosition(0.0);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,256) != 0) return 28;
    head.position.setBpm(60);
    head.position.setPpqPosition(20.0 - 64.0 / 48000.0);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,64) != 0 || audio.getMagnitude(64,192) < 0.001f) return 29;
    head.position.setIsPlaying(false);
    hosted->processBlock(audio,midi);
    if (audio.getMagnitude(0,256) != 0) return 30;
    head.position.setIsPlaying(true);
    head.position.setPpqPosition(4.0);
    hosted->processBlock(audio,midi);
    const auto baseline = audio.getMagnitude(0,256);
    auto* master = dynamic_cast<juce::AudioParameterFloat*>(hosted->getParameters()[0]);
    if (!master || baseline < 0.001f) return 31;
    master->setValueNotifyingHost(master->convertTo0to1(-12.0f));
    for (int i = 0; i < 6; ++i) hosted->processBlock(audio,midi);
    if (std::abs(audio.getMagnitude(0,256) / baseline - 0.25119f) > 0.005f) return 32;
    hosted->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!xml || std::abs(xml->getDoubleAttribute("masterVolumeDb") + 12.0) > 0.01) return 33;
    std::cout << "Master volume automation, smoothing, and saved value verified\n";
    auto custom = std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    custom->prepareToPlay(48000,256);
    custom->getStateInformation(state);
    auto patch = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return 159;
    patch->setAttribute("customSynthEnabled",true);
    patch->setAttribute("customSynth"+juce::String(bgp::SynthPatch::lfoDepth),0);
    patch->setAttribute("customSynth"+juce::String(bgp::SynthPatch::attack),1);
    juce::AudioProcessor::copyXmlToBinary(*patch,restored);
    custom->setStateInformation(restored.getData(),int(restored.getSize()));
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1,69,juce::uint8(127)),0);
    custom->processBlock(audio,midi);
    const auto customLevel = audio.getMagnitude(0,256);
    if (customLevel < 0.01f) return 160;
    custom->getStateInformation(state);
    patch = juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || !patch->getBoolAttribute("customSynthEnabled") ||
        patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::attack))!=1) return 161;
    bgp::SynthPatch sharedPatch;
    sharedPatch.enabled = true;
    sharedPatch.values[bgp::SynthPatch::lfoDepth] = 0;
    const auto generated = bgp::voice(bgp::melody,69,0.115,0,1,0,0,0,&sharedPatch,48000);
    if (std::abs(generated-bgp::voice(bgp::synth,69,0.115,0,1,0,0,0,&sharedPatch,48000))>0.000001 ||
        std::abs(generated-bgp::voice(bgp::melody,69,0.115,0,1))<0.0001) return 162;
    sharedPatch.values[bgp::SynthPatch::lfoDepth] = 100;
    if (std::abs(generated-bgp::voice(bgp::melody,69,0.115,0,1,0,0,0,&sharedPatch,48000))<0.0001) return 163;
    const auto renderPatch = [](const bgp::SynthPatch& settings) {
        return settings.render(440,0.115,0,1,48000);
    };
    sharedPatch.values[bgp::SynthPatch::lfoDepth] = 0;
    const auto originalSound = renderPatch(sharedPatch);
    for (const auto control : {bgp::SynthPatch::levelC,bgp::SynthPatch::lfoDepth2,bgp::SynthPatch::lfoDepth3}) {
        auto changed = sharedPatch;
        changed.values[control] = 100;
        if (std::abs(renderPatch(changed)-originalSound)<0.0001) return 164;
    }
    if (patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::levelC),-1)!=0 ||
        patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::lfoDepth2),-1)!=0 ||
        patch->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::lfoDepth3),-1)!=0) return 165;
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
        || synthTab.getY()-midiTab.getBottom()>4 || synthTab.getX()>=pedalsTab.getX()) return 193;
    if (!click("SYNTH")) return 166;
    bool saveSynthPresetVisible=false;
    for (auto* child : editor->getChildren()) {
        auto* button=dynamic_cast<juce::TextButton*>(child);
        if (!button || !button->isVisible()) continue;
        const auto label=button->getButtonText();
        if (label=="Generate from sample" || label=="DRAG MIDI" || label=="DRAG AUDIO"
            || label=="EXPORT MIDI" || label=="EXPORT WAV") return 194;
        if (label=="Save New Unique Preset" && button->getY()>editor->getHeight()*.88)
            saveSynthPresetVisible=true;
    }
    if (!saveSynthPresetVisible) return 194;
    if (const auto path=juce::SystemStats::getEnvironmentVariable("BGP_SYNTH_PREVIEW",{}); path.isNotEmpty()) {
        juce::File file(path);
        file.deleteFile();
        auto stream=file.createOutputStream();
        const auto synth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"HITMAKER Synthesizer"));
        const auto synthEditor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*synth));
        if (!stream || !synthEditor || !juce::PNGImageFormat().writeImageToStream(
            synthEditor->createComponentSnapshot(synthEditor->getLocalBounds()),*stream)) return 194;
    }
    auto* presets = browserByName("Synth preset browser");
    const auto factoryBank=juce::SystemStats::getEnvironmentVariable("BGP_VERIFY_SYNTH_BANK",{});
    const int expectedFactoryPresets=factoryBank=="1" ? 1100 : factoryBank.getIntValue();
    const bool verifyFactoryBank=expectedFactoryPresets>0;
    if (!presets || presets->getListBoxModel()->getNumRows()!=int(bgp::synthPresetNames.size())+expectedFactoryPresets) return 167;
    presets->selectRow(7);
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("synthSound")!=7) return 168;
    juce::ComboBox* bankFilter=nullptr;
    for (auto* child : editor->getChildren())
        if (auto* combo=dynamic_cast<juce::ComboBox*>(child); combo && combo->getName()=="Synth preset category")
            bankFilter=combo;
    if (!bankFilter || !bankFilter->isVisible()) return 248;
    const auto bank=bgp::synthPresetCategory(7);
    bankFilter->setSelectedId(bank+2,juce::sendNotificationSync);
    int bankSize=0;
    for (int i=0;i<int(bgp::synthPresetNames.size());++i)
        if (bgp::synthPresetCategory(i)==bank) ++bankSize;
    if (presets->getListBoxModel()->getNumRows()!=bankSize || !click("Preview Preset")) return 249;
    juce::AudioBuffer<float> presetPreviewAudio(2,256);
    juce::MidiBuffer presetPreviewMidi;
    plugin->processBlock(presetPreviewAudio,presetPreviewMidi);
    if (presetPreviewAudio.getMagnitude(0,256)<=0.00001f) return 250;
    if (verifyFactoryBank) {
        bankFilter->setSelectedId(int(bgp::synthCategoryNames.size())+2,juce::sendNotificationSync);
        if (presets->getListBoxModel()->getNumRows()!=100) return 251;
        presets->selectRow(0);
        plugin->getStateInformation(state);
        const auto installedPatch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!installedPatch || !installedPatch->getBoolAttribute("customSynthEnabled") ||
            !click("Preview Preset")) return 252;
        plugin->processBlock(presetPreviewAudio,presetPreviewMidi);
        if (presetPreviewAudio.getMagnitude(0,256)<=0.00001f) return 253;
    }
    if (!click("HOME") || !browserByName("Genre browser") ||
        browserByName("Genre browser")->getModel()->getNumRows()!=int(bgp::genreNames.size())) return 169;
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
        texture.at(bgp::GranularTexture::duration)[0]!=0) return 170;
    bgp::GranularStack stack;
    stack.layers[0]=texture;
    stack.layers[1]=texture;
    stack.layers[1].pitch=12;
    stack.muted[1]=true;
    const auto mixed=stack.at(0.226);
    if (std::abs(mixed[0]-frozen[0]/3)>0.000001 ||
        std::abs(stack.at(0.226,1)[0]-frozen[0])<0.0001) return 175;
    if (!click("GRANULAR") || !click("GENERATE TEXTURE")) return 171;
    midi.clear();
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return 172;
    drag->filesDropped({aiff.getFullPathName()},500,600);
    if (!click("GENERATE TEXTURE")) return 171;
    for (int i=0;i<20;++i) plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f) return 172;
    if (!click("Stop")) return 173;
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return 174;
    bool hasGranularKeyboard=false;
    for (auto* workspace : editor->getChildren())
        if (workspace->isVisible())
            for (auto* child : workspace->getChildren())
                hasGranularKeyboard |= dynamic_cast<juce::MidiKeyboardComponent*>(child)!=nullptr;
    if (!hasGranularKeyboard ||
        std::abs(stack.at(0.226,-1,12)[0]-mixed[0])<0.0001) return 176;
    midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(112)),32);
    midi.addEvent(juce::MidiMessage::noteOn(1,67,juce::uint8(112)),64);
    plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,32)!=0) return 177;
    midi.clear();
    for (int i=0;i<16;++i) plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)<0.001f) return 178;
    midi.addEvent(juce::MidiMessage::noteOff(1,60),0);
    midi.addEvent(juce::MidiMessage::noteOff(1,67),0);
    plugin->processBlock(audio,midi);
    midi.clear();
    for (int i=0;i<60;++i) plugin->processBlock(audio,midi);
    if (audio.getMagnitude(0,256)!=0) return 179;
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
            if (!std::isfinite(wet[0]) || !std::isfinite(wet[1])) return 180;
            changed+=std::abs(wet[0]-dry);
            output+=std::abs(wet[0]);
        }
        if (changed<1 || output<1) return 181;
    }
    custom->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return 182;
    patch->setAttribute("synthFxWet0",75);
    patch->setAttribute("synthFxOrder0",7);
    patch->setAttribute("synthFxOrder7",0);
    juce::AudioProcessor::copyXmlToBinary(*patch,restored);
    custom->setStateInformation(restored.getData(),int(restored.getSize()));
    custom->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("synthFxWet0")!=75 ||
        patch->getIntAttribute("synthFxOrder0")!=7 || patch->getIntAttribute("synthFxOrder7")!=0) return 183;
    auto routedLayout=plugin->getBusesLayout();
    if (routedLayout.outputBuses.size()!=17) return 184;
    routedLayout.outputBuses.set(1,juce::AudioChannelSet::stereo());
    routedLayout.outputBuses.set(2,juce::AudioChannelSet::stereo());
    if (!plugin->setBusesLayout(routedLayout)) return 185;
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return 186;
    patch->setAttribute("drumOut0",1);
    patch->setAttribute("chopOut0",2);
    juce::AudioProcessor::copyXmlToBinary(*patch,restored);
    plugin->setStateInformation(restored.getData(),int(restored.getSize()));
    juce::AudioBuffer<float> routedAudio(6,256);
    if (!click("DRUM MACHINE") || !click("1  Kick")) return 187;
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)>0.00001f ||
        routedAudio.getMagnitude(2,0,256)<0.001f ||
        routedAudio.getMagnitude(4,0,256)>0.00001f) return 188;
    if (!click("SAMPLE CHOPS")) return 189;
    drag->filesDropped({aiff.getFullPathName()},500,600);
    midi.addEvent(juce::MidiMessage::noteOn(1,36,juce::uint8(127)),0);
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)>0.00001f ||
        routedAudio.getMagnitude(2,0,256)>0.00001f ||
        routedAudio.getMagnitude(4,0,256)<0.001f) return 190;
    routedLayout.outputBuses.set(2,juce::AudioChannelSet::disabled());
    if (!plugin->setBusesLayout(routedLayout)) return 191;
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1,36,juce::uint8(127)),0);
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)<0.001f) return 192;
    midi.clear();
    {
        const auto hipHopFlute=bgp::interpretSoundPrompt("hip hop flute");
        const auto keysPrompt=bgp::interpretSoundPrompt("warm electric keys");
        if (hipHopFlute.first!=bgp::concertFlutePreset || hipHopFlute.second>=0 ||
            !keysPrompt.active()) return 229;
        auto flute=directory.getChildFile("Recorded Instruments").getChildFile("Concert Flute");
        if (flute.createDirectory().failed() ||
            !kit.getChildFile("15 Test.wav").copyFileTo(flute.getChildFile("60.wav"))) return 230;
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
            return 231;
    }
    const auto requested=bgp::interpretSoundPrompt("Trap flute sound with bells!");
    if (!requested.active() || requested.second<0 ||
        juce::String(bgp::synthPresetNames[requested.first])!="Breathy Flute" ||
        juce::String(bgp::synthPresetNames[requested.second])!="Glass Bell" ||
        bgp::interpretSoundPrompt("xyzzy").active()) return 196;
    if (!click("SYNTH") || !click("Sound Prompt")) return 197;
    for (auto* control : editor->getChildren())
        if (control->getName()=="Sound description")
            if (auto* description=dynamic_cast<juce::TextEditor*>(control))
                if (description->isVisible() && description->getWidth()<editor->getWidth()/2)
                    description->setText("Trap flute sound with bells",false);
    if (!click("GENERATE SOUND")) return 198;
    plugin->processBlock(routedAudio,midi);
    if (routedAudio.getMagnitude(0,0,256)<0.0001f) return 199;
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("promptFirst")!=requested.first ||
        patch->getIntAttribute("promptSecond")!=requested.second) return 203;
    const int promptVariation=patch->getIntAttribute("promptVariation");
    if (!click("GENERATE SOUND")) return 222;
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("promptVariation")==promptVariation ||
        patch->getIntAttribute("promptFirst")!=requested.first || patch->getIntAttribute("promptSecond")!=requested.second)
        return 223;
    if (!click("MIXER")) return 204;
    juce::Viewport* console=nullptr;
    for (auto* control : editor->getChildren())
        if (auto* viewport=dynamic_cast<juce::Viewport*>(control); viewport && viewport->isVisible()) console=viewport;
    if (!console || !console->getViewedComponent()) return 205;
    const auto stripCount=[&] {
        int result=0;
        for (auto* strip : console->getViewedComponent()->getChildren()) if (strip->isVisible()) ++result;
        return result;
    };
    if (stripCount()!=16 || !click("Add Channel") || stripCount()!=17) return 206;
    bgp::MixerStrip* firstStrip=nullptr;
    for (auto* control : console->getViewedComponent()->getChildren())
        if (auto* strip=dynamic_cast<bgp::MixerStrip*>(control);
            strip && strip->name.getText()=="Chords") firstStrip=strip;
    if (!firstStrip || !firstStrip->route.isVisible()) return 212;
    firstStrip->route.setToggleState(true,juce::dontSendNotification);
    firstStrip->route.onClick();
    firstStrip->pan.setValue(-100,juce::sendNotificationSync);
    firstStrip->inserts[0].itemDropped({juce::var("mixer-effect:1"),nullptr,{}});
    bool passive=false;
    for (auto* control : editor->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(control);
            button && button->getButtonText()=="MIX THAT HIT") passive=!button->isEnabled();
    if (!passive || firstStrip->inserts[0].getButtonText()!="Distortion") return 213;
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch || patch->getIntAttribute("mixerPadChannels")!=10) return 207;
    if (patch->getIntAttribute("mixer0_insert0")!=1 || !patch->getBoolAttribute("mixer0_group")) return 214;
    bgp::Settings arpSettings;
    const bgp::Pattern chord{{0,16,60,99,bgp::chords},{0,16,64,99,bgp::chords},{0,16,67,99,bgp::chords}};
    const auto arp=bgp::makeArpeggio(arpSettings,chord,bgp::ArpDirection::bounce,bgp::ticksPerTriplet);
    if (arp.size()!=12 || !std::all_of(arp.begin(),arp.end(),[&](auto note) { return bgp::valid(arpSettings,note); }) || arp[0].pitch!=60 ||
        arp[1].pitch!=64 || arp[2].pitch!=67 || arp[3].pitch!=64 ||
        arp[1].startTick()!=bgp::ticksPerTriplet) return 208;
    if (!click("MIDI / PIANO ROLL")) return 209;
    for (auto* control : editor->getChildren())
        if (control->getName()=="Arp source")
            if (auto* source=dynamic_cast<juce::ComboBox*>(control)) source->setSelectedId(2,juce::dontSendNotification);
    if (!click("GENERATE ARP")) return 209;
    plugin->getStateInformation(state);
    patch=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
    if (!patch) return 210;
    bool hasArp=false;
    for (auto* note : patch->getChildIterator())
        if (note->getIntAttribute("role")==bgp::melody && note->getIntAttribute("gateTicks")>0) hasArp=true;
    if (!hasArp) return 211;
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
    if (!clickArp("GENERATE ARP")) return 218;
    auto dedicatedState=readArp();
    if (!dedicatedState) return 218;
    const auto initialArp=arpPhrase(*dedicatedState);
    const int arpKey=dedicatedState->getIntAttribute("key");
    const int arpScale=dedicatedState->getIntAttribute("scale");
    if (initialArp.empty() || !clickArp("REGEN ARP")) return 219;
    dedicatedState=readArp();
    if (!dedicatedState || dedicatedState->getIntAttribute("key")!=arpKey ||
        dedicatedState->getIntAttribute("scale")!=arpScale) return 220;
    if (const auto next=arpPhrase(*dedicatedState); next.empty() || next==initialArp) return 221;
    for (int bars : {8,4}) {
        if (!clickArp(juce::String(bars)+" Bars") || !clickArp("GENERATE ARP")) return 281;
        auto updated=readArp();
        if (!updated || updated->getIntAttribute("bars")!=bars) return 282;
        const auto notes=arpPhrase(*updated);
        if (notes.empty() || std::get<0>(notes.back())<(bars-1)*bgp::stepsPerBar ||
            std::get<0>(notes.back())>=bars*bgp::stepsPerBar) return 283;
    }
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
        muted[1]!=0 || std::abs(wet[0]-groupedSignal[0])<0.001f) return 215;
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
        if (!chords->producesMidi() || output.isEmpty() || signal.getMagnitude(0,0,256)!=0) return 216;
        synth->processBlock(signal,output);
        if (signal.getMagnitude(0,0,256)<0.001f) return 217;
        output.clear();
        for (auto* control : chordEditor->getChildren())
            if (auto* button=dynamic_cast<juce::Button*>(control); button && button->getButtonText()=="Stop")
                button->onClick();
        chords->processBlock(signal,output);
        if (output.isEmpty()) return 218;
        bgp::Settings harmony;
        harmony.key=5;
        harmony.tempo=124;
        bgp::Pattern notes{{0,16,53,96,bgp::chords},{0,16,57,96,bgp::chords}};
        const auto group=juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getNonexistentChildFile("hitmaker-suite-test",".xml");
        if (!bgp::SuiteLink::send(group,harmony,notes)) return 219;
        const auto context=bgp::SuiteLink::receive(group);
        group.deleteFile();
        if (!context || context->settings.key!=5 || context->settings.tempo!=124 || context->chords.size()!=2) return 220;
        bgp::Pattern bass{{0,4,36,96,bgp::bass}};
        context->fitPattern(bass);
        if (bass.front().pitch!=41 || !context->matches(*context)) return 221;
        auto different=*context;
        ++different.chords[0].pitch;
        if (context->matches(different)) return 222;
        bgp::Settings follower;
        context->applyContext(follower);
        if (follower.key!=5 || follower.tempo!=124) return 223;
        bgp::Pattern melody{{0,4,54,96,bgp::melody},{1,3,54,96,bgp::melody}};
        context->fitPattern(melody);
        if (melody[0].pitch!=53 || melody[1].pitch!=54) return 224;
    }
    {
        std::unique_ptr<juce::AudioProcessor> leader(createHitmakerStudio(1,"Chords Auto Link Test"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*leader));
        auto* drop=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
        if (!drop) return 250;
        juce::TemporaryFile midi(".mid");
        bgp::Settings source;
        source.tempo=122;
        source.bars=4;
        bgp::Pattern progression{
            {0,1,53,101,bgp::chords,12,2200}, {0,1,57,91,bgp::chords,32,2180},
            {16,1,55,97,bgp::chords,60,3300}, {16,1,58,94,bgp::chords,80,3280}
        };
        if (!bgp::exportMidi(std::filesystem::u8path(midi.getFile().getFullPathName().toStdString()),
                             source,progression)) return 251;
        juce::StringArray paths{midi.getFile().getFullPathName()};
        if (!drop->isInterestedInFileDrag(paths)) return 252;
        drop->filesDropped(paths,0,0);
        editor.reset();
        const auto tick=[] {
            juce::Thread::sleep(250);
            juce::Timer::callPendingTimersSynchronously();
        };
        tick();
        const auto shared=bgp::SuiteLink::receive(bgp::SuiteLink::automaticLocation());
        if (!shared || shared->settings.bars!=4 || shared->settings.tempo!=122 ||
            shared->chords.size()!=progression.size() || shared->chords.front().startTick()!=12 ||
            shared->chords.front().durationTicks()!=2200) {
            if (shared && !shared->chords.empty())
                std::cerr << "Imported chord link: " << shared->settings.bars << " bars, "
                          << shared->settings.tempo << " BPM, " << shared->chords.size() << " notes, first start "
                          << shared->chords.front().startTick() << ", gate " << shared->chords.front().durationTicks() << '\n';
            else std::cerr << "Chord leader did not publish a progression\n";
            return 253;
        }
        std::unique_ptr<juce::AudioProcessor> secondLeader(createHitmakerStudio(1,"Second Chords"));
        std::vector<std::unique_ptr<juce::AudioProcessor>> followers;
        for (int workspace:{102,2,6,11})
            followers.emplace_back(createHitmakerStudio(workspace,"Auto Link Follower"));
        tick();
        for (const auto& follower:followers) {
            juce::MemoryBlock data;
            follower->getStateInformation(data);
            const auto xml=juce::AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
            if (!xml || xml->getIntAttribute("tempo")!=122 || xml->getIntAttribute("bars")!=4 ||
                xml->getIntAttribute("key")!=shared->settings.key) return 254;
        }
        secondLeader.reset();
        leader.reset();
        if (bgp::SuiteLink::automaticLocation().existsAsFile()) return 255;
    }
    if (const auto folder=juce::SystemStats::getEnvironmentVariable("BGP_SUITE_PROMO",{}); folder.isNotEmpty()) {
        const auto output=juce::File(folder);
        const auto press=[](juce::Component& root,const juce::String& label,bool prefix=false) {
            const auto visit=[&](auto&& self,juce::Component& component) -> bool {
                for (auto* child:component.getChildren()) {
                    if (!child->isVisible() || child->getBounds().isEmpty()) continue;
                    if (auto* button=dynamic_cast<juce::Button*>(child); button && button->isEnabled() && button->onClick) {
                        const auto name=button->getButtonText();
                        if (name.equalsIgnoreCase(label) || (prefix && name.startsWithIgnoreCase(label))) {
                            if (auto* toggle=dynamic_cast<juce::ToggleButton*>(button))
                                toggle->setToggleState(!toggle->getToggleState(),juce::dontSendNotification);
                            button->onClick();
                            return true;
                        }
                    }
                    if (self(self,*child)) return true;
                }
                return false;
            };
            return visit(visit,root);
        };
        const auto setCombo=[](juce::Component& root,const juce::String& name,int id) {
            for (auto* child:root.getChildren())
                if (auto* box=dynamic_cast<juce::ComboBox*>(child); box && box->getName()==name)
                    box->setSelectedId(id,juce::sendNotificationSync);
        };
        const auto save=[&](juce::AudioProcessorEditor& editor,const juce::String& key,int take) {
            juce::Timer::callPendingTimersSynchronously();
            const auto path=output.getChildFile(key+"-"+juce::String(take)+".png");
            auto stream=path.createOutputStream();
            if (!stream || !juce::PNGImageFormat().writeImageToStream(
                    editor.createComponentSnapshot(editor.getLocalBounds()),*stream))
                throw std::runtime_error("Unable to save promo capture");
        };
        {
            const auto chords=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(1,"HITMAKER Chord Anchor"));
            const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*chords));
            editor->setSize(1600,1000);
            save(*editor,"chords",0);
            press(*editor,"Generate",true);
            save(*editor,"chords",1);
            press(*editor,"8 Bars");
            press(*editor,"Generate",true);
            save(*editor,"chords",2);
            struct Scene { int workspace; const char* product; const char* file; };
            constexpr Scene scenes[]{
                {2,"Live Link","link"},{102,"Hookline","melody"},{11,"Arp Relay","arp"},{6,"UnderTone","bass"},
                {8,"Beat Shift","beat"},{19,"Chop Deck","chop"},{17,"FORGE","forge"}
            };
            for (const auto& scene:scenes) {
                const auto name=juce::String("HITMAKER ")+scene.product;
                auto synth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(scene.workspace,name.toRawUTF8()));
                auto panel=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*synth));
                panel->setSize(1600,1000);
                synth->prepareToPlay(48000,256);
                if (scene.workspace==19) {
                    if (auto* files=dynamic_cast<juce::FileDragAndDropTarget*>(panel.get()))
                        files->filesDropped({flipFixture.getFullPathName()},500,600);
                    save(*panel,"chop",0);
                    press(*panel,"Loop Flip");
                    save(*panel,"chop",1);
                    if (!press(*panel,"Generate Flip")) press(*panel,"Flip Loop");
                    for (auto* child:panel->getChildren()) {
                        const auto pick=[&](auto&& self,juce::Component& node) -> void {
                            if (auto* box=dynamic_cast<juce::ComboBox*>(&node); box && box->getName()=="Selected chop effect")
                                box->setSelectedId(4,juce::sendNotificationSync);
                            for (auto* control:node.getChildren()) self(self,*control);
                        };
                        if (child->isVisible()) pick(pick,*child);
                    }
                    save(*panel,"chop",2);
                } else if (scene.workspace==17) {
                    save(*panel,"forge",0);
                    press(*panel,"Generate Sound");
                    setCombo(*panel,"FORGE skin",9);
                    save(*panel,"forge",1);
                    press(*panel,"Sound Layers");
                    save(*panel,"layers",0);
                    press(*panel,"Enable Layer");
                    press(*panel,"Generate Frame");
                    save(*panel,"layers",1);
                    press(*panel,"Beat Starters");
                    press(*panel,"8 Bars");
                    press(*panel,"Generate MIDI");
                    save(*panel,"starters",0);
                    press(*panel,"Generate MIDI");
                    save(*panel,"starters",1);
                } else {
                    save(*panel,scene.file,0);
                    press(*panel,"Generate",true);
                    save(*panel,scene.file,1);
                    if (scene.workspace!=8) press(*panel,"8 Bars");
                    press(*panel,"Generate",true);
                    if (scene.workspace==8) {
                        if (press(*panel,"Play")) {
                            juce::MidiBuffer events;
                            juce::AudioBuffer<float> buffer(2,256);
                            synth->processBlock(buffer,events);
                        }
                    }
                    save(*panel,scene.file,2);
                    if (scene.workspace==8) {
                        press(*panel,"Hi Hat Maker");
                        setCombo(*panel,"Hi-hat Rhythm",7);
                        press(*panel,"Generate",true);
                        save(*panel,"hats",0);
                        press(*panel,"Generate",true);
                        save(*panel,"hats",1);
                    }
                }
            }
        }
    }
    if (const auto folder=juce::SystemStats::getEnvironmentVariable("BGP_TINT_PREVIEWS",{}); folder.isNotEmpty()) {
        struct Preview { int workspace; const char* product; const char* file; const char* tab=nullptr; };
        const Preview previews[]{
            {2,"Live Link","midi"}, {102,"Hookline","melody-mode-melody"},
            {102,"Hookline","melody-mode-hybrid","HYBRID"}, {102,"Hookline","melody-mode-flex","FLEX"},
            {102,"Hookline","melody-mode-type-beat","TYPE BEAT"},
            {1,"Chord Anchor","chords-current"}, {11,"Arp Relay","arp"}, {6,"UnderTone","bass"},
            {8,"Beat Shift","drums"}, {8,"Beat Shift","hats","Hi Hat Maker"},
            {19,"Chop Deck","sampler"}, {17,"FORGE","synth-current"},
            {17,"FORGE","synth-midi","Beat Starters"}
        };
        for (const auto& item : previews) {
            const auto name=juce::String("HITMAKER ")+item.product;
            const auto module=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(item.workspace,name.toRawUTF8()));
            const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*module));
            if (item.tab) {
                bool opened=false;
                for (auto* child : editor->getChildren())
                    if (auto* button=dynamic_cast<juce::Button*>(child); button && button->getButtonText()==item.tab) {
                        if (auto* toggle=dynamic_cast<juce::ToggleButton*>(button))
                            toggle->setToggleState(true,juce::dontSendNotification);
                        button->onClick();
                        opened=true;
                        break;
                    }
                if (!opened) return 224;
            }
            if (item.workspace==19) {
                if (auto* files=dynamic_cast<juce::FileDragAndDropTarget*>(editor.get()))
                    files->filesDropped({flipFixture.getFullPathName()},500,600);
            }
            const auto target=juce::File(folder).getChildFile(juce::String(item.file)+".png");
            target.deleteFile();
            auto stream=target.createOutputStream();
            if (!stream || !juce::PNGImageFormat().writeImageToStream(
                editor->createComponentSnapshot(editor->getLocalBounds()),*stream)) return 224;
            if (item.workspace==19) {
                auto* flip=findButton(*editor,"Loop Flip");
                if (!flip || !flip->isEnabled()) return 215;
                flip->onClick();
                if (auto* generate=findButton(*editor,"Flip Loop")) generate->onClick();
                auto wave=juce::File(folder).getChildFile("sampler-flip.png").createOutputStream();
                if (!wave || !juce::PNGImageFormat().writeImageToStream(
                    editor->createComponentSnapshot(editor->getLocalBounds()),*wave)) return 215;
            }
        }
    }
    {
        const auto synth=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(17,"Generated sound test"));
        const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*synth));
        juce::ComboBox* soundGenre=nullptr;
        juce::ComboBox* soundType=nullptr;
        juce::Button* generateSound=nullptr;
        for (auto* control:editor->getChildren()) {
            if (control->getName()=="Sound generation genre") soundGenre=dynamic_cast<juce::ComboBox*>(control);
            if (control->getName()=="Sound type") soundType=dynamic_cast<juce::ComboBox*>(control);
            if (auto* button=dynamic_cast<juce::Button*>(control);
                button && button->getButtonText()=="GENERATE SOUND") generateSound=button;
        }
        if (!soundGenre || !soundType || !generateSound || !generateSound->isVisible()) return 192;
        soundGenre->setSelectedId(4,juce::dontSendNotification);
        soundType->setSelectedId(bgp::SynthPatch::bassSound+1,juce::dontSendNotification);
        generateSound->onClick();
        juce::MemoryBlock firstPatch;
        synth->getStateInformation(firstPatch);
        const auto first=juce::AudioProcessor::getXmlFromBinary(firstPatch.getData(),int(firstPatch.getSize()));
        if (!first || !first->getBoolAttribute("customSynthEnabled") ||
            first->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::attack))>40) return 193;
        soundType->setSelectedId(bgp::SynthPatch::padSound+1,juce::dontSendNotification);
        generateSound->onClick();
        juce::MemoryBlock secondPatch;
        synth->getStateInformation(secondPatch);
        const auto second=juce::AudioProcessor::getXmlFromBinary(secondPatch.getData(),int(secondPatch.getSize()));
        if (!second || second->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::attack))<200 ||
            first->getNumChildElements()!=second->getNumChildElements()) return 194;
        generateSound->onClick();
        juce::MemoryBlock nextPatch;
        synth->getStateInformation(nextPatch);
        const auto next=juce::AudioProcessor::getXmlFromBinary(nextPatch.getData(),int(nextPatch.getSize()));
        if (!next || std::abs(next->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::cutoff))-
                             second->getIntAttribute("customSynth"+juce::String(bgp::SynthPatch::cutoff)))<24) return 194;
        for (int i=0;i<bgp::SynthPatch::size;++i) {
            const auto key="customSynth"+juce::String(i);
            if (next->getIntAttribute(key)==second->getIntAttribute(key)) return 194;
        }
        synth->prepareToPlay(48000,256);
        juce::AudioBuffer<float> preview(2,256);
        juce::MidiBuffer events;
        double peak=0;
        for (int block=0;block<32;++block) {
            synth->processBlock(preview,events);
            peak=std::max(peak,double(preview.getMagnitude(0,256)));
        }
        if (!std::isfinite(peak) || peak<.001) return 195;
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
        Slider* character=nullptr;
        Slider* mix=nullptr;
        for (auto* panel:editor->getChildren()) {
            if (panel->getName()!="Forge granular effect" || !panel->isVisible() || panel->getBounds().isEmpty()) continue;
            for (auto* item:panel->getChildren()) {
                if (item->getName()=="Grain character") character=dynamic_cast<Slider*>(item);
                if (item->getName()=="Granular mix") mix=dynamic_cast<Slider*>(item);
            }
        }
        auto* generate=findButton(*editor,"GENERATE SOUND",findButton);
        auto* grainToggle=findButton(*editor,"Granular",findButton);
        if (!character || !mix || !generate || !grainToggle || grainToggle->getToggleState()) return 215;
        character->setValue(28,sendNotificationSync);
        mix->setValue(21,sendNotificationSync);
        const auto originalCharacter=character->getValue(), originalMix=mix->getValue();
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
        if (*std::max_element(original.begin(),original.end())<.001f) { std::cerr<<"Factory preset produced no granular MIDI audio\n"; return 262; }
        generate->onClick();
        const auto generated=audition();
        if (generated==original || *std::max_element(generated.begin(),generated.end())<.001f) {
            std::cerr<<"Granular generation failed to change factory preset audio\n"; return 263;
        }
        if (!character->isVisible() || !mix->isVisible() || mix->getValue()<=0 ||
            character->getValue()==originalCharacter || mix->getValue()==originalMix) return 265;
        juce::ComboBox* source=nullptr;
        juce::ToggleButton* smart=nullptr;
        for (auto* control:editor->getChildren()) {
            if (control->getName()=="Smart preset source") source=dynamic_cast<juce::ComboBox*>(control);
            if (auto* toggle=dynamic_cast<juce::ToggleButton*>(control);
                toggle && toggle->getButtonText()=="Smart Presets") smart=toggle;
        }
        if (!smart || !source) return 285;
        smart->setToggleState(true,juce::sendNotificationSync);
        source->setSelectedId(4,juce::sendNotificationSync);
        auto* generatePreset=findButton(*editor,"GENERATE SOUND",findButton);
        if (!generatePreset) return 286;
        generatePreset->onClick();
        MemoryBlock preset;
        synth->getStateInformation(preset);
        auto generatedState=AudioProcessor::getXmlFromBinary(preset.getData(),int(preset.getSize()));
        const auto slot=String(bgp::SynthRackSettings::granular);
        if (!generatedState || generatedState->getIntAttribute("synthFxWet"+slot)<=0 ||
            !generatedState->getBoolAttribute("customSynthEnabled") ||
            !findButton(*editor,"GENERATE SOUND",findButton) || findButton(*editor,"Use Current Preset",findButton)) {
            std::cerr<<"Granular Smart Preset did not stay in the synth rack\n";
            return 287;
        }
        const auto restoredSynth=std::unique_ptr<AudioProcessor>(createHitmakerStudio(17,"Granular rack recall"));
        restoredSynth->setStateInformation(preset.getData(),int(preset.getSize()));
        MemoryBlock recalled;
        restoredSynth->getStateInformation(recalled);
        const auto recalledState=AudioProcessor::getXmlFromBinary(recalled.getData(),int(recalled.getSize()));
        if (!recalledState || recalledState->getIntAttribute("synthFxWet"+slot)!=generatedState->getIntAttribute("synthFxWet"+slot) ||
            recalledState->getIntAttribute("synthFxAmount"+slot)!=generatedState->getIntAttribute("synthFxAmount"+slot)) return 288;
    }
    {
        std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"FORGE skin options"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*synth));
        juce::ComboBox* skins=nullptr;
        for (auto* control:editor->getChildren())
            if (control->getName()=="FORGE skin") skins=dynamic_cast<juce::ComboBox*>(control);
        if (!skins || !skins->isVisible() || skins->getBounds().isEmpty()) return 289;
        const int initialSkin=skins->getSelectedId();
        juce::MemoryBlock originalSound;
        synth->getStateInformation(originalSound);
        std::set<uint64_t> renderedSkins;
        for (const auto* name:{"Ice Alloy","Copper Oxide","Cherry Smoke","After Hours","Signal Lime","Desert Radio"}) {
            int skinId=0;
            for (int item=0;item<skins->getNumItems();++item)
                if (skins->getItemText(item)==name) skinId=skins->getItemId(item);
            if (skinId==0) {
                std::cerr<<"Missing FORGE skin "<<name<<'\n';
                return 290;
            }
            skins->setSelectedId(skinId,juce::sendNotificationSync);
            const auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true,.25f);
            uint64_t checksum=0;
            for (int y=15;y<image.getHeight();y+=4)
                for (int x=0;x<image.getWidth();x+=4)
                    checksum=checksum*31u+image.getPixelAt(x,y).getARGB();
            renderedSkins.insert(checksum);
        }
        skins->setSelectedId(initialSkin,juce::sendNotificationSync);
        juce::MemoryBlock currentSound;
        synth->getStateInformation(currentSound);
        if (renderedSkins.size()!=6 || currentSound!=originalSound) return 291;
    }
    for (const int workspace : {8,17,19}) {
        const auto module=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(workspace,"Header test"));
        const auto editor=std::unique_ptr<juce::AudioProcessorEditor>(detailedEditor(*module));
        for (auto* item : editor->getChildren()) {
            if (!item->isVisible()) continue;
            if (item->getName()=="Genre" || item->getName()=="Scale") return 224;
            if (workspace==8)
                if (const auto* button=dynamic_cast<juce::TextButton*>(item); button &&
                    button->isVisible() && (button->getButtonText()=="DRUM GEN" || button->getButtonText()=="PERCUSSION"
                                           || button->getButtonText()=="DRUM MACHINE")) return 224;
            if (auto* button=dynamic_cast<juce::ToggleButton*>(item); button &&
                (button->getButtonText()=="Lock Key" || button->getButtonText()=="Lock Scale")) return 224;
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
            || scaleLock->getToggleState() || !scaleMenu->getItemText(1).startsWith("Minor")) return 224;
        const juce::StringArray expectedKeys{"C","C# / Db","D","D# / Eb","E","F",
                                             "F# / Gb","G","G# / Ab","A","A# / Bb","B / Cb"};
        if (!keyMenu || keyMenu->getNumItems()!=expectedKeys.size()) return 224;
        for (int pitchClass=0;pitchClass<expectedKeys.size();++pitchClass)
            if (keyMenu->getItemText(pitchClass)!=expectedKeys[pitchClass] ||
                keyMenu->getItemId(pitchClass)!=pitchClass+1) return 224;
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
                return 225;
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
            return 226;
        juce::MemoryBlock saved;
        generator->getStateInformation(saved);
        auto restored=std::unique_ptr<juce::AudioProcessor>(createHitmakerStudio(workspace,"Restoration test"));
        restored->setStateInformation(saved.getData(),int(saved.getSize()));
        std::unique_ptr<juce::AudioProcessorEditor> restoredEditor(detailedEditor(*restored));
        bool restoredLock=false;
        for (auto* item : restoredEditor->getChildren())
            if (auto* control=dynamic_cast<juce::ToggleButton*>(item); control && control->getButtonText()=="Lock Key")
                restoredLock=control->getToggleState();
        if (!restoredLock) return 227;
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
            if (!mode || mode->getBounds().isEmpty()) return 160;
            mode->onClick();
        }
        juce::Button *generate=nullptr,*play=nullptr;
        for (auto* item : editor->getChildren()) {
            if (auto* button=dynamic_cast<juce::Button*>(item); button && button->isVisible()) {
                if (button->getButtonText()==module.command) generate=button;
                if (button->getButtonText()=="Play") play=button;
                if (button->getButtonText()=="DRAG AUDIO") return 233;
            }
        }
        if (!generator->producesMidi() || !generate || !generate->isEnabled() || !play) return 234;
        for (int length : {8,4}) {
            juce::Button* loopLength=nullptr;
            for (auto* item : editor->getChildren())
                if (auto* button=dynamic_cast<juce::Button*>(item); button && button->isVisible() &&
                    button->getButtonText()==juce::String(length)+" Bars") loopLength=button;
            if (!loopLength || !loopLength->isEnabled() || loopLength->getBounds().isEmpty()) return 275;
            loopLength->onClick();
            generate->onClick();
            juce::MemoryBlock loopState;
            generator->getStateInformation(loopState);
            const auto loop=juce::AudioProcessor::getXmlFromBinary(loopState.getData(),int(loopState.getSize()));
            if (!loop || loop->getIntAttribute("bars")!=length) return 276;
            bgp::Pattern generated;
            int finalStep=0;
            for (auto* note=loop->getFirstChildElement();note!=nullptr;note=note->getNextElement()) {
                if (!note->hasTagName("Note")) continue;
                const int step=note->getIntAttribute("step");
                finalStep=std::max(finalStep,step);
                generated.push_back({step,note->getIntAttribute("length"),note->getIntAttribute("pitch"),
                    note->getIntAttribute("velocity"),note->getIntAttribute("role"),
                    note->getIntAttribute("tickOffset"),note->getIntAttribute("gateTicks")});
            }
            if (finalStep<(length-1)*bgp::stepsPerBar || finalStep>=length*bgp::stepsPerBar) return 277;
            bgp::Settings settings;
            settings.bars=length;
            settings.tempo=loop->getIntAttribute("tempo");
            juce::TemporaryFile output(".mid");
            const auto path=std::filesystem::u8path(output.getFile().getFullPathName().toStdString());
            if (!bgp::exportMidi(path,settings,generated)) return 279;
            auto input=output.getFile().createInputStream();
            juce::MidiFile midiLoop;
            if (!input || !midiLoop.readFrom(*input) || midiLoop.getLastTimestamp()!=length*bgp::ticksPerBar)
                return 280;
        }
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
            return 235;
        }
        if (module.tab==nullptr && roles!=bgp::roleBit(bgp::melody)) return 236;
        generator->prepareToPlay(48000,256);
        play->onClick();
        juce::AudioBuffer<float> signal(2,256);
        bool emittedNote=false;
        for (int block=0;block<128 && !emittedNote;++block) {
            juce::MidiBuffer midi;
            generator->processBlock(signal,midi);
            if (signal.getMagnitude(0,256)!=0.0f) return 237;
            for (const auto event : midi) emittedNote|=event.getMessage().isNoteOn();
        }
        if (!emittedNote) return 238;
        juce::ComboBox *factorySound=nullptr,*pitch=nullptr,*octave=nullptr;
        juce::Button *monitor=nullptr,*stop=nullptr;
        for (auto* control : editor->getChildren()) {
            if (!control->isVisible() || control->getBounds().isEmpty()) continue;
            if (auto* menu=dynamic_cast<juce::ComboBox*>(control)) {
                if (menu->getName()=="Factory Sounds") factorySound=menu;
                if (menu->getName()=="Piano roll pitch") pitch=menu;
                if (menu->getName()=="Piano roll octave") octave=menu;
            }
            if (auto* button=dynamic_cast<juce::Button*>(control)) {
                if (button->getButtonText()=="Monitor Sound") monitor=button;
                if (button->getButtonText()=="Stop") stop=button;
            }
        }
        if (!factorySound || !pitch || !octave || !monitor || !stop) {
            std::cerr<<"Missing MIDI roll controls in "<<module.command<<"\n";
            return 270;
        }
        stop->onClick();
        pitch->setSelectedId(1,juce::sendNotificationSync);
        octave->setSelectedId(6,juce::sendNotificationSync);
        std::array<float,256> firstSound{};
        const int firstPreset=factorySound->getSelectedId()%factorySound->getNumItems()+1;
        factorySound->setSelectedId(firstPreset,juce::sendNotificationSync);
        juce::MidiBuffer previewMidi;
        generator->processBlock(signal,previewMidi);
        if (signal.getMagnitude(0,256)<.001f) return 271;
        std::copy_n(signal.getReadPointer(0),256,firstSound.begin());
        auto secondPreset=firstPreset%factorySound->getNumItems()+1;
        factorySound->setSelectedId(secondPreset,juce::sendNotificationSync);
        previewMidi.clear();
        generator->processBlock(signal,previewMidi);
        float difference=0;
        for (size_t i=0;i<firstSound.size();++i)
            difference+=std::abs(firstSound[i]-signal.getSample(0,int(i)));
        if (difference<.02f) return 272;
        generator->getStateInformation(state);
        xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (xml->getIntAttribute("sound")!=secondPreset-1) return 273;
        monitor->setToggleState(true,juce::dontSendNotification);
        monitor->onClick();
        play->onClick();
        bool monitored=false;
        for (int block=0;block<128 && !monitored;++block) {
            juce::MidiBuffer midi;
            generator->processBlock(signal,midi);
            for (const auto event : midi)
                monitored|=event.getMessage().isNoteOn() && signal.getMagnitude(0,256)>.00001f;
        }
        if (!monitored) return 274;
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
    const auto voiceModeAudio=[](const juce::String& mode,bool secondNote) {
        std::unique_ptr<juce::AudioProcessor> synth(createHitmakerStudio(17,"Synth voice test"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*synth));
        for (auto* component : editor->getChildren())
            if (auto* button=dynamic_cast<juce::Button*>(component); button && button->getButtonText()==mode &&
                button->isVisible() && !button->getBounds().isEmpty()) button->onClick();
        juce::MemoryBlock saved;
        synth->getStateInformation(saved);
        const auto state=juce::AudioProcessor::getXmlFromBinary(saved.getData(),int(saved.getSize()));
        synth->prepareToPlay(48000,512);
        std::array<float,2048> out{};
        for (int block=0;block<4;++block) {
            juce::MidiBuffer midi;
            if (block==0) midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),0);
            if (secondNote && block==1) midi.addEvent(juce::MidiMessage::noteOn(1,67,juce::uint8(90)),128);
            if (secondNote && block==2) midi.addEvent(juce::MidiMessage::noteOff(1,67),128);
            juce::AudioBuffer<float> signal(2,512);
            synth->processBlock(signal,midi);
            std::copy_n(signal.getReadPointer(0),512,out.begin()+block*512);
        }
        return std::pair{state->getIntAttribute("synthVoiceMode"),out};
    };
    {
        const auto [polyMode,poly]=voiceModeAudio("Poly",true);
        const auto [monoMode,mono]=voiceModeAudio("Mono",true);
        const auto [legatoMode,legato]=voiceModeAudio("Legato",true);
        if (polyMode!=0 || monoMode!=1 || legatoMode!=2 || poly==mono || mono==legato ||
            *std::max_element(mono.begin()+1536,mono.end())<.001f ||
            *std::max_element(legato.begin()+1536,legato.end())<.001f) {
            std::cerr<<"Synth voice mode or note fallback failed\n";
            return 278;
        }
    }
    bgp::PitchMotion motion;
    for (const int cents : {0,35,100,150}) {
        motion.holdCents=cents;
        for (uint32_t seed=1;seed<=64;++seed)
            for (int ms=0;ms<motion.glideMs;++ms) {
                const auto modulation=motion.offset(60,60,seed,ms*.001,0);
                if (std::abs(modulation)>std::min(cents,100)/100.0) return 247;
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
        return 246;
    }
    for (auto shape : {bgp::SynthPatch::phaseDistortion,bgp::SynthPatch::additive}) {
        double maximum=0,difference=0;
        for (int i=0;i<256;++i) {
            const auto phase=i*bgp::SynthPatch::tau/256;
            const auto audio=bgp::SynthPatch::wave(shape,phase,12,100,.05,.9);
            if (!std::isfinite(audio)) return 255;
            maximum=std::max(maximum,std::abs(audio));
            difference+=std::abs(audio-std::sin(phase));
        }
        if (maximum<.1 || difference<10) return 255;
    }
    {
        std::unique_ptr<juce::AudioProcessor> plugin(createHitmakerStudio(17,"Resonator Test"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*plugin));
        const auto findButton=[](auto&& self,juce::Component& parent,const juce::String& text) -> juce::Button* {
            for (auto* child:parent.getChildren()) {
                if (auto* button=dynamic_cast<juce::Button*>(child); button && button->getButtonText()==text)
                    return button;
                if (auto* found=self(self,*child,text)) return found;
            }
            return nullptr;
        };
        auto* mode=findButton(findButton,*editor,"Resonator");
        auto* lock=findButton(findButton,*editor,"Lock Tuning");
        auto* generate=findButton(findButton,*editor,"GENERATE SOUND");
        if (!mode || !lock || !generate) {
            std::cerr << "Resonator controls unavailable\n";
            return 160;
        }
        mode->setToggleState(true,juce::sendNotificationSync);
        lock->setToggleState(true,juce::sendNotificationSync);
        generate->onClick();
        juce::MemoryBlock state;
        plugin->getStateInformation(state);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        if (!xml || !xml->getBoolAttribute("customSynthResonator") ||
            xml->getIntAttribute("customSynthResonatorLocks")!=bgp::Resonator::tuningLock ||
            xml->getIntAttribute("customSynthResonator3")!=bgp::Resonator::defaults[bgp::Resonator::tuning] ||
            xml->getIntAttribute("customSynthResonator0")==bgp::Resonator::defaults[bgp::Resonator::material]) {
            std::cerr << "Resonator generation did not honor the tuning lock\n";
            return 161;
        }
        std::unique_ptr<juce::AudioProcessor> restored(createHitmakerStudio(17,"Resonator Reload"));
        restored->setStateInformation(state.getData(),int(state.getSize()));
        juce::MemoryBlock reloaded;
        restored->getStateInformation(reloaded);
        const auto saved=juce::AudioProcessor::getXmlFromBinary(reloaded.getData(),int(reloaded.getSize()));
        if (!saved || saved->getStringAttribute("customSynthResonator")!=xml->getStringAttribute("customSynthResonator") ||
            saved->getIntAttribute("customSynthResonatorLocks")!=bgp::Resonator::tuningLock) return 162;
        for (int i=0;i<bgp::Resonator::size;++i) {
            const auto key="customSynthResonator"+juce::String(i);
            if (saved->getIntAttribute(key)!=xml->getIntAttribute(key)) return 163;
        }
        std::cout << "Resonator generation, tuning lock and state reload verified\n";
    }
    const bgp::SynthPatch basePatch;
    std::array<bool,bgp::SynthPatch::size> changed{};
    for (uint32_t seed=1;seed<=64;++seed) {
        const auto patch=basePatch.randomized(seed,90);
        for (size_t i=0;i<changed.size();++i) {
            if (patch.values[i]<bgp::SynthPatch::minimum[i] || patch.values[i]>bgp::SynthPatch::maximum[i]) return 232;
            changed[i]=changed[i] || (patch.values[i]!=basePatch.values[i]);
        }
    }
    if (!std::all_of(changed.begin(),changed.end(),[](bool value){ return value; })) return 233;
    const auto variation=basePatch.randomized(41,80);
    if (basePatch.randomized(41,0).values!=basePatch.values ||
        variation.values!=basePatch.randomized(41,80).values ||
        variation.values==basePatch.randomized(42,80).values ||
        renderStrum(0,{60,67},false,false,80)==renderStrum(0,{60,67},false)) return 254;
    const auto chordAudio=renderStrum(0,{60,67,72},false);
    const auto rootOnly=renderStrum(0,{60},false);
    const auto outerNotes=renderStrum(0,{60,72},false);
    const auto lowerNotes=renderStrum(0,{60,67},false);
    if (std::equal(chordAudio.begin(),chordAudio.begin()+256,rootOnly.begin()) ||
        std::equal(chordAudio.begin(),chordAudio.begin()+256,outerNotes.begin()) ||
        std::equal(chordAudio.begin(),chordAudio.begin()+256,lowerNotes.begin())) {
        std::cerr << "Synth chord did not render distinct pitches together in the first block\n";
        return 245;
    }
    const auto up=renderStrum(1,{72,60},false);
    const auto down=renderStrum(2,{60,72},false);
    const auto lowOnly=renderStrum(1,{60},false);
    const auto highOnly=renderStrum(2,{72},false);
    const auto canceled=renderStrum(1,{72,60},true);
    if (up==lowOnly || down==highOnly || canceled!=lowOnly ||
        !std::equal(up.begin(),up.begin()+864,lowOnly.begin()) ||
        !std::equal(down.begin(),down.begin()+864,highOnly.begin())) return 239;
    {
        std::unique_ptr<juce::AudioProcessor> demo(createHitmakerStudio(103,"HITMAKER Free Demo"));
        std::unique_ptr<juce::AudioProcessorEditor> editor(detailedEditor(*demo));
        juce::Button* generate=nullptr;
        for (auto* component : editor->getChildren()) {
            if (auto* button=dynamic_cast<juce::Button*>(component); button && button->isVisible()) {
                const auto label=button->getButtonText();
                if (label=="GENERATE MELODY") generate=button;
                if (label.startsWith("EXPORT ") || label.startsWith("DRAG ") || label=="Generate from sample"
                    || label=="Send context" || label=="Receive context") return 240;
            }
        }
        if (!generate || demo->producesMidi()) return 241;
        generate->onClick();
        juce::MemoryBlock state;
        demo->getStateInformation(state);
        const auto xml=juce::AudioProcessor::getXmlFromBinary(state.getData(),int(state.getSize()));
        int notes=0;
        for (auto* note=xml->getFirstChildElement();note!=nullptr;note=note->getNextElement()) {
            if (!note->hasTagName("Note")) continue;
            if (note->getIntAttribute("role")!=bgp::melody) return 242;
            ++notes;
        }
        if (notes==0) return 243;
        demo->prepareToPlay(48000,256);
        juce::AudioBuffer<float> signal(2,256);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(96)),0);
        demo->processBlock(signal,midi);
        if (signal.getMagnitude(0,256)<0.001f) return 244;
    }
    hosted->setPlayHead(nullptr);
    std::cout << "Host sync verified for sample offsets, loop phase, tempo changes, seeking and stop\n";
    std::cout << "MIDI onset, release, pattern playback, project state, kit validation, WAV/AIFF sample playback, and kit rendering passed\n";
    return 0;
}

int main() {
    const int result=verifyProcessor();
    if (result!=0) std::cerr << "Processor verification failed at check " << result << '\n';
    return result;
}
