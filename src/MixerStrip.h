#pragma once
#include "StudioLook.h"
#include <atomic>

namespace bgp {
class MixerStrip : public juce::Component, private juce::Timer {
public:
    juce::Label name;
    juce::Slider gain,pan;
    juce::TextButton mute{"M"},solo{"S"};
    const std::atomic<float>* meter=nullptr;

    MixerStrip() {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&name,&gain,&pan,&mute,&solo}) addAndMakeVisible(*c);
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
        pan.setTextBoxStyle(Slider::NoTextBox,false,0,0);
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
    void resized() override {
        auto area=getLocalBounds().reduced(4,5);
        name.setBounds(area.removeFromTop(25));
        if (pan.isVisible()) pan.setBounds(area.removeFromTop(std::min(54,area.getHeight()/4)).reduced(4,0));
        auto buttons=area.removeFromBottom(26);
        mute.setBounds(buttons.removeFromLeft(buttons.getWidth()/2).reduced(1));
        solo.setBounds(buttons.reduced(1));
        level=area.removeFromRight(std::max(6,area.getWidth()/5)).reduced(1,14);
        gain.setBounds(area);
    }
    void paint(juce::Graphics& g) override {
        using namespace juce;
        const auto face=getLocalBounds().toFloat().reduced(1);
        g.setGradientFill(ColourGradient(Colour(0xff302824),face.getTopLeft(),Colour(0xff100d0e),face.getBottomLeft(),false));
        g.fillRoundedRectangle(face,5);
        g.setColour(Colour(0x907c5d39));
        g.drawRoundedRectangle(face.reduced(0.5f),5,1);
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
