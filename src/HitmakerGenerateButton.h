#pragma once
#include "StudioLook.h"

namespace bgp {
class HitmakerGenerateButton final : public juce::TextButton, private juce::Timer {
public:
    HitmakerGenerateButton() : TextButton("GENERATE MIDI") {
        setTooltip("Generate MIDI. The gloves clash when a new pattern is generated.");
    }

    void setGlove(juce::Image image) {
        rightFacingGlove=std::move(image);
        leftFacingGlove={};
        if (rightFacingGlove.isValid()) {
            const auto w=rightFacingGlove.getWidth(), h=rightFacingGlove.getHeight();
            leftFacingGlove=juce::Image(juce::Image::ARGB,w,h,true);
            const juce::Image::BitmapData source(rightFacingGlove,juce::Image::BitmapData::readOnly);
            const juce::Image::BitmapData mirrored(leftFacingGlove,juce::Image::BitmapData::writeOnly);
            for (int y=0;y<h;++y)
                for (int x=0;x<w;++x)
                    mirrored.setPixelColour(w-1-x,y,source.getPixelColour(x,y));
        }
        repaint();
    }

    void setImpact(juce::Image image) { impactAtlas=std::move(image); }
    void setFrameGlow(juce::Colour colour) { frameGlow=colour; }
    void setGloveGlow(juce::Colour colour) { gloveGlow=colour; }

    void hit() {
        started = juce::Time::getMillisecondCounterHiRes();
        startTimerHz(60);
        repaint();
    }

    void paintButton(juce::Graphics& g,bool highlighted,bool down) override {
        using namespace juce;
        const auto area = getLocalBounds().toFloat();
        const auto frame = area.reduced(3);
        const float radius = frame.getHeight()*0.38f;
        g.setColour(frameGlow);
        g.drawRoundedRectangle(frame.expanded(0.5f),radius,4);
        g.setColour(Colours::black);
        g.fillRoundedRectangle(frame,radius);
        StudioLook::strokeGold(g,frame,radius,3);
        for (const auto y : {frame.getY()+1.0f,frame.getBottom()-1.0f}) {
            const auto x=frame.getCentreX();
            const auto flareWidth=frame.getWidth()*0.36f;
            g.setGradientFill(ColourGradient(Colour(0xffffe299),x,y,Colours::transparentBlack,
                                             x+flareWidth,y,true));
            g.fillEllipse(x-flareWidth,y-1.6f,2*flareWidth,3.2f);
        }
        if (highlighted || down) {
            g.setColour(Colour(down ? 0xffffd082 : 0xffa86022));
            g.drawRoundedRectangle(frame.reduced(3),radius-3,1.2f);
        }
        const auto centre = area.getCentreX();
        const auto width = std::min(area.getHeight()*0.98f,area.getWidth()*0.35f);
        const auto aspect = rightFacingGlove.isValid() ? float(rightFacingGlove.getHeight())/rightFacingGlove.getWidth() : 0.65f;
        const auto height = std::min(area.getHeight()*0.65f,width*aspect);
        const auto gloveWidth = height/aspect;
        const auto y = area.getHeight()*0.37f;
        const double elapsed = Time::getMillisecondCounterHiRes() - started;
        const float travel = started < 0 || elapsed >= duration ? 0.0f
            : elapsed <= impactTime ? float(elapsed/impactTime)
                                   : 1.0f-float((elapsed-impactTime)/(duration-impactTime));
        const auto separation = gloveWidth*(0.64f-0.145f*travel);
        if (!gloveGlow.isTransparent()) {
            Graphics::ScopedSaveState glowState(g);
            g.reduceClipRegion(frame.getSmallestIntegerContainer());
            const auto glowRadius=gloveWidth*.61f;
            for (const auto x:{centre-separation,centre+separation}) {
                ColourGradient halo(gloveGlow.withAlpha(.66f),x,y,Colours::transparentBlack,x+glowRadius,y,true);
                halo.addColour(.45,gloveGlow.withAlpha(.28f));
                g.setGradientFill(halo);
                g.fillEllipse(x-glowRadius,y-glowRadius,2*glowRadius,2*glowRadius);
            }
        }
        if (started>=0 && elapsed<duration && impactAtlas.isValid()) {
            const auto frameIndex=std::clamp(int(elapsed*frames/duration),0,frames-1);
            const auto art=Rectangle<float>(std::min(area.getWidth()-12,gloveWidth*2.4f),area.getHeight()*0.72f)
                .withCentre({centre,y-area.getHeight()*0.045f});
            const auto cellWidth=impactAtlas.getWidth()/columns, cellHeight=impactAtlas.getHeight()/rows;
            g.setImageResamplingQuality(Graphics::highResamplingQuality);
            g.drawImage(impactAtlas,roundToInt(art.getX()),roundToInt(art.getY()),roundToInt(art.getWidth()),roundToInt(art.getHeight()),
                (frameIndex%columns)*cellWidth,(frameIndex/columns)*cellHeight,cellWidth,cellHeight);
        } else {
            if (started>=0 && elapsed>=impactTime && elapsed<impactTime+105)
                drawImpact(g,{centre,y},gloveWidth*0.54f,float((elapsed-impactTime)/105));
            drawGlove(g,rightFacingGlove,{centre-separation-gloveWidth*0.5f,y-height*0.5f,gloveWidth,height});
            drawGlove(g,leftFacingGlove,{centre+separation-gloveWidth*0.5f,y-height*0.5f,gloveWidth,height});
        }
        const auto compact=area.getHeight()<110;
        const auto label=compact ? frame.withTrimmedTop(frame.getHeight()*0.70f).withTrimmedBottom(7).reduced(8,0)
                                 : area.withTrimmedTop(area.getHeight()*0.72f).reduced(7,3);
        const auto fontSize=compact ? label.getHeight()*0.90f : area.getHeight()*0.25f;
        g.setColour(Colour(0xfffff3d8));
        g.setFont(FontOptions(jlimit(8.0f,30.0f,fontSize)).withStyle("Bold"));
        g.drawFittedText(getButtonText(),label.getSmallestIntegerContainer(),Justification::centred,1);
    }

private:
    static constexpr int columns=6,rows=5,frames=columns*rows;
    static constexpr double impactTime=112.0,duration=780.0;
    juce::Colour frameGlow{0x60c31d08};
    juce::Colour gloveGlow{juce::Colours::transparentBlack};
    double started = -1;
    juce::Image rightFacingGlove,leftFacingGlove,impactAtlas;

    void timerCallback() override {
        if (juce::Time::getMillisecondCounterHiRes()-started >= duration) {
            stopTimer();
            started=-1;
        }
        repaint();
    }

    static void drawGlove(juce::Graphics& g,const juce::Image& image,juce::Rectangle<float> box) {
        if (!image.isValid()) return;
        juce::Graphics::ScopedSaveState state(g);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.setOpacity(1.0f);
        g.drawImage(image,box);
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
