#pragma once
#include "Pedalboard.h"
#include "StudioLook.h"

namespace bgp {
class PedalboardView final : public juce::Component, private juce::Timer, private juce::ListBoxModel {
public:
    explicit PedalboardView(Pedalboard& board,bool studio) : board(board),inStudio(studio) {
        look.setAccent(juce::Colour(0xff434344));
        look.setColour(juce::ScrollBar::thumbColourId,juce::Colour(0xffb48c50));
        setLookAndFeel(&look);
        if (studio) addAndMakeVisible(back);
        addAndMakeVisible(previous);
        addAndMakeVisible(next);
        addAndMakeVisible(presets);
        presets.setName("Factory FX presets");
        presets.setModel(this);
        presets.setRowHeight(29);
        presets.setColour(juce::ListBox::backgroundColourId,juce::Colours::transparentBlack);
        addAndMakeVisible(savePreset);
        addAndMakeVisible(openPreset);
        addAndMakeVisible(randomPreset);
        savePreset.onClick=[this] { choosePresetFile(true); };
        openPreset.onClick=[this] { choosePresetFile(false); };
        randomPreset.onClick=[this] {
            const auto current=presets.getSelectedRow();
            auto choice=random.nextInt(getNumRows()-(current>=0));
            if (current>=0 && choice>=current) ++choice;
            presets.selectRow(choice);
        };
        addAndMakeVisible(roll);
        addAndMakeVisible(compare);
        roll.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff790c09));
        roll.setTooltip("Generate a new effect chain and vary every pedal’s controls.");
        roll.onClick=[this] { this->board.rollChain(random); presets.deselectAllRows(); showPage(0); };
        compare.setToggleState(board.isDryComparison(),juce::dontSendNotification);
        compare.onClick=[this] {
            this->board.setDryComparison(compare.getToggleState());
            updateComparisonText();
        };
        updateComparisonText();
        previous.onClick=[this] { showPage(page-1); };
        next.onClick=[this] { showPage(page+1); };
        for (size_t i=0;i<cards.size();++i) {
            auto& card=cards[i];
            addAndMakeVisible(card.level);
            addAndMakeVisible(card.drive);
            addAndMakeVisible(card.mix);
            addAndMakeVisible(card.engage);
            card.engage.setButtonText("Engage");
            card.engage.silver=silverFinish(i);
            card.engage.setTitle(juce::String(pedalNames[i])+" Engage");
            for (auto* slider : {&card.level,&card.mix,&card.drive}) {
                slider->setLookAndFeel(&sliderHardware);
                slider->setSliderStyle(juce::Slider::LinearHorizontal);
                slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,47,16);
                slider->setColour(juce::Slider::trackColourId,juce::Colour(0xffe4b357));
                slider->setColour(juce::Slider::thumbColourId,juce::Colour(0xffffe5ab));
                slider->setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff242126));
                slider->setColour(juce::Slider::textBoxTextColourId,juce::Colour(0xffffedce));
                slider->setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xff73655d));
            }
            card.drive.setSliderStyle(juce::Slider::RotaryVerticalDrag);
            card.drive.setTextBoxStyle(juce::Slider::TextBoxBelow,false,45,15);
            card.drive.setColour(juce::Slider::rotarySliderFillColourId,
                                 juce::Colour(colors[i]).interpolatedWith(juce::Colours::black,0.22f));
            card.level.setTitle(juce::String(pedalNames[i])+" Wet Level");
            card.drive.setTitle(juce::String(pedalNames[i])+" "+pedalControlNames[i]);
            card.mix.setTitle(juce::String(pedalNames[i])+" Mix");
            card.on=std::make_unique<juce::ButtonParameterAttachment>(*board.engage[i],card.engage);
            card.amount=std::make_unique<juce::SliderParameterAttachment>(*board.amount[i],card.drive);
            card.gain=std::make_unique<juce::SliderParameterAttachment>(*board.level[i],card.level);
            card.wet=std::make_unique<juce::SliderParameterAttachment>(*board.mix[i],card.mix);
            card.level.textFromValueFunction=[](double db) { return juce::String(db,1)+" dB"; };
            card.level.valueFromTextFunction=[](const juce::String& text) { return text.getDoubleValue(); };
            for (auto* slider : {&card.mix,&card.drive}) {
                slider->textFromValueFunction=[](double value) { return juce::String(juce::roundToInt(value*100))+"%"; };
                slider->valueFromTextFunction=[](const juce::String& text) { return text.getDoubleValue()*0.01; };
                slider->updateText();
            }
            card.level.updateText();
        }
        previous.setEnabled(false);
        startTimerHz(8);
    }
    ~PedalboardView() override {
        presets.setModel(nullptr);
        for (auto& card : cards)
            for (auto* slider : {&card.level,&card.mix,&card.drive}) slider->setLookAndFeel(nullptr);
        setLookAndFeel(nullptr);
    }

    juce::TextButton back{"Back to Studio"};

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(look.surface(Colour(0xff070707),.13f));
        const auto drawPanel=[&](Rectangle<int> area) {
            const auto bounds=area.toFloat();
            ColourGradient enamel(look.surface(Colour(0xff1d1d1e),.28f),bounds.getTopLeft(),
                                  look.surface(Colour(0xff080808),.12f),bounds.getBottomLeft(),false);
            g.setGradientFill(enamel);
            g.fillRoundedRectangle(bounds,8);
            StudioLook::strokeGold(g,bounds.reduced(.7f),8,1.3f);
        };
        drawPanel({12,10,getWidth()-24,61});
        drawPanel(presetPanel());
        const auto workspace=workspaceBounds();
        drawPanel(workspace.withTrimmedBottom(58));
        drawPanel(workspace.withY(workspace.getBottom()-46).withHeight(46));
        const auto title=Rectangle<int>(inStudio ? 152 : 27,16,getWidth()-(inStudio ? 174 : 54),48);
        g.setColour(Colour(0xfff5d991));
        g.setFont(FontOptions(25).withStyle("Bold"));
        g.drawFittedText("HITMAKER FX GENERATOR",title.withHeight(27),Justification::centredLeft,1);
        g.setColour(Colour(0xffc7b8aa));
        g.setFont(FontOptions(12));
        g.drawFittedText("MUSIC GENERATOR SUITE",title.withTrimmedTop(30),Justification::centredLeft,1);
        g.setColour(Colour(0xfff5d991));
        g.setFont(FontOptions(16).withStyle("Bold"));
        g.drawFittedText("FACTORY PRESETS",presetPanel().reduced(10,7).withHeight(28),Justification::centredLeft,1);
        constexpr const char* types[]{"OVERDRIVE","TONE FILTER","BIT CRUSHER","TREMOLO","CHORUS","TAPE MODULATION",
            "STEREO DELAY","REVERB","REVERSE","BUFFER REPEAT","GRANULAR","HALF SPEED"};
        const auto order=board.order();
        g.setFont(FontOptions(11));
        for (size_t slot=0;slot<order.size();++slot) {
            const auto strip=rail(slot);
            g.setColour(int(slot/3)==page ? look.surface(Colour(0xff151516),.44f) : look.surface(Colour(0xff151516),.15f));
            g.fillRoundedRectangle(strip.toFloat(),4);
            g.setColour(Colour(0xfff5d991));
            g.drawFittedText(pedalNames[order[slot]],strip.reduced(3),Justification::centred,1);
        }
        for (size_t slot=0;slot<3;++slot) {
            const auto i=order[size_t(page)*3+slot];
            const auto bounds=box(slot);
            const auto face=bounds.toFloat();
            const auto base=Colour(colors[i]);
            const auto radius=enclosureRadius(face);
            for (int depth=15;depth>0;--depth) {
                g.setColour(Colours::black.withAlpha(0.075f));
                g.fillRoundedRectangle(face.translated(3,depth).expanded(depth*0.26f),radius);
            }
            drawEnclosure(g,face,base);
            drawJacks(g,face);
            paintEnamel(g,face,i);
            ColourGradient rim(Colour(0xc2ffddb3),face.getTopLeft(),Colour(0xa0261317),
                               face.getBottomRight(),false);
            rim.addColour(0.58,Colour(0x278e674e));
            g.setGradientFill(rim);
            g.drawRoundedRectangle(face.reduced(1.1f),radius-1,2.1f);
            const auto screwInset=std::max(13.f,radius*0.60f);
            for (float x : {face.getX()+screwInset,face.getRight()-screwInset})
                for (float y : {face.getY()+screwInset,face.getBottom()-screwInset}) drawScrew(g,x,y);
            drawFaceArt(g,face,i);
            paintWear(g,face,i);
            auto name=bounds.withTrimmedTop(int(face.getHeight()*0.135f)).reduced(14,0)
                            .removeFromTop(int(face.getHeight()*0.095f));
            auto type=name.withY(name.getBottom()).withHeight(std::max(12,int(face.getHeight()*0.043f)));
            auto badge=face.withHeight(face.getHeight()*0.082f).translated(0,face.getHeight()*0.038f);
            drawBadge(g,badge.withSizeKeepingCentre(badge.getHeight()*1.5f,badge.getHeight()),i);
            g.setFont(FontOptions(std::clamp(face.getWidth()*0.089f,15.f,31.f)).withStyle("Bold"));
            g.setColour(Colour(0x91000000));
            g.drawFittedText(String(pedalNames[i]).toUpperCase(),name.translated(1,2),Justification::centred,1);
            g.setColour(Colour(0xffffeaca));
            g.drawFittedText(String(pedalNames[i]).toUpperCase(),name,Justification::centred,1);
            g.setFont(FontOptions(std::clamp(face.getWidth()*0.036f,8.f,13.f)).withStyle("Bold"));
            g.drawFittedText(types[i],type,Justification::centred,1);
            const auto& card=cards[i];
            g.setColour(Colour(0xffffeaca));
            g.setFont(FontOptions(12).withStyle("Bold"));
            auto controlLabel=[&](const Slider& slider,const String& label) {
                const auto text=slider.getBounds().withY(slider.getY()-12).withHeight(12);
                g.setColour(Colour(silverFinish(i) ? 0xff171a20 : 0xffffeaca));
                g.drawFittedText(label.toUpperCase(),text,Justification::centred,1);
            };
            controlLabel(card.level,"Effect Strength");
            controlLabel(card.mix,"Wet / Dry");
            controlLabel(card.drive,pedalControlNames[i]);
        }
        const auto rack=rackBounds();
        g.setColour(look.surface(Colour(0xff111112),.15f));
        g.fillRoundedRectangle(rack.toFloat(),8);
        StudioLook::strokeGold(g,rack.toFloat().reduced(0.5f),8,1);
        g.setColour(Colour(0xfff5d991));
        g.setFont(FontOptions(14).withStyle("Bold"));
        g.drawFittedText("PEDAL RACK",rack.reduced(8,2).removeFromTop(24),Justification::centred,1);
        for (size_t thumbnail=0;thumbnail<9;++thumbnail) {
            const auto slot=rackSlot(thumbnail);
            drawThumbnail(g,rackCell(thumbnail),order[slot]);
        }
        if (dragging && targetSlot>=0) {
            const auto target=isDisplayed(targetSlot) ? box(size_t(targetSlot%3)) : rail(size_t(targetSlot));
            g.setColour(Colour(0xffffdf99));
            g.drawRoundedRectangle(target.toFloat().expanded(3),6,2);
        }
        if (dragging && dragSlot>=0) {
            const auto image=Rectangle<int>(88,112).withCentre(dragPoint+Point<int>(20,18));
            Graphics::ScopedSaveState state(g);
            g.beginTransparencyLayer(0.82f);
            drawThumbnail(g,image,order[size_t(dragSlot)]);
            g.endTransparencyLayer();
        }
    }

    void mouseDown(const juce::MouseEvent& event) override {
        dragSlot=slotAt(event.getPosition());
        targetSlot=dragSlot;
        dragFromRack=rackBounds().contains(event.getPosition());
        dragging=false;
        if (dragSlot>=0 && event.y<header) showPage(dragSlot/3);
    }
    void mouseDrag(const juce::MouseEvent& event) override {
        if (dragSlot<0) return;
        targetSlot=slotAt(event.getPosition());
        dragPoint=event.getPosition();
        dragging=true;
        repaint();
    }
    void mouseUp(const juce::MouseEvent& event) override {
        const auto slot=slotAt(event.getPosition());
        if (event.mouseWasDraggedSinceMouseDown() && dragSlot>=0 && slot>=0) {
            if (dragFromRack || rackBounds().contains(event.getPosition())) {
                if (isDisplayed(dragSlot)!=isDisplayed(slot)) {
                    board.swapSlots(size_t(dragSlot),size_t(slot));
                    resized();
                }
            } else {
                board.move(size_t(dragSlot),size_t(slot));
                showPage(slot/3);
            }
        }
        dragSlot=targetSlot=-1;
        dragging=false;
        repaint();
    }

    void resized() override {
        back.setBounds(21,25,120,29);
        auto browser=presetPanel().reduced(9,8);
        browser.removeFromTop(30);
        auto actions=browser.removeFromBottom(63);
        randomPreset.setBounds(actions.removeFromTop(27));
        actions.removeFromTop(5);
        savePreset.setBounds(actions.removeFromLeft((actions.getWidth()-6)/2));
        openPreset.setBounds(actions.withTrimmedLeft(6));
        presets.setBounds(browser.withTrimmedBottom(7));
        auto footer=workspaceBounds().withY(getHeight()-58).withHeight(46).reduced(9,7);
        const int buttonWidth=std::min(102,footer.getWidth()/6);
        previous.setBounds(footer.removeFromLeft(buttonWidth));
        next.setBounds(footer.removeFromRight(buttonWidth));
        const int centerWidth=std::min(365,footer.getWidth()-12);
        auto center=footer.withSizeKeepingCentre(centerWidth,footer.getHeight());
        roll.setBounds(center.removeFromLeft(center.getWidth()*3/5));
        compare.setBounds(center.withTrimmedLeft(7));
        const auto order=board.order();
        displayedOrder=order;
        for (auto& card:cards) {
            card.level.setVisible(false);
            card.drive.setVisible(false);
            card.mix.setVisible(false);
            card.engage.setVisible(false);
        }
        for (size_t slot=0;slot<3;++slot) {
            auto& card=cards[order[size_t(page)*3+slot]];
            auto area=box(slot).reduced(12,10);
            const int height=area.getHeight();
            area.removeFromTop(int(height*0.29f));
            card.engage.setBounds(area.removeFromBottom(std::clamp(int(height*0.18f),37,78)));
            auto dial=area.removeFromLeft(area.getWidth()*2/5);
            card.drive.setBounds(dial.withTrimmedTop(13).reduced(2,0));
            area.removeFromLeft(8);
            card.level.setBounds(area.removeFromTop(area.getHeight()/2).withTrimmedTop(13));
            card.mix.setBounds(area.withTrimmedTop(13));
            card.level.setVisible(true);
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
    void updateComparisonText() {
        compare.setButtonText(compare.getToggleState() ? "Listening: Dry" : "Compare Dry");
    }
    void showPage(int requested) {
        page=std::clamp(requested,0,3);
        previous.setEnabled(page>0);
        next.setEnabled(page<3);
        resized();
        repaint();
    }
    static constexpr int header=124;
    juce::Rectangle<int> presetPanel() const {
        return {12,79,std::clamp(getWidth()/6,145,240),getHeight()-91};
    }
    juce::Rectangle<int> workspaceBounds() const {
        const int x=presetPanel().getRight()+9;
        return {x,79,getWidth()-x-12,getHeight()-91};
    }
    juce::Rectangle<int> rail(size_t i) const {
        const auto workspace=workspaceBounds().reduced(8,0);
        const int width=workspace.getWidth()/12;
        return {workspace.getX()+int(i)*width,87,width-2,27};
    }
    juce::Rectangle<int> box(size_t i) const {
        const int start=workspaceBounds().getX()+15;
        const int cell=(rackBounds().getX()-start-15)/3;
        const int height=std::max(180,std::min({getHeight()-header-80,int(cell*1.5f),620}));
        const int width=std::min(cell-25,int(height*0.64f));
        const int y=header+std::max(5,(getHeight()-header-67-height)/2);
        return {start+int(i)*cell+(cell-width)/2,y,width,height};
    }
    bool isDisplayed(int slot) const { return slot/3==page; }
    juce::Rectangle<int> rackBounds() const {
        const int width=std::clamp(getWidth()*21/100,145,340);
        return {getWidth()-width-19,header+7,width,getHeight()-header-64};
    }
    size_t rackSlot(size_t thumbnail) const {
        return thumbnail<size_t(page)*3 ? thumbnail : thumbnail+3;
    }
    juce::Rectangle<int> rackCell(size_t thumbnail) const {
        const auto area=rackBounds().withTrimmedTop(29).reduced(6);
        const int w=area.getWidth()/3,h=area.getHeight()/3;
        return {area.getX()+int(thumbnail%3)*w,area.getY()+int(thumbnail/3)*h,w,h};
    }
    int slotAt(juce::Point<int> point) const {
        for (size_t i=0;i<9;++i)
            if (rackCell(i).contains(point)) return int(rackSlot(i));
        for (size_t i=0;i<cards.size();++i)
            if (rail(i).contains(point)) return int(i);
        for (size_t i=0;i<3;++i)
            if (box(i).contains(point)) return page*3+int(i);
        return -1;
    }
    inline static constexpr uint32_t colors[]{0xff883e24,0xff255b59,0xff603879,0xff806124,0xff304d7f,0xff714350,
            0xff86552f,0xff355c70,0xff75304e,0xff2a5d43,0xff484182,0xff834331};
    void drawThumbnail(juce::Graphics& g,juce::Rectangle<int> cell,size_t pedal) const {
        using namespace juce;
        auto available=cell.reduced(6,3);
        const auto label=available.removeFromBottom(16);
        const float h=float(std::min(available.getHeight()-5,99));
        const float w=std::min(float(available.getWidth()-8),0.64f*h);
        const auto face=available.toFloat().withSizeKeepingCentre(w,h);
        const auto base=Colour(colors[pedal]);
        const auto radius=enclosureRadius(face);
        drawEnclosure(g,face,base);
        drawJacks(g,face);
        paintEnamel(g,face,pedal);
        drawFaceArt(g,face,pedal);
        g.setColour(Colour(0xa6e6bd87));
        g.drawRoundedRectangle(face.reduced(0.5f),radius-0.5f,0.7f);
        drawBadge(g,face.withHeight(h*0.15f).translated(0,h*0.10f).reduced(w*0.27f,0),pedal);
        const float knob=w*0.29f;
        const auto cap=Rectangle<float>(knob,knob).withCentre({face.getCentreX(),face.getY()+h*0.53f});
        const auto& dial=cards[pedal].drive;
        const auto travel=dial.getRotaryParameters();
        const auto angle=travel.startAngleRadians
            + board.amount[pedal]->convertTo0to1(board.amount[pedal]->get())*(travel.endAngleRadians-travel.startAngleRadians);
        rotaryCap(g,cap,dial.findColour(Slider::rotarySliderFillColourId),angle);
        steel(g,Rectangle<float>(knob*0.74f,knob*0.74f).withCentre({face.getCentreX(),face.getY()+h*0.79f}));
        g.setColour(Colour(board.engage[pedal]->get() ? 0xffffb267 : 0xff4f3130));
        g.fillEllipse(face.getCentreX()+w*0.16f,face.getY()+h*0.78f,3,3);
        g.setColour(Colour(0xffffeaca));
        g.setFont(FontOptions(11));
        g.drawFittedText(pedalNames[pedal],label,Justification::centred,1);
    }
    static bool silverFinish(size_t pedal) { return pedal%2==1; }

    static void paintEnamel(juce::Graphics& g,juce::Rectangle<float> face,size_t pedal) {
        using namespace juce;
        constexpr uint32_t upperColors[]{0xffb47754,0xff679789,0xffa17bb2,0xffbb9d56,0xff6d90c0,0xffbb7b88,
            0xffbd8a50,0xff7da5b4,0xffbc6f8d,0xff70a47a,0xff8c83bb,0xffbd7b56};
        const auto radius=enclosureRadius(face);
        const auto top=Colour(upperColors[pedal]);
        const bool silver=silverFinish(pedal);
        ColourGradient enamel(top.brighter(0.10f),face.getX(),face.getY(),
                             Colour(silver ? 0xff8a929e : 0xff08070b),face.getX(),face.getBottom(),false);
        enamel.addColour(0.23,top.darker(0.13f));
        enamel.addColour(0.47,top.interpolatedWith(Colour(silver ? 0xffc6ccd4 : 0xff28222a),0.48f));
        enamel.addColour(0.72,Colour(silver ? 0xffd7dce4 : 0xff221a27));
        enamel.addColour(0.91,Colour(silver ? 0xffaeb6c0 : 0xff110b15));
        g.setGradientFill(enamel);
        g.fillRoundedRectangle(face,radius);
        paintFinish(g,face,radius,pedal);
        Graphics::ScopedSaveState state(g);
        Path outline;
        outline.addRoundedRectangle(face,radius);
        g.reduceClipRegion(outline);
        const auto x=face.getX(), y=face.getY(), width=face.getWidth(), height=face.getHeight();
        // Broad softbox reflection across the clear coat, with a narrow, brighter edge.
        ColourGradient clearCoat(Colour(0xb5fff7e9),x+width*.12f,y,
                                 Colour(0x00fff7e9),x+width*.45f,y+height*.49f,false);
        clearCoat.addColour(.28,Colour(0x57fff6e8));
        clearCoat.addColour(.67,Colour(0x1cffece0));
        g.setGradientFill(clearCoat);
        Path reflection;
        reflection.startNewSubPath(face.getTopLeft());
        reflection.lineTo(face.getTopRight());
        reflection.lineTo(face.getRight(),y+height*.16f);
        reflection.cubicTo(x+width*.74f,y+height*.25f,x+width*.29f,y+height*.30f,x,y+height*.50f);
        reflection.closeSubPath();
        g.fillPath(reflection);

        auto shoulder=face.reduced(std::clamp(width*.022f,1.2f,5.f));
        ColourGradient edge(Colour(0xeafffdf5),shoulder.getTopLeft(),
                            Colour(0x26777783),shoulder.getBottomRight(),false);
        edge.addColour(.20,Colour(0xb8fff4e2));
        edge.addColour(.55,Colour(0x2affedeb));
        edge.addColour(.87,Colour(silver ? 0x84ffffff : 0x736a594d));
        g.setGradientFill(edge);
        g.drawRoundedRectangle(shoulder,std::max(1.f,radius-3),std::clamp(width*.009f,.6f,2.1f));

        const auto kick=face.getBottomRight()-Point<float>(width*.17f,height*.063f);
        g.setGradientFill(ColourGradient(Colour(silver ? 0x72ffffff : 0x49b58adb),kick,
                                       Colours::transparentBlack,kick+Point<float>(width*.48f,0),true));
        g.fillRect(face.withTrimmedTop(height*.76f));
    }

    static float enclosureRadius(juce::Rectangle<float> face) {
        return std::clamp(face.getWidth()*0.13f,5.f,41.f);
    }

    static void drawEnclosure(juce::Graphics& g,juce::Rectangle<float> face,juce::Colour base) {
        using namespace juce;
        const float depth=std::clamp(face.getWidth()*0.08f,3.f,25.f);
        const auto radius=enclosureRadius(face);
        const auto rear=face.translated(-depth,-depth*.72f);
        Path silhouette;
        silhouette.addRoundedRectangle(rear,radius);
        Path wall;
        wall.addRoundedRectangle(face,radius);
        silhouette.addPath(wall);
        silhouette.addQuadrilateral(rear.getX(),rear.getY()+radius,face.getX(),face.getY()+radius,
                                    face.getX(),face.getBottom()-radius,rear.getX(),rear.getBottom()-radius);
        ColourGradient metal(base.brighter(.20f),rear.getTopLeft(),base.darker(2.65f),face.getBottomRight(),false);
        metal.addColour(.13,base.brighter(.10f));
        metal.addColour(.28,base.darker(.65f));
        metal.addColour(.82,Colour(0xff252228));
        g.setGradientFill(metal);
        g.fillPath(silhouette);
        g.setColour(Colour(0xb2252328));
        g.drawRoundedRectangle(rear.reduced(depth*.14f),radius-depth*.14f,std::clamp(depth*.1f,.4f,1.7f));
        ColourGradient edge(Colour(0xcdfff2d3),rear.getTopLeft(),Colour(0x18554f50),rear.getBottomRight(),false);
        edge.addColour(.32,Colour(0x50ffe9cc));
        g.setGradientFill(edge);
        g.drawRoundedRectangle(rear.reduced(.6f),radius-.6f,std::clamp(depth*.065f,.4f,1.15f));
    }

    static void drawJacks(juce::Graphics& g,juce::Rectangle<float> face) {
        using namespace juce;
        const float scale=std::clamp(face.getWidth()/240.f,.35f,1.25f);
        const float shoulder=face.getY()+face.getHeight()*.34f;
        for (const float x : {face.getX(),face.getRight()}) {
            auto jack=Rectangle<float>(18*scale,24*scale).withCentre({x,shoulder});
            g.setColour(Colour(0xdd0b090a));
            g.fillRoundedRectangle(jack.expanded(2*scale).translated(0,2*scale),3*scale);
            ColourGradient sleeve(Colour(0xffe0ddd3),jack.getTopLeft(),Colour(0xff25262a),jack.getBottomLeft(),false);
            sleeve.addColour(.25,Colour(0xff969397));
            sleeve.addColour(.45,Colour(0xff454249));
            sleeve.addColour(.70,Colour(0xffaaa6a6));
            g.setGradientFill(sleeve);
            g.fillRoundedRectangle(jack,3*scale);
            g.setColour(Colour(0xff141317));
            g.fillRoundedRectangle(jack.reduced(5*scale,6*scale),2*scale);
        }
    }

    static void drawFaceArt(juce::Graphics& g,juce::Rectangle<float> face,size_t pedal) {
        using namespace juce;
        Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(face.reduced(std::min(12.f,face.getWidth()*0.10f),
                                        std::min(17.f,face.getHeight()*0.10f)).toNearestInt());
        const float w=face.getWidth(), h=face.getHeight();
        const auto point=[&](float x,float y){return face.getTopLeft()+Point<float>(x*w,y*h);};
        const Colour ink[]={Colour(0x95f2c476),Colour(0x9cdbe9a9),Colour(0x91f4bfd8)};
        g.setColour(ink[pedal%3]);
        if (pedal%3==0) {
            for (int stripe=0;stripe<4;++stripe) {
                const float shift=stripe*0.027f;
                Path print;
                print.startNewSubPath(point(-0.07f,0.91f+shift));
                print.cubicTo(point(0.46f,0.87f+shift),point(0.79f,0.77f+shift),point(1.03f,0.57f+shift));
                g.strokePath(print,PathStrokeType(stripe==0 ? 4.f : 1.5f));
            }
        } else if (pedal%3==1) {
            for (int ring=0;ring<5;++ring) {
                const float d=w*(0.31f+0.055f*ring);
                g.drawEllipse(Rectangle<float>(d,d).withCentre(point(0.10f,0.84f)),1.7f);
                g.drawEllipse(Rectangle<float>(d,d).withCentre(point(0.90f,0.69f)),1.7f);
            }
        } else {
            for (int row=0;row<9;++row) {
                const auto centre=point((row%2==0 ? 0.14f : 0.20f),0.51f+row*0.043f);
                const auto reflected=point((row%2==0 ? 0.86f : 0.80f),0.77f-row*0.043f);
                for (const auto c : {centre,reflected}) {
                    Path mark;
                    mark.addTriangle(c+Point<float>(0,-w*0.022f),c+Point<float>(w*0.028f,w*0.017f),
                                     c+Point<float>(-w*0.028f,w*0.017f));
                    const auto rotation=AffineTransform::rotation(6.2831853f*(row%3)/3.f,c.x,c.y);
                    g.fillPath(mark,rotation);
                }
            }
        }
        g.setColour(Colour(0x6ff0d3a2));
        g.drawLine({point(0.15f,0.285f),point(0.85f,0.285f)},1.2f);
    }
    static void drawBadge(juce::Graphics& g,juce::Rectangle<float> bounds,size_t pedal) {
        using namespace juce;
        const auto centre=bounds.getCentre();
        const auto scale=bounds.getHeight()*.42f;
        const auto point=[&](float x,float y) { return centre+Point<float>(x*scale,y*scale); };
        const auto ring=[&](float x,float y,float radius,float width=1.f) {
            const auto d=radius*2*scale;
            g.drawEllipse(Rectangle<float>(d,d).withCentre(point(x,y)),width);
        };
        const auto line=[&](float x1,float y1,float x2,float y2) {
            g.drawLine({point(x1,y1),point(x2,y2)},1.25f);
        };
        g.setColour(Colour(0xf2fff1ce));
        switch (pedal) {
            case 0: // Overdrive: transfer curve.
                for (int i=-5;i<5;++i) {
                    const float x=i*.27f;
                    line(x,std::tanh(x*1.8f)*.68f,x+.27f,std::tanh((x+.27f)*1.8f)*.68f);
                }
                break;
            case 1: // Filter: nested slopes.
                for (int i=0;i<3;++i) {
                    const float y=-.52f+i*.34f;
                    line(-1.3f,y,.1f,y);
                    line(.1f,y,1.24f,y+.53f);
                }
                break;
            case 2: // Crusher: stepped pixels.
                for (int i=0;i<4;++i) {
                    const float x=-1.17f+i*.65f;
                    auto block=Rectangle<float>(scale*.38f,scale*.38f).withCentre(point(x,.63f-i*.40f));
                    g.fillRoundedRectangle(block,.7f);
                }
                break;
            case 3: // Tremolo: tapered periodic pulses.
            case 4: // Chorus: two moving voices.
                for (int voice=0;voice<(pedal==4 ? 2 : 1);++voice) {
                    Path wave;
                    for (int i=0;i<=28;++i) {
                        float x=-1.35f+2.7f*i/28.f;
                        float y=.56f*std::sin(x*(pedal==3 ? 7.f : 4.f)+voice*1.15f);
                        if (i==0) wave.startNewSubPath(point(x,y)); else wave.lineTo(point(x,y));
                    }
                    g.strokePath(wave,PathStrokeType(1.2f));
                }
                break;
            case 5: // Tape: reels and path.
                for (const auto x : {-.66f,.66f}) { ring(x,0,.51f); ring(x,0,.18f); }
                line(-.66f,.51f,.66f,.51f);
                break;
            case 6: // Delay: decaying taps.
                for (int i=0;i<5;++i) {
                    const float x=-1.3f+i*.60f;
                    line(x,.72f,x,-.77f+i*.29f);
                }
                break;
            case 7: // Reverb: room reflections.
                for (int i=0;i<3;++i) ring(0,0,.32f+.35f*i);
                break;
            case 8: // Reverse: opposing chevrons.
                for (const auto x : {-.29f,.66f}) { line(x,.63f,x-.62f,0); line(x-.62f,0,x,-.63f); }
                break;
            case 9: // Buffer: repeating window.
                for (const auto x : {-1.f,0.f,1.f}) {
                    auto block=Rectangle<float>(scale*.72f,scale*.72f).withCentre(point(x,0));
                    g.drawRoundedRectangle(block,1,1.2f);
                }
                break;
            case 10: // Granular: overlapping grains.
                for (int i=0;i<8;++i)
                    ring(-1.2f+i*.34f,.43f*std::sin(i*1.7f),.09f+.05f*(i%4));
                break;
            case 11: // Half speed: two transport divisions.
                line(-1.12f,0,1.12f,0);
                line(-1.12f,-.57f,-1.12f,.57f);
                line(1.12f,-.57f,1.12f,.57f);
                line(0,-.36f,0,.36f);
                break;
        }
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
    static unsigned grainHash(unsigned n) noexcept {
        n=(n^(n>>16))*0x45d9f3bu;
        n=(n^(n>>16))*0x45d9f3bu;
        return n^(n>>16);
    }

    static void paintFinish(juce::Graphics& g,juce::Rectangle<float> face,float radius,size_t pedal) {
        using namespace juce;
        static const auto powder=[] {
            constexpr int tile=160;
            Image texture(Image::ARGB,tile,tile,true);
            for (int y=0;y<tile;++y)
                for (int x=0;x<tile;++x) {
                    const auto hash=grainHash(unsigned(y*tile+x)+19u);
                    texture.setPixelAt(x,y,((hash&1u) ? Colours::white : Colours::black)
                        .withAlpha(float((hash>>2)&63u)*0.00145f));
                }
            return texture;
        }();
        Graphics::ScopedSaveState state(g);
        Path outline;
        outline.addRoundedRectangle(face,radius);
        g.reduceClipRegion(outline);
        const auto hotspot=face.getTopLeft()+Point<float>(face.getWidth()*0.26f,face.getHeight()*0.12f);
        g.setGradientFill(ColourGradient(Colour(0x36ffe4be),hotspot,Colours::transparentBlack,
                                       hotspot+Point<float>(face.getWidth()*0.83f,face.getHeight()*0.51f),true));
        g.fillRect(face);
        g.setTiledImageFill(powder,int(face.getX())+int(pedal)*11,int(face.getY()),0.22f);
        g.fillRect(face);
        g.setColour(Colour(0x31ffefd0));
        g.drawRoundedRectangle(face.reduced(3),std::max(1.f,radius-2),1);
        g.setColour(Colour(0x68231a22));
        g.drawRoundedRectangle(face.reduced(1.6f),radius,1.2f);
    }

    static void paintWear(juce::Graphics& g,juce::Rectangle<float> face,size_t pedal) {
        using namespace juce;
        const auto seed=unsigned((pedal+1)*997);
        for (unsigned mark=0;mark<36;++mark) {
            const auto bits=grainHash(seed+mark);
            const auto distance=float((bits>>16)&255u)/255.f;
            const float x=mark%3==0 ? face.getX()+4+distance*(face.getWidth()-8)
                      : mark%3==1 ? face.getX()+3+float(bits&3u) : face.getRight()-5-float(bits&3u);
            const float y=mark%3==0 ? face.getBottom()-4-float(bits&3u)
                                   : face.getY()+15+distance*(face.getHeight()-30);
            const float length=0.8f+float((bits>>4)&7u)*0.55f;
            g.setColour(Colour(0x3c201919));
            g.drawLine(x,y+1,x+length,y+0.6f,1.1f);
            g.setColour(Colour(0x72ddbea2));
            g.drawLine(x,y,x+length,y-0.4f,0.7f);
        }
    }

    static void steel(juce::Graphics& g,juce::Rectangle<float> bounds) {
        using namespace juce;
        static const auto reflection=[] {
            constexpr int side=128;
            Image image(Image::ARGB,side,side,true);
            for (int y=0;y<side;++y) {
                for (int x=0;x<side;++x) {
                    const float dx=(x+0.5f-side*0.5f)/(side*0.5f);
                    const float dy=(y+0.5f-side*0.5f)/(side*0.5f);
                    const float radius=std::sqrt(dx*dx+dy*dy);
                    if (radius>=1.0f) continue;
                    const float angle=std::atan2(dy,dx);
                    const float lobes=0.26f*std::cos(2*angle+0.8f)+0.12f*std::cos(4*angle-1.1f);
                    const float machining=float(grainHash(unsigned(radius*420))&255u)/255.f-0.5f;
                    const float bevel=radius>0.9f ? (-dx-dy)*0.16f-0.16f : 0.f;
                    const float value=std::clamp(0.62f+lobes*std::min(1.f,radius*20)+machining*0.12f+bevel,0.f,1.f);
                    image.setPixelAt(x,y,Colour::fromFloatRGBA(value*0.99f,value,std::min(1.f,value*1.02f),
                        std::min(1.f,(1.0f-radius)*64.f)));
                }
            }
            return image;
        }();
        g.drawImage(reflection,bounds);
    }

    static void rotaryCap(juce::Graphics& g,juce::Rectangle<float> bounds,juce::Colour finish,float angle) {
        using namespace juce;
        const auto centre=bounds.getCentre();
        g.setColour(Colour(0xb5000000));
        g.fillEllipse(bounds.expanded(1).translated(1,3));
        const auto skirt=bounds.reduced(0.5f);
        g.setColour(Colour(0xff121217));
        g.fillEllipse(skirt);
        for (int groove=0;groove<36;++groove) {
            const auto a=float(groove)*MathConstants<float>::twoPi/36.f;
            const auto radius=skirt.getWidth()*0.5f;
            g.setColour(groove%2==0 ? Colour(0xff55525a) : Colour(0xff24232b));
            g.drawLine(Line<float>(centre.getPointOnCircumference(radius*0.88f,a),
                                   centre.getPointOnCircumference(radius,a)),0.85f);
        }
        auto top=bounds.reduced(bounds.getWidth()*0.075f).translated(0,-bounds.getHeight()*0.024f);
        steel(g,top);
        g.setColour(finish.withAlpha(0.74f));
        g.fillEllipse(top.reduced(0.65f));
        g.setColour(Colours::white.withAlpha(0.38f));
        g.drawEllipse(top.reduced(0.5f),0.7f);
        const auto radius=top.getWidth()*0.5f;
        const auto pointer=Line<float>(top.getCentre().getPointOnCircumference(radius*0.50f,angle),
                                       top.getCentre().getPointOnCircumference(radius*0.88f,angle));
        g.setColour(Colour(0xff18171a));
        g.drawLine(pointer,std::max(1.2f,radius*0.15f));
        g.setColour(Colour(0xffffe5b9));
        g.drawLine(pointer,std::max(0.75f,radius*0.08f));
    }

    class SliderHardware final : public juce::LookAndFeel_V4 {
    public:
        void drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float position,
                              float start,float end,juce::Slider& slider) override {
            const float diameter=float(std::min({width-6,height-6,74}));
            if (diameter<=0.f) return;
            const auto bounds=juce::Rectangle<float>(diameter,diameter)
                .withCentre({x+width*0.5f,y+height*0.5f});
            rotaryCap(g,bounds,slider.findColour(juce::Slider::rotarySliderFillColourId),
                      start+(end-start)*position);
        }

        void drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,
                              float position,float minPosition,float maxPosition,
                              juce::Slider::SliderStyle style,juce::Slider& slider) override {
            using namespace juce;
            if (style!=Slider::LinearHorizontal || width<20) {
                LookAndFeel_V4::drawLinearSlider(g,x,y,width,height,position,minPosition,maxPosition,style,slider);
                return;
            }
            const auto centre=float(y)+height*.5f;
            const auto rail=Rectangle<float>(float(x)+3,centre-3,float(width)-6,6.f);
            g.setColour(Colour(0x9e09080b));
            g.fillRoundedRectangle(rail.expanded(1.5f).translated(0,1),3.5f);
            g.setColour(Colour(0xff19171b));
            g.fillRoundedRectangle(rail,3);
            g.setColour(Colour(0x7cf3c891));
            g.drawLine(rail.getX()+3,rail.getBottom(),rail.getRight()-3,rail.getBottom(),.75f);
            const auto signal=rail.withWidth(std::clamp(position-rail.getX(),0.f,rail.getWidth()));
            g.setColour(Colour(0xffbc8754));
            g.fillRoundedRectangle(signal.reduced(0,1.6f),1);
            for (int i=0;i<=10;++i) {
                const auto at=rail.getX()+i*rail.getWidth()/10;
                g.setColour(Colour(0x8bffedc9));
                g.drawVerticalLine(int(at),centre+6,centre+(i%5==0 ? 10.f : 8.f));
            }
            const auto cap=Rectangle<float>(11.f,15.f).withCentre({position,centre});
            g.setColour(Colour(0xc51a1316));
            g.fillRoundedRectangle(cap.expanded(.8f).translated(0,2),2.f);
            ColourGradient machined(Colour(0xfffaf1df),cap.getTopLeft(),Colour(0xff5f595b),cap.getBottomRight(),false);
            machined.addColour(.34,Colour(0xffbfbbc1));
            machined.addColour(.48,Colour(0xffe8e2d3));
            machined.addColour(.58,Colour(0xff87838a));
            g.setGradientFill(machined);
            g.fillRoundedRectangle(cap,2);
            g.setColour(Colour(0xff514a4c));
            g.drawLine(position,cap.getY()+3,position,cap.getBottom()-3,1);
        }
    };

    struct Footswitch final : juce::ToggleButton {
        bool silver=false;
        void paintButton(juce::Graphics& g,bool hover,bool down) override {
            using namespace juce;
            auto area=getLocalBounds().toFloat();
            const auto centre=area.getCentre();
            const auto size=std::min(area.getHeight()*0.54f,38.f);
            auto metal=Rectangle<float>(size,size).withCentre({centre.x,centre.y-size*0.17f});
            const auto lamp=Rectangle<float>(8,8).withCentre({metal.getRight()+16,metal.getCentreY()});
            g.setColour(Colour(0xff241a1a));
            g.fillEllipse(metal.expanded(4).translated(0,3));
            Path washer;
            constexpr float turn=6.2831853f;
            for (int corner=0;corner<6;++corner) {
                const auto angle=(corner+.5f)*turn/6;
                const auto tip=metal.getCentre()+Point<float>(std::cos(angle),std::sin(angle))*(size*.62f);
                if (corner==0) washer.startNewSubPath(tip); else washer.lineTo(tip);
            }
            washer.closeSubPath();
            g.setGradientFill(ColourGradient(Colour(0xffe3d8c9),metal.getTopLeft(),
                                             Colour(0xff544e58),metal.getBottomRight(),false));
            g.fillPath(washer);
            steel(g,metal.expanded(1));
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
            g.setColour(Colour(silver ? 0xff171a20 : 0xffffedc6));
            g.setFont(FontOptions(10).withStyle("Bold"));
            g.drawText("ENGAGE",area.toNearestInt().removeFromBottom(14),Justification::centred);
        }
    };
    struct Card {
        juce::Slider level,drive,mix;
        Footswitch engage;
        std::unique_ptr<juce::SliderParameterAttachment> gain,amount,wet;
        std::unique_ptr<juce::ButtonParameterAttachment> on;
    };
    Pedalboard& board;
    bool inStudio;
    juce::TextButton previous{"Previous 3"}, next{"Next 3"};
    void choosePresetFile(bool saving) {
        using namespace juce;
        presetChooser.reset();
        presetChooser=std::make_unique<FileChooser>(saving ? "Save FX preset" : "Load FX preset",
            File{}, "*.hmfx",true);
        const auto mode=saving ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                               : FileBrowserComponent::openMode;
        presetChooser->launchAsync(mode | FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<PedalboardView>(this),saving](const FileChooser& chooser) {
                if (!safe) return;
                const auto file=chooser.getResult();
                if (file==File{}) return;
                if (saving) {
                    auto target=file.withFileExtension("hmfx");
                    if (target!=file && target.exists()) {
                        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"FX Generator","That .hmfx preset already exists. Choose it explicitly to replace it.");
                        return;
                    }
                    XmlElement xml("HitmakerFxPreset");
                    safe->board.save(xml);
                    if (!xml.writeTo(target))
                        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"FX Generator","Could not save the preset.");
                } else if (auto xml=XmlDocument::parse(file); xml && xml->hasTagName("HitmakerFxPreset")) {
                    safe->board.restore(*xml);
                    safe->presets.deselectAllRows();
                    safe->showPage(0);
                } else {
                    AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"FX Generator","Choose a valid HITMAKER FX preset.");
                }
            });
    }

    int getNumRows() override { return int(Pedalboard::presetNames.size()); }
    void paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected) override {
        if (!juce::isPositiveAndBelow(row,getNumRows())) return;
        const auto bounds=juce::Rectangle<float>(0,1,float(width),float(height-2));
        g.setColour(look.surface(juce::Colour(selected ? 0xff712d17 : 0xff211e1c),.26f));
        g.fillRoundedRectangle(bounds,4);
        if (selected) StudioLook::strokeGold(g,bounds.reduced(.5f),4,1);
        g.setColour(juce::Colour(selected ? 0xffffe5b0 : 0xffe3d3bc));
        g.setFont(juce::FontOptions(13).withStyle(selected ? "Bold" : "Regular"));
        g.drawFittedText(Pedalboard::presetNames[size_t(row)],{8,1,width-13,height-2},
                         juce::Justification::centredLeft,1);
    }
    void selectedRowsChanged(int row) override {
        if (!juce::isPositiveAndBelow(row,getNumRows())) return;
        board.loadPreset(row);
        showPage(0);
    }
    juce::ListBox presets;
    juce::TextButton savePreset{"Save Preset"},openPreset{"Load Preset"},randomPreset{"Random Factory"};
    std::unique_ptr<juce::FileChooser> presetChooser;
    juce::TextButton roll{"Generate Unique Effect"};
    juce::ToggleButton compare;
    juce::Random random;
    int page=0, dragSlot=-1, targetSlot=-1;
    bool dragFromRack=false, dragging=false;
    juce::Point<int> dragPoint;
    StudioLook look;
    SliderHardware sliderHardware;
    std::array<Card,12> cards;
};
}
