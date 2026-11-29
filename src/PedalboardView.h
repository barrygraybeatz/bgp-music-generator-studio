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
    ~PedalboardView() override { setLookAndFeel(nullptr); }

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
            auto face=bounds.toFloat();
            const auto base=Colour(colors[i]);
            g.setColour(Colour(0xff17101b));
            g.fillRoundedRectangle(face.translated(0,4),9);
            g.setGradientFill(ColourGradient(base.brighter(0.21f),face.getX(),face.getY(),
                base.darker(0.6f),face.getRight(),face.getBottom(),false));
            g.fillRoundedRectangle(face,9);
            g.setColour(Colour(0xffbe9957));
            g.drawRoundedRectangle(face.reduced(1),8,1);
            g.setColour(base.brighter(0.4f));
            g.drawRoundedRectangle(face.reduced(5),6,1);
            for (float x : {face.getX()+9,face.getRight()-13})
                for (float y : {face.getY()+9,face.getBottom()-13}) {
                    g.setColour(Colour(0xffd3b875));
                    g.fillEllipse(x,y,4,4);
                }
            g.setColour(Colour(0xffffedc6));
            g.setFont(FontOptions(17).withStyle("Bold"));
            g.drawFittedText(pedalNames[i],bounds.reduced(8).removeFromTop(30),Justification::centred,1);
            const auto& card=cards[i];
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
            auto area=box(slot).reduced(12,9);
            area.removeFromTop(32);
            card.engage.setBounds(area.removeFromBottom(26));
            area.removeFromBottom(18);
            const auto half=area.getWidth()/2;
            const auto knobSize=std::min({half,110,area.getHeight()});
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
        const int width=(getWidth()-38)/3;
        return {19+int(i)*width+4,header+4,width-8,getHeight()-header-55};
    }
    int slotAt(juce::Point<int> point) const {
        for (size_t i=0;i<cards.size();++i)
            if (rail(i).contains(point)) return int(i);
        for (size_t i=0;i<3;++i)
            if (box(i).contains(point)) return page*3+int(i);
        return -1;
    }
    struct Footswitch final : juce::ToggleButton {
        void paintButton(juce::Graphics& g,bool hover,bool down) override {
            using namespace juce;
            auto area=getLocalBounds().toFloat();
            const auto lamp=area.removeFromRight(area.getWidth()/2).removeFromLeft(12).withSizeKeepingCentre(7,7);
            const auto metal=area.removeFromRight(28).withSizeKeepingCentre(21,21);
            g.setGradientFill(ColourGradient(Colour(0xfff2e5d5),metal.getTopLeft(),
                Colour(down ? 0xff594939 : 0xff867e78),metal.getBottomRight(),false));
            g.fillEllipse(metal);
            g.setColour(Colour(hover ? 0xffffdf94 : 0xff463b3b));
            g.drawEllipse(metal,1.5f);
            g.setColour(Colour(getToggleState() ? 0xffff724b : 0xff442a2e));
            g.fillEllipse(lamp);
            g.setColour(Colour(0xffffedc6));
            g.setFont(FontOptions(11));
            g.drawText("ENGAGE",area.toNearestInt(),Justification::centredRight);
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
    std::array<Card,12> cards;
};
}
