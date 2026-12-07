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
        juce::StringArray shapes;
        for (auto* shape : SynthPatch::lfoShapeNames) shapes.add(shape);
        for (size_t i=0;i<lfoShapes.size();++i)
            configureMenu(lfoShapes[i],SynthPatch::lfoShapeControls[i],
                          "LFO "+juce::String(int(i)+1)+" Shape",shapes);
        sync(patch);
    }

    static void metalPanel(juce::Graphics& g,juce::Rectangle<float> box) {
        using namespace juce;
        static const auto grain=[] {
            Image tile(Image::ARGB,128,128,true);
            Random random(4529);
            for (int y=0;y<tile.getHeight();++y)
                for (int x=0;x<tile.getWidth();++x)
                    tile.setPixelAt(x,y,Colour::fromFloatRGBA(.75f,.69f,.59f,random.nextFloat()*.12f));
            return tile;
        }();
        g.setColour(Colour(0xff080808));
        g.fillRoundedRectangle(box.translated(0,2),5);
        g.setGradientFill(ColourGradient(Colour(0xff393638),box.getTopLeft(),Colour(0xff171719),box.getBottomRight(),false));
        g.fillRoundedRectangle(box,5);
        g.setTiledImageFill(grain,0,0,.8f);
        g.fillRoundedRectangle(box.reduced(1),4);
        g.setColour(Colour(0xff766352));
        g.drawRoundedRectangle(box.reduced(.5f),5,1);
        g.setColour(Colour(0xff0a0a0b));
        g.drawRoundedRectangle(box.reduced(2),4,1.2f);
        for (float x : {box.getX()+7,box.getRight()-7}) {
            for (float y : {box.getY()+7,box.getBottom()-7}) {
                const Rectangle<float> screw(x-2.5f,y-2.5f,5,5);
                g.setGradientFill(ColourGradient(Colour(0xffb58f6c),screw.getTopLeft(),Colour(0xff35271e),screw.getBottomRight(),false));
                g.fillEllipse(screw);
                g.setColour(Colour(0xff201611));
                g.drawLine(x-1.2f,y+1.2f,x+1.2f,y-1.2f,1);
            }
        }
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
        repaint();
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
        if (fullPanel) {
            const auto title=[&](const String& text,Rectangle<int> box) {
                g.setColour(Colour(0xffffe0b2));
                g.setFont(FontOptions(19.f).withStyle("Bold").withHorizontalScale(.88f));
                g.drawFittedText(text,box.withHeight(28).reduced(14,0),Justification::centredLeft,1);
            };
            for (size_t i=0;i<instrumentPanels.size();++i)
                metalPanel(g,instrumentPanels[i].toFloat());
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
        auto top=area.removeFromTop(area.getHeight()*29/100);
        top.removeFromLeft(top.getWidth()*43/100);
        auto middle=area.removeFromTop(area.getHeight()*53/100);
        auto filter=middle.removeFromLeft(middle.getWidth()/5);
        auto envelope=middle.removeFromLeft(middle.getWidth()*58/100);
        instrumentPanels[0]=top.reduced(3);
        instrumentPanels[1]=filter.reduced(3);
        instrumentPanels[2]=envelope.reduced(3);
        for (int i=0;i<3;++i)
            instrumentPanels[size_t(3+i)]=area.removeFromLeft(area.getWidth()/(3-i)).reduced(3);
        enable.setBounds(getLocalBounds().withHeight(24).withTrimmedLeft(14).translated(0,6));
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
        for (auto& knob : knobs) knob.getProperties().set("synthBrass",true);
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
