#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
class StudioLook final : public juce::LookAndFeel_V4 {
public:
    StudioLook() {
        using namespace juce;
        setColour(TextButton::buttonColourId,Colour(0xff161616));
        setColour(TextButton::textColourOffId,gold);
        setColour(TextButton::textColourOnId,Colour(0xfff2f2f2));
        setColour(ComboBox::backgroundColourId,Colour(0xff121212));
        setColour(ComboBox::outlineColourId,edge);
        setColour(ComboBox::arrowColourId,gold);
        setColour(ComboBox::textColourId,Colour(0xfff2f2f2));
        setColour(PopupMenu::backgroundColourId,Colour(0xff151515));
        setColour(PopupMenu::highlightedBackgroundColourId,Colour(0xff8b0000));
        setColour(TextEditor::backgroundColourId,Colour(0xff111111));
        setColour(TextEditor::outlineColourId,edge);
        setColour(TextEditor::textColourId,Colour(0xfff2f2f2));
        setColour(Label::textColourId,Colour(0xfff2f2f2));
        setColour(Slider::textBoxOutlineColourId,edge);
        setColour(Slider::textBoxBackgroundColourId,Colour(0xff111111));
        setColour(Slider::textBoxTextColourId,gold);
        setColour(Slider::thumbColourId,gold);
        setColour(Slider::trackColourId,edge);
        setColour(ToggleButton::textColourId,gold);
        setColour(ToggleButton::tickColourId,gold);
        setColour(ListBox::backgroundColourId,Colour(0xff151515));
    }
    const juce::Colour gold{0xfff5d77b}, edge{0xffb78a31};
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                              bool highlighted, bool down) override {
        using namespace juce;
        const auto box = button.getLocalBounds().toFloat().reduced(1);
        const auto base = colour.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.6f);
        g.setGradientFill(ColourGradient(base.brighter(highlighted ? 0.3f : 0.12f),0,box.getY(),
              base.darker(down ? 0.70f : 0.30f),0,box.getBottom(),false));
        g.fillRoundedRectangle(box,5);
        const bool generate = button.getButtonText() == "GENERATE MIDI";
        g.setColour(edge.withAlpha(button.isEnabled() ? 0.95f : 0.35f));
        g.drawRoundedRectangle(box,5,generate ? 3.0f : 1.0f);
        if (generate) {
            g.setColour(gold.withAlpha(0.75f));
            g.drawRoundedRectangle(box.reduced(4),4,1);
        }
    }
    juce::Font getTextButtonFont(juce::TextButton& button,int height) override {
        return juce::Font(juce::FontOptions(juce::jlimit(9.0f,38.0f,height *
            (button.getButtonText() == "GENERATE MIDI" ? 0.47f : 0.43f))).withStyle("Bold"));
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float position,
                          float start,float end,juce::Slider&) override {
        using namespace juce;
        const auto d = float(std::max(0,std::min(width,height)-6));
        Rectangle<float> box(float(x) + (width-d)/2,float(y) + (height-d)/2,d,d);
        g.setGradientFill(ColourGradient(gold,box.getTopLeft(),edge.darker(0.7f),box.getBottomRight(),false));
        g.fillEllipse(box);
        const auto face = box.reduced(d*0.07f);
        g.setGradientFill(ColourGradient(Colour(0xff303030),face.getTopLeft(),Colour(0xff080808),face.getBottomRight(),false));
        g.fillEllipse(face);
        const auto centre = face.getCentre();
        const auto angle = start + position*(end-start);
        const auto tip = centre.getPointOnCircumference(d*0.38f,angle);
        const auto root = centre.getPointOnCircumference(d*0.15f,angle);
        g.setColour(Colour(0xffd71920));
        g.drawLine(Line<float>(root,tip),2);
    }
};
}
