#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
class StudioLook final : public juce::LookAndFeel_V4 {
public:
    StudioLook() {
        using namespace juce;
        setColour(TextButton::buttonColourId,Colour(0xff171717));
        setColour(TextButton::textColourOffId,ink);
        setColour(TextButton::textColourOnId,Colour(0xfff7f2ed));
        setColour(ComboBox::backgroundColourId,Colour(0xff080808));
        setColour(ComboBox::outlineColourId,edge);
        setColour(ComboBox::arrowColourId,ink);
        setColour(ComboBox::textColourId,Colour(0xfff7f2ed));
        setColour(PopupMenu::backgroundColourId,Colour(0xff0c0c0c));
        setColour(PopupMenu::highlightedBackgroundColourId,Colour(0xff592a17));
        setColour(TextEditor::backgroundColourId,Colour(0xff080808));
        setColour(TextEditor::outlineColourId,edge);
        setColour(TextEditor::textColourId,Colour(0xfff7f2ed));
        setColour(Label::textColourId,Colour(0xfff7f2ed));
        setColour(Slider::textBoxOutlineColourId,edge);
        setColour(Slider::textBoxBackgroundColourId,Colour(0xff080808));
        setColour(Slider::textBoxTextColourId,ink);
        setColour(Slider::thumbColourId,Colour(0xffd6763a));
        setColour(Slider::trackColourId,Colour(0xff686868));
        setColour(ToggleButton::textColourId,ink);
        setColour(ToggleButton::tickColourId,ink);
        setColour(ListBox::backgroundColourId,Colour(0xff0c0c0c));
        setColour(ScrollBar::thumbColourId,Colour(0xffae602f));
    }
    const juce::Colour ink{0xfff1eee9}, edge{0xff4e4e4e};
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                              bool highlighted, bool down) override {
        using namespace juce;
        const auto box = button.getLocalBounds().toFloat().reduced(1);
        const auto base = colour.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.6f);
        g.setGradientFill(ColourGradient(base.brighter(highlighted ? 0.3f : 0.12f),0,box.getY(),
              base.darker(down ? 0.70f : 0.30f),0,box.getBottom(),false));
        g.fillRoundedRectangle(box,5);
        const bool generate = button.getButtonText() == "GENERATE MIDI";
        const auto border = generate ? Colour(0xffbc6734)
            : (colour == Colour(0xff592a17) ? Colour(0xffae602f) : edge);
        g.setColour(border.withAlpha(button.isEnabled() ? 0.95f : 0.35f));
        g.drawRoundedRectangle(box,5,generate ? 3.0f : 1.0f);
        if (generate) {
            g.setColour(Colour(0xffcb7038).withAlpha(0.75f));
            g.drawRoundedRectangle(box.reduced(4),4,1);
        }
    }
    void drawButtonText(juce::Graphics& g,juce::TextButton& button,bool highlighted,bool down) override {
        if (button.getButtonText() != "GENERATE MIDI") {
            LookAndFeel_V4::drawButtonText(g,button,highlighted,down);
            return;
        }
        g.setColour(juce::Colour(0xfffff1e7));
        g.setFont(getTextButtonFont(button,button.getHeight()));
        g.drawFittedText(button.getButtonText(),button.getLocalBounds().reduced(6),
                         juce::Justification::centred,1);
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
        g.setGradientFill(ColourGradient(Colour(0xffd87539),box.getTopLeft(),Colour(0xff6c301d),box.getBottomRight(),false));
        g.fillEllipse(box);
        const auto face = box.reduced(d*0.07f);
        g.setGradientFill(ColourGradient(Colour(0xff343434),face.getTopLeft(),Colour(0xff090909),face.getBottomRight(),false));
        g.fillEllipse(face);
        const auto centre = face.getCentre();
        const auto angle = start + position*(end-start);
        const auto tip = centre.getPointOnCircumference(d*0.38f,angle);
        const auto root = centre.getPointOnCircumference(d*0.15f,angle);
        g.setColour(Colour(0xffd6763a));
        g.drawLine(Line<float>(root,tip),2);
    }
};
}
