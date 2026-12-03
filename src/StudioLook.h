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
        setColour(PopupMenu::highlightedBackgroundColourId,Colour(0xff790c09));
        setColour(TextEditor::backgroundColourId,Colour(0xff080808));
        setColour(TextEditor::outlineColourId,edge);
        setColour(TextEditor::textColourId,Colour(0xfff7f2ed));
        setColour(Label::textColourId,Colour(0xfff7f2ed));
        setColour(Slider::textBoxOutlineColourId,edge);
        setColour(Slider::textBoxBackgroundColourId,Colour(0xff080808));
        setColour(Slider::textBoxTextColourId,ink);
        setColour(Slider::thumbColourId,Colour(0xffff3e22));
        setColour(Slider::trackColourId,Colour(0xff686868));
        setColour(ToggleButton::textColourId,ink);
        setColour(ToggleButton::tickColourId,ink);
        setColour(ListBox::backgroundColourId,Colour(0xff0c0c0c));
        setColour(ScrollBar::thumbColourId,Colour(0xffb98336));
    }
    void setAccent(juce::Colour colour) {
        accent=colour;
        setColour(juce::ScrollBar::thumbColourId,accent);
        setColour(juce::Slider::thumbColourId,accent);
        setColour(juce::PopupMenu::highlightedBackgroundColourId,accent.darker(1.0f));
        const auto recess=surface(juce::Colour(0xff080808),.11f);
        setColour(juce::ComboBox::backgroundColourId,recess);
        setColour(juce::TextEditor::backgroundColourId,recess);
        setColour(juce::Slider::textBoxBackgroundColourId,recess);
        setColour(juce::PopupMenu::backgroundColourId,recess);
        setColour(juce::ListBox::backgroundColourId,recess);
    }
    juce::Colour surface(juce::Colour base,float amount) const {
        return base.interpolatedWith(accent,amount);
    }
    static juce::Colour surfaceFor(juce::Component& component,juce::Colour base,float amount) {
        if (const auto* theme=dynamic_cast<const StudioLook*>(&component.getLookAndFeel()))
            return theme->surface(base,amount);
        return base;
    }
    juce::Colour accent{0xfff0321c};
    const juce::Colour ink{0xfff1eee9}, edge{0xff9b732c};
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& colour,
                              bool highlighted, bool down) override {
        using namespace juce;
        const bool main = button.getButtonText() == "GENERATE MIDI";
        const bool active = main || colour == Colour(0xff790c09) || button.getToggleState();
        const auto box = button.getLocalBounds().toFloat().reduced(main ? 4.0f : 1.3f);
        const auto radius = main ? box.getHeight()*0.5f : 5.0f;
        const float opacity = button.isEnabled() ? 1.0f : 0.40f;
        Graphics::ScopedSaveState state(g);
        g.setOpacity(opacity);
        if (active) {
            g.setColour(accent.withAlpha(0.58f));
            g.drawRoundedRectangle(box.expanded(0.7f),radius,main ? 7.0f : 2.5f);
        }
        ColourGradient face(active ? (highlighted ? accent.brighter(0.2f) : accent) : surface(Colour(0xff444240),.21f),
                            0,box.getY(),active ? accent.darker(2.0f) : surface(Colour(0xff111010),.09f),
                            0,box.getBottom(),false);
        face.addColour(0.42,active ? accent.darker(0.5f) : surface(Colour(0xff22201f),.16f));
        face.addColour(0.54,active ? accent.darker(2.0f) : surface(Colour(0xff080808),.10f));
        if (down) g.setColour(active ? accent.darker(1.5f) : surface(Colour(0xff111111),.14f));
        else g.setGradientFill(face);
        g.fillRoundedRectangle(box,radius);
        strokeGold(g,box,radius,main ? 3.8f : 1.15f);
        if (main) {
            g.setColour(Colour(0xffffca67));
            g.drawRoundedRectangle(box.reduced(4),radius-4,1.3f);
            g.setColour(Colour(0xffe74b22));
            g.drawRoundedRectangle(box.reduced(7),radius-7,1);
        } else if (active) {
            g.setColour(accent.brighter(0.15f));
            g.drawRoundedRectangle(box.reduced(2),radius-1,0.85f);
        }
    }
    static void strokeGold(juce::Graphics& g,juce::Rectangle<float> box,float radius,float width) {
        using namespace juce;
        ColourGradient metal(Colour(0xfffff7d2),0,box.getY(),Colour(0xffffba32),0,box.getBottom(),false);
        metal.addColour(0.10,Colour(0xffffdc7a));
        metal.addColour(0.27,Colour(0xffad7429));
        metal.addColour(0.47,Colour(0xff543410));
        metal.addColour(0.74,Colour(0xff986016));
        metal.addColour(0.88,Colour(0xffffd974));
        metal.addColour(0.96,Colour(0xfffff0aa));
        g.setGradientFill(metal);
        g.drawRoundedRectangle(box,radius,width);
    }
    void drawButtonText(juce::Graphics& g,juce::TextButton& button,bool highlighted,bool down) override {
        if (button.getButtonText()=="GEN") {
            g.setColour(juce::Colour(0xffffedcc));
            g.setFont(juce::FontOptions(juce::jlimit(8.f,13.f,button.getHeight()*0.36f)).withStyle("Bold"));
            g.drawFittedText("GEN",button.getLocalBounds().reduced(3),juce::Justification::centred,1);
            return;
        }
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
        g.setGradientFill(ColourGradient(Colour(0xffffe896),box.getTopLeft(),Colour(0xff875511),box.getBottomRight(),false));
        g.fillEllipse(box);
        const auto face = box.reduced(d*0.07f);
        g.setGradientFill(ColourGradient(surface(Colour(0xff343434),.19f),face.getTopLeft(),surface(Colour(0xff090909),.08f),face.getBottomRight(),false));
        g.fillEllipse(face);
        const auto centre = face.getCentre();
        const auto angle = start + position*(end-start);
        const auto tip = centre.getPointOnCircumference(d*0.38f,angle);
        const auto root = centre.getPointOnCircumference(d*0.15f,angle);
        Path light;
        light.addCentredArc(centre.x,centre.y,d*0.46f,d*0.46f,0,start,angle,true);
        g.setColour(accent);
        g.strokePath(light,PathStrokeType(std::max(1.2f,d*0.04f)));
        g.setColour(accent.brighter(0.15f));
        g.drawLine(Line<float>(root,tip),2);
    }
};
}
