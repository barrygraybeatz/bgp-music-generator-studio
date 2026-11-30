#pragma once
#include "Pedalboard.h"
#include "StudioLook.h"

namespace bgp {
class PedalboardView final : public juce::Component, private juce::Timer {
public:
    explicit PedalboardView(Pedalboard& board,bool studio) : board(board),inStudio(studio) {
        setLookAndFeel(&look);
        if (studio) addAndMakeVisible(back);
        addAndMakeVisible(previous);
        addAndMakeVisible(next);
        addAndMakeVisible(presets);
        presets.setTextWhenNothingSelected("Effect presets");
        presets.addItemList({"Copper Room","Slow Atmosphere","Broken Signal","Reverse Tape","Clean Space"},1);
        presets.onChange=[this] {
            this->board.loadPreset(presets.getSelectedId()-1);
            presets.setSelectedId(0,juce::dontSendNotification);
            showPage(0);
        };
        previous.onClick=[this] { showPage(page-1); };
        next.onClick=[this] { showPage(page+1); };
        for (size_t i=0;i<cards.size();++i) {
            auto& card=cards[i];
            addAndMakeVisible(card.drive);
            addAndMakeVisible(card.mix);
            addAndMakeVisible(card.engage);
            card.engage.setButtonText("Engage");
            card.engage.setTitle(juce::String(pedalNames[i])+" Engage");
            for (auto* knob : {&card.drive,&card.mix}) {
                knob->setLookAndFeel(&hardwareLook);
                knob->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
                knob->setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
            }
            card.drive.setTitle(juce::String(pedalNames[i])+" "+pedalControlNames[i]);
            card.mix.setTitle(juce::String(pedalNames[i])+" Mix");
            card.on=std::make_unique<juce::ButtonParameterAttachment>(*board.engage[i],card.engage);
            card.amount=std::make_unique<juce::SliderParameterAttachment>(*board.amount[i],card.drive);
            card.wet=std::make_unique<juce::SliderParameterAttachment>(*board.mix[i],card.mix);
        }
        previous.setEnabled(false);
        startTimerHz(8);
    }
    ~PedalboardView() override {
        for (auto& card : cards) {
            card.drive.setLookAndFeel(nullptr);
            card.mix.setLookAndFeel(nullptr);
        }
        setLookAndFeel(nullptr);
    }

    juce::TextButton back{"Back to Studio"};

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(Colour(0xff0b090d));
        auto title=getLocalBounds().removeFromTop(header).reduced(18,5);
        g.setColour(Colour(0xfff5d991));
        g.setFont(FontOptions(27).withStyle("Bold"));
        g.drawText("HITMAKER PEDALBOARD",title.removeFromTop(33),Justification::centred);
        g.setColour(Colour(0xffb5adb6));
        g.setFont(FontOptions(12));
        g.drawText(inStudio ? "Studio output  /  Drag pedals to reorder the signal chain"
                            : "DAW audio input  /  Drag pedals to reorder the signal chain",
            title.removeFromTop(29),Justification::centred);
        constexpr uint32_t colors[]{0xff681c25,0xff183a43,0xff3e2859,0xff694021,0xff253755,0xff613744,
            0xff674325,0xff253d4a,0xff53243c,0xff254849,0xff332b60,0xff653026};
        const auto order=board.order();
        g.setFont(FontOptions(11));
        for (size_t slot=0;slot<order.size();++slot) {
            const auto strip=rail(slot);
            g.setColour(int(slot/3)==page ? Colour(0xff593123) : Colour(0xff211824));
            g.fillRoundedRectangle(strip.toFloat(),4);
            g.setColour(Colour(0xfff5d991));
            g.drawFittedText(pedalNames[order[slot]],strip.reduced(3),Justification::centred,1);
        }
        for (size_t slot=0;slot<3;++slot) {
            const auto i=order[size_t(page)*3+slot];
            const auto bounds=box(slot);
            const auto face=bounds.toFloat();
            const auto base=Colour(colors[i]);
            for (int depth=15;depth>0;--depth) {
                g.setColour(Colours::black.withAlpha(0.075f));
                g.fillRoundedRectangle(face.translated(5,depth).expanded(depth*0.38f),14);
            }
            auto casing=face.translated(5,11);
            g.setGradientFill(ColourGradient(base.darker(0.25f),casing.getTopLeft(),
                                             base.darker(1.8f),casing.getBottomRight(),false));
            g.fillRoundedRectangle(casing,14);
            g.setColour(Colour(0xff1a1414));
            g.drawRoundedRectangle(casing,14,2);
            ColourGradient enamel(base.brighter(0.48f),face.getTopLeft(),base.darker(0.57f),face.getBottomRight(),false);
            enamel.addColour(0.22,base.brighter(0.18f));
            enamel.addColour(0.61,base);
            g.setGradientFill(enamel);
            g.fillRoundedRectangle(face,14);
            g.setColour(Colour(0x967e6247));
            g.drawRoundedRectangle(face.reduced(1),13,1.6f);
            g.setColour(Colours::white.withAlpha(0.21f));
            g.drawLine(face.getX()+16,face.getY()+4,face.getRight()-15,face.getY()+4,1.3f);
            g.drawLine(face.getX()+4,face.getY()+17,face.getX()+4,face.getBottom()-17,1.0f);
            for (int y=int(face.getY())+13;y<face.getBottom()-12;y+=2) {
                g.setColour(Colours::white.withAlpha(float((y*17)%11)*0.0018f));
                g.drawHorizontalLine(y,face.getX()+11,face.getRight()-11);
            }
            const float shoulder=face.getY()+face.getHeight()*0.29f;
            for (const auto x : {face.getX()-7,face.getRight()-3}) {
                const Rectangle<float> jack{x,shoulder,10,19};
                g.setColour(Colour(0xff19161a));
                g.fillRoundedRectangle(jack,2);
                g.setGradientFill(ColourGradient(Colour(0xff958b81),jack.getTopLeft(),Colour(0xff2a2527),jack.getBottomLeft(),false));
                g.fillRoundedRectangle(jack.reduced(1),2);
            }
            for (float x : {face.getX()+14,face.getRight()-14})
                for (float y : {face.getY()+15,face.getBottom()-15}) drawScrew(g,x,y);
            auto name=bounds.withTrimmedTop(int(face.getHeight()*0.09f)).reduced(16,0).removeFromTop(48);
            g.setFont(FontOptions(std::clamp(face.getWidth()*0.085f,17.f,29.f)).withStyle("Bold"));
            g.setColour(Colour(0x91000000));
            g.drawFittedText(String(pedalNames[i]).toUpperCase(),name.translated(1,2),Justification::centred,1);
            g.setColour(Colour(0xffffeaca));
            g.drawFittedText(String(pedalNames[i]).toUpperCase(),name,Justification::centred,1);
            const float stripe=name.getBottom()+8.0f;
            g.setColour(Colour(0x92f4cb8d));
            g.drawLine(face.getX()+22,stripe,face.getRight()-22,stripe,1.2f);
            g.setColour(Colour(0x48291414));
            g.drawLine(face.getX()+22,stripe+3,face.getRight()-22,stripe+3,1.2f);
            const auto& card=cards[i];
            g.setColour(Colour(0xffffeaca));
            g.setFont(FontOptions(12));
            g.drawText(pedalControlNames[i],card.drive.getBounds().withY(card.drive.getBottom()).withHeight(15),Justification::centred);
            g.drawText("Mix",card.mix.getBounds().withY(card.mix.getBottom()).withHeight(15),Justification::centred);
        }
        if (dragSlot>=0 && targetSlot>=0) {
            g.setColour(Colour(0xffffdf99));
            g.drawRoundedRectangle(rail(size_t(targetSlot)).toFloat(),4,2);
        }
    }

    void mouseDown(const juce::MouseEvent& event) override {
        dragSlot=slotAt(event.getPosition());
        targetSlot=dragSlot;
        if (dragSlot>=0 && event.y<110) showPage(dragSlot/3);
    }
    void mouseDrag(const juce::MouseEvent& event) override {
        if (dragSlot<0) return;
        targetSlot=slotAt(event.getPosition());
        repaint();
    }
    void mouseUp(const juce::MouseEvent& event) override {
        const auto slot=slotAt(event.getPosition());
        if (event.mouseWasDraggedSinceMouseDown() && dragSlot>=0 && slot>=0) {
            board.move(size_t(dragSlot),size_t(slot));
            showPage(slot/3);
        }
        dragSlot=targetSlot=-1;
        repaint();
    }

    void resized() override {
        back.setBounds(17,13,120,30);
        presets.setBounds(getWidth()-176,13,159,29);
        previous.setBounds(20,getHeight()-39,104,25);
        next.setBounds(getWidth()-124,getHeight()-39,104,25);
        const auto order=board.order();
        displayedOrder=order;
        for (auto& card:cards) {
            card.drive.setVisible(false);
            card.mix.setVisible(false);
            card.engage.setVisible(false);
        }
        for (size_t slot=0;slot<3;++slot) {
            auto& card=cards[order[size_t(page)*3+slot]];
            auto area=box(slot).reduced(14,14);
            const int height=area.getHeight();
            area.removeFromTop(int(height*0.24f));
            card.engage.setBounds(area.removeFromBottom(std::clamp(int(height*0.20f),47,95)));
            area.removeFromBottom(int(height*0.08f));
            const auto half=area.getWidth()/2;
            const auto knobSize=std::min({half,123,area.getHeight()});
            card.drive.setBounds(area.removeFromLeft(half).withSizeKeepingCentre(knobSize,knobSize));
            card.mix.setBounds(area.withSizeKeepingCentre(knobSize,knobSize));
            card.drive.setVisible(true);
            card.mix.setVisible(true);
            card.engage.setVisible(true);
        }
    }
private:
    void timerCallback() override {
        if (isShowing() && displayedOrder!=board.order()) {
            resized();
            repaint();
        }
    }
    Pedalboard::Order displayedOrder{};
    void showPage(int requested) {
        page=std::clamp(requested,0,3);
        previous.setEnabled(page>0);
        next.setEnabled(page<3);
        resized();
        repaint();
    }
    static constexpr int header=110;
    juce::Rectangle<int> rail(size_t i) const {
        const int width=(getWidth()-32)/12;
        return {16+int(i)*width,72,width-2,27};
    }
    juce::Rectangle<int> box(size_t i) const {
        const int cell=(getWidth()-54)/3;
        const int height=std::max(210,std::min(getHeight()-header-72,int(cell*1.65f)));
        const int width=std::min(cell-28,int(height*0.65f));
        const int y=header+std::max(8,(getHeight()-header-58-height)/2);
        return {27+int(i)*cell+(cell-width)/2,y,width,height};
    }
    int slotAt(juce::Point<int> point) const {
        for (size_t i=0;i<cards.size();++i)
            if (rail(i).contains(point)) return int(i);
        for (size_t i=0;i<3;++i)
            if (box(i).contains(point)) return page*3+int(i);
        return -1;
    }
    static void drawScrew(juce::Graphics& g,float x,float y) {
        using namespace juce;
        const Rectangle<float> screw{x-5,y-5,10,10};
        g.setColour(Colour(0xb71b1214));
        g.fillEllipse(screw.expanded(1).translated(0,1));
        g.setGradientFill(ColourGradient(Colour(0xffffe7ac),screw.getTopLeft(),Colour(0xff61513e),screw.getBottomRight(),false));
        g.fillEllipse(screw);
        g.setColour(Colour(0xff302520));
        g.drawLine(x-2.4f,y+2.4f,x+2.4f,y-2.4f,1.2f);
        g.drawLine(x-2.4f,y-2.4f,x+2.4f,y+2.4f,1.2f);
    }
    static void steel(juce::Graphics& g,juce::Rectangle<float> bounds) {
        using namespace juce;
        ColourGradient finish(Colour(0xfff6e9da),bounds.getTopLeft(),Colour(0xff6a6262),bounds.getBottomRight(),false);
        finish.addColour(0.28,Colour(0xffa29993));
        finish.addColour(0.49,Colour(0xffece2d7));
        finish.addColour(0.56,Colour(0xff827a76));
        finish.addColour(0.80,Colour(0xffc5bcb6));
        g.setGradientFill(finish);
        g.fillEllipse(bounds);
    }

    struct HardwareLook final : juce::LookAndFeel_V4 {
        void drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float position,
                              float start,float end,juce::Slider&) override {
            using namespace juce;
            const float diameter=std::min(width,height)*0.61f;
            const auto face=Rectangle<float>(float(x),float(y),float(width),float(height)).withSizeKeepingCentre(diameter,diameter);
            const auto centre=face.getCentre();
            for (int i=0;i<=10;++i) {
                const float angle=start+(end-start)*i/10.f;
                const auto point=Point<float>(std::sin(angle),-std::cos(angle));
                g.setColour(Colour(0xd1f4d19d));
                g.drawLine({centre+point*(diameter*0.59f),centre+point*(diameter*0.65f)},i%5==0 ? 1.7f : 0.8f);
            }
            g.setColour(Colour(0xb6130c0e));
            g.fillEllipse(face.expanded(4).translated(1,4));
            g.setColour(Colour(0xff282325));
            g.fillEllipse(face.expanded(1.8f).translated(0,2));
            steel(g,face);
            g.setColour(Colour(0x85ffead4));
            g.drawEllipse(face.reduced(1),1.2f);
            const float angle=start+(end-start)*position;
            const auto direction=Point<float>(std::sin(angle),-std::cos(angle));
            g.setColour(Colour(0xff292226));
            g.drawLine({centre+direction*(diameter*0.25f),centre+direction*(diameter*0.42f)},2.7f);
        }
    };
    struct Footswitch final : juce::ToggleButton {
        void paintButton(juce::Graphics& g,bool hover,bool down) override {
            using namespace juce;
            auto area=getLocalBounds().toFloat();
            const auto centre=area.getCentre();
            const auto size=std::min(area.getHeight()*0.54f,38.f);
            auto metal=Rectangle<float>(size,size).withCentre({centre.x,centre.y-size*0.17f});
            const auto lamp=Rectangle<float>(8,8).withCentre({metal.getRight()+16,metal.getCentreY()});
            g.setColour(Colour(0xff241a1a));
            g.fillEllipse(metal.expanded(4).translated(0,3));
            steel(g,metal.expanded(2));
            g.setColour(Colour(0xff5f5454));
            g.fillEllipse(metal.reduced(1).translated(0,1));
            steel(g,metal.reduced(3).translated(0,down ? 2.0f : 0.0f));
            g.setColour(Colour(hover ? 0xfff7d798 : 0xff554548));
            g.drawEllipse(metal.expanded(2),1);
            g.setColour(Colour(0xff392324));
            g.fillEllipse(lamp.expanded(2));
            if (getToggleState()) {
                g.setGradientFill(ColourGradient(Colour(0xb7ff6927),lamp.getCentre(),Colours::transparentBlack,
                                                lamp.getCentre()+Point<float>(14,0),true));
                g.fillEllipse(lamp.expanded(10));
            }
            g.setColour(Colour(getToggleState() ? 0xffffae65 : 0xff733c37));
            g.fillEllipse(lamp);
            g.setColour(Colour(0xffffedc6));
            g.setFont(FontOptions(10).withStyle("Bold"));
            g.drawText("ENGAGE",area.toNearestInt().removeFromBottom(14),Justification::centred);
        }
    };
    struct Card {
        juce::Slider drive,mix;
        Footswitch engage;
        std::unique_ptr<juce::SliderParameterAttachment> amount,wet;
        std::unique_ptr<juce::ButtonParameterAttachment> on;
    };
    Pedalboard& board;
    bool inStudio;
    juce::TextButton previous{"Previous 3"}, next{"Next 3"};
    juce::ComboBox presets;
    int page=0, dragSlot=-1, targetSlot=-1;
    StudioLook look;
    HardwareLook hardwareLook;
    std::array<Card,12> cards;
};
}
