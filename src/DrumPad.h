#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
class DrumPad final : public juce::TextButton, private juce::Timer {
public:
    int number=0;
    juce::String voice;
    bool selected=false;
    void flash() {
        lit=true;
        startTimer(110);
        repaint();
    }
    void paintButton(juce::Graphics& g,bool hover,bool down) override {
        using namespace juce;
        const bool hit=isEnabled() && (down || lit || getToggleState());
        const auto shell=getLocalBounds().toFloat().reduced(1.5f);
        const auto surface=shell.reduced(4.0f);
        g.setColour(Colour(0xff09070a));
        g.fillRoundedRectangle(shell,7);
        g.setColour(Colour(hit ? 0xffffbf69 : selected ? 0xffbc985b : 0xff62504a));
        g.drawRoundedRectangle(shell.reduced(0.5f),7,hit ? 2.5f : 1.f);
        const auto top=Colour(hit ? 0xffffd081 : hover ? 0xff584047 : 0xff373036);
        const auto bottom=Colour(hit ? 0xffb65718 : 0xff211c24);
        g.setGradientFill(ColourGradient(top,surface.getTopLeft(),bottom,surface.getBottomLeft(),false));
        g.fillRoundedRectangle(surface,5);
        g.setColour(Colour(hit ? 0xffffcc78 : 0xff867169));
        g.drawRoundedRectangle(surface,5,1.f);
        auto text=surface.reduced(5).getSmallestIntegerContainer();
        g.setFont(FontOptions(jlimit(7.f,13.f,surface.getHeight()*0.18f)).withStyle("Bold"));
        g.setColour(Colour(hit ? 0xff28150a : 0xffd8ab65));
        g.drawText(String(number).paddedLeft('0',2),text.removeFromTop(jlimit(10,text.getHeight(),int(surface.getHeight()*0.27f))),
                   Justification::centredLeft);
        g.setFont(FontOptions(jlimit(7.f,14.f,surface.getHeight()*0.19f)).withStyle("Bold"));
        g.setColour(Colour(hit ? 0xff28150a : 0xffffedcc));
        g.drawFittedText(voice,text.reduced(1,0),Justification::centred,2);
    }

private:
    bool lit=false;
    void timerCallback() override {
        stopTimer();
        lit=false;
        repaint();
    }
};
}
