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
                        juce::Colour text,juce::Colour accent,bool centre=true) {
    using namespace juce;
    constexpr auto prefix="HIT";
    constexpr auto highlight="MAKR";
    const auto width=GlyphArrangement::getStringWidth(font,String(prefix)+highlight);
    if (width>bounds.getWidth())
        font.setHorizontalScale(font.getHorizontalScale()*float(bounds.getWidth())/float(width));
    const int prefixWidth=GlyphArrangement::getStringWidth(font,prefix);
    const int highlightWidth=GlyphArrangement::getStringWidth(font,highlight);
    const float wordWidth=float(prefixWidth+highlightWidth);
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

inline juce::Typeface::Ptr pluginTitleTypeface(const juce::String& module) {
    using namespace HitmakerArtwork;
    using juce::Typeface;
    const auto load=[](const char* data,int size) {
        return Typeface::createSystemTypefaceFor(data,size_t(size));
    };
    if (module=="FORGE") { static const auto face=load(forge_ttf,forge_ttfSize); return face; }
    if (module=="LIVE LINK") { static const auto face=load(livelink_ttf,livelink_ttfSize); return face; }
    if (module=="CHORD ANCHOR") { static const auto face=load(chordanchor_ttf,chordanchor_ttfSize); return face; }
    if (module=="HOOKLINE") { static const auto face=load(hookline_ttf,hookline_ttfSize); return face; }
    if (module=="ARP RELAY") { static const auto face=load(arprelay_ttf,arprelay_ttfSize); return face; }
    if (module=="UNDERTONE") { static const auto face=load(undertone_ttf,undertone_ttfSize); return face; }
    if (module=="BEAT SHIFT" || module=="HATROLL") {
        static const auto face=load(beatshift_ttf,beatshift_ttfSize); return face;
    }
    if (module=="CHOP DECK") { static const auto face=load(chopdeck_ttf,chopdeck_ttfSize); return face; }
    if (module=="TONE VAULT") { static const auto face=load(tonevault_ttf,tonevault_ttfSize); return face; }
    return {};
}

inline void drawPluginTitle(juce::Graphics& g,const juce::String& title,juce::Rectangle<int> bounds,
                             float size,juce::Colour fill,juce::Colour accent,bool centre=false) {
    using namespace juce;
    const auto face=pluginTitleTypeface(title.replaceCharacter('\n',' '));
    const Font font=(face ? FontOptions(face).withHeight(size) : FontOptions(size).withStyle("Bold"));
    const auto displayTitle=title=="HOOKLINE" ? String("Hookline") :
                            title=="TONE VAULT" ? String("Tone Vault") : title;
    const auto lines=StringArray::fromLines(displayTitle);
    if (lines.isEmpty()) return;
    const float lineHeight=float(bounds.getHeight())/float(lines.size());
    for (int i=0;i<lines.size();++i) {
        const bool compactWords=title=="BEAT SHIFT" || title=="ARP RELAY";
        GlyphArrangement glyphs;
        Path shape;
        if (compactWords) {
            glyphs.addLineOfText(font,lines[i].upToFirstOccurrenceOf(" ",false,false),0.f,0.f);
            glyphs.createPath(shape);
            glyphs.clear();
            glyphs.addLineOfText(font,lines[i].fromFirstOccurrenceOf(" ",false,false),0.f,0.f);
            Path lastWord;
            glyphs.createPath(lastWord);
            const float gap=size*.20f;
            shape.addPath(lastWord,AffineTransform::translation(
                shape.getBounds().getRight()+gap-lastWord.getBounds().getX(),0.f));
        } else {
            glyphs.addLineOfText(font,lines[i],0.f,0.f);
            glyphs.createPath(shape);
        }
        const auto ink=shape.getBounds();
        if (ink.isEmpty()) continue;
        const float trim=std::max(1.f,size*.085f);
        const float scale=std::min({1.f,(bounds.getWidth()-trim)/ink.getWidth(),
                                  (lineHeight-trim)/ink.getHeight()});
        if (scale<=0) continue;
        const float x=centre ? bounds.getCentreX()-ink.getWidth()*scale*.5f : bounds.getX()+trim*.5f;
        const float y=bounds.getY()+lineHeight*(i+.5f)-ink.getHeight()*scale*.5f;
        shape.applyTransform(AffineTransform::translation(-ink.getX(),-ink.getY()).scaled(scale).translated(x,y));
        g.setColour(accent);
        g.strokePath(shape,PathStrokeType(trim,PathStrokeType::curved,PathStrokeType::rounded));
        g.setColour(fill);
        g.fillPath(shape);
    }
}

inline void drawToneVaultTitle(juce::Graphics& g,juce::Rectangle<int> bounds,float size,juce::Colour accent) {
    using namespace juce;
    const auto fill=Colour(0xfff3f2f8);
    const Font brand(FontOptions(size).withStyle("Bold"));
    const Font title(FontOptions(pluginTitleTypeface("TONE VAULT")).withHeight(size));
    const int gap=roundToInt(size*.2f);
    const int brandWidth=GlyphArrangement::getStringWidth(brand,"HITMAKR")+2;
    const int titleWidth=GlyphArrangement::getStringWidth(title,"Tone Vault")+4;
    auto line=bounds.withSizeKeepingCentre(std::min(bounds.getWidth(),brandWidth+gap+titleWidth),bounds.getHeight());
    drawHitmakr(g,line.removeFromLeft(std::min(brandWidth,line.getWidth()/2)),brand,fill,accent);
    line.removeFromLeft(std::min(gap,line.getWidth()));
    drawPluginTitle(g,"TONE VAULT",line,size,fill,accent);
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
    drawPluginTitle(g,module,{232,roundToInt(y),620,roundToInt(titleHeight)},
                    titleHeight*.84f,Colour(0xffead9bd),accent);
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
    drawPluginTitle(g,module,{339,19,690,70},49.f,Colour(0xfff5e3c7),accent);
    g.setColour(accent.withAlpha(.85f));
    g.fillRect(341.f,99.f,113.f,3.f);
}
}
