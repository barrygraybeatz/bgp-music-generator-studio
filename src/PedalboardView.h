#pragma once
#include "PluginColors.h"
#include "Pedalboard.h"
#include "GeneratedFxPanel.h"
#include "StompToneView.h"
#include "PedalLoopView.h"
#include "ContentLocation.h"
#include "HitmakerBrand.h"
#include "HitmakerArtwork.h"

namespace bgp {
class PedalboardView final : public juce::Component, private juce::Timer, private juce::ListBoxModel {
public:
    explicit PedalboardView(Pedalboard& board,bool studio) : board(board),inStudio(studio),toneView(board) {
        colorPicker.setContext("StompLink",juce::Colour(0xffa44afa));
        look.setAccent(colorPicker.accent());
        setLookAndFeel(&look);
        addAndMakeVisible(colorPicker);
        colorPicker.changed=[this](juce::Colour color) {
            look.setAccent(color);
            roll.setAccent(color);
            sendLookAndFeelChange();
            repaint();
        };
        if (studio) addAndMakeVisible(back);
        addAndMakeVisible(previous);
        addAndMakeVisible(next);
        addChildComponent(drawerPage);
        drawerPage.onClick=[this] {
            trayOffset=trayOffset==0 ? 3 : 0;
            drawerPage.setButtonText(trayOffset==0 ? "More" : "Back");
            repaint(rackBounds());
        };
        addAndMakeVisible(generatedChain);
        generatedChain.setTooltip("Generate or edit a six-module effects chain, including offline text prompts.");
        addChildComponent(chainViewport);
        addChildComponent(closeChain);
        chainViewport.setScrollBarsShown(true,true);
        generatedChain.onClick=[this] {
            if (!chainViewport.getViewedComponent())
                chainViewport.setViewedComponent(new GeneratedFxPanel(this->board),true);
            chainViewport.setVisible(true);
            closeChain.setVisible(true);
            chainViewport.toFront(false);
            closeChain.toFront(true);
        };
        closeChain.onClick=[this] {
            chainViewport.setVisible(false);
            closeChain.setVisible(false);
        };
        addAndMakeVisible(presets);
        addAndMakeVisible(factoryTab);
        addAndMakeVisible(vocalTab);
        factoryTab.setToggleState(true,juce::dontSendNotification);
        factoryTab.onClick=[this] { setTonePage(StompToneView::pedals); };
        vocalTab.onClick=[this] { setTonePage(StompToneView::vocals); };
        addChildComponent(toneView);
        for (size_t i=0;i<toneTabs.size();++i) {
            const auto page=StompToneView::Page(i+2);
            toneTabs[i].setButtonText(StompToneView::pageName(page));
            toneTabs[i].setTooltip(StompToneView::pageName(page));
            toneTabs[i].onClick=[this,page] { setTonePage(page); };
            addAndMakeVisible(toneTabs[i]);
        }
        for (size_t i=0;i<vocalDials.size();++i) {
            auto& dial=vocalDials[i];
            constexpr const char* names[]{"Compression","De-ess","Gate","Low Cut"};
            const char* name=names[i];
            dial.setName(name);
            dial.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            dial.setTextBoxStyle(juce::Slider::TextBoxBelow,false,53,17);
            vocalLabels[i].setText(name,juce::dontSendNotification);
            vocalLabels[i].setJustificationType(juce::Justification::centred);
            addChildComponent(dial);
            addChildComponent(vocalLabels[i]);
            vocalAttachments[i]=std::make_unique<juce::SliderParameterAttachment>(
                *board.vocalParameters()[i],dial);
        }
        addChildComponent(presetSearch);
        presetSearch.setName("Search Presets");
        presetSearch.setTextToShowWhenEmpty("Search Presets",juce::Colour(0xff9b9bab));
        presetSearch.onTextChange=[this] { filterPresets(); };
        rebuildPresetMatches();
        presets.setName("Factory FX presets");
        presets.setModel(this);
        presets.setRowHeight(29);
        presets.setColour(juce::ListBox::backgroundColourId,juce::Colours::transparentBlack);
        addAndMakeVisible(savePreset);
        addAndMakeVisible(openPreset);
        addAndMakeVisible(randomPreset);
        if (!compact) addAndMakeVisible(outputVolume);
        outputVolume.setName("Master Volume");
        outputVolume.setTooltip("Master Volume in dB. Adjusts the plugin output after the pedals.");
        outputVolume.setLookAndFeel(&sliderHardware);
        outputVolume.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        outputVolume.setTextBoxStyle(juce::Slider::TextBoxRight,false,61,22);
        outputVolume.setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff1a1226));
        outputVolume.setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xff9270bb));
        outputVolume.setColour(juce::Slider::textBoxTextColourId,juce::Colour(0xffe8c7ff));
        outputVolume.setDoubleClickReturnValue(true,0.0);
        outputAttachment=std::make_unique<juce::SliderParameterAttachment>(*board.outputLevel,outputVolume);
        outputVolume.setTextValueSuffix(" dB");
        savePreset.onClick=[this] { choosePresetFile(true); };
        openPreset.onClick=[this] { choosePresetFile(false); };
        randomPreset.onClick=[this] {
            const auto current=presets.getSelectedRow();
            const auto alternatives=getNumRows()-(current>=0);
            if (alternatives<=0) return;
            auto choice=random.nextInt(alternatives);
            if (current>=0 && choice>=current) ++choice;
            presets.selectRow(choice);
        };
        addAndMakeVisible(roll);
        roll.setAccent(fxAccent());
        roll.useVaultMount();
        roll.setButtonText("Generate Unique Effect");
        addAndMakeVisible(compare);
        roll.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff790c09));
        roll.setTooltip("Generate a new effect chain and vary every pedal’s controls.");
        roll.onClick=[this] {
            if (!hasGenerate()) return;
            if (tonePage!=StompToneView::pedals) randomPreset.onClick();
            else {
                this->board.clearVocalControls();
                this->board.rollChain(random);
                presets.deselectAllRows();
            }
            showPage(0);
            roll.hit();
        };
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
            card.engage.setTitle(juce::String(pedalNames[i])+" Engage");
            for (auto* slider : {&card.level,&card.mix,&card.drive}) {
                slider->setLookAndFeel(&sliderHardware);
                slider->setSliderStyle(juce::Slider::RotaryVerticalDrag);
                slider->setTextBoxStyle(juce::Slider::TextBoxBelow,false,46,16);
                slider->setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(0xff919fac));
                slider->setColour(juce::Slider::trackColourId,juce::Colour(0xffe4b357));
                slider->setColour(juce::Slider::thumbColourId,juce::Colour(0xffffe5ab));
                slider->setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff242126));
                slider->setColour(juce::Slider::textBoxTextColourId,juce::Colour(0xffffedce));
                slider->setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xff73655d));
            }
            card.drive.setSliderStyle(juce::Slider::RotaryVerticalDrag);
            card.drive.setTextBoxStyle(juce::Slider::TextBoxBelow,false,45,15);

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
        stopTimer();
        presetChooser.reset();
        if (loopDialog) { loopDialog->setVisible(false); loopDialog->exitModalState(0); }
        presets.setModel(nullptr);
        outputVolume.setLookAndFeel(nullptr);
        for (auto& card : cards)
            for (auto* slider : {&card.level,&card.mix,&card.drive}) slider->setLookAndFeel(nullptr);
        setLookAndFeel(nullptr);
    }

    juce::TextButton back{"Back to Studio"};
    void enableLoopTools(PedalLoopView::Preview preview,std::function<double()> tempo) {
        addAndMakeVisible(loopTools);
        loopTools.onClick=[this,preview=std::move(preview),tempo=std::move(tempo)] {
            if (loopDialog) { loopDialog->toFront(true); return; }
            juce::DialogWindow::LaunchOptions options;
            options.dialogTitle="Tone Vault Loop Tools";
            options.dialogBackgroundColour=juce::Colour(0xff141423);
            options.componentToCentreAround=this;
            options.content.setOwned(new PedalLoopView(board,preview,tempo()));
            options.resizable=false;
            loopDialog=options.launchAsync();
        };
        resized();
    }
    juce::Colour fxAccent() const { return look.accent; }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(Colours::black);
        const auto drawPanel=[&](Rectangle<int> area) {
            if (compact) StudioLook::metalPanel(g,area.toFloat(),fxAccent());
            else StudioLook::workstationPanel(g,area.toFloat(),fxAccent());
        };
        const auto workspace=workspaceBounds();
        const auto bellArea=bellPanel();
        if (!compact) {
            paintBrushedBay(g,getLocalBounds().reduced(3),false);
            for (const auto& corner : {juce::Point<float>{18.f,18.f},
                 juce::Point<float>{18.f,float(getHeight()-17)},
                 juce::Point<float>{float(getWidth()-18),float(getHeight()-17)}})
                drawScrew(g,corner.x,corner.y);
            const auto nav=vaultNav();
            const auto title=nav.withY(9).withHeight(nav.getY()-14);
            drawToneVaultTitle(g,title.reduced(title.getWidth()/8,0),
                               float(std::clamp(title.getWidth()/24,18,49)),fxAccent());
            g.setColour(fxAccent().brighter(.3f));
            for (float x : {float(title.getWidth())*.14f,float(title.getWidth())*.86f}) {
                const float length=title.getWidth()*.085f;
                g.drawLine(x-length*.5f,title.getCentreY()+1.f,x+length*.5f,title.getCentreY()+1.f,2.f);
            }
            drawPanel(vaultNav());
            auto bay=workspace.withBottom(getHeight()-footerHeight);
            if (isPedalPage()) bay.setRight(rackBounds().getX()-5);
            else if (hasGenerate()) bay.setRight(bellPanel().getX()-5);
            paintBrushedBay(g,bay);
            paintBrushedBay(g,vaultFooter(),false);
            if (hasGenerate()) paintBrushedBay(g,bellArea,false);
            drawOutputCaption(g);
            drawOutputMeters(g);
            if (vocalMode) drawPanel(vocalStrip());
            if (isPedalPage()) {
                auto routing=workspace.withY(routeY()-12).withHeight(49).reduced(9,0);
                routing.setRight(rackBounds().getX()-8);
                drawPanel(routing);
                g.setColour(Colour(0xfff0e4d4));
                g.setFont(FontOptions(15.f).withStyle("Bold"));
                auto ports=routing.withY(routeY()).withHeight(26).reduced(11,0);
                auto caption=ports.removeFromLeft(std::clamp(routing.getWidth()/5,66,200));
                g.drawFittedText("SIGNAL ROUTING",caption.reduced(5,0),Justification::centredLeft,1);
                g.setFont(FontOptions(10.f).withStyle("Bold"));
                const auto start=rail(size_t(page)*3);
                const auto end=rail(size_t(page)*3+2);
                g.drawText("IN",start.withX(start.getX()-37).withWidth(17),Justification::centred);
                g.drawText("OUT",end.withX(end.getRight()+19).withWidth(22),Justification::centred);
            }
        } else {
            drawPanel(getLocalBounds().reduced(5));
            drawPanel(bellArea);
            drawRingsidePlate(g,bellArea.reduced(8).toFloat());
            g.setColour(Colour(0xff221b15));
            g.fillRect(bellArea.withHeight(70).reduced(4));
            drawRackWordmark(g,bellArea.withHeight(28).reduced(22,0),fxAccent());
            drawPluginTitle(g,"TONE VAULT",bellArea.withY(bellArea.getY()+29).withHeight(35),
                            29.f,Colour(0xfff3dcb3),fxAccent(),true);
            drawPanel(workspace);
        }
        drawPanel(presetPanel());
        g.setColour(Colour(0xfff5d991));
        g.setFont(FontOptions(16).withStyle("Bold"));
        g.drawFittedText(tonePage==StompToneView::pedals ? "FACTORY PRESETS"
            : String(StompToneView::pageName(tonePage)).toUpperCase(),presetPanel().reduced(10,7).withHeight(28),Justification::centredLeft,1);
        if (!isPedalPage()) return;
        constexpr const char* types[]{"OVERDRIVE","TONE FILTER","BIT CRUSHER","TREMOLO","CHORUS","TAPE MODULATION",
            "STEREO DELAY","REVERB","REVERSE","BUFFER REPEAT","GRANULAR","HALF SPEED"};
        const auto order=board.order();
        if (!compact) {
            const auto first=rail(size_t(page)*3).toFloat(),last=rail(size_t(page)*3+2).toFloat();
            const auto y=first.getCentreY();
            g.setColour(Colour(0xffb7c0d2));
            for (size_t i=0;i<2;++i) {
                const auto left=rail(size_t(page)*3+i).getRight()+4.f;
                const auto right=rail(size_t(page)*3+i+1).getX()-4.f;
                g.drawArrow({left,y,right,y},1.25f,5.f,6.f);
            }
            g.drawArrow({first.getX()-18.f,y,first.getX()-4.f,y},1.25f,5.f,6.f);
            g.drawArrow({last.getRight()+3.f,y,last.getRight()+16.f,y},1.25f,5.f,6.f);
        }
        g.setFont(FontOptions(11));
        for (size_t slot=0;slot<order.size();++slot) {
            if (!compact && !isDisplayed(int(slot))) continue;
            const auto strip=rail(slot);
            g.setColour(int(slot/3)==page ? look.surface(Colour(0xff151516),.44f) : look.surface(Colour(0xff151516),.15f));
            g.fillRoundedRectangle(strip.toFloat(),4);
            if (!compact && int(slot/3)==page) {
                g.setColour(Colour(vaultColors[order[slot]]).withAlpha(.9f));
                g.drawRoundedRectangle(strip.toFloat().reduced(.5f),4,1.f);
            }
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
            if (compact) {
                drawEnclosure(g,face,base.darker(1.1f));
                drawJacks(g,face);
            } else drawVaultEnclosure(g,face,i);
            paintEnamel(g,face,i);
            if (!compact) drawVaultIcon(g,face.withSizeKeepingCentre(face.getWidth()*.38f,face.getHeight()*.19f)
                                        .withCentre({face.getCentreX(),face.getY()+face.getHeight()*.52f}),i);
            g.setColour(Colour(0x33040405));
            g.drawRoundedRectangle(insetFace(face),radius-2,1.2f);
            const auto screwInset=std::max(13.f,radius*0.60f);
            for (float x : {face.getX()+screwInset,face.getRight()-screwInset})
                for (float y : {face.getY()+screwInset,face.getBottom()-screwInset}) drawScrew(g,x,y);
            auto name=bounds.withTrimmedTop(int(face.getHeight()*(compact ? .08f : .62f))).reduced(12,0)
                            .removeFromTop(int(face.getHeight()*.12f));
            auto type=name.withY(name.getBottom()).withHeight(std::max(12,int(face.getHeight()*.040f)));

            g.setFont(FontOptions(std::clamp(face.getWidth()*0.076f,11.f,26.f)).withStyle(compact ? "Bold Italic" : "Bold"));
            g.setColour(Colour(0x91000000));
            g.drawFittedText(String(pedalNames[i]).toUpperCase(),name.translated(1,2),Justification::centred,1);
            g.setColour(Colour(0xffffeaca));
            g.drawFittedText(String(pedalNames[i]).toUpperCase(),name,Justification::centred,1);
            g.setFont(FontOptions(std::clamp(face.getWidth()*0.036f,8.f,13.f)).withStyle("Bold"));
            if (compact) g.drawFittedText(types[i],type,Justification::centred,1);
            const auto& card=cards[i];
            g.setColour(Colour(0xffffeaca));
            g.setFont(FontOptions(12).withStyle("Bold"));
            auto controlLabel=[&](const Slider& slider,const String& label) {
                const auto text=slider.getBounds().withY(slider.getY()-12).withHeight(12);
                g.setColour(Colour(0xfff1e8d7));
                g.drawFittedText(label.toUpperCase(),text.reduced(4,0),Justification::centred,1);
            };
            controlLabel(card.level,compact ? "Effect Strength" : "Level");
            controlLabel(card.mix,compact ? "Wet / Dry" : "Mix");
            controlLabel(card.drive,pedalControlNames[i]);
        }
        if (compact) return;
        const auto rack=rackBounds();
        g.setColour(look.surface(Colour(0xff111112),.15f));
        g.fillRoundedRectangle(rack.toFloat(),8);
        StudioLook::strokeGold(g,rack.toFloat().reduced(0.5f),8,1);
        g.setColour(Colour(0xfff5d991));
        g.setFont(FontOptions(14).withStyle("Bold"));
        g.drawFittedText("DRAG & DROP PEDALS",rack.reduced(8,2).withTrimmedRight(42).removeFromTop(24),Justification::centred,1);
        for (size_t thumbnail=0;thumbnail<6;++thumbnail) {
            const auto slot=rackSlot(thumbnail+size_t(trayOffset));
            drawThumbnail(g,rackCell(thumbnail),order[slot]);
        }
        if (dragging && targetSlot>=0) {
            const auto target=isDisplayed(targetSlot) ? box(size_t(targetSlot%3)) : rail(size_t(targetSlot));
            const auto violet=fxAccent();
            g.setColour(violet.withAlpha(.28f));
            g.drawRoundedRectangle(target.toFloat().expanded(4),7,6);
            juce::Path edge, dashes;
            edge.addRoundedRectangle(target.toFloat().expanded(3),7);
            const float lengths[]{8,5};
            juce::PathStrokeType(2).createDashedStroke(dashes,edge,lengths,2);
            g.setColour(violet.brighter(.45f));
            g.fillPath(dashes);
        }
        if (dragging && dragSlot>=0) {
            const auto image=Rectangle<int>(96,96).withCentre(dragPoint+Point<int>(20,18));
            Graphics::ScopedSaveState state(g);
            g.beginTransparencyLayer(0.82f);
            drawThumbnail(g,image,order[size_t(dragSlot)]);
            g.endTransparencyLayer();
        }
    }

    void mouseDown(const juce::MouseEvent& event) override {
        if (!isPedalPage()) return;
        dragSlot=slotAt(event.getPosition());
        targetSlot=dragSlot;
        dragFromRack=rackBounds().contains(event.getPosition());
        dragging=false;
        if (!dragFromRack && dragSlot>=0 && rail(size_t(dragSlot)).contains(event.getPosition())) showPage(dragSlot/3);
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
        const auto chainArea=getLocalBounds().reduced(12).withTrimmedTop(42);
        chainViewport.setBounds(chainArea.withSizeKeepingCentre(std::min(800,chainArea.getWidth()),
                                                                 std::min(675,chainArea.getHeight())));
        closeChain.setBounds(chainViewport.getRight()-88,chainViewport.getY()-30,88,26);
        look.setFullWindowFinish(!compact);
        back.setBounds(21,22,120,29);
        colorPicker.setBounds(compact ? getWidth()-105 : 14,14,67,24);
        colorPicker.toFront(false);
        auto browser=presetPanel().reduced(9,8);
        browser.removeFromTop(30);
        presetSearch.setVisible(!compact);
        if (!compact) presetSearch.setBounds(browser.removeFromTop(29).reduced(0,2));
        if (compact) {
            auto tabs=browser.removeFromTop(27);
            factoryTab.setBounds(tabs.removeFromLeft(tabs.getWidth()/2).reduced(2));
            vocalTab.setBounds(tabs.reduced(2));
            for (size_t i=0;i<toneTabs.size();i+=2) {
                auto row=browser.removeFromTop(24);
                toneTabs[i].setBounds(row.removeFromLeft(i+1<toneTabs.size() ? row.getWidth()/2 : row.getWidth()).reduced(2));
                if (i+1<toneTabs.size()) toneTabs[i+1].setBounds(row.reduced(2));
            }
        } else {
            auto tabs=vaultNav().reduced(5,4);
            auto takeTab=[&](juce::TextButton& tab,int remaining) {
                tab.setBounds(tabs.removeFromLeft(tabs.getWidth()/remaining).reduced(2));
            };
            takeTab(factoryTab,7);
            takeTab(vocalTab,6);
            for (size_t i=0;i<toneTabs.size();++i) takeTab(toneTabs[i],int(toneTabs.size()-i));
        }
        auto actions=browser.removeFromBottom(92);
        generatedChain.setBounds(actions.removeFromTop(26).reduced(0,1));
        actions.removeFromTop(3);
        randomPreset.setBounds(actions.removeFromTop(27));
        actions.removeFromTop(5);
        savePreset.setBounds(actions.removeFromLeft((actions.getWidth()-6)/2));
        openPreset.setBounds(actions.withTrimmedLeft(6));
        if (vocalMode && compact) {
            auto strip=browser.removeFromBottom(std::clamp(browser.getHeight()/2,0,142));
            for (size_t i=0;i<vocalDials.size();i+=2) {
                auto row=strip.removeFromTop(strip.getHeight()/int((vocalDials.size()-i)/2));
                for (size_t j=i;j<i+2;++j) {
                    auto cell=row.removeFromLeft(row.getWidth()/int(i+2-j));
                    vocalLabels[j].setBounds(cell.removeFromTop(17));
                    vocalDials[j].setBounds(cell.reduced(3,0));
                }
            }
        }
        presets.setBounds(browser.withTrimmedBottom(7));
        auto footer=compact ? workspaceBounds().withY(getHeight()-48).withHeight(36).reduced(9,2)
                           : vaultFooter().reduced(9,5);
        const int buttonWidth=std::min(88,footer.getWidth()/8);
        if (!compact && isPedalPage()) {
            auto banks=browser.removeFromBottom(34).reduced(0,3);
            previous.setBounds(banks.removeFromLeft(banks.getWidth()/2).reduced(1,0));
            next.setBounds(banks.reduced(1,0));
            presets.setBounds(browser.withTrimmedBottom(7));
        }
        drawerPage.setVisible(isPedalPage() && !compact);
        if (drawerPage.isVisible()) drawerPage.setBounds(rackBounds().withTrimmedLeft(rackBounds().getWidth()-48).withHeight(25).reduced(3));
        previous.setVisible(isPedalPage());
        next.setVisible(isPedalPage());
        if (compact) {
            previous.setBounds(footer.removeFromLeft(buttonWidth).withSizeKeepingCentre(buttonWidth,28));
            next.setBounds(footer.removeFromRight(buttonWidth).withSizeKeepingCentre(buttonWidth,28));
        }
        if (compact && loopTools.getParentComponent()==this) loopTools.setBounds(footer.withSizeKeepingCentre(120,28));
        roll.setVisible(hasGenerate());
        auto bell=bellPanel().reduced(5,6);
        if (compact) {
            bell.removeFromTop(58);
            if (hasGenerate()) roll.setBounds(bell.removeFromTop(bell.getWidth()+8));
            compare.setBounds(bell.removeFromTop(36).reduced(7,3));
        } else {
            outputMeter=footer.removeFromLeft(footer.getWidth()*49/100).reduced(9,4);
            auto output=footer.removeFromLeft(std::min(370,footer.getWidth()*3/5)).withTrimmedLeft(9);
            outputLabel=output.removeFromLeft(std::min(96,output.getWidth()/3));
            outputVolume.setBounds(output.withSizeKeepingCentre(std::min(200,output.getWidth()),output.getHeight()));
            auto compareArea=footer.removeFromLeft(std::min(130,footer.getWidth()/2));
            compare.setBounds(compareArea.withSizeKeepingCentre(compareArea.getWidth()-4,27));
            if (loopTools.getParentComponent()==this) {
                auto loopArea=footer.removeFromLeft(std::min(118,footer.getWidth()));
                loopTools.setBounds(loopArea.withSizeKeepingCentre(std::max(1,loopArea.getWidth()-4),27));
            }
            const int size=std::min(bell.getWidth(),bell.getHeight());
            roll.setBounds(bell.withSizeKeepingCentre(size,size));
        }
        const auto order=board.order();
        displayedOrder=order;
        for (auto& card:cards) {
            card.level.setVisible(false);
            card.drive.setVisible(false);
            card.mix.setVisible(false);
            card.engage.setVisible(false);
        }
        for (size_t slot=0;isPedalPage() && slot<3;++slot) {
            auto& card=cards[order[size_t(page)*3+slot]];
            auto area=box(slot).reduced(12,10);
            const int height=area.getHeight();
            card.engage.vaultFinish=!compact;
            card.engage.lampColour=juce::Colour(vaultColors[order[size_t(page)*3+slot]]);
            card.engage.setBounds(area.removeFromBottom(std::clamp(int(height*.25f),35,85)));
            area.removeFromTop(int(height*(compact ? .26f : .015f)));
            auto controls=area.removeFromTop(int(height*(compact ? .37f : .40f)));
            controls.removeFromTop(14);
            for (auto* slider:{&card.drive,&card.level,&card.mix})
                slider->setBounds(controls.removeFromLeft(area.getWidth()/3).reduced(1,0));
            card.level.setVisible(true);
            card.drive.setVisible(true);
            card.mix.setVisible(true);
            card.engage.setVisible(true);
        }
        if (toneView.isVisible()) {
            auto panel=workspaceBounds().reduced(8);
            panel.setBottom(getHeight()-(compact ? 52 : footerHeight+4));
            if (!compact && hasGenerate()) panel.setRight(bellPanel().getX()-12);
            if (vocalMode && !compact) {
                auto strip=vocalStrip().reduced(6,3);
                panel.setRight(strip.getX()-12);
                for (size_t i=0;i<vocalDials.size();++i) {
                    auto cell=strip.removeFromTop(strip.getHeight()/int(vocalDials.size()-i));
                    vocalLabels[i].setBounds(cell.removeFromTop(17));
                    vocalDials[i].setBounds(cell.reduced(2,0));
                }
            }
            toneView.setBounds(panel);
            toneView.toFront(false);
        }
    }
private:
    PluginColors colorPicker;
    void timerCallback() override {
        if (toneView.isVisible()) toneView.refresh();
        if (!compact) {
            const auto peaks=board.takeOutputPeaks();
            bool changed=false;
            for (size_t i=0;i<peaks.size();++i) {
                const float next=std::max(peaks[i],shownPeaks[i]*.78f);
                changed=changed || std::abs(shownPeaks[i]-next)>.0001f;
                shownPeaks[i]=next;
            }
            if (changed) repaint(outputMeter);
        }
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
    bool compact=false;
    static constexpr int footerHeight=80;
    int routeY() const { return workspaceBounds().getY()+52; }
    bool isPedalPage() const { return tonePage==StompToneView::pedals; }
    bool hasGenerate() const {
        return tonePage==StompToneView::pedals || tonePage==StompToneView::vocals || tonePage==StompToneView::vintage;
    }
    juce::Rectangle<int> vaultNav() const {
        const int width=hasGenerate() ? bellPanel().getX()-14 : getWidth()-18;
        return {9,tabY(),width,std::clamp(getHeight()/12,42,74)};
    }
    int tabY() const { return std::clamp(getHeight()/12,50,76); }
    juce::Rectangle<int> vaultFooter() const {
        return {9,getHeight()-footerHeight+4,getWidth()-18,footerHeight-12};
    }
    juce::Rectangle<int> vocalStrip() const {
        return workspaceBounds().withBottom(getHeight()-footerHeight-5)
            .withTrimmedTop(8).withRight(bellPanel().getX()-8)
            .removeFromRight(std::clamp(getWidth()/10,87,155));
    }
    void drawOutputMeters(juce::Graphics& g) const {
        using namespace juce;
        if (outputMeter.getWidth()<125) return;
        auto panel=outputMeter.withSizeKeepingCentre(outputMeter.getWidth()-9,std::min(48,outputMeter.getHeight()));
        const auto title=panel.removeFromLeft(std::min(120,panel.getWidth()/4)).reduced(4);
        g.setColour(Colour(0xfff1f3f8));
        g.setFont(FontOptions(12.f).withStyle("Bold"));
        g.drawFittedText("SAMPLE PEAK",title,Justification::centred,1);
        g.setColour(Colour(0xff090e17));
        g.fillRoundedRectangle(panel.toFloat(),6.f);
        g.setColour(Colour(0xff536175));
        g.drawRoundedRectangle(panel.toFloat().reduced(.5f),6.f,1.f);
        panel=panel.reduced(5,3);
        for (size_t channel=0;channel<shownPeaks.size();++channel) {
            auto row=panel.removeFromTop(panel.getHeight()/int(shownPeaks.size()-channel)).reduced(3,2);
            const float db=Decibels::gainToDecibels(shownPeaks[channel],-60.f);
            g.setColour(Colour(0xffeaebf5));
            g.setFont(FontOptions(11.f).withStyle("Bold"));
            g.drawText(channel==0 ? "L" : "R",row.removeFromLeft(15),Justification::centred);
            g.drawText(db<=-60.f ? "-inf" : String(db,1)+" dB",row.removeFromRight(57),Justification::centredRight);
            const int segments=std::clamp(row.getWidth()/6,8,72);
            const int count=roundToInt(segments*std::clamp((db+60.f)/60.f,0.f,1.f));
            for (int i=0;i<segments;++i) {
                auto segment=row.removeFromLeft(row.getWidth()/(segments-i)).reduced(1,2);
                const float tint=std::clamp((float(i)/segments-.38f)*1.7f,0.f,1.f);
                g.setColour(i<count ? Colour(0xff00dbe9).interpolatedWith(Colour(0xffbe63ff),tint) : Colour(0xff253044));
                g.fillRect(segment);
                if (i<count) {
                    g.setColour(Colour(0x77d9faff));
                    g.drawHorizontalLine(segment.getY(),float(segment.getX()),float(segment.getRight()));
                }
            }
        }
    }
    void drawOutputCaption(juce::Graphics& g) const {
        const auto label=outputLabel;
        const auto y=label.getY()+5;
        const auto bottom=label.getBottom()-5;
        g.setColour(juce::Colour(0xffa0a9b8));
        g.drawVerticalLine(label.getX()-4,float(y),float(bottom));
        g.setColour(juce::Colour(0xfff0e4d4));
        g.setFont(juce::FontOptions(11.f).withStyle("Bold"));
        g.drawText("OUTPUT",label,juce::Justification::centred);
    }
    juce::Rectangle<int> bellPanel() const {
        if (compact) return {12,12,std::clamp(getWidth()*15/100,126,241),getHeight()-24};
        const int width=std::clamp(getWidth()*21/100,124,390);
        const int height=std::min(width,std::max(113,getHeight()*36/100));
        return {getWidth()-width-8,5,width,height};
    }
    juce::Rectangle<int> presetPanel() const {
        if (!compact) {
            const int top=vaultNav().getBottom()+5;
            return {8,top,std::clamp(getWidth()*17/100,124,365),getHeight()-top-footerHeight-5};
        }
        const int width=std::clamp(getWidth()/6,124,240);
        return {bellPanel().getRight()+8,12,width,getHeight()-24};
    }
    juce::Rectangle<int> workspaceBounds() const {
        const int x=presetPanel().getRight()+9;
        const int y=compact ? 12 : vaultNav().getBottom()+5;
        return {x,y,getWidth()-x-12,getHeight()-y-12};
    }
    juce::Rectangle<int> rail(size_t i) const {
        auto workspace=workspaceBounds().reduced(18,0);
        if (!compact) {
            workspace.setRight(rackBounds().getX()-42);
            workspace=workspace.withTrimmedLeft(std::clamp(workspace.getWidth()/5,66,200)+26);
        }
        const int width=workspace.getWidth()/(compact ? 12 : 3);
        const int position=int(compact ? i : i%3);
        const int inset=compact ? 1 : 14;
        return {workspace.getX()+position*width+inset,compact ? 21 : routeY(),width-inset*2,26};
    }
    juce::Rectangle<int> box(size_t i) const {
        auto chain=workspaceBounds().reduced(11,0);
        chain.setTop(compact ? 53 : routeY()+45);
        chain.setBottom(getHeight()-(compact ? 65 : footerHeight+12));
        if (!compact) { chain.setRight(rackBounds().getX()-9); chain.translate(0,-std::clamp(getHeight()/55,4,18)); }
        const int cell=chain.getWidth()/3;
        const int edge=std::max(1,std::min(cell-11,chain.getHeight()-12));
        return juce::Rectangle<int>(edge,edge).withCentre({chain.getX()+int(i)*cell+cell/2,chain.getCentreY()});
    }
    bool isDisplayed(int slot) const { return slot/3==page; }
    juce::Rectangle<int> rackBounds() const {
        if (compact) return {};
        const auto bell=bellPanel();
        const int top=bell.getBottom()+3;
        return {bell.getX(),top,bell.getWidth(),getHeight()-top-footerHeight+2};
    }
    size_t rackSlot(size_t thumbnail) const {
        return thumbnail<size_t(page)*3 ? thumbnail : thumbnail+3;
    }
    juce::Rectangle<int> rackCell(size_t thumbnail) const {
        const auto area=rackBounds().withTrimmedTop(29).reduced(6);
        const int w=area.getWidth()/2,h=area.getHeight()/3;
        return {area.getX()+int(thumbnail%2)*w,area.getY()+int(thumbnail/2)*h,w,h};
    }
    int slotAt(juce::Point<int> point) const {
        for (size_t i=0;i<6;++i)
            if (rackCell(i).contains(point)) return int(rackSlot(i+size_t(trayOffset)));
        for (size_t i=0;i<cards.size();++i)
            if ((compact || isDisplayed(int(i))) && rail(i).contains(point)) return int(i);
        for (size_t i=0;i<3;++i)
            if (box(i).contains(point)) return page*3+int(i);
        return -1;
    }
    static void drawVaultEnclosure(juce::Graphics& g,juce::Rectangle<float> face,size_t pedal) {
        using namespace juce;
        const float radius=enclosureRadius(face)*.76f;
        const auto edge=Colour(vaultColors[pedal]);
        const auto rim=face.reduced(1.5f);
        g.setGradientFill(ColourGradient(Colour(0xff9096a0),rim.getTopLeft(),
                                         Colour(0xff161b21),rim.getBottomRight(),false));
        g.fillRoundedRectangle(face,radius);
        g.setColour(edge.darker(.66f));
        g.fillRoundedRectangle(rim.reduced(1.f),radius);
        g.setColour(Colour(0xff070a0d));
        g.fillRoundedRectangle(rim.reduced(4.f),radius-1.f);
        g.setColour(edge.brighter(.28f));
        g.drawRoundedRectangle(rim.reduced(2.f),radius,1.3f);
    }
    static void paintBrushedBay(juce::Graphics& g,juce::Rectangle<int> bounds,bool blue=true) {
        using namespace juce;
        const auto area=bounds.toFloat();
        Graphics::ScopedSaveState restore(g);
        g.reduceClipRegion(bounds);
        g.setGradientFill(ColourGradient(Colour(blue ? 0xff203e60 : 0xff424955),area.getTopLeft(),
                                         Colour(blue ? 0xff080d17 : 0xff111820),area.getBottomRight(),false));
        g.fillRect(area);
        for (int y=bounds.getY();y<bounds.getBottom();++y) {
            g.setColour(Colour((y%5==0) ? 0x0984baed : (y%3==0) ? 0x10020509 : 0x05000000));
            g.drawHorizontalLine(y,area.getX(),area.getRight());
        }
        g.setColour(Colour(0xff495265));
        g.drawRoundedRectangle(area.reduced(.5f),10.f,1.f);
    }
    static void drawVaultIcon(juce::Graphics& g,juce::Rectangle<float> icon,size_t pedal) {
        using namespace juce;
        g.setColour(Colour(vaultColors[pedal]).brighter(.18f));
        const float w=icon.getWidth(),h=icon.getHeight(),x=icon.getX(),y=icon.getY();
        const float stroke=std::clamp(h*.07f,1.f,3.f);
        if (pedal==6 || pedal==5) {
            for (float side : {.24f,.76f}) {
                const auto ring=Rectangle<float>(h*.78f,h*.78f).withCentre({x+w*side,y+h*.48f});
                g.drawEllipse(ring,stroke*1.35f);
                for (int spoke=0;spoke<3;++spoke) {
                    const float a=spoke*2.0944f;
                    const auto c=ring.getCentre();
                    g.drawLine({c,c+Point<float>(std::cos(a),std::sin(a))*h*.34f},stroke);
                }
            }
        } else if (pedal==0 || pedal==5 || pedal==2) {
            Path shape;
            shape.startNewSubPath(x,y+h*.7f);
            if (pedal==5) {
                for (int i=1;i<=5;++i) shape.lineTo(x+w*i/5.f,y+h*(i%2 ? .24f : .70f));
            } else {
                for (int i=1;i<6;++i) {
                    const float at=x+w*i/6.f;
                    shape.lineTo(at,y+h*(i%2 ? .7f : .32f));
                    shape.lineTo(at,y+h*(i%2 ? .32f : .7f));
                }
                shape.lineTo(x+w,y+h*.32f);
            }
            g.strokePath(shape,PathStrokeType(stroke));
        } else if (pedal==1) {
            for (int i=0;i<7;++i) {
                const float height=h*(.25f+.18f*(3-std::abs(i-3)));
                g.drawRoundedRectangle({x+w*(i+.18f)/7.f,y+h*.90f-height,w*.075f,height},1.f,stroke*.65f);
            }
        } else if (pedal==7) {
            for (float layer : {.33f,.63f}) {
                Path plate;
                plate.startNewSubPath(x,y+h*layer);
                plate.lineTo(x+w*.5f,y+h*(layer-.23f));
                plate.lineTo(x+w,y+h*layer);
                plate.lineTo(x+w*.5f,y+h*(layer+.23f));
                plate.closeSubPath();
                g.strokePath(plate,PathStrokeType(stroke));
            }
        } else {
            for (int i=0;i<3;++i) {
                const float mid=y+h*(.22f+.28f*i);
                Path wave;
                wave.startNewSubPath(x,mid);
                wave.cubicTo(x+w*.22f,mid-h*.40f,x+w*.28f,mid+h*.40f,x+w*.5f,mid);
                wave.cubicTo(x+w*.72f,mid-h*.40f,x+w*.78f,mid+h*.40f,x+w,mid);
                g.strokePath(wave,PathStrokeType(stroke));
            }
        }
    }
    inline static constexpr std::array<uint32_t,12> vaultColors{
        0xffe26472,0xff62daa5,0xffc77afd,0xff81bbee,0xff26d8f6,0xffd277c3,
        0xfff4af38,0xffd255f9,0xff9fb943,0xff58ccaf,0xff9276f5,0xffc6adc8};
    inline static constexpr std::array<uint32_t,12> colors{
        0xffdb3c35,0xff00aa88,0xff9532ef,0xffe39819,0xff1476ef,0xffeb287d,
        0xff158f86,0xffc88a25,0xff99b021,0xff5baa25,0xff5545cc,0xffb58029};
    void drawThumbnail(juce::Graphics& g,juce::Rectangle<int> cell,size_t pedal) const {
        using namespace juce;
        auto available=cell.reduced(6,3);
        auto label=compact ? available.removeFromBottom(16) : juce::Rectangle<int>();
        const float h=float(std::max(1,std::min({available.getHeight()-5,available.getWidth()-8,155})));
        const float w=h;
        const auto face=available.toFloat().withSizeKeepingCentre(w,h);
        if (!compact) label=face.withY(face.getY()+h*.48f).withHeight(h*.16f).reduced(5.f,0.f).toNearestInt();
        const auto base=Colour(colors[pedal]);
        if (compact) {
            drawEnclosure(g,face,base.darker(1.1f));
            drawJacks(g,face);
        } else drawVaultEnclosure(g,face,pedal);
        paintEnamel(g,face,pedal);
        if (compact) drawFaceArt(g,face,pedal);
        else drawVaultIcon(g,face.withSizeKeepingCentre(w*.44f,h*.24f)
                           .withCentre({face.getCentreX(),face.getY()+h*.35f}),pedal);

        drawBadge(g,face.withHeight(h*.12f).translated(0,h*.57f).reduced(w*.27f,0),pedal);
        const float knob=w*0.29f;
        const auto cap=Rectangle<float>(knob,knob).withCentre({face.getCentreX(),face.getY()+h*.27f});
        const auto& dial=cards[pedal].drive;
        const auto travel=dial.getRotaryParameters();
        const auto angle=travel.startAngleRadians
            + board.amount[pedal]->convertTo0to1(board.amount[pedal]->get())*(travel.endAngleRadians-travel.startAngleRadians);
        if (compact) rotaryCap(g,cap,dial.findColour(Slider::rotarySliderFillColourId),angle);
        steel(g,Rectangle<float>(knob*0.74f,knob*0.74f).withCentre({face.getCentreX(),face.getY()+h*0.79f}));
        g.setColour(Colour(board.engage[pedal]->get() ? 0xffffb267 : 0xff4f3130));
        g.fillEllipse(face.getCentreX()+w*0.16f,face.getY()+h*0.78f,3,3);
        g.setColour(Colour(0xffffeaca));
        g.setFont(FontOptions(11));
        g.drawFittedText(pedalNames[pedal],label,Justification::centred,1);
    }
    static bool silverFinish(size_t pedal) { return pedal%2==1; }

    static const juce::Image& liquidChrome(size_t pedal) {
        using namespace juce;
        static const auto finishes=[] {
            constexpr std::array<uint32_t,12> secondary{
                0xffff9151,0xff80efc1,0xff647bff,0xffffdd77,0xff46dafa,0xffff9ab0,
                0xffffa55f,0xff7fbffa,0xffcaef54,0xff40df9d,0xffbc79ff,0xffffca69};
            const auto chrome=ImageCache::getFromMemory(HitmakerArtwork::fxliquidchrome_jpg,
                                                       HitmakerArtwork::fxliquidchrome_jpgSize);
            std::array<Image,12> images;
            if (!chrome.isValid()) return images;
            const auto width=chrome.getWidth(), height=chrome.getHeight();
            const Image::BitmapData source(chrome,Image::BitmapData::readOnly);
            for (size_t i=0;i<images.size();++i) {
                const Colour base(colors[i]), accent(secondary[i]);
                const bool silver=silverFinish(i);
                images[i]=Image(Image::RGB,width,height,false);
                Image::BitmapData target(images[i],Image::BitmapData::writeOnly);
                for (int y=0;y<height;++y) {
                    const float vertical=float(y)/height;
                    const auto body=base.interpolatedWith(accent,std::clamp((vertical-.18f)*.85f,0.f,.65f));
                    const float fade=std::clamp((vertical-.50f)*1.25f,0.f,.60f);
                    const auto ink=Colour(0xff06070d).interpolatedWith(body,.15f);
                    for (int x=0;x<width;++x) {
                        const int sx=i%2 ? width-1-x : x;
                        const int sy=i%4>=2 ? height-1-y : y;
                        const float light=source.getPixelColour(sx,sy).getFloatRed();
                        const float reflection=std::clamp((light-.48f)/.52f,0.f,1.f);
                        const float highlight=reflection*reflection;
                        auto colour=ink.interpolatedWith(body,std::min(1.f,light/.53f))
                                       .interpolatedWith(Colours::white,highlight*.96f);
                        const auto lower=silver ? Colour::fromFloatRGBA(light,light,light,1.f)
                                                        : Colour(0xff08080b);
                        colour=colour.interpolatedWith(lower,fade*(1.f-.72f*highlight));
                        target.setPixelColour(x,y,colour.interpolatedWith(Colours::black,.17f));
                    }
                }
            }
            return images;
        }();
        return finishes[pedal];
    }

    static juce::Rectangle<float> insetFace(juce::Rectangle<float> face) {
        return face.reduced(face.getWidth()*.027f,face.getHeight()*.027f);
    }
    void paintEnamel(juce::Graphics& g,juce::Rectangle<float> face,size_t pedal) const {
        using namespace juce;
        face=insetFace(face);
        Graphics::ScopedSaveState state(g);
        const auto radius=enclosureRadius(face);
        Path outline;
        outline.addRoundedRectangle(face,radius);
        g.reduceClipRegion(outline);
        if (!compact) {
            const auto edge=Colour(vaultColors[pedal]);
            g.setGradientFill(ColourGradient(Colour(0xff242831),face.getTopLeft(),
                                             Colour(0xff080b10),face.getBottomRight(),false));
            g.fillRect(face);
            juce::Random grain(int64_t(731+pedal));
            for (int i=0;i<int(face.getWidth()*face.getHeight()*.018f);++i) {
                g.setColour(Colour(i%3==0 ? 0x184f5f77 : 0x22000000));
                g.fillRect(face.getX()+grain.nextFloat()*face.getWidth(),
                           face.getY()+grain.nextFloat()*face.getHeight(),1.f,1.f);
            }
            const auto branch=[&](bool right) {
                const float sign=right ? -1.f : 1.f;
                const float x=right ? face.getRight() : face.getX();
                Path channel;
                channel.startNewSubPath(x,face.getY()+face.getHeight()*.54f);
                channel.lineTo(x+sign*face.getWidth()*.27f,face.getY()+face.getHeight()*.81f);
                channel.lineTo(x+sign*face.getWidth()*.27f,face.getBottom());
                g.setColour(Colour(0xaa020305));
                g.strokePath(channel,PathStrokeType(std::max(2.f,face.getWidth()*.034f)));
                g.setColour(Colour(0x725f6675));
                g.strokePath(channel,PathStrokeType(1.f));
            };
            branch(false);
            branch(true);
            g.setColour(edge.withAlpha(.38f));
            g.drawRoundedRectangle(face.reduced(3),radius,6.f);
            g.setColour(edge.brighter(.28f));
            g.drawRoundedRectangle(face.reduced(3),radius,2.f);
            g.setColour(edge.withAlpha(.45f));
            g.drawRoundedRectangle(face.reduced(7),radius,1.f);
            return;
        }
        g.setColour(Colour(colors[pedal]).darker(.65f));
        g.fillRect(face);
        const auto& finish=liquidChrome(pedal);
        if (finish.isValid()) {
            g.setImageResamplingQuality(Graphics::highResamplingQuality);
            g.setOpacity(.29f);
            g.drawImage(finish,face,RectanglePlacement::stretchToFit);
            g.setOpacity(1.f);
        }
        const auto enamel=Colour(colors[pedal]).interpolatedWith(Colour(0xff15171c),.58f);
        ColourGradient coat(enamel.withAlpha(.98f),face.getCentreX(),face.getY(),
                            Colour(0x29000000),face.getCentreX(),face.getBottom(),false);
        coat.addColour(.20,enamel.darker(.22f).withAlpha(.96f));
        coat.addColour(.44,enamel.darker(.76f).withAlpha(.92f));
        coat.addColour(.60,Colour(0x3e050507));
        coat.addColour(.80,Colour(0x17050508));
        g.setGradientFill(coat);
        g.fillRect(face);
        const auto shoulder=face.reduced(std::clamp(face.getWidth()*.022f,1.2f,5.f));
        ColourGradient edge(Colour(0xfafffff9),shoulder.getTopLeft(),
                            Colour(0x26777783),shoulder.getBottomRight(),false);
        edge.addColour(.28,Colour(0xb8fff4e2));
        edge.addColour(.72,Colour(0x29ffedeb));
        edge.addColour(.91,Colour(silverFinish(pedal) ? 0x94ffffff : 0x736a594d));
        g.setGradientFill(edge);
        g.drawRoundedRectangle(shoulder,std::max(1.f,radius-3),std::clamp(face.getWidth()*.009f,.6f,2.1f));
    }

    static float enclosureRadius(juce::Rectangle<float> face) {
        return std::clamp(face.getWidth()*0.13f,5.f,41.f);
    }

    static void drawEnclosure(juce::Graphics& g,juce::Rectangle<float> face,juce::Colour base) {
        using namespace juce;
        static const auto shell=ImageCache::getFromMemory(HitmakerArtwork::fxenclosureshell_png,
                                                          HitmakerArtwork::fxenclosureshell_pngSize);
        if (!shell.isValid()) {
            g.setColour(base);
            g.fillRoundedRectangle(face,enclosureRadius(face));
            return;
        }
        // Map the rendered front plane to the interactive pedal face.
        const Rectangle<float> front(.1651425f,.1347087f,.7610399f,.7718447f);
        const float width=face.getWidth()/front.getWidth(), height=face.getHeight()/front.getHeight();
        const Rectangle<float> body(face.getX()-width*front.getX(),face.getY()-height*front.getY(),width,height);
        g.setOpacity(1.f);
        g.drawImage(shell,body,RectanglePlacement::stretchToFit);
    }

    static void drawJacks(juce::Graphics& g,juce::Rectangle<float> face) {
        using namespace juce;
        const float scale=std::clamp(face.getWidth()/240.f,.35f,1.25f);
        const float shoulder=face.getY()+face.getHeight()*.34f;
        for (const float x : {face.getX()-4*scale,face.getRight()}) {
            auto jack=Rectangle<float>(19*scale,26*scale).withCentre({x,shoulder});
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
        static const auto knob=ImageCache::getFromMemory(HitmakerArtwork::fxmetalknob_png,
                                                          HitmakerArtwork::fxmetalknob_pngSize);
        g.setColour(Colour(0x78000000));
        g.fillEllipse(bounds.expanded(2).translated(2,4));
        if (knob.isValid()) {
            g.setOpacity(1.f);
            g.drawImage(knob,bounds,RectanglePlacement::stretchToFit);
        } else steel(g,bounds);
        const auto top=bounds.reduced(bounds.getWidth()*.12f,bounds.getHeight()*.15f)
                             .translated(0,-bounds.getHeight()*.065f);
        g.setColour(finish.withAlpha(.40f));
        g.fillEllipse(top);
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
            if (slider.getName()=="Master Volume") {
                drawMasterDial(g,{float(x),float(y),float(width),float(height)},start,end,position);
                return;
            }
            const float diameter=float(std::min({width-6,height-6,74}));
            if (diameter<=0.f) return;
            const auto bounds=juce::Rectangle<float>(diameter,diameter)
                .withCentre({x+width*0.5f,y+height*0.5f});
            const auto angle=start+(end-start)*position;
            const auto centre=bounds.getCentre();
            const auto radius=diameter*.5f;
            g.setColour(juce::Colour(0xffa1a6ae));
            for (int tick=0;tick<=10;++tick) {
                const auto step=start+(end-start)*float(tick)/10;
                g.drawLine({centre.getPointOnCircumference(radius+1.f,step),
                            centre.getPointOnCircumference(radius+3.5f,step)},1.f);
            }
            rotaryCap(g,bounds,slider.findColour(juce::Slider::rotarySliderFillColourId),angle);
        }

        static void drawMasterDial(juce::Graphics& g,juce::Rectangle<float> area,float start,float end,float position) {
            using namespace juce;
            const float d=std::min(area.getWidth(),area.getHeight())-2.f;
            if (d<12.f) return;
            const auto bounds=area.withSizeKeepingCentre(d,d);
            const auto centre=bounds.getCentre();
            const float r=d*.5f;
            const float angle=start+(end-start)*position;
            g.setColour(Colour(0xdd02040a));
            g.fillEllipse(bounds);
            g.setColour(Colour(0xff9aa6b5));
            g.drawEllipse(bounds.reduced(1.f),1.f);
            Path valueTrack;
            valueTrack.addCentredArc(centre.x,centre.y,r-4,r-4,0,start,end,true);
            g.setColour(Colour(0xff49375c));
            g.strokePath(valueTrack,PathStrokeType(2.f));
            Path valueGlow;
            valueGlow.addCentredArc(centre.x,centre.y,r-4,r-4,0,start,angle,true);
            g.setColour(Colour(0xffbe75fa));
            g.strokePath(valueGlow,PathStrokeType(2.4f,PathStrokeType::curved,PathStrokeType::rounded));
            const auto face=bounds.reduced(d*.155f);
            g.setColour(Colour(0xff070a10));
            g.fillEllipse(face.expanded(1.5f));
            steel(g,face);
            g.setColour(Colour(0xfff2f5ff));
            g.drawLine({centre.getPointOnCircumference(face.getWidth()*.18f,angle),
                        centre.getPointOnCircumference(face.getWidth()*.46f,angle)},std::max(1.5f,d*.043f));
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
        bool vaultFinish=false;
        juce::Colour lampColour{0xffffae65};
        void paintButton(juce::Graphics& g,bool hover,bool down) override {
            using namespace juce;
            auto area=getLocalBounds().toFloat();
            const auto centre=area.getCentre();
            const auto size=std::min(area.getHeight()*(vaultFinish ? .57f : .54f),vaultFinish ? 54.f : 38.f);
            auto metal=Rectangle<float>(size,size).withCentre({centre.x,centre.y-size*0.17f});
            const auto lamp=Rectangle<float>(8,8).withCentre(vaultFinish ?
                Point<float>{metal.getCentreX(),metal.getY()-8} : Point<float>{metal.getRight()+16,metal.getCentreY()});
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
            if (vaultFinish) {
                g.setGradientFill(ColourGradient(Colour(0xfff3d38f),metal.getTopLeft(),
                                                 Colour(0xff4b3218),metal.getBottomRight(),false));
                g.fillEllipse(metal.reduced(2.f).translated(0,down ? 2.f : 0.f));
                g.setColour(Colour(0xffdfb56e));
                g.drawEllipse(metal.reduced(4.f),1.f);
            } else steel(g,metal.reduced(3).translated(0,down ? 2.0f : 0.0f));
            g.setColour(Colour(hover ? 0xfff7d798 : 0xff554548));
            g.drawEllipse(metal.expanded(2),1);
            g.setColour(Colour(0xff392324));
            g.fillEllipse(lamp.expanded(2));
            if (getToggleState()) {
                g.setGradientFill(ColourGradient((vaultFinish ? lampColour.withAlpha(.68f) : Colour(0xb7ff6927)),lamp.getCentre(),Colours::transparentBlack,
                                                lamp.getCentre()+Point<float>(14,0),true));
                g.fillEllipse(lamp.expanded(10));
            }
            g.setColour(getToggleState() ? lampColour : Colour(0xff443745));
            g.fillEllipse(lamp);
            g.setColour(Colour(0xffffedc6));
            g.setFont(FontOptions(10).withStyle("Bold"));
            if (!vaultFinish) g.drawText("ENGAGE",area.toNearestInt().removeFromBottom(14),Justification::centred);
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
    juce::Slider outputVolume;
    std::unique_ptr<juce::SliderParameterAttachment> outputAttachment;
    void choosePresetFile(bool saving) {
        using namespace juce;
        presetChooser.reset();
        presetChooser=std::make_unique<FileChooser>(saving ? "Save FX preset" : "Load FX preset",
            userContentFolder("Presets"), "*.hmfx",true);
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
                        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Tone Vault","That .hmfx preset already exists. Choose it explicitly to replace it.");
                        return;
                    }
                    XmlElement xml("HitmakerFxPreset");
                    safe->board.save(xml,false);
                    if (!xml.writeTo(target))
                        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Tone Vault","Could not save the preset.");
                } else if (auto xml=XmlDocument::parse(file); xml && xml->hasTagName("HitmakerFxPreset")) {
                    safe->board.restore(*xml,false);
                    if (!xml->hasAttribute("fxPresetTrim")) safe->board.matchPresetLevel();
                    safe->presets.deselectAllRows();
                    safe->showPage(0);
                } else {
                    AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Tone Vault","Choose a valid HITMAKER FX preset.");
                }
            });
    }

    void setTonePage(StompToneView::Page selected) {
        if (tonePage==selected) return;
        presets.deselectAllRows();
        tonePage=selected;
        vocalMode=selected==StompToneView::vocals;
        factoryTab.setToggleState(selected==StompToneView::pedals,juce::dontSendNotification);
        vocalTab.setToggleState(vocalMode,juce::dontSendNotification);
        for (size_t i=0;i<toneTabs.size();++i)
            toneTabs[i].setToggleState(int(selected)==int(i)+2,juce::dontSendNotification);
        randomPreset.setButtonText(vocalMode ? "Random Vocal" :
            selected==StompToneView::pedals ? "Random Factory" : "Random Setup");
        presets.setName(juce::String(StompToneView::pageName(selected))+" FX presets");
        for (size_t i=0;i<vocalDials.size();++i) {
            vocalDials[i].setVisible(vocalMode);
            vocalLabels[i].setVisible(vocalMode);
        }
        toneView.setPage(tonePage);
        filterPresets();
        resized();
        repaint();
    }

    int getNumRows() override { return int(presetMatches.size()); }
    void rebuildPresetMatches() {
        const auto filter=presetSearch.getText().trim();
        const int count=isPedalPage() ? int(Pedalboard::presetNames.size()) : vocalMode ? 26 : 20;
        presetMatches.clear();
        for (int i=0;i<count;++i)
            if (filter.isEmpty() || presetName(size_t(i)).containsIgnoreCase(filter)) presetMatches.push_back(i);
    }
    void filterPresets() {
        presets.deselectAllRows();
        rebuildPresetMatches();
        presets.updateContent();
        presets.repaint();
    }

    juce::String presetName(size_t row) const {
        if (vocalMode) {
            constexpr const char* added[]{"Tracking Clean","Warm Tube Lead","Tape Ad-libs","Airy Double",
                "Room Lead","Tight Rap","Wide Chorus","Grit Double","Close Whisper","Bright Stacks","Warm Spoken",
                "Ducked Rap Plate","Velvet R&B Hall","Close Pop Room","Dark Vocal Chamber","Lush Ad-lib Hall","Tempo Plate Throws"};
            if (row<Pedalboard::vocalNames.size()) return Pedalboard::vocalNames[row];
            return added[row-Pedalboard::vocalNames.size()];
        }
        if (tonePage==StompToneView::pedals) return Pedalboard::presetNames[row];
        constexpr const char* names[][4]{
            {"Aged Tape","Dusty Room","Warped Playback","Early Digital"},
            {"Clean Bus","Wide Polish","Warm Master","Firm Mix"},
            {"Clear Low Mids","Soften Highs","Add Air","Band Drive"},
            {"Tube Control","Tape Punch","Iron Cut","Clean Ceiling"},
            {"808 Weight","Drill Edge","Punchy Low End","Warm Bass"}
        };
        constexpr const char* variations[]{"Soft","Natural","Strong","Wide","Deep"};
        return juce::String(names[int(tonePage)-2][row/5])+" · "+variations[row%5];
    }

    void loadToneSetup(int index) {
        using T=StompToneTools;
        const int row=index/5;
        const float strength=.12f+float(index%5)*.137f;
        const float level=std::min(.86f,strength+float(row)*.08f);
        const auto set=[this](T::Control c,float value) { board.setTone(c,value); };
        switch (tonePage) {
            case StompToneView::vintage:
                set(T::era,1.f-float(row)*.23f);set(T::age,level);
                set(T::space,.19f);set(T::drive,level*.65f);set(T::noise,row==1?.38f:.09f);
                set(T::wobble,row==2?.70f:level*.43f);set(T::wear,level*.48f);
                set(T::digital,row==3?.7f:0.f);set(T::tone,row==3?.62f:.47f);set(T::vintageMix,.49f+strength*.58f);break;
            case StompToneView::master:
                set(T::low,.50f+level*.08f);set(T::body,.50f-level*.10f);
                set(T::high,.50f+level*.14f);set(T::compress,level);
                set(T::masterDrive,row==2?.48f:.15f);set(T::width,row==1?.78f:.54f);
                set(T::masterClip,row==3?.36f:.09f);set(T::masterMix,.52f+strength*.67f);break;
            case StompToneView::eq:
                set(T::gain1,row==0?.49f-strength*.23f:.5f);set(T::gain2,row==1?.49f-strength*.23f:.5f);
                set(T::gain3,row==2?.51f+strength*.18f:.5f);
                set(T::frequency1,.31f+strength*.07f);set(T::frequency2,.69f+strength*.07f);
                set(T::frequency3,.83f+strength*.07f);
                set(T::lowDrive,row==3?strength*.51f:0.f);set(T::midDrive,row==3?strength*.71f:0.f);
                set(T::highDrive,row==3?strength*.31f:0.f);set(T::silk,.24f);
                set(T::atmosSpace,.36f+strength*.62f);set(T::atmosMotion,.62f-strength*.36f);
                set(T::atmosColour,.31f+strength*.61f);set(T::atmosMix,row==2 ? strength*.33f : 0.f);break;
            case StompToneView::limit:
                set(T::clipDrive,row==3?0.f:level);set(T::lowProtect,.62f);
                set(T::clipStyle,float(std::min(row,2))*.5f);set(T::clipTone,.53f);
                set(T::ceiling,.70f+strength*.30f);set(T::punch,row==1?.7f:.18f+strength*.19f);set(T::delta,0);set(T::clipMix,1);break;
            case StompToneView::bass:
                set(T::weight,.21f+level*.45f);set(T::bite,row==1?.66f:level*.6f);
                set(T::attack,row==2?.62f:level*.52f);set(T::presence,.17f+level*.27f);
                set(T::bassGlue,.26f);set(T::bassClip,row==1?.21f:.12f);set(T::bassMix,1);break;
            default:break;
        }
        board.matchPresetLevel();
    }

    void paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected) override {
        if (!juce::isPositiveAndBelow(row,getNumRows())) return;
        const auto bounds=juce::Rectangle<float>(0,1,float(width),float(height-2));
        g.setColour(look.surface(juce::Colour(selected ? 0xff27282b : 0xff141416),.26f));
        g.fillRoundedRectangle(bounds,4);
        if (selected) {
            g.setColour(fxAccent().withAlpha(.38f));
            g.fillRoundedRectangle(bounds,4.f);
            g.setColour(fxAccent().withAlpha(.92f));
            g.drawRoundedRectangle(bounds.reduced(.5f),4.f,1.f);
        }
        g.setColour(juce::Colour(selected ? 0xfffaf4ff : 0xffdadce6));
        g.setFont(juce::FontOptions(13).withStyle(selected ? "Bold" : "Regular"));
        g.drawFittedText(presetName(size_t(presetMatches[size_t(row)])),{8,1,width-13,height-2},
                         juce::Justification::centredLeft,1);
    }
    void selectedRowsChanged(int row) override {
        if (!juce::isPositiveAndBelow(row,getNumRows())) return;
        row=presetMatches[size_t(row)];
        if (vocalMode) {
            if (row==int(Pedalboard::vocalNames.size())) board.loadTrackingPreset();
            else {
                board.loadVocalPreset(row%int(Pedalboard::vocalNames.size()));
                if (row>=int(Pedalboard::vocalNames.size())) {
                    using T=StompToneTools;
                    const float colour=float(row-9)/10.f;
                    board.setTone(T::vocalTone,.46f+colour*.14f);
                    board.setTone(T::vocalDrive,.11f+colour*.31f);
                    board.setTone(T::vocalStyle,float(row%4)/3.f);
                    board.setTone(T::vocalAir,.11f+colour*.33f);
                    board.setTone(T::vocalRoom,row%2==0 ? .12f+colour*.31f : .08f);
                    if (row>=20) {
                        const int profile=row-20;
                        board.setTone(T::vocalRoom,.27f+.063f*profile);
                        board.setTone(T::roomType,.5f*((profile+1)%3));
                        board.setTone(T::roomColour,.5f*((profile/2)%3));
                        board.setTone(T::roomPreDelay,.12f+.14f*profile);
                        board.setTone(T::roomDecay,.18f+.12f*profile);
                        board.setTone(T::roomDucking,.40f+.10f*(profile%3));
                        board.setTone(T::roomSync,profile==0 || profile==5 ? 1.f : 0.f);
                    }
                    board.matchPresetLevel();
                }
            }
        } else if (tonePage==StompToneView::pedals) board.loadPreset(row);
        else loadToneSetup(row);
        showPage(0);
    }
    juce::ListBox presets;
    juce::TextEditor presetSearch;
    std::vector<int> presetMatches;
    juce::Rectangle<int> outputMeter,outputLabel;
    std::array<float,2> shownPeaks{};
    juce::TextButton factoryTab{"Pedals"},vocalTab{"Vocals"},drawerPage{"More"};
    bool vocalMode=false;
    StompToneView::Page tonePage=StompToneView::pedals;
    StompToneView toneView;
    std::array<juce::TextButton,5> toneTabs;
    std::array<juce::Slider,4> vocalDials;
    std::array<juce::Label,4> vocalLabels;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>,4> vocalAttachments;
    juce::TextButton loopTools{"Loop Tools"};
    juce::Component::SafePointer<juce::DialogWindow> loopDialog;
    juce::TextButton savePreset{"Save Preset"},openPreset{"Load Preset"},randomPreset{"Random Factory"};
    std::unique_ptr<juce::FileChooser> presetChooser;
    HitmakerGenerateButton roll;
    juce::ToggleButton compare;
    juce::Random random;
    juce::TextButton generatedChain{"FX Chain"},closeChain{"Close FX Chain"};
    juce::Viewport chainViewport;
    int page=0, trayOffset=0, dragSlot=-1, targetSlot=-1;
    bool dragFromRack=false, dragging=false;
    juce::Point<int> dragPoint;
    StudioLook look;
    SliderHardware sliderHardware;
    std::array<Card,12> cards;
};
}
