#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
class HitmakerGenerateButton final : public juce::TextButton, private juce::Timer {
public:
    HitmakerGenerateButton() : TextButton("GENERATE MIDI") {
        setTooltip("Generate MIDI. The gloves clash when a new pattern is generated.");
    }

    void hit() {
        started = juce::Time::getMillisecondCounterHiRes();
        startTimerHz(60);
        repaint();
    }

    void paintButton(juce::Graphics& g,bool highlighted,bool down) override {
        using namespace juce;
        auto& skin = getLookAndFeel();
        skin.drawButtonBackground(g,*this,findColour(TextButton::buttonColourId),highlighted,down);
        const auto area = getLocalBounds().toFloat();
        const auto centre = area.getCentreX();
        const auto width = std::min(area.getHeight()*0.51f,area.getWidth()*0.17f);
        const auto height = width*0.72f;
        const auto y = area.getHeight()*0.32f;
        const double elapsed = Time::getMillisecondCounterHiRes() - started;
        const float travel = started < 0 || elapsed >= duration ? 0.0f
            : elapsed <= impactTime ? float(elapsed/impactTime)
                                   : 1.0f-float((elapsed-impactTime)/(duration-impactTime));
        const auto separation = width*(0.69f-0.25f*travel);
        if (started >= 0 && elapsed >= impactTime && elapsed < impactTime + 105)
            drawImpact(g,{centre,y},width,float((elapsed-impactTime)/105));
        drawGlove(g,{centre-separation-width*0.5f,y-height*0.5f,width,height},false);
        drawGlove(g,{centre+separation-width*0.5f,y-height*0.5f,width,height},true);
        const auto label = area.withTrimmedTop(area.getHeight()*0.58f).reduced(7,3);
        g.setColour(Colour(0xfffff3d8));
        g.setFont(FontOptions(jlimit(10.0f,30.0f,area.getHeight()*0.31f)).withStyle("Bold"));
        g.drawFittedText(getButtonText(),label.getSmallestIntegerContainer(),Justification::centred,1);
    }

private:
    static constexpr double impactTime = 112.0, duration = 310.0;
    double started = -1;

    void timerCallback() override {
        if (juce::Time::getMillisecondCounterHiRes()-started >= duration) {
            stopTimer();
            started=-1;
        }
        repaint();
    }

    static void drawGlove(juce::Graphics& g,juce::Rectangle<float> box,bool mirrored) {
        using namespace juce;
        Graphics::ScopedSaveState state(g);
        const auto transform = mirrored
            ? AffineTransform(-box.getWidth()/64,0,box.getRight(),0,box.getHeight()/46,box.getY())
            : AffineTransform(box.getWidth()/64,0,box.getX(),0,box.getHeight()/46,box.getY());
        g.addTransform(transform);
        Path glove;
        glove.startNewSubPath(12,13);
        glove.cubicTo(19,3,34,0,48,1);
        glove.cubicTo(60,2,65,12,62,23);
        glove.cubicTo(60,32,54,37,45,39);
        glove.cubicTo(39,46,31,47,24,40);
        glove.lineTo(13,39);
        glove.closeSubPath();
        ColourGradient leather(Colour(0xffff6347),23,1,Colour(0xff640906),38,45,false);
        leather.addColour(0.38,Colour(0xffe02a17));
        g.setGradientFill(leather);
        g.fillPath(glove);
        g.setColour(Colour(0xffff9c68));
        g.strokePath(glove,PathStrokeType(1.2f));
        g.setColour(Colour(0xff861009));
        g.fillRoundedRectangle(0,14,19,26,4);
        g.setColour(Colour(0xfff3bf66));
        g.drawRoundedRectangle(0.6f,14.6f,17.8f,24.8f,3,1.3f);
        g.drawLine(5,17,5,37,1.1f);
        Path seam;
        seam.startNewSubPath(25,29);
        seam.quadraticTo(38,17,48,26);
        seam.quadraticTo(49,33,43,38);
        g.setColour(Colour(0xff7b100a));
        g.strokePath(seam,PathStrokeType(1.6f));
        g.setColour(Colour(0x99ffd5a1));
        g.drawLine(29,7,48,5,1.8f);
    }

    static void drawImpact(juce::Graphics& g,juce::Point<float> centre,float size,float progress) {
        using namespace juce;
        g.setGradientFill(ColourGradient(Colour(0xffffdb70).withAlpha(0.9f*(1-progress)),centre,
                                          Colours::transparentBlack,centre.translated(size*0.85f,0),true));
        g.fillEllipse(centre.x-size,centre.y-size,2*size,2*size);
        g.setColour(Colour(0xffffdc83).withAlpha(1-progress));
        for (float angle : {0.3f,0.95f,1.8f,2.6f,3.4f,4.15f,5.1f,5.8f}) {
            const auto inner = centre.getPointOnCircumference(size*(0.22f+0.36f*progress),angle);
            const auto outer = centre.getPointOnCircumference(size*(0.7f+0.4f*progress),angle);
            g.drawLine(Line<float>(inner,outer),1.8f);
        }
    }
};
}
