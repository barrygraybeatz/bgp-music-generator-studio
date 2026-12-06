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
            notify();
        };
        constexpr std::array<const char*, SynthPatch::size> names{
            "Wave A", "Wave B", "A/B Blend", "B Detune", "Cutoff", "Attack", "Decay",
            "Sustain", "Release", "Rate", "Depth", "Destination", "Wave C", "C Blend",
            "C Detune", "Rate", "Depth", "Destination", "Rate", "Depth", "Destination"};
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

    void useRackPages() {
        paged=true;
        constexpr std::array<const char*,4> names{"Oscillators","Filter","Envelope","LFO"};
        for (size_t i=0;i<pageButtons.size();++i) {
            auto& button=pageButtons[i];
            button.setButtonText(names[i]);
            button.onClick=[this,i] { page=int(i); resized(); repaint(); };
            addAndMakeVisible(button);
        }
        resized();
    }

    void sync(const SynthPatch& settings) {
        using namespace juce;
        patch = settings;
        enable.setToggleState(patch.enabled,dontSendNotification);
        for (size_t i=0;i<waveMenus.size();++i) {
            waveMenus[i].setSelectedId(patch.values[SynthPatch::waveControls[i]]+1,dontSendNotification);
            lfoMenus[i].setSelectedId(patch.values[SynthPatch::targetControls[i]]+1,dontSendNotification);
        }
        for (size_t i=0;i<knobs.size();++i)
            if (knobs[i].getName().isNotEmpty()) knobs[i].setValue(patch.values[i],dontSendNotification);
        repaint();
    }

    void resized() override {
        auto body = getLocalBounds().reduced(10);
        enable.setBounds(body.removeFromTop(26));
        if (paged) {
            auto tabs=body.removeFromTop(32);
            for (size_t i=0;i<pageButtons.size();++i) {
                auto& button=pageButtons[i];
                button.setBounds(tabs.removeFromLeft(132).reduced(2));
                button.setToggleState(int(i)==page,juce::dontSendNotification);
            }
            body.removeFromTop(4);
            panels.fill({});
            graphs.fill({});
            lfoHeaders.fill({});
            for (auto* list : {&waveMenus,&lfoMenus})
                for (auto& menu : *list) menu.setVisible(false);
            for (size_t i=0;i<knobs.size();++i) {
                knobs[i].setVisible(false);
                labels[i].setVisible(false);
            }
            const auto reserve=std::min(232,body.getWidth()/4);
            const auto filter=body.removeFromRight(reserve).reduced(5,2);
            filterPanel=filter;
            auto filterControl=filter.reduced(14).withTrimmedTop(23);
            if (page==1) {
                filterPanel=filterPanel.getUnion(body.reduced(4));
                filterControl=filterPanel.reduced(14).withTrimmedTop(23);
            }
            placeKnobs(filterControl.withSizeKeepingCentre(std::min(220,filterControl.getWidth()),filterControl.getHeight()),
                       {SynthPatch::cutoff});
            if (page==1) return;
            const auto panelIndex=page==0 ? 0 : page==2 ? 1 : 2;
            panels[size_t(panelIndex)]=body.reduced(4);
            auto interior=panels[size_t(panelIndex)].reduced(8).withTrimmedTop(23);
            if (page==0) {
                auto menus=interior.removeFromTop(26);
                auto traces=interior.removeFromTop(interior.getHeight()/2);
                for (int i=0;i<3;++i) {
                    waveMenus[i].setVisible(true);
                    waveMenus[i].setBounds(menus.removeFromLeft(menus.getWidth()/(3-i)).reduced(3,0));
                    graphs[i]=traces.removeFromLeft(traces.getWidth()/(3-i)).reduced(4,5);
                }
                placeKnobs(interior,{SynthPatch::blend,SynthPatch::detune,SynthPatch::levelC,SynthPatch::detuneC});
            } else if (page==2) {
                graphs[3]=interior.removeFromTop(interior.getHeight()/2).reduced(3,5);
                placeKnobs(interior,{SynthPatch::attack,SynthPatch::decay,SynthPatch::sustain,SynthPatch::release});
            } else {
                for (int i=0;i<3;++i) {
                    auto column=interior.removeFromLeft(interior.getWidth()/(3-i)).reduced(5,0);
                    lfoHeaders[i]=column.removeFromTop(17);
                    lfoMenus[i].setVisible(true);
                    lfoMenus[i].setBounds(column.removeFromTop(24));
                    graphs[i+4]=column.removeFromTop(column.getHeight()/2).reduced(0,5);
                    placeKnobs(column,{SynthPatch::rateControls[i],SynthPatch::depthControls[i]});
                }
            }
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
        g.fillAll(StudioLook::surfaceFor(*this,Colour(0xff101012),.13f));
        const char* titles[]{"OSCILLATORS A / B / C","AMPLITUDE ENVELOPE","MODULATION"};
        if (paged && !filterPanel.isEmpty()) {
            StudioLook::strokeGold(g,filterPanel.toFloat(),5,1);
            g.setColour(Colour(0xffffd691));
            g.setFont(FontOptions(15.f).withStyle("Bold"));
            g.drawFittedText("FILTER",filterPanel.withHeight(23).reduced(8,0),Justification::centredLeft,1);
        }
        for (size_t i=0; i<panels.size(); ++i) {
            if (panels[i].isEmpty()) continue;
            StudioLook::strokeGold(g,panels[i].toFloat(),5,1);
            g.setColour(Colour(0xffffd691));
            g.setFont(FontOptions(15.f).withStyle("Bold"));
            g.drawFittedText(titles[i],panels[i].withHeight(23).reduced(8,0),Justification::centredLeft,1);
        }
        for (size_t i=0;i<lfoHeaders.size();++i)
            g.drawFittedText("LFO "+String(int(i)+1),lfoHeaders[i],Justification::centred,1);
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
                else if (i >= 4) v = std::sin(t*SynthPatch::tau) * patch.values[SynthPatch::depthControls[i-4]]/100.0;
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
    bool paged=false;
    int page=0;
    juce::Rectangle<int> filterPanel;
    std::array<juce::TextButton,4> pageButtons;
    juce::ToggleButton enable{"Use custom patch for playing and generation"};
    std::array<juce::ComboBox,3> waveMenus, lfoMenus;
    std::array<juce::Slider,SynthPatch::size> knobs;
    std::array<juce::Label,SynthPatch::size> labels;
    std::array<juce::Rectangle<int>,3> panels;
    std::array<juce::Rectangle<int>,7> graphs;
    std::array<juce::Rectangle<int>,3> lfoHeaders;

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
