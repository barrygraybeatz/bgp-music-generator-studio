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

inline void drawHitmakr(juce::Graphics& g,juce::Rectangle<int> bounds,juce::Font font,
                        juce::Colour text,juce::Colour accent,bool centre=true,
                        const juce::String& suffix={}) {
    using namespace juce;
    constexpr auto prefix="HIT";
    constexpr auto highlight="MAKR";
    const auto width=GlyphArrangement::getStringWidth(font,String(prefix)+highlight+suffix);
    if (width>bounds.getWidth())
        font.setHorizontalScale(font.getHorizontalScale()*float(bounds.getWidth())/float(width));
    const int prefixWidth=GlyphArrangement::getStringWidth(font,prefix);
    const int highlightWidth=GlyphArrangement::getStringWidth(font,highlight);
    const int suffixWidth=GlyphArrangement::getStringWidth(font,suffix);
    const float wordWidth=float(prefixWidth+highlightWidth+suffixWidth);
    const float x=centre ? bounds.getCentreX()-wordWidth*.5f : float(bounds.getX());
    const float baseline=bounds.getCentreY()+(font.getAscent()-font.getDescent())*.5f;
    const auto draw=[&](const String& value,float left,Colour colour) {
        GlyphArrangement glyphs;
        glyphs.addLineOfText(font,value,left,baseline);
        g.setColour(colour);
        glyphs.draw(g);
    };
    draw(prefix,x,text);
    draw(highlight,x+prefixWidth,accent);
    if (suffix.isNotEmpty()) draw(suffix,x+prefixWidth+highlightWidth,text);
}

inline void drawRackWordmark(juce::Graphics& g,juce::Rectangle<int> bounds,juce::Colour accent) {
    using namespace juce;
    g.setColour(Colour(0xffead1a7));
    const Font font(FontOptions(float(bounds.getHeight())*.77f).withStyle("Bold Italic").withHorizontalScale(.82f));
    const auto centre=float(bounds.getCentreX()), mid=float(bounds.getCentreY());
    const auto gap=bounds.getWidth()*.255f;
    for (float y : {mid-2.f,mid+2.f}) {
        g.drawLine(float(bounds.getX()),y,centre-gap,y,1.f);
        g.drawLine(centre+gap,y,float(bounds.getRight()),y,1.f);
    }
    drawHitmakr(g,bounds.withSizeKeepingCentre(int(gap*2),bounds.getHeight()),font,Colour(0xffead1a7),accent);
}

inline void drawRackTitle(juce::Graphics& g,const juce::String& title,juce::Rectangle<int> bounds,
                          float size,int lines=1) {
    using namespace juce;
    g.setColour(Colour(0xfff3dcb3));
    g.setFont(FontOptions(size).withStyle("Bold Italic").withHorizontalScale(.80f));
    g.drawFittedText(title,bounds,Justification::centred,lines);
}

inline void drawWorkstationMasthead(juce::Graphics& g,juce::Rectangle<float> bounds,
                                   const juce::String& module,juce::Colour accent) {
    using namespace juce;
    Graphics::ScopedSaveState state(g);
    const float scale=bounds.getWidth()/1600.f;
    if (scale<=0 || bounds.getHeight()<4) return;
    const float height=bounds.getHeight()/scale;
    const float titleHeight=std::clamp(height*.65f,26.f,54.f);
    const float y=std::max(4.f,(height-titleHeight)*.38f);
    g.addTransform(AffineTransform::scale(scale).translated(bounds.getX(),bounds.getY()));
    StudioLook::workstationPanel(g,{6,5,1588,height-10},accent);
    const float marker=y+titleHeight*.22f;
    g.setColour(accent.withAlpha(.30f));
    g.fillRoundedRectangle({19,marker-4,50,titleHeight*.7f+8},5.f);
    g.setColour(accent);
    for (int i=0;i<3;++i) {
        const float x=24.f+i*13.f;
        const float h=titleHeight*.67f;
        Path mark;
        mark.addQuadrilateral(x+8,marker,x+15,marker,x+7,marker+h,x,marker+h);
        g.fillPath(mark);
    }
    drawHitmakr(g,{78,roundToInt(y),154,roundToInt(titleHeight)},
                Font(FontOptions(titleHeight*.74f).withStyle("Bold").withHorizontalScale(.88f)),
                Colour(0xffead9bd),accent,false);
    g.setColour(accent.brighter(.12f));
    g.setFont(FontOptions(titleHeight*.84f).withStyle("Bold").withHorizontalScale(.91f));
    g.drawFittedText(module,{232,roundToInt(y),620,roundToInt(titleHeight)},Justification::centredLeft,1);
    g.setColour(accent.withAlpha(.8f));
    g.drawLine(23.f,height-10.f,858.f,height-10.f,1.5f);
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
    drawHitmakr(g,{22,73,199,39},Font(FontOptions(22.f).withStyle("Bold")),Colour(0xffe5c59b),accent);
    g.setColour(Colour(0xfff5e3c7));
    g.setFont(FontOptions(49.f).withStyle("Bold"));
    g.drawFittedText(module,{339,19,690,70},Justification::centredLeft,1);
    g.setColour(accent.withAlpha(.85f));
    g.fillRect(341.f,99.f,113.f,3.f);
}
}
