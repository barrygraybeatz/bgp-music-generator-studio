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
            "Sustain", "Release", "Rate", "Depth", "Destination"};
        for (const int index : {SynthPatch::waveA, SynthPatch::waveB, SynthPatch::lfoTarget}) {
            auto& menu = menus[index == SynthPatch::waveA ? 0 : index == SynthPatch::waveB ? 1 : 2];
            menu.setName(names[index]);
            menu.addItemList(index == SynthPatch::lfoTarget ? StringArray{"Amplitude", "Cutoff"}
                                                            : StringArray{"Sine", "Saw", "Triangle", "Square"}, 1);
            menu.onChange = [this, index, box = &menu] {
                patch.values[index] = box->getSelectedId() - 1;
                notify();
            };
            addAndMakeVisible(menu);
        }
        for (const int index : {SynthPatch::blend, SynthPatch::detune, SynthPatch::cutoff, SynthPatch::attack,
                               SynthPatch::decay, SynthPatch::sustain, SynthPatch::release,
                               SynthPatch::lfoRate, SynthPatch::lfoDepth}) {
            auto& knob = knobs[index];
            knob.setName(names[index]);
            knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle(Slider::TextBoxBelow,false,64,18);
            knob.setRange(SynthPatch::minimum[index],SynthPatch::maximum[index],1);
            knob.setDoubleClickReturnValue(true,SynthPatch::defaults[index]);
            if (index == SynthPatch::lfoRate) {
                knob.textFromValueFunction = [](double v) { return String(v * 0.1,1) + " Hz"; };
                knob.valueFromTextFunction = [](const String& t) { return t.getDoubleValue() * 10; };
            } else {
                knob.setTextValueSuffix(index == SynthPatch::detune ? " ct" :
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

    void sync(const SynthPatch& settings) {
        using namespace juce;
        patch = settings;
        enable.setToggleState(patch.enabled,dontSendNotification);
        menus[0].setSelectedId(patch.values[SynthPatch::waveA]+1,dontSendNotification);
        menus[1].setSelectedId(patch.values[SynthPatch::waveB]+1,dontSendNotification);
        menus[2].setSelectedId(patch.values[SynthPatch::lfoTarget]+1,dontSendNotification);
        for (size_t i=0;i<knobs.size();++i)
            if (knobs[i].isVisible()) knobs[i].setValue(patch.values[i],dontSendNotification);
        repaint();
    }

    void resized() override {
        auto body = getLocalBounds().reduced(10);
        enable.setBounds(body.removeFromTop(26));
        const int osc = body.getWidth() * 48 / 100;
        const int env = body.getWidth() * 28 / 100;
        panels[0] = body.removeFromLeft(osc).reduced(4);
        panels[1] = body.removeFromLeft(env).reduced(4);
        panels[2] = body.reduced(4);
        auto oscillators = panels[0].reduced(8);
        auto envelope = panels[1].reduced(8);
        auto modulation = panels[2].reduced(8);
        for (auto* block : {&oscillators,&envelope,&modulation}) block->removeFromTop(22);
        auto menuRow = oscillators.removeFromTop(25);
        menus[0].setBounds(menuRow.removeFromLeft(menuRow.getWidth()/2).reduced(2,0));
        menus[1].setBounds(menuRow.reduced(2,0));
        auto shapes = oscillators.removeFromTop(oscillators.getHeight()*55/100);
        graphs[0] = shapes.removeFromLeft(shapes.getWidth()/2).reduced(2,5);
        graphs[1] = shapes.reduced(2,5);
        placeKnobs(oscillators,{SynthPatch::blend,SynthPatch::detune,SynthPatch::cutoff});
        graphs[2] = envelope.removeFromTop(envelope.getHeight()*58/100).reduced(3,5);
        placeKnobs(envelope,{SynthPatch::attack,SynthPatch::decay,SynthPatch::sustain,SynthPatch::release});
        menus[2].setBounds(modulation.removeFromTop(25));
        graphs[3] = modulation.removeFromTop(modulation.getHeight()*55/100).reduced(3,5);
        placeKnobs(modulation,{SynthPatch::lfoRate,SynthPatch::lfoDepth});
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(Colour(0xff100d0c));
        const char* titles[]{"OSCILLATORS A / B","AMPLITUDE ENVELOPE","LFO"};
        for (size_t i=0; i<panels.size(); ++i) {
            StudioLook::strokeGold(g,panels[i].toFloat(),5,1);
            g.setColour(Colour(0xffffd691));
            g.setFont(FontOptions(15.f).withStyle("Bold"));
            g.drawFittedText(titles[i],panels[i].withHeight(23).reduced(8,0),Justification::centredLeft,1);
        }
        for (size_t i=0; i<graphs.size(); ++i) {
            const auto bounds = graphs[i].toFloat();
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
                if (i < 2) v = SynthPatch::wave(patch.values[i], t*SynthPatch::tau, 12);
                else if (i == 3) v = std::sin(t*SynthPatch::tau) * patch.values[SynthPatch::lfoDepth]/100.0;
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
            g.setColour(Colour(i==3 ? 0xffff633e : 0xffffbd53));
            g.strokePath(trace,PathStrokeType(1.7f));
        }
    }

private:
    SynthPatch patch;
    juce::ToggleButton enable{"Use custom patch for playing and generation"};
    std::array<juce::ComboBox,3> menus;
    std::array<juce::Slider,SynthPatch::size> knobs;
    std::array<juce::Label,SynthPatch::size> labels;
    std::array<juce::Rectangle<int>,3> panels;
    std::array<juce::Rectangle<int>,4> graphs;

    void notify() {
        if (onEdit) onEdit(patch);
        repaint();
    }
    void placeKnobs(juce::Rectangle<int> row, std::initializer_list<int> ids) {
        const auto width = row.getWidth()/int(ids.size());
        for (const auto index : ids) {
            auto cell = row.removeFromLeft(width);
            labels[index].setBounds(cell.removeFromTop(17));
            knobs[index].setBounds(cell);
        }
    }
};
}
