#pragma once
#include "StudioLook.h"
#include "MixerRack.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

namespace bgp {
class MixerInsert : public juce::TextButton, public juce::DragAndDropTarget {
public:
    std::function<void(int)> assign;
    bool isInterestedInDragSource(const SourceDetails& source) override {
        return source.description.toString().startsWith("mixer-effect:");
    }
    void itemDropped(const SourceDetails& source) override {
        if (isInterestedInDragSource(source) && assign)
            assign(source.description.toString().fromFirstOccurrenceOf(":",false,false).getIntValue());
    }
};

class MixerEffectTile : public juce::TextButton {
public:
    int effect=0;
    void mouseDrag(const juce::MouseEvent& event) override {
        if (!event.mouseWasDraggedSinceMouseDown()) return;
        if (auto* drag=juce::DragAndDropContainer::findParentDragContainerFor(this);
            drag && !drag->isDragAndDropActive())
            drag->startDragging("mixer-effect:"+juce::String(effect),this);
    }
};

class MixerStrip : public juce::Component, private juce::Timer {
public:
    juce::Label name;
    juce::Slider gain,pan;
    juce::TextButton mute{"M"},solo{"S"},route{"GROUP"};
    std::array<MixerInsert,MixerChannelSettings::slots> inserts;
    juce::Colour accent{0xffd7a14f};
    void showInserts(const MixerChannelSettings& settings) {
        for (size_t slot=0;slot<inserts.size();++slot) {
            const int id=settings.inserts[slot];
            inserts[slot].setButtonText(id ? SynthRackSettings::names[id-1] : "+ FX");
            inserts[slot].setColour(juce::TextButton::buttonColourId,juce::Colour(id ? 0xff49221c : 0xff111016));
        }
    }
    const std::atomic<float>* meter=nullptr;

    MixerStrip() {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&name,&gain,&pan,&mute,&solo,&route}) addAndMakeVisible(*c);
        name.setJustificationType(Justification::centred);
        name.setColour(Label::textColourId,Colour(0xfff3d39c));
        name.setFont(FontOptions(12).withStyle("Bold"));
        static ConsoleLook consoleLook;
        gain.setLookAndFeel(&consoleLook);
        gain.setSliderStyle(Slider::LinearVertical);
        gain.setTextBoxStyle(Slider::TextBoxBelow,false,48,18);
        gain.setColour(Slider::trackColourId,Colour(0xffb58b43));
        gain.setColour(Slider::thumbColourId,Colour(0xffe8ca98));
        pan.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle(Slider::TextBoxBelow,false,48,16);
        pan.textFromValueFunction=[](double value) {
            return value==0 ? String("PAN C") : (value<0 ? "L " : "R ")+String(int(std::abs(value)));
        };
        pan.valueFromTextFunction=[](const String& text) {
            const auto x=text.retainCharacters("0123456789").getIntValue();
            return double(text.trimStart().startsWithIgnoreCase("L") || text.trimStart().startsWith("-") ? -x : x);
        };
        route.setClickingTogglesState(true);
        route.setTooltip("Send this channel to the Group bus instead of its direct output.");
        for (auto& insert : inserts) {
            addAndMakeVisible(insert);
            insert.setTooltip("Drop an effect here, or click to choose or remove one.");
        }
        pan.setDoubleClickReturnValue(true,0);
        mute.setClickingTogglesState(true);
        solo.setClickingTogglesState(true);
        mute.setTooltip("Mute channel");
        solo.setTooltip("Solo channel");
    }
    ~MixerStrip() override { gain.setLookAndFeel(nullptr); }
    void visibilityChanged() override {
        if (isShowing()) startTimerHz(24);
        else stopTimer();
    }
    void parentHierarchyChanged() override { visibilityChanged(); }
    void setCompact(bool compact) {
        if (compact==compactMode) return;
        if (compact) {
            hasPan=pan.isVisible();
            hasRoute=route.isVisible();
        }
        compactMode=compact;
        pan.setVisible(!compact && hasPan);
        route.setVisible(!compact && hasRoute);
        for (auto& insert : inserts) insert.setVisible(!compact);
        resized();
    }
    void resized() override {
        auto area=getLocalBounds().reduced(4,5);
        name.setBounds(area.removeFromTop(23));
        if (!compactMode) for (auto& insert : inserts) insert.setBounds(area.removeFromTop(21).reduced(1,1));
        if (pan.isVisible()) pan.setBounds(area.removeFromTop(63).reduced(3,0));
        if (route.isVisible()) route.setBounds(area.removeFromBottom(26).reduced(1));
        if (mute.isVisible() || solo.isVisible()) {
            auto buttons=area.removeFromBottom(24);
            mute.setBounds(buttons.removeFromLeft(solo.isVisible() ? buttons.getWidth()/2 : buttons.getWidth()).reduced(1));
            solo.setBounds(buttons.reduced(1));
        }
        level=area.removeFromRight(std::max(10,area.getWidth()/5)).reduced(1,9);
        gain.setBounds(area);
    }
    void paint(juce::Graphics& g) override {
        using namespace juce;
        auto face=getLocalBounds().toFloat().reduced(1);
        g.setGradientFill(ColourGradient(Colour(0xff322c36),face.getTopLeft(),Colour(0xff0b0a10),face.getBottomLeft(),false));
        g.fillRoundedRectangle(face,5);
        g.setColour(Colour(0x907c5d39));
        g.drawRoundedRectangle(face.reduced(0.5f),5,1);
        g.setColour(accent);
        g.fillRoundedRectangle(face.removeFromTop(3).reduced(5,0),1.5f);
        g.setColour(Colour(0xff050505));
        g.fillRoundedRectangle(level.toFloat(),2);
        const int bars=22;
        for (int i=0;i<bars;++i) {
            const auto bottom=level.getBottom()-i*level.getHeight()/bars;
            const auto top=level.getBottom()-(i+1)*level.getHeight()/bars;
            const float levelDb=-60.f+60.f*(i+1)/bars;
            const auto ink=i>=20 ? Colour(0xffec3934) : i>=16 ? Colour(0xffe6bd50) : Colour(0xff73ba70);
            g.setColour(ink.withAlpha(displayDb>=levelDb ? 1.f : 0.10f));
            g.fillRect(level.getX()+1,top+1,std::max(0,level.getWidth()-2),std::max(1,bottom-top-1));
        }
    }
private:
    bool compactMode=false,hasPan=true,hasRoute=true;
    struct ConsoleLook : juce::LookAndFeel_V4 {
        void drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,float position,float,float,
                              juce::Slider::SliderStyle,juce::Slider&) override {
            using namespace juce;
            const float middle=x+width*0.48f;
            const auto rail=Rectangle<float>(middle-2,y+4.f,4,std::max(0.f,height-8.f));
            g.setColour(Colour(0xff070606));
            g.fillRoundedRectangle(rail,2);
            g.setColour(Colour(0xff4b423b));
            g.drawRoundedRectangle(rail.expanded(0.5f),2,0.8f);
            for (int i=0;i<=10;++i) {
                const float tick=y+5+(height-10)*i/10.0f;
                g.setColour(Colour(i%5==0 ? 0xffb59772 : 0xff665340));
                g.drawLine(middle+6,tick,middle+(i%5==0 ? 13.f : 10.f),tick);
            }
            const auto cap=Rectangle<float>(std::min(23.f,width*0.62f),13).withCentre({middle,position});
            g.setColour(Colour(0xa9000000));
            g.fillRoundedRectangle(cap.translated(1,2),2);
            ColourGradient metal(Colour(0xffd5c5ad),cap.getTopLeft(),Colour(0xff665b51),cap.getBottomLeft(),false);
            metal.addColour(0.40,Colour(0xff82796d));
            metal.addColour(0.52,Colour(0xffe4d5bd));
            g.setGradientFill(metal);
            g.fillRoundedRectangle(cap,2);
            g.setColour(Colour(0xff463931));
            g.drawHorizontalLine(int(cap.getCentreY()),cap.getX()+2,cap.getRight()-2);
        }
    };
    juce::Rectangle<int> level;
    float displayDb=-60.f;
    void timerCallback() override {
        if (!meter) return;
        const auto next=juce::Decibels::gainToDecibels(meter->load(std::memory_order_relaxed),-60.f);
        displayDb=std::max(next,displayDb-2.5f);
        repaint(level);
    }
};
}
