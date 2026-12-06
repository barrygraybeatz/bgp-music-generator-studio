#pragma once
#include "HitmakerGenerateButton.h"

namespace bgp {
inline void drawRingsidePlate(juce::Graphics& g,juce::Rectangle<float> area) {
    using namespace juce;
    Path plate;
    plate.startNewSubPath(area.getX()+area.getWidth()*.21f,area.getY());
    plate.lineTo(area.getRight(),area.getY());
    plate.lineTo(area.getX()+area.getWidth()*.79f,area.getBottom());
    plate.lineTo(area.getX(),area.getBottom());
    plate.closeSubPath();
    ColourGradient metal(Colour(0xffe6c79d),area.getTopLeft(),Colour(0xff63503b),area.getBottomRight(),false);
    metal.addColour(.44,Colour(0xffa18865));
    metal.addColour(.68,Colour(0xffc4a27a));
    g.setGradientFill(metal);
    g.fillPath(plate);
    g.setColour(Colour(0xffe7cda7));
    g.strokePath(plate,PathStrokeType(1));
}

inline void drawRingsideMasthead(juce::Graphics& g,juce::Rectangle<float> bounds,
                                 const juce::String& module,juce::Colour accent) {
    using namespace juce;
    Graphics::ScopedSaveState state(g);
    g.addTransform(AffineTransform::scale(bounds.getWidth()/1600.f,bounds.getHeight()/140.f)
                                      .translated(bounds.getX(),bounds.getY()));
    const Rectangle<float> face(8,8,1584,125);
    ColourGradient finish(Colour(0xff25231f),0,8,Colour(0xff100f0e),0,134,false);
    g.setGradientFill(finish);
    g.fillRoundedRectangle(face,6);
    StudioLook::strokeGold(g,face,6,1.2f);
    drawRingsidePlate(g,{226,10,92,121});
    g.setColour(Colour(0xffe5c59b));
    g.setFont(FontOptions(22.f).withStyle("Bold"));
    g.drawFittedText("H I T M A K E R",{22,73,199,39},Justification::centred,1);
    g.setColour(Colour(0xfff5e3c7));
    g.setFont(FontOptions(49.f).withStyle("Bold"));
    g.drawFittedText(module,{339,19,690,70},Justification::centredLeft,1);
    g.setColour(accent.withAlpha(.85f));
    g.fillRect(341.f,99.f,113.f,3.f);
}
}
