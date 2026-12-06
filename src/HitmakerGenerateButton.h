#pragma once
#include "StudioLook.h"

namespace bgp {
class HitmakerGenerateButton final : public juce::TextButton, private juce::Timer {
public:
    HitmakerGenerateButton() : TextButton("GENERATE MIDI") {}

    void setAccent(juce::Colour colour) { accent=colour; repaint(); }

    void setCompactLabel(bool compact) { compactLabel=compact; repaint(); }

    void hit() {
        pulseStart=juce::Time::getMillisecondCounterHiRes();
        startTimerHz(30);
        repaint();
    }

    void paintButton(juce::Graphics& g,bool highlighted,bool down) override {
        using namespace juce;
        const auto area=getLocalBounds().toFloat().reduced(3);
        if (area.isEmpty()) return;
        const bool wide=area.getWidth()>area.getHeight()*1.65f;
        const auto diameter=std::min(area.getHeight(),area.getWidth())*(wide ? .93f : .96f);
        const auto center=wide ? Point<float>{area.getX()+diameter*.57f,area.getCentreY()} : area.getCentre();
        const auto rim=Rectangle<float>(diameter,diameter).withCentre(center);
        const auto enamel=rim.reduced(diameter*.075f);
        ColourGradient brass(Colour(0xffffe0a5),rim.getTopLeft(),Colour(0xff47301d),rim.getBottomRight(),false);
        brass.addColour(.41,Colour(0xff8b5e37));
        brass.addColour(.62,Colour(0xfff5ce92));
        g.setGradientFill(brass);
        g.fillEllipse(rim);
        const auto elapsed=Time::getMillisecondCounterHiRes()-pulseStart;
        const float pulse=pulseStart>=0 ? float(std::max(0.0,1.0-elapsed/440.0)) : 0.f;
        const auto red=accent.brighter(highlighted || down ? .25f : .06f);
        const auto focus=enamel.getCentre().translated(0,diameter*.10f);
        ColourGradient lacquer(red.darker(.23f).brighter(pulse*.17f),focus,
                               red.darker(1.20f),focus.translated(diameter*.58f,0),true);
        lacquer.addColour(.59,red.darker(.43f));
        lacquer.addColour(.79,red.brighter(.12f));
        lacquer.addColour(.90,red.brighter(.38f));
        g.setGradientFill(lacquer);
        g.fillEllipse(enamel);
        g.setColour(red.brighter(.38f).withAlpha(.75f));
        g.drawEllipse(enamel.reduced(1.5f),std::max(1.0f,diameter*.013f));
        g.setColour(Colour(0x88220e09));
        g.drawEllipse(rim.reduced(diameter*.032f),1.f);
        const auto shine=enamel.withSizeKeepingCentre(enamel.getWidth()*.58f,enamel.getHeight()*.21f)
                                .translated(0,-diameter*.23f);
        ColourGradient gloss(Colours::white.withAlpha(.28f),shine.getCentre(),Colours::transparentWhite,
                             shine.getCentre().translated(0,shine.getHeight()*.65f),true);
        g.setGradientFill(gloss);
        g.fillEllipse(shine);
        const auto glint=enamel.withSizeKeepingCentre(enamel.getWidth()*.69f,enamel.getHeight()*.69f);
        Path highlight;
        highlight.addCentredArc(glint.getCentreX(),glint.getCentreY(),glint.getWidth()*.5f,
                                glint.getHeight()*.5f,0,-1.1f,-.22f,true);
        g.setColour(Colour(0xffffefd2).withAlpha(.88f));
        g.strokePath(highlight,PathStrokeType(std::max(1.f,diameter*.031f),PathStrokeType::curved,PathStrokeType::rounded));
        if (compactLabel && !wide) {
            paintBellHardware(g,center,diameter);
            return;
        }
        const auto label=wide ? area.withLeft(rim.getRight()+8).reduced(4,0)
                             : enamel.withSizeKeepingCentre(enamel.getWidth()*.85f,enamel.getHeight()*.56f);
        g.setColour(Colour(0xffffefd4));
        g.setFont(FontOptions(jlimit(10.f,23.f,diameter*(wide ? .24f : .19f))).withStyle("Bold"));
        g.drawFittedText(compactLabel ? juce::String("GENERATE") : getButtonText(),label.getSmallestIntegerContainer(),Justification::centred,wide ? 2 : 3,.72f);
    }

private:
    static void paintBellHardware(juce::Graphics& g,juce::Point<float> centre,float diameter) {
        using namespace juce;
        const auto striker=Rectangle<float>(diameter*.172f,diameter*.172f).withCentre(centre.translated(0,diameter*.067f));
        g.setColour(Colour(0xb2120703));
        g.fillEllipse(striker.expanded(diameter*.015f).translated(0,diameter*.017f));
        ColourGradient metal(Colour(0xffffe5b7),striker.getTopLeft(),Colour(0xff38221a),striker.getBottomRight(),false);
        metal.addColour(.30,Colour(0xff8d602f));
        metal.addColour(.48,Colour(0xffffe6b0));
        metal.addColour(.76,Colour(0xffad7746));
        g.setGradientFill(metal);
        g.fillEllipse(striker);
        g.setColour(Colour(0xff654624));
        g.drawEllipse(striker.reduced(diameter*.011f),std::max(0.75f,diameter*.007f));
        for (float angle : {0.f,MathConstants<float>::halfPi,-MathConstants<float>::halfPi}) {
            const auto point=centre.translated(std::sin(angle)*diameter*.466f,-std::cos(angle)*diameter*.466f);
            const auto screw=Rectangle<float>(diameter*.048f,diameter*.048f).withCentre(point);
            g.setColour(Colour(0xff3a291b));
            g.fillEllipse(screw);
            g.setColour(Colour(0xffdfbc82));
            g.fillEllipse(screw.reduced(diameter*.0045f));
            g.setColour(Colour(0xff694b31));
            g.drawLine(point.x-diameter*.01f,point.y+diameter*.01f,
                       point.x+diameter*.01f,point.y-diameter*.01f,1.f);
        }
        const String title("GENERATE");
        const float radius=diameter*.317f;
        const float size=jlimit(10.f,27.f,diameter*.134f);
        g.setFont(FontOptions(size).withStyle("Bold"));
        g.setColour(Colour(0xffffe6b5));
        for (int i=0;i<title.length();++i) {
            const float theta=(float(i)-3.5f)*.222f;
            const auto where=centre.translated(std::sin(theta)*radius,diameter*.10f-std::cos(theta)*radius);
            Graphics::ScopedSaveState transform(g);
            g.addTransform(AffineTransform::rotation(theta,where.x,where.y));
            g.drawText(title.substring(i,i+1),Rectangle<float>(size,size*1.2f).withCentre(where),Justification::centred);
        }
    }

    juce::Colour accent{0xffbb1825};
    double pulseStart=-1;
    bool compactLabel=false;

    void timerCallback() override {
        if (juce::Time::getMillisecondCounterHiRes()-pulseStart>=440) {
            stopTimer();
            pulseStart=-1;
        }
        repaint();
    }
};
}
