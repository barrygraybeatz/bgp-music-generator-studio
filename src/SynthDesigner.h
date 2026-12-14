#pragma once
#include "SynthPatch.h"
#include "StudioLook.h"

namespace bgp {
class SynthDesigner final : public juce::Component {
public:
    std::function<void(const SynthPatch&)> onEdit;

    SynthDesigner() {
        using namespace juce;
        addAndMakeVisible(enable);
        enable.onClick = [this] {
            patch.enabled = enable.getToggleState();
            sync(patch);
            notify();
        };
        constexpr std::array<const char*, SynthPatch::size> names{
            "Wave A", "Wave B", "A/B Blend", "B Detune", "Cutoff", "Attack", "Decay",
            "Sustain", "Release", "Rate", "Depth", "Destination", "Wave C", "C Blend",
            "C Detune", "Rate", "Depth", "Destination", "Rate", "Depth", "Destination", "Shape", "Shape", "Shape"};
        StringArray oscillatorShapes;
        for (auto* shape : SynthPatch::shapeNames) oscillatorShapes.add(shape);
        for (size_t slot=0;slot<SynthPatch::waveControls.size();++slot) {
            configureMenu(waveMenus[slot],SynthPatch::waveControls[slot],names[SynthPatch::waveControls[slot]],
                          oscillatorShapes);
            configureMenu(lfoMenus[slot],SynthPatch::targetControls[slot],"LFO "+String(int(slot)+1)+" Destination",
                          {"Amplitude","Cutoff"});
        }
        for (const int index : {SynthPatch::blend, SynthPatch::detune, SynthPatch::cutoff, SynthPatch::attack,
                               SynthPatch::decay, SynthPatch::sustain, SynthPatch::release, SynthPatch::levelC,
                               SynthPatch::detuneC, SynthPatch::lfoRate, SynthPatch::lfoDepth, SynthPatch::lfoRate2,
                               SynthPatch::lfoDepth2, SynthPatch::lfoRate3, SynthPatch::lfoDepth3}) {
            auto& knob = knobs[index];
            knob.setName(names[index]);
            knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle(Slider::TextBoxBelow,false,64,18);
            knob.setRange(SynthPatch::minimum[index],SynthPatch::maximum[index],1);
            knob.setDoubleClickReturnValue(true,SynthPatch::defaults[index]);
            if (index == SynthPatch::lfoRate || index == SynthPatch::lfoRate2 || index == SynthPatch::lfoRate3) {
                knob.textFromValueFunction = [](double v) { return String(v * 0.1,1) + " Hz"; };
                knob.valueFromTextFunction = [](const String& t) { return t.getDoubleValue() * 10; };
            } else {
                knob.setTextValueSuffix((index == SynthPatch::detune || index == SynthPatch::detuneC) ? " ct" :
                    index == SynthPatch::attack || index == SynthPatch::decay || index == SynthPatch::release ? " ms" : "%");
            }
            knob.onValueChange = [this,index] {
                patch.values[index] = int(knobs[index].getValue());
                notify();
            };
            labels[index].setText(names[index],dontSendNotification);
            labels[index].setJustificationType(Justification::centred);
            addAndMakeVisible(labels[index]);
            addAndMakeVisible(knob);
        }
        sync(patch);
    }

    void useFullPanel() {
        fullPanel=true;
        using namespace juce;
        addAndMakeVisible(resonatorMode);
        resonatorMode.onClick=[this] {
            patch.resonator.enabled=resonatorMode.getToggleState();
            patch.enabled=true;
            sync(patch);
            notify();
        };
        const auto menu=[this](ComboBox& box,int control,const String& name,const auto& entries) {
            box.setName(name);
            for (auto* entry:entries) box.addItem(entry,box.getNumItems()+1);
            box.onChange=[this,control,selector=&box] {
                patch.resonator.values[control]=std::max(0,selector->getSelectedId()-1);
                notify();
            };
            addChildComponent(box);
        };
        menu(material,Resonator::material,"Resonator material",Resonator::materials);
        menu(rhythm,Resonator::rhythm,"Resonator rhythm",Resonator::rhythms);
        const char* dialNames[]{"Strike Position","Decay","Tuning","Motion"};
        const char* units[]{"%"," ms"," st","%"};
        for (size_t i=0;i<resonatorKnobs.size();++i) {
            const int control=resonatorControls[i];
            auto& dial=resonatorKnobs[i];
            dial.setName(dialNames[i]);
            dial.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            dial.setTextBoxStyle(Slider::TextBoxBelow,false,52,17);
            dial.setRange(Resonator::minimum[control],Resonator::maximum[control],1);
            dial.setDoubleClickReturnValue(true,Resonator::defaults[control]);
            dial.setTextValueSuffix(units[i]);
            dial.onValueChange=[this,i,control] {
                patch.resonator.values[control]=int(resonatorKnobs[i].getValue());
                notify();
            };
            resonatorLabels[i].setText(dialNames[i],dontSendNotification);
            resonatorLabels[i].setJustificationType(Justification::centred);
            addChildComponent(resonatorLabels[i]);
            addChildComponent(dial);
        }
        const char* lockNames[]{"Lock Tone","Lock Tuning","Lock Rhythm"};
        for (size_t i=0;i<resonatorLocks.size();++i) {
            auto& button=resonatorLocks[i];
            button.setButtonText(lockNames[i]);
            button.onClick=[this,i] {
                patch.resonator.locks^=1<<i;
                notify();
            };
            addChildComponent(button);
        }
        juce::StringArray shapes;
        for (auto* shape : SynthPatch::lfoShapeNames) shapes.add(shape);
        for (size_t i=0;i<lfoShapes.size();++i)
            configureMenu(lfoShapes[i],SynthPatch::lfoShapeControls[i],
                          "LFO "+juce::String(int(i)+1)+" Shape",shapes);
        sync(patch);
    }

    void sync(const SynthPatch& settings) {
        using namespace juce;
        patch = settings;
        enable.setToggleState(patch.enabled,dontSendNotification);
        for (size_t i=0;i<waveMenus.size();++i) {
            waveMenus[i].setSelectedId(patch.values[SynthPatch::waveControls[i]]+1,dontSendNotification);
            lfoMenus[i].setSelectedId(patch.values[SynthPatch::targetControls[i]]+1,dontSendNotification);
            lfoShapes[i].setSelectedId(patch.values[SynthPatch::lfoShapeControls[i]]+1,dontSendNotification);
        }
        for (size_t i=0;i<knobs.size();++i)
            if (knobs[i].getName().isNotEmpty()) knobs[i].setValue(patch.values[i],dontSendNotification);
        if (fullPanel) {
            const bool active=showResonator();
            resonatorMode.setToggleState(active,dontSendNotification);
            material.setSelectedId(patch.resonator.values[Resonator::material]+1,dontSendNotification);
            rhythm.setSelectedId(patch.resonator.values[Resonator::rhythm]+1,dontSendNotification);
            for (size_t i=0;i<resonatorKnobs.size();++i)
                resonatorKnobs[i].setValue(patch.resonator.values[resonatorControls[i]],dontSendNotification);
            for (size_t i=0;i<resonatorLocks.size();++i)
                resonatorLocks[i].setToggleState((patch.resonator.locks&(1<<i))!=0,dontSendNotification);
            resized();
        }
        repaint();
    }

    void showSourceControls(bool visible) {
        enable.setVisible(visible);
        resonatorMode.setVisible(visible && fullPanel);
    }

    void resized() override {
        auto body = getLocalBounds().reduced(10);
        enable.setBounds(body.removeFromTop(26));
        if (fullPanel) {
            layoutInstrument();
            return;
        }
        const int osc = body.getWidth() * 41 / 100;
        const int env = body.getWidth() * 22 / 100;
        panels[0] = body.removeFromLeft(osc).reduced(4);
        panels[1] = body.removeFromLeft(env).reduced(4);
        panels[2] = body.reduced(4);
        auto oscillators = panels[0].reduced(8);
        auto envelope = panels[1].reduced(8);
        auto modulation = panels[2].reduced(8);
        for (auto* block : {&oscillators,&envelope,&modulation}) block->removeFromTop(22);
        auto menuRow = oscillators.removeFromTop(25);
        auto shapes = oscillators.removeFromTop(oscillators.getHeight()*55/100);
        for (int i=0;i<3;++i) {
            waveMenus[i].setBounds(menuRow.removeFromLeft(menuRow.getWidth()/(3-i)).reduced(2,0));
            graphs[i] = shapes.removeFromLeft(shapes.getWidth()/(3-i)).reduced(2,5);
        }
        placeKnobs(oscillators,{SynthPatch::blend,SynthPatch::detune,SynthPatch::levelC,SynthPatch::detuneC,SynthPatch::cutoff});
        graphs[3] = envelope.removeFromTop(envelope.getHeight()*58/100).reduced(3,5);
        placeKnobs(envelope,{SynthPatch::attack,SynthPatch::decay,SynthPatch::sustain,SynthPatch::release});
        for (int i=0;i<3;++i) {
            auto column = modulation.removeFromLeft(modulation.getWidth()/(3-i)).reduced(3,0);
            lfoHeaders[i] = column.removeFromTop(17);
            lfoMenus[i].setBounds(column.removeFromTop(25));
            graphs[i+4] = column.removeFromTop(column.getHeight()*48/100).reduced(0,5);
            placeKnobs(column,{SynthPatch::rateControls[i],SynthPatch::depthControls[i]});
        }
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        if (showResonator()) {
            StudioLook::strokeGold(g,resonatorPanel.toFloat(),5,1);
            g.setColour(Colour(0xffffd691));
            g.setFont(FontOptions(15.f).withStyle("Bold"));
            g.drawFittedText("RESONATOR",resonatorPanel.withHeight(22).reduced(8,0),
                             Justification::centredLeft,1);
            return;
        }
        if (fullPanel) {
            const auto title=[&](const String& text,Rectangle<int> box) {
                g.setColour(Colour(0xffffe0b2));
                g.setFont(FontOptions(19.f).withStyle("Bold").withHorizontalScale(.88f));
                g.drawFittedText(text,box.withHeight(28).reduced(14,0),Justification::centredLeft,1);
            };
            for (size_t i=0;i<instrumentPanels.size();++i)
                StudioLook::workstationPanel(g,instrumentPanels[i].toFloat(),Colour(0xffef732d));
            title("OSCILLATORS",instrumentPanels[0]);
            g.setFont(FontOptions(12.f).withStyle("Bold"));
            for (size_t i=0;i<waveMenus.size();++i) {
                auto label=waveMenus[i].getBounds().withX(waveMenus[i].getX()-47).withWidth(44);
                g.drawFittedText("OSC "+String::charToString(juce_wchar('A'+i)),label,Justification::centredLeft,1);
            }
            title("FILTER",instrumentPanels[1]);
            title("AMP ENVELOPE",instrumentPanels[2]);
            for (int i=0;i<3;++i) {
                title("LFO "+String(i+1),instrumentPanels[size_t(3+i)]);
                auto destination=lfoMenus[size_t(i)].getBounds().translated(0,-19).withHeight(18);
                g.setFont(FontOptions(12.f).withStyle("Bold"));
                g.drawFittedText("DESTINATION",destination,Justification::centredLeft,1);
            }
        } else {
            g.fillAll(StudioLook::surfaceFor(*this,Colour(0xff101012),.13f));
            const char* titles[]{"OSCILLATORS A / B / C","AMPLITUDE ENVELOPE","MODULATION"};
            for (size_t i=0;i<panels.size();++i) {
                if (panels[i].isEmpty()) continue;
                StudioLook::strokeGold(g,panels[i].toFloat(),5,1);
                g.setColour(Colour(0xffffd691));
                g.setFont(FontOptions(15.f).withStyle("Bold"));
                g.drawFittedText(titles[i],panels[i].withHeight(23).reduced(8,0),Justification::centredLeft,1);
            }
            for (size_t i=0;i<lfoHeaders.size();++i)
                g.drawFittedText("LFO "+String(int(i)+1),lfoHeaders[i],Justification::centred,1);
        }
        for (size_t i=0; i<graphs.size(); ++i) {
            const auto bounds = graphs[i].toFloat();
            if (bounds.isEmpty()) continue;
            g.setColour(Colour(0xff060506));
            g.fillRoundedRectangle(bounds,4);
            g.setColour(Colour(0xff30251e));
            for (int j=1;j<8;++j)
                g.drawVerticalLine(int(bounds.getX()+bounds.getWidth()*j/8),bounds.getY(),bounds.getBottom());
            g.drawHorizontalLine(int(bounds.getCentreY()),bounds.getX(),bounds.getRight());
            Path trace;
            for (int x=0;x<=128;++x) {
                const auto t=x/128.0;
                double v;
                if (i < 3) v = SynthPatch::wave(patch.values[SynthPatch::waveControls[i]], t*SynthPatch::tau, 12);
                else if (i >= 4) v = SynthPatch::lfoWave(patch.values[SynthPatch::lfoShapeControls[i-4]],t*SynthPatch::tau)
                                          * patch.values[SynthPatch::depthControls[i-4]]/100.0;
                else {
                    const double a = patch.values[SynthPatch::attack]/2500.0 + 0.02;
                    const double d = patch.values[SynthPatch::decay]/4000.0 + 0.02;
                    const double r = patch.values[SynthPatch::release]/4000.0 + 0.02;
                    const double s = patch.values[SynthPatch::sustain]/100.0;
                    const double level = t<a ? t/a : t<a+d ? 1-(1-s)*(t-a)/d
                                          : t<1-r ? s : s*(1-t)/r;
                    v = level*2 - 1;
                }
                const auto xx = bounds.getX()+float(t)*bounds.getWidth();
                const auto yy = bounds.getCentreY()-float(v)*bounds.getHeight()*0.42f;
                if (x==0) trace.startNewSubPath(xx,yy); else trace.lineTo(xx,yy);
            }
            g.setColour(Colour(i>=4 ? 0xffff633e : 0xffffbd53));
            g.strokePath(trace,PathStrokeType(1.7f));
        }
    }

private:
    SynthPatch patch;
    bool fullPanel=false;
    juce::ToggleButton resonatorMode{"Resonator"};
    juce::ComboBox material,rhythm;
    juce::Rectangle<int> resonatorPanel;
    std::array<juce::Slider,4> resonatorKnobs;
    std::array<juce::Label,4> resonatorLabels;
    std::array<juce::ToggleButton,3> resonatorLocks;
    inline static constexpr std::array<int,4> resonatorControls{
        Resonator::strike,Resonator::decay,Resonator::tuning,Resonator::motion};
    bool showResonator() const { return fullPanel && patch.enabled && patch.resonator.enabled; }
    std::array<juce::Rectangle<int>,6> instrumentPanels;
    juce::ToggleButton enable{"Use custom patch for playing and generation"};
    std::array<juce::ComboBox,3> waveMenus, lfoMenus, lfoShapes;
    std::array<juce::Slider,SynthPatch::size> knobs;
    std::array<juce::Label,SynthPatch::size> labels;
    std::array<juce::Rectangle<int>,3> panels;
    std::array<juce::Rectangle<int>,7> graphs;
    std::array<juce::Rectangle<int>,3> lfoHeaders;

    void layoutInstrument() {
        using namespace juce;
        auto area=getLocalBounds().reduced(6);
        const bool resonance=showResonator();
        auto toolbar=area.removeFromTop(27);
        enable.setBounds(toolbar.removeFromLeft(std::min(286,toolbar.getWidth()/3)));
        resonatorMode.setBounds(toolbar.removeFromLeft(108));
        material.setVisible(resonance);
        rhythm.setVisible(resonance);
        for (auto& item:resonatorKnobs) item.setVisible(resonance);
        for (auto& item:resonatorLabels) item.setVisible(resonance);
        for (auto& item:resonatorLocks) item.setVisible(resonance);
        for (auto& menu:waveMenus) menu.setVisible(!resonance);
        for (auto& menu:lfoMenus) menu.setVisible(!resonance);
        for (auto& menu:lfoShapes) menu.setVisible(!resonance);
        for (size_t i=0;i<knobs.size();++i) {
            knobs[i].setVisible(false);
            labels[i].setVisible(false);
        }
        auto top=area.removeFromTop(area.getHeight()*45/100);
        if (resonance) {
            resonatorPanel=top.withWidth(top.getWidth()*52/100).reduced(3);
            auto controls=resonatorPanel.reduced(8).withTrimmedTop(21);
            auto selectors=controls.removeFromTop(25);
            material.setBounds(selectors.removeFromLeft(selectors.getWidth()/2).reduced(2,0));
            rhythm.setBounds(selectors.reduced(2,0));
            auto locks=controls.removeFromBottom(22);
            for (size_t i=0;i<resonatorLocks.size();++i)
                resonatorLocks[i].setBounds(locks.removeFromLeft(locks.getWidth()/int(resonatorLocks.size()-i)));
            for (size_t i=0;i<resonatorKnobs.size();++i) {
                auto cell=controls.removeFromLeft(controls.getWidth()/int(resonatorKnobs.size()-i));
                resonatorLabels[i].setBounds(cell.removeFromTop(16));
                resonatorKnobs[i].setBounds(cell);
            }
            return;
        }
        auto middle=top.removeFromLeft(top.getWidth()*51/100);
        auto filter=top.removeFromLeft(top.getWidth()*28/100);
        auto envelope=top;
        instrumentPanels[0]=middle.reduced(3);
        instrumentPanels[1]=filter.reduced(3);
        instrumentPanels[2]=envelope.reduced(3);
        for (int i=0;i<3;++i)
            instrumentPanels[size_t(3+i)]=area.removeFromLeft(area.getWidth()/(3-i)).reduced(3);
        auto oscillators=instrumentPanels[0].reduced(10).withTrimmedTop(21);
        auto shapes=oscillators.removeFromLeft(oscillators.getWidth()*30/100).withTrimmedLeft(47);
        for (size_t i=0;i<waveMenus.size();++i)
            waveMenus[i].setBounds(shapes.removeFromTop(shapes.getHeight()/int(waveMenus.size()-i)).reduced(3,3));
        placeKnobs(oscillators.reduced(3,0),{SynthPatch::blend,SynthPatch::detune,SynthPatch::levelC,SynthPatch::detuneC});
        placeKnobs(instrumentPanels[1].reduced(22,8).withTrimmedTop(21),{SynthPatch::cutoff});
        placeKnobs(instrumentPanels[2].reduced(12,8).withTrimmedTop(21),
                   {SynthPatch::attack,SynthPatch::decay,SynthPatch::sustain,SynthPatch::release});
        for (size_t i=0;i<lfoMenus.size();++i) {
            auto cell=instrumentPanels[3+i].reduced(12);
            auto heading=cell.removeFromTop(23);
            lfoShapes[i].setBounds(heading.removeFromRight(std::min(96,heading.getWidth()/3)));
            auto destination=cell.removeFromRight(cell.getWidth()*41/100).reduced(3,0);
            lfoMenus[i].setBounds(destination.withSizeKeepingCentre(destination.getWidth(),25));
            placeKnobs(cell,{SynthPatch::rateControls[i],SynthPatch::depthControls[i]});
        }
    }

    void configureMenu(juce::ComboBox& menu, int index, const juce::String& name, const juce::StringArray& options) {
        menu.setName(name);
        menu.addItemList(options,1);
        menu.onChange = [this,index,box=&menu] {
            patch.values[index] = std::max(0,box->getSelectedId()-1);
            notify();
        };
        addAndMakeVisible(menu);
    }

    void notify() {
        if (onEdit) onEdit(patch);
        repaint();
    }
    void placeKnobs(juce::Rectangle<int> row, std::initializer_list<int> ids) {
        const auto width = row.getWidth()/int(ids.size());
        for (const auto index : ids) {
            auto cell = row.removeFromLeft(width);
            labels[index].setVisible(true);
            knobs[index].setVisible(true);
            labels[index].setBounds(cell.removeFromTop(17));
            knobs[index].setTextBoxStyle(juce::Slider::TextBoxBelow,false,std::min(64,cell.getWidth()),18);
            knobs[index].setBounds(cell);
        }
    }
};
}
