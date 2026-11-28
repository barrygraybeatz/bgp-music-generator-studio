#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
class StudioLook final : public juce::LookAndFeel_V4 {
public:
    StudioLook() {
        using namespace juce;
        setColour(TextButton::buttonColourId,Colour(0xff192038));
        setColour(TextButton::textColourOffId,ink);
        setColour(TextButton::textColourOnId,Colour(0xfff5f2ff));
        setColour(ComboBox::backgroundColourId,Colour(0xff10162a));
        setColour(ComboBox::outlineColourId,edge);
        setColour(ComboBox::arrowColourId,ink);
        setColour(ComboBox::textColourId,Colour(0xfff5f2ff));
        setColour(PopupMenu::backgroundColourId,Colour(0xff131a30));
        setColour(PopupMenu::highlightedBackgroundColourId,Colour(0xff5534b0));
        setColour(TextEditor::backgroundColourId,Colour(0xff10162a));
        setColour(TextEditor::outlineColourId,edge);
        setColour(TextEditor::textColourId,Colour(0xfff5f2ff));
        setColour(Label::textColourId,Colour(0xfff5f2ff));
        setColour(Slider::textBoxOutlineColourId,edge);
        setColour(Slider::textBoxBackgroundColourId,Colour(0xff10162a));
        setColour(Slider::textBoxTextColourId,ink);
        setColour(Slider::thumbColourId,Colour(0xff43dfd1));
        setColour(Slider::trackColourId,Colour(0xff6172ab));
        setColour(ToggleButton::textColourId,ink);
        setColour(ToggleButton::tickColourId,ink);
        setColour(ListBox::backgroundColourId,Colour(0xff131a30));
    }
    const juce::Colour ink{0xffe7e8ff}, edge{0xff4a587f};
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                              bool highlighted, bool down) override {
        using namespace juce;
        const auto box = button.getLocalBounds().toFloat().reduced(1);
        const auto base = colour.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.6f);
        g.setGradientFill(ColourGradient(base.brighter(highlighted ? 0.3f : 0.12f),0,box.getY(),
              base.darker(down ? 0.70f : 0.30f),0,box.getBottom(),false));
        g.fillRoundedRectangle(box,5);
        const bool generate = button.getButtonText() == "GENERATE MIDI";
        const auto border = generate ? Colour(0xffbd9dff)
            : (colour == Colour(0xff5534b0) ? Colour(0xffa686ff) : edge);
        g.setColour(border.withAlpha(button.isEnabled() ? 0.95f : 0.35f));
        g.drawRoundedRectangle(box,5,generate ? 3.0f : 1.0f);
        if (generate) {
            g.setColour(Colour(0xffbca5ff).withAlpha(0.75f));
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
        g.setGradientFill(ColourGradient(Colour(0xff7af4e3),box.getTopLeft(),Colour(0xff5a61ad),box.getBottomRight(),false));
        g.fillEllipse(box);
        const auto face = box.reduced(d*0.07f);
        g.setGradientFill(ColourGradient(Colour(0xff30395a),face.getTopLeft(),Colour(0xff11182d),face.getBottomRight(),false));
        g.fillEllipse(face);
        const auto centre = face.getCentre();
        const auto angle = start + position*(end-start);
        const auto tip = centre.getPointOnCircumference(d*0.38f,angle);
        const auto root = centre.getPointOnCircumference(d*0.15f,angle);
        g.setColour(Colour(0xff43dfd1));
        g.drawLine(Line<float>(root,tip),2);
    }
};
}
