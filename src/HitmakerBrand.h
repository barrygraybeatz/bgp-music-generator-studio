#pragma once
#include "HitmakerArtwork.h"
#include "HitmakerGenerateButton.h"

namespace bgp {
inline juce::Image loadMasthead() {
    return juce::ImageCache::getFromMemory(HitmakerArtwork::hitmakermasthead_png,
                                          HitmakerArtwork::hitmakermasthead_pngSize);
}

inline void loadGloveArtwork(HitmakerGenerateButton& button,bool graphite=false) {
    const auto artwork=[graphite](const void* data,int size) {
        auto image=juce::ImageCache::getFromMemory(data,size);
        if (graphite && image.isValid()) {
            image=image.createCopy();
            image.desaturate();
        }
        return image;
    };
    button.setGlove(artwork(HitmakerArtwork::hitmakerglove_png,HitmakerArtwork::hitmakerglove_pngSize));
    button.setImpact(artwork(HitmakerArtwork::hitmakergloveimpact_png,HitmakerArtwork::hitmakergloveimpact_pngSize));
    if (graphite) button.setFrameGlow(juce::Colour(0x505d6068));
}

inline void drawHitmakerMasthead(juce::Graphics& g,juce::Rectangle<float> bounds,const juce::Image& masthead,
                                juce::Colour accent,const juce::String& subtitleText,
                                juce::Colour artworkTint=juce::Colours::transparentBlack) {
    using namespace juce;
    Graphics::ScopedSaveState headerState(g);
    g.addTransform(AffineTransform::scale(bounds.getWidth()/1600.0f,bounds.getHeight()/140.0f)
                   .translated(bounds.getX(),bounds.getY()));
    g.setOpacity(1.0f);
    if (masthead.isValid()) {
        g.drawImage(masthead,7,7,1586,126,0,222,masthead.getWidth(),245);
        g.setColour((artworkTint.isTransparent() ? accent : artworkTint).withAlpha(.13f));
        g.fillRoundedRectangle(7.f,7.f,1586.f,126.f,7.f);
    }
    const auto font = Font(FontOptions(Font::getDefaultSerifFontName(),72.0f,Font::bold));
    GlyphArrangement letters;
    letters.addFittedText(font,"HITMAKER",480,10,643,77,Justification::centred,1);
    Path outline;
    letters.createPath(outline);
    auto shadow=outline;
    shadow.applyTransform(AffineTransform::translation(0,4));
    g.setColour(Colour(0xaa301000));
    g.strokePath(shadow,PathStrokeType(8));
    g.setColour(Colour(0xffffedac));
    g.strokePath(outline,PathStrokeType(2));
    ColourGradient metal(Colour(0xfffff1b3),0,10,Colour(0xffab6510),0,85,false);
    metal.addColour(0.25,Colour(0xffd99525));
    metal.addColour(0.46,Colour(0xffffed9a));
    metal.addColour(0.54,Colour(0xff96530a));
    metal.addColour(0.78,Colour(0xfff8be49));
    g.setGradientFill(metal);
    g.fillPath(outline);
    const Rectangle<float> plaque(480,81,640,47);
    ColourGradient halo(accent.withAlpha(.68f),800,124,Colours::transparentBlack,800,137,true);
    g.setGradientFill(halo);
    g.fillEllipse(482.0f,119.0f,636.0f,16.0f);
    ColourGradient badge(accent,0,81,accent.darker(2.8f),0,128,false);
    badge.addColour(0.42,accent.darker(1.1f));
    badge.addColour(0.55,accent.darker(2.5f));
    g.setGradientFill(badge);
    g.fillRoundedRectangle(plaque,18);
    StudioLook::strokeGold(g,plaque,18,2.3f);
    GlyphArrangement subtitle;
    subtitle.addFittedText(Font(FontOptions(Font::getDefaultSerifFontName(),39.0f,Font::bold | Font::italic)),
                           subtitleText,
                           490,82,620,44,Justification::centred,1);
    Path subtitlePath;
    subtitle.createPath(subtitlePath);
    auto subtitleShadow=subtitlePath;
    subtitleShadow.applyTransform(AffineTransform::translation(0,2));
    g.setColour(Colour(0xff2b0800));
    g.strokePath(subtitleShadow,PathStrokeType(4));
    g.setColour(Colour(0xffffd578));
    g.strokePath(subtitlePath,PathStrokeType(0.9f));
    ColourGradient lettering(Colour(0xfffffff3),0,88,Colour(0xffffad33),0,122,false);
    lettering.addColour(0.45,Colour(0xffffedb9));
    lettering.addColour(0.63,Colour(0xffd88d22));
    g.setGradientFill(lettering);
    g.fillPath(subtitlePath);
}

inline const juce::Colour instrumentMastheadTint{0xffa4b853};
inline void drawInstrumentMasthead(juce::Graphics& g,juce::Rectangle<float> bounds,
                                  const juce::Image& masthead,const juce::String& moduleName,
                                  juce::Colour plaqueColour=instrumentMastheadTint) {
    drawHitmakerMasthead(g,bounds,masthead,plaqueColour,moduleName,instrumentMastheadTint);
}

}
