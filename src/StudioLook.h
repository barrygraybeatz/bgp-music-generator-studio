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
        setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff202126).interpolatedWith(accent,.25f));
        const auto recess=surface(juce::Colour(0xff080808),.11f);
        setColour(juce::ComboBox::backgroundColourId,recess);
        setColour(juce::TextEditor::backgroundColourId,recess);
        setColour(juce::Slider::textBoxBackgroundColourId,recess);
        setColour(juce::PopupMenu::backgroundColourId,recess);
        setColour(juce::ListBox::backgroundColourId,recess);
    }
    juce::Colour surface(juce::Colour base,float amount) const {
        return base.interpolatedWith(accent,amount*.28f);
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
        const auto top=Colour(highlighted ? 0xff36373d : 0xff27282d);
        ColourGradient face(active ? top.interpolatedWith(accent,.13f) : top,
                            0,box.getY(),Colour(0xff070708),0,box.getBottom(),false);
        face.addColour(.44,active ? Colour(0xff202126).interpolatedWith(accent,.08f) : Colour(0xff18191c));
        face.addColour(.57,Colour(0xff0b0b0c));
        if (down) g.setColour(Colour(0xff16171a).interpolatedWith(accent,active ? .18f : .04f));
        else g.setGradientFill(face);
        g.fillRoundedRectangle(box,radius);
        strokeGold(g,box,radius,main ? 3.8f : 1.15f);
        if (main) {
            g.setColour(Colour(0xffffca67));
            g.drawRoundedRectangle(box.reduced(4),radius-4,1.3f);
            g.setColour(accent);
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
        const int transport=int(button.getProperties()["rackTransport"]);
        if (transport==1 || transport==2) {
            drawTransportSymbol(g,button,transport);
            return;
        }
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
    void drawToggleButton(juce::Graphics& g,juce::ToggleButton& button,bool hover,bool down) override {
        if (int(button.getProperties()["rackTransport"])!=3) {
            LookAndFeel_V4::drawToggleButton(g,button,hover,down);
            return;
        }
        drawButtonBackground(g,button,juce::Colour(0xff171717),hover,down);
        drawTransportSymbol(g,button,3);
    }

    static void drawTransportSymbol(juce::Graphics& g,juce::Button& button,int kind) {
        using namespace juce;
        const auto bounds=button.getLocalBounds().toFloat();
        const auto c=bounds.getCentre();
        const float r=std::min(bounds.getWidth(),bounds.getHeight())*.21f;
        g.setColour(Colour(0xffe6c797));
        if (kind==1) {
            Path triangle;
            triangle.addTriangle(c.x-r*.72f,c.y-r,c.x+r,c.y,c.x-r*.72f,c.y+r);
            g.fillPath(triangle);
        } else if (kind==2) {
            g.fillRect(Rectangle<float>(r*1.65f,r*1.65f).withCentre(c));
        } else {
            Path strokes;
            for (float start : {-.57f,2.57f}) {
                const float end=start+2.55f;
                strokes.addCentredArc(c.x,c.y,r,r,0,start,end,true);
                const auto tip=c.getPointOnCircumference(r,end);
                const auto v=Point<float>(std::cos(end),std::sin(end));
                const auto side=Point<float>(-v.y,v.x);
                const auto a=tip-v*r*.52f+side*r*.33f;
                const auto b=tip-v*r*.52f-side*r*.33f;
                Path arrow;
                arrow.addTriangle(tip.x,tip.y,a.x,a.y,b.x,b.y);
                g.fillPath(arrow);
            }
            g.strokePath(strokes,PathStrokeType(1.7f));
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
