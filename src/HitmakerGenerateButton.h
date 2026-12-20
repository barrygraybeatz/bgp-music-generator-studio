#pragma once
#include "StudioLook.h"
#include "HitmakerArtwork.h"

namespace bgp {
class HitmakerGenerateButton final : public juce::TextButton, private juce::Timer {
public:
    HitmakerGenerateButton() : TextButton("GENERATE MIDI") {}

    std::function<void()> onOptions;

    void mouseDown(const juce::MouseEvent& event) override {
        if (event.mods.isPopupMenu() && onOptions) { onOptions(); return; }
        juce::TextButton::mouseDown(event);
    }

    void setAccent(juce::Colour colour) {
        if (accent==colour) return;
        accent=colour;
        tintedArtwork={};
        repaint();
    }

    void useVaultMount() { vaultMount=true; repaint(); }

    void hit() {
        pulseStart=juce::Time::getMillisecondCounterHiRes();
        startTimerHz(30);
        repaint();
    }

    void paintButton(juce::Graphics& g,bool highlighted,bool down) override {
        using namespace juce;
        const auto area=getLocalBounds().toFloat().reduced(3);
        if (area.isEmpty()) return;
        const auto diameter=std::min(area.getHeight(),area.getWidth())*.96f;
        const auto rim=Rectangle<float>(diameter,diameter).withCentre(area.getCentre());
        if (paintArtwork(g,rim,highlighted,down)) return;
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
                                glint.getHeight()*.5f,0,-.71f,.12f,true);
        g.setColour(Colour(0xffffefd2).withAlpha(.88f));
        g.strokePath(highlight,PathStrokeType(std::max(1.f,diameter*.031f),PathStrokeType::curved,PathStrokeType::rounded));
        const auto label=enamel.withSizeKeepingCentre(enamel.getWidth()*.85f,enamel.getHeight()*.56f);
        g.setColour(Colour(0xffffefd4));
        g.setFont(FontOptions(jlimit(10.f,23.f,diameter*.19f)).withStyle("Bold"));
        g.drawFittedText("GENERATE",label.getSmallestIntegerContainer(),Justification::centred,1,.72f);
    }

private:
    const juce::Image& bellArtwork() const {
        using namespace juce;
        static const auto original=ImageCache::getFromMemory(HitmakerArtwork::hitmakerworkstationbell_png,
                                                             HitmakerArtwork::hitmakerworkstationbell_pngSize);
        if (!original.isValid() || accent==Colour(0xffff7828)) return original;
        if (tintedArtwork.isValid()) return tintedArtwork;

        tintedArtwork=original.createCopy();
        Image::BitmapData pixels(tintedArtwork,Image::BitmapData::readWrite);
        for (int y=0;y<pixels.height;++y)
            for (int x=0;x<pixels.width;++x) {
                const auto pixel=pixels.getPixelColour(x,y);
                const float dx=float(x)/float(pixels.width)-.515f;
                const float dy=float(y)/float(pixels.height)-.51f;
                const auto radius=std::sqrt(dx*dx+dy*dy);
                if (pixel.getSaturation()<.24f || radius<.17f || radius>.455f) continue;
                const float weight=juce::jlimit(0.f,1.f,(pixel.getSaturation()-.24f)*2.4f);
                const auto recoloured=Colour::fromHSV(std::fmod(accent.getHue()+pixel.getHue()+.92f,1.f),
                    pixel.getSaturation()*juce::jlimit(.42f,1.f,accent.getSaturation()+.12f),
                    pixel.getBrightness(),pixel.getFloatAlpha());
                pixels.setPixelColour(x,y,pixel.interpolatedWith(recoloured,weight));
            }
        return tintedArtwork;
    }

    bool paintArtwork(juce::Graphics& g,juce::Rectangle<float> rim,bool hover,bool down) const {
        using namespace juce;
        const auto& hardware=bellArtwork();
        if (!hardware.isValid()) return false;
        const float diameter=rim.getWidth();
        const auto offset=down ? diameter*.008f : 0.f;
        rim=rim.translated(0,offset);
        const auto centre=rim.getCentre();
        g.setColour(Colour(0x80000000));
        g.fillEllipse(rim.translated(0,diameter*.02f));
        g.setOpacity(1.f);
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(hardware,rim);
        if (vaultMount) {
            const auto ring=rim.reduced(diameter*.028f);
            ColourGradient metal(Colour(0xffe6bf85),ring.getTopLeft(),Colour(0xff503219),ring.getBottomRight(),false);
            metal.addColour(.40,Colour(0xff785232));
            metal.addColour(.57,Colour(0xffc59b60));
            g.setGradientFill(metal);
            g.drawEllipse(ring,diameter*.031f);
            g.setColour(Colour(0xfff0cc91));
            g.drawEllipse(ring.expanded(diameter*.014f),std::max(1.f,diameter*.004f));
            for (int i=0;i<8;++i) {
                const auto point=centre.getPointOnCircumference(ring.getWidth()*.50f,float(i)*0.7853982f);
                const float screw=std::max(2.2f,diameter*.009f);
                const auto head=Rectangle<float>(screw*2.f,screw*2.f).withCentre(point);
                g.setColour(Colour(0xff4b3020));
                g.fillEllipse(head.expanded(.7f));
                g.setColour(Colour(0xffd8b483));
                g.fillEllipse(head);
                g.setColour(Colour(0xff65503c));
                g.drawLine({point.translated(-screw*.55f,screw*.45f),point.translated(screw*.55f,-screw*.45f)},1.f);
            }
        }
        const auto elapsed=Time::getMillisecondCounterHiRes()-pulseStart;
        const auto pulse=pulseStart>=0 ? float(std::max(0.0,1.0-elapsed/440.0)) : 0.f;
        if (hover || pulse>0) {
            const auto glass=rim.reduced(diameter*.10f);
            ColourGradient glow(accent.brighter(.45f).withAlpha(hover ? .12f+pulse*.15f : pulse*.15f),
                                centre.translated(0,diameter*.23f),Colours::transparentBlack,
                                centre.translated(0,-diameter*.34f),true);
            g.setGradientFill(glow);
            g.fillEllipse(glass);
        }
        return true;
    }

    mutable juce::Image tintedArtwork;
    juce::Colour accent{0xffbb1825};
    double pulseStart=-1;
    bool vaultMount=false;

    void timerCallback() override {
        if (juce::Time::getMillisecondCounterHiRes()-pulseStart>=440) {
            stopTimer();
            pulseStart=-1;
        }
        repaint();
    }
};
}
