#include "StompToneTools.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cmath>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static int verifyPedals() {
    juce::ScopedJuceInitialiser_GUI desktop;
    const std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    if (plugin->acceptsMidi() || plugin->getTotalNumInputChannels()!=2) return 1;
    auto prepare=[&] { plugin->prepareToPlay(48000,512); };
    juce::AudioBuffer<float> audio(2,512);
    juce::MidiBuffer midi;
    auto fill=[&](int block) {
        for (int i=0;i<audio.getNumSamples();++i) {
            const auto x=float(0.38*std::sin((block*512+i)*0.038));
            audio.setSample(0,i,x);
            audio.setSample(1,i,x*0.7f);
        }
    };
    prepare();
    fill(0);
    const float first=audio.getSample(0,27);
    plugin->processBlock(audio,midi);
    if (audio.getSample(0,27)!=first) return 2;
    const auto parameters=plugin->getParameters();
    struct HostTempo final : juce::AudioPlayHead {
        PositionInfo position;
        juce::Optional<PositionInfo> getPosition() const override { return position; }
    } host;
    host.position.setBpm(120.0);
    plugin->setPlayHead(&host);
    parameters[18]->setValueNotifyingHost(1);
    parameters[19]->setValueNotifyingHost(0.5f);
    parameters[20]->setValueNotifyingHost(1);
    prepare();
    for (int block=0;block<24;++block) {
        audio.clear();
        if (block==0) audio.setSample(0,0,1.f);
        plugin->processBlock(audio,midi);
        if (block<23 && audio.getMagnitude(0,512)>0.00001f) return 34;
        if (block==23 && (audio.getMagnitude(0,224)>0.00001f || audio.getSample(0,224)<0.99f)) return 35;
    }
    plugin->setPlayHead(nullptr);
    parameters[18]->setValueNotifyingHost(0);


    for (int pedal=0;pedal<12;++pedal) {
        auto* enable=parameters[pedal*3];
        enable->setValueNotifyingHost(1);
        prepare();
        double change=0;
        for (int block=0;block<55;++block) {
            fill(block);
            const auto source=audio.getSample(0,99);
            plugin->processBlock(audio,midi);
            const auto result=audio.getSample(0,99);
            if (!std::isfinite(result)) return 3;
            change+=std::abs(result-source);
        }
        if (change<0.05) return 4;
        juce::MemoryBlock state;
        plugin->getStateInformation(state);
        enable->setValueNotifyingHost(0);
        plugin->setStateInformation(state.getData(),int(state.getSize()));
        if (enable->getValue()!=1) return 5;
        enable->setValueNotifyingHost(0);
    }
    parameters[0]->setValueNotifyingHost(1);
    parameters[2]->setValueNotifyingHost(1);
    parameters[36]->setValueNotifyingHost(0);
    prepare();
    fill(0);
    plugin->processBlock(audio,midi);
    const auto quiet=audio.getSample(0,27);
    parameters[36]->setValueNotifyingHost(1);
    fill(0);
    plugin->processBlock(audio,midi);
    if (std::abs(audio.getSample(0,27))<=std::abs(quiet)*3) return 24;
    parameters[2]->setValueNotifyingHost(0);
    fill(0);
    const float dry=audio.getSample(0,27);
    plugin->processBlock(audio,midi);
    // Compare the output in float precision after the unity master-gain stage.
    const float dryOutput=audio.getSample(0,27);
    if (std::abs(dryOutput-dry)>1.e-6f || !std::isfinite(dryOutput)) {
        std::cerr<<"Dry bypass expected "<<dry<<", received "<<dryOutput<<'\n';
        return 25;
    }
    parameters[0]->setValueNotifyingHost(0);
    parameters[2]->setValueNotifyingHost(parameters[2]->getDefaultValue());
    parameters[36]->setValueNotifyingHost(parameters[36]->getDefaultValue());
    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditor());
    auto* view=editor->getChildComponent(0);
    editor->setBoundsConstrained({0,0,800,450});
    if (editor->getWidth()!=800 || editor->getHeight()!=450) return 37;
    editor->setSize(1600,830);
    for (auto* child:view->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(child);
            button && (button->getButtonText()=="Full Controls" || button->getButtonText()=="Rack View"))
            return 36;
    juce::ListBox* presets=nullptr;
    int visibleSliders=0;
    for (auto* child:view->getChildren()) {
        if (auto* box=dynamic_cast<juce::ListBox*>(child)) presets=box;
        if (child->isVisible() && dynamic_cast<juce::Slider*>(child)) ++visibleSliders;
    }
    if (!presets || !presets->getListBoxModel() || presets->getListBoxModel()->getNumRows()!=30 || presets->getX()>view->getWidth()/3 || visibleSliders!=10) return 8;
    const auto tab=[&](const char* label) -> juce::TextButton* {
        for (auto* child:view->getChildren())
            if (auto* button=dynamic_cast<juce::TextButton*>(child); button && button->getButtonText()==label)
                return button;
        return nullptr;
    };
    juce::Button* generateBell=nullptr;
    for (auto* child:view->getChildren())
        if (auto* button=dynamic_cast<juce::Button*>(child); button && button->getButtonText()=="Generate Unique Effect")
            generateBell=button;
    if (!generateBell) return 45;
    constexpr std::array<const char*,7> pages{"Pedals","Vocals","Vintage","Master Mix","EQ","Limit/Clip","Basshead"};
    for (size_t i=0;i<pages.size();++i) {
        auto* pageButton=tab(pages[i]);
        if (!pageButton) return 45;
        pageButton->onClick();
        if (generateBell->isVisible()!=(i<3)) return 45;
    }
    tab("Pedals")->onClick();
    if (!tab("Vocals") || !tab("Pedals")) return 38;
    tab("Vocals")->onClick();
    if (presets->getListBoxModel()->getNumRows()!=26) return 39;
    presets->selectRow(6);
    if (parameters.size()!=53+bgp::StompToneTools::count || parameters[49]->getValue()<=0 || parameters[50]->getValue()<=0 ||
        parameters[51]->getValue()<=0 || parameters[52]->getValue()<=0 || parameters[0]->getValue()!=1) return 40;
    juce::MemoryBlock vocalState;
    plugin->getStateInformation(vocalState);
    prepare();
    double difference=0;
    for (int block=0;block<10;++block) {
        fill(block);
        const auto before=audio.getSample(0,99);
        plugin->processBlock(audio,midi);
        difference+=std::abs(audio.getSample(0,99)-before);
    }
    if (difference<.01) return 41;
    tab("Pedals")->onClick();
    if (presets->getListBoxModel()->getNumRows()!=30) return 42;
    presets->selectRow(1);
    if (parameters[49]->getValue()!=0) return 43;
    plugin->setStateInformation(vocalState.getData(),int(vocalState.getSize()));
    if (parameters[49]->getValue()<=0 || parameters[50]->getValue()<=0) return 44;

    presets->selectRow(3);
    if (parameters[5*3]->getValue()!=1 || parameters[6*3]->getValue()!=1
        || parameters[8*3]->getValue()!=1 || parameters[11*3]->getValue()!=1
        || parameters[1*3]->getValue()!=0) return 9;
    juce::MemoryBlock chain;
    plugin->getStateInformation(chain);
    const auto xml=juce::AudioProcessor::getXmlFromBinary(chain.getData(),int(chain.getSize()));
    if (!xml || (xml->getStringAttribute("pedalOrder").getLargeIntValue()&0xffff)!=0xb865) return 10;
    if (const auto folder=juce::SystemStats::getEnvironmentVariable("BGP_SUITE_PROMO",{}); folder.isNotEmpty()) {
        const auto capture=[&](int take) {
            auto stream=juce::File(folder).getChildFile("fx-"+juce::String(take)+".png").createOutputStream();
            return stream && juce::PNGImageFormat().writeImageToStream(
                editor->createComponentSnapshot(editor->getLocalBounds()),*stream);
        };
        if (!capture(0)) return 45;
        tab("Vocals")->onClick();
        presets->selectRow(0);
        if (!capture(1)) return 46;
        presets->selectRow(7);
        if (!capture(2)) return 47;
        tab("Factory")->onClick();
        presets->selectRow(3);
    }
    if (const auto file=juce::SystemStats::getEnvironmentVariable("BGP_PEDAL_PREVIEW",{}); file.isNotEmpty()) {
        juce::File destination(file);
        if (destination.existsAsFile()) destination.deleteFile();
        auto stream=destination.createOutputStream();
        if (!stream || !juce::PNGImageFormat().writeImageToStream(
            editor->createComponentSnapshot(editor->getLocalBounds()),*stream)) return 11;
    }
    const auto source=juce::Desktop::getInstance().getMainMouseSource();
    std::vector<juce::Component*> visiblePedals;
    for (auto* child:view->getChildren())
        if (child->isVisible() && child->getTitle().endsWith(" Engage")) visiblePedals.push_back(child);
    std::sort(visiblePedals.begin(),visiblePedals.end(),[](auto* a,auto* b) { return a->getX()<b->getX(); });
    if (visiblePedals.size()!=3) return 13;
    const auto start=visiblePedals.front()->getBounds().getCentre().toFloat();
    const auto end=visiblePedals.back()->getBounds().getCentre().toFloat();
    const auto now=juce::Time::getCurrentTime();
    const auto event=[&](juce::Point<float> pos,bool dragged) {
        return juce::MouseEvent(source,pos,juce::ModifierKeys::leftButtonModifier,
                               0,0,0,0,0,view,view,now,pos==start ? pos : start,now,1,dragged);
    };
    view->mouseDown(event(start,false));
    view->mouseDrag(event(end,true));
    view->mouseUp(event(end,true));
    plugin->getStateInformation(chain);
    const auto reordered=juce::AudioProcessor::getXmlFromBinary(chain.getData(),int(chain.getSize()));
    if (!reordered || (reordered->getStringAttribute("pedalOrder").getLargeIntValue()&0xffff)!=0xb586) return 13;
    presets->selectRow(0);
    plugin->setStateInformation(chain.getData(),int(chain.getSize()));
    juce::MemoryBlock restored;
    plugin->getStateInformation(restored);
    if (chain!=restored) return 12;
    const auto packed=reordered->getStringAttribute("pedalOrder").getLargeIntValue();
    auto* more=tab("More");
    if (!more || more->getBounds().isEmpty()) return 14;
    const auto thumbnail=more->getBounds().getCentre().toFloat()
        +juce::Point<float>{-float(std::clamp(view->getWidth()*19/100,118,331)*.6f),50.f};
    juce::Component* firstEngage=nullptr;
    for (auto* child:view->getChildren())
        if (child->isVisible() && child->getTitle().endsWith(" Engage") &&
            (!firstEngage || child->getX()<firstEngage->getX())) firstEngage=child;
    if (!firstEngage) return 14;
    const auto visiblePedal=firstEngage->getBounds().getCentre().toFloat();
    view->mouseDown(event(thumbnail,false));
    view->mouseDrag(event(visiblePedal,true));
    view->mouseUp(event(visiblePedal,true));
    plugin->getStateInformation(restored);
    const auto swapped=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
    const auto expected=(packed & ~juce::int64(0xf00f)) | ((packed & 15)<<12) | ((packed>>12)&15);
    if (!swapped || swapped->getStringAttribute("pedalOrder").getLargeIntValue()!=expected) return 14;
    juce::Button* rollButton=nullptr;
    juce::ToggleButton* dryButton=nullptr;
    for (auto* control : view->getChildren()) {
        if (auto* b=dynamic_cast<juce::Button*>(control); b && b->getButtonText()=="Generate Unique Effect") rollButton=b;
        if (auto* b=dynamic_cast<juce::ToggleButton*>(control); b && b->getButtonText()=="Compare Dry") dryButton=b;
    }
    if (!rollButton || !dryButton) return 15;
    for (const char* label : {"Save Preset","Load Preset","Random Factory"}) {
        auto controls=view->getChildren();
        if (std::none_of(controls.begin(),controls.end(),[label](auto* control) {
            auto* button=dynamic_cast<juce::Button*>(control);
            return button && button->getButtonText()==label;
        })) return 26;
    }
    const auto previousPreset=presets->getSelectedRow();
    for (auto* control:view->getChildren())
        if (auto* button=dynamic_cast<juce::TextButton*>(control); button && button->getButtonText()=="Random Factory")
            button->onClick();
    if (presets->getSelectedRow()<0 || presets->getSelectedRow()==previousPreset) return 27;
    std::array<float,36> before{};
    if (parameters.size()!=53+bgp::StompToneTools::count || parameters[48]->getName(32)!="Master Volume") return 22;
    juce::Slider* volume=nullptr;
    for (auto* control : view->getChildren())
        if (control->getName()=="Master Volume") volume=dynamic_cast<juce::Slider*>(control);
    if (!volume || !volume->isVisible() || volume->getBounds().isEmpty()) return 28;
    volume->setValue(-12,juce::sendNotificationSync);
    plugin->getStateInformation(restored);
    const auto levelState=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
    if (!levelState || std::abs(levelState->getDoubleAttribute("fxOutput")+12)>.11 ||
        !levelState->hasAttribute("fxPresetTrim")) return 29;
    for (int pedal=0;pedal<12;++pedal) {
        before[pedal*3]=parameters[pedal*3+1]->getValue();
        before[pedal*3+1]=parameters[pedal*3+2]->getValue();
        before[pedal*3+2]=parameters[36+pedal]->getValue();
    }
    rollButton->onClick();
    for (int pedal=0;pedal<12;++pedal)
        if (before[pedal*3]==parameters[pedal*3+1]->getValue() ||
            before[pedal*3+1]==parameters[pedal*3+2]->getValue() ||
            before[pedal*3+2]==parameters[36+pedal]->getValue()) return 23;
    plugin->getStateInformation(restored);
    const auto rolled=juce::AudioProcessor::getXmlFromBinary(restored.getData(),int(restored.getSize()));
    if (!rolled) return 16;
    const auto rolledOrder=rolled->getStringAttribute("pedalOrder").getLargeIntValue();
    unsigned seen=0;
    unsigned engaged=0;
    for (int i=0;i<12;++i) {
        const int pedal=int((rolledOrder>>(4*i))&15);
        if (pedal>=12 || (seen & (1u<<pedal))) return 17;
        seen|=1u<<pedal;
        engaged+=parameters[pedal*3]->getValue()>0.5f ? 1u : 0u;
        if (i<3 && !parameters[pedal*3]->getValue()) return 18;
    }
    if (engaged!=3) return 19;
    dryButton->setToggleState(true,juce::dontSendNotification);
    dryButton->onClick();
    for (int i=0;i<3;++i) { fill(i); plugin->processBlock(audio,midi); }
    const auto dryExpected=float(0.38*std::sin((2*512+27)*0.038));
    const auto atMinusTwelve=dryExpected*juce::Decibels::decibelsToGain(-12.f);
    if (std::abs(audio.getSample(0,27)-atMinusTwelve)>.00003) return 20;
    volume->setValue(0,juce::sendNotificationSync);
    dryButton->setToggleState(false,juce::dontSendNotification);
    dryButton->onClick();
    for (int i=0;i<3;++i) { fill(i); plugin->processBlock(audio,midi); }
    if (std::abs(audio.getSample(0,27)-dryExpected)<0.00001) return 21;
    for (int i=0;i<12;++i) parameters[i*3]->setValueNotifyingHost(0);
    auto layout=plugin->getBusesLayout();
    layout.inputBuses.set(0,juce::AudioChannelSet::mono());
    layout.outputBuses.set(0,juce::AudioChannelSet::mono());
    if (!plugin->setBusesLayout(layout)) return 6;
    prepare();
    juce::AudioBuffer<float> mono(1,64);
    mono.clear();
    mono.setSample(0,3,0.25f);
    plugin->processBlock(mono,midi);
    const float monoOutput=mono.getSample(0,3);
    // The mono path averages equal channels and applies the master gain.
    // Allow floating-point rounding, while still rejecting any audible level change.
    if (!std::isfinite(monoOutput) || std::abs(monoOutput-0.25f)>1.e-6f) {
        std::cerr<<"Mono bypass expected 0.25, received "<<monoOutput<<'\n';
        return 7;
    }
    std::cout << "Verified mono and stereo, transparent bypass, all twelve effects and state recall\n";
    return 0;
}

int main() {
    const int result=verifyPedals();
    if (result) std::cerr<<"Pedal test failed at check "<<result<<'\n';
    return result;
}
