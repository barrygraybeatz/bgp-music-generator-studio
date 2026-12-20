#pragma once
#include "Pedalboard.h"

namespace bgp {
class StompToneView final : public juce::Component {
    using T=StompToneTools;
    using C=T::Control;

    class Graph final : public juce::Component {
    public:
        explicit Graph(Pedalboard& b):board(b) { setName("Visual multi-band EQ"); }
        bool editable=false;
        void paint(juce::Graphics& g) override {
            using namespace juce;
            const auto box=plot();
            g.setColour(Colour(0xff101117));g.fillRoundedRectangle(getLocalBounds().toFloat(),7.f);
            if (box.getWidth()<5.f || box.getHeight()<5.f) return;
            g.setFont(FontOptions(11.f));
            for (int db : {-18,-12,-6,0,6,12,18}) {
                g.setColour(Colour(db==0 ? 0xff67616f : 0xff30313a));
                g.drawHorizontalLine(roundToInt(y(db)),box.getX(),box.getRight());
                g.setColour(Colour(0xffb5afba));
                g.drawText(String(db),0,roundToInt(y(db))-7,28,14,Justification::centredRight);
            }
            for (const int hz : {30,100,300,1000,3000,10000}) {
                const auto xpos=x(T::hzValue(hz));
                g.setColour(Colour(0xff35343f));
                g.drawVerticalLine(roundToInt(xpos),box.getY(),box.getBottom());
                g.setColour(Colour(0xffb5afba));
                g.drawText(hz<1000 ? String(hz) : String(hz/1000)+"k",roundToInt(xpos)-20,
                           roundToInt(box.getBottom())+1,40,14,Justification::centred);
            }
            Path spectrum;
            spectrum.startNewSubPath(box.getX(),box.getBottom());
            for (size_t i=0;i<T::centres.size();++i) {
                const auto db=board.toneStage().spectrumDb(i);
                const auto value=float(std::clamp((db+72.)/64.,0.,1.));
                spectrum.lineTo(x(T::hzValue(T::centres[i])),box.getBottom()-value*box.getHeight());
            }
            spectrum.lineTo(box.getRight(),box.getBottom());spectrum.closeSubPath();
            g.setColour(Colour(0x556976a8));g.fillPath(spectrum);
            Path curve;
            for (int step=0;step<=200;++step) {
                const auto nx=step/200.;
                const auto audioHz=T::hz(nx);
                double db=0;
                for (int band=0;band<3;++band) {
                    const auto i=T::frequency1+band*3;
                    db+=T::response(48000,audioHz,T::hz(value(i)),T::gainDb(value(i+1)),T::quality(value(i+2)));
                }
                const auto point=Point<float>{x(nx),y(db)};
                if (step==0) curve.startNewSubPath(point); else curve.lineTo(point);
            }
            g.setColour(Colour(0xffe8b774));g.strokePath(curve,PathStrokeType(2.f));
            if (editable) {
                for (int band=0;band<3;++band) {
                    const auto i=T::frequency1+band*3;
                    const auto px=x(value(i)),py=y(T::gainDb(value(i+1)));
                    const auto dot=Rectangle<float>{px-8,py-8,16,16};
                    g.setColour(Colour(0xfff5be80));g.fillEllipse(dot);
                    g.setColour(Colour(0xff101117));
                    g.drawText(String(band+1),dot,Justification::centred);
                }
            }
        }
        void mouseDown(const juce::MouseEvent& mouse) override {
            if (!editable) return;
            float best=30.f;
            for (int i=0;i<3;++i) {
                auto idx=T::frequency1+i*3;
                auto distance=mouse.position.getDistanceFrom({x(value(idx)),y(T::gainDb(value(idx+1)))});
                if (distance<best) { best=distance; drag=i; }
            }
            if (drag>=0) {
                board.toneControls()[T::frequency1+drag*3]->beginChangeGesture();
                board.toneControls()[T::gain1+drag*3]->beginChangeGesture();
            }
        }
        void mouseDrag(const juce::MouseEvent& event) override {
            if (drag<0) return;
            const auto box=plot();
            if (box.getWidth()<1 || box.getHeight()<1) return;
            board.setTone(C(T::frequency1+drag*3),(event.position.x-box.getX())/box.getWidth());
            board.setTone(C(T::gain1+drag*3),1.f-(event.position.y-box.getY())/box.getHeight());
            repaint();
        }
        void mouseUp(const juce::MouseEvent&) override {
            if (drag<0) return;
            board.toneControls()[T::frequency1+drag*3]->endChangeGesture();
            board.toneControls()[T::gain1+drag*3]->endChangeGesture();
            drag=-1;
        }
    private:
        Pedalboard& board;
        int drag=-1;
        juce::Rectangle<float> plot() const {
            return getLocalBounds().toFloat().withTrimmedLeft(33.f).withTrimmedRight(15.f)
                .withTrimmedTop(9.f).withTrimmedBottom(21.f);
        }
        double value(int i) const { return board.toneControls()[size_t(i)]->get(); }
        float x(double f) const { const auto p=plot(); return p.getX()+float(f)*p.getWidth(); }
        float y(double db) const { const auto p=plot(); return p.getCentreY()-float(std::clamp(db,-18.,18.)/36.)*p.getHeight(); }
    };

public:
    enum Page { pedals, vocals, vintage, master, eq, limit, bass };
    explicit StompToneView(Pedalboard& owner):board(owner),graph(owner) {
        using namespace juce;
        for (auto* component : std::initializer_list<Component*>{&graph,&title,&source,&goal,&learn,&saturate,
                                                                &tracking,&match,&readout})
            addChildComponent(component);
        title.setFont(FontOptions(19.f,Font::bold));
        source.addItemList({"Vocal","Kick","Snare","Hi-Hat","808","Melody","Mix Bus"},1);
        source.setSelectedId(7,dontSendNotification);
        goal.addItemList({"Reduce Mud","Tame Harshness","Add Air","Carve a Pocket"},1);
        goal.setSelectedId(1,dontSendNotification);
        learn.onClick=[this] {
            board.toneStage().learn(source.getSelectedId()-1,goal.getSelectedId()-1);
            readout.setText("Listening to the next 1.45 seconds…",dontSendNotification);
            learning=true;
        };
        saturate.onClick=[this] {
            using namespace juce;
            const int use=source.getSelectedId(), want=goal.getSelectedId();
            const float low = (use==2 || use==5) ? .13f : .26f;
            board.setTone(T::lowDrive,want==1 ? low+.23f : low);
            board.setTone(T::midDrive,want==4 ? .13f : .31f);
            board.setTone(T::highDrive,want==3 ? .38f : .12f);
            board.setTone(T::saturationStyle,want==2 ? .33f : want==4 ? .66f : 0.f);
            board.setTone(T::silk,want==2 ? .62f : .23f);
            readout.setText("Applied source and goal saturation settings.",dontSendNotification);
        };
        tracking.onClick=[this] { board.loadTrackingPreset(); };
        match.onClick=[this] { board.matchPresetLevel(); };
        for (size_t i=0;i<controls.size();++i) {
            auto& slider=controls[i];
            const auto name=T::parameters[i].name;
            slider.setName(name);
            slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(Slider::TextBoxBelow,false,62,17);
            labels[i].setText(name,dontSendNotification);
            labels[i].setJustificationType(Justification::centred);
            addChildComponent(slider);
            addChildComponent(labels[i]);
            attachments[i]=std::make_unique<SliderParameterAttachment>(*board.toneControls()[i],slider);
            slider.textFromValueFunction=[i](double value) {
                if (i==T::era) return String(1950+10*int(std::round(value*7)));
                if (i==T::frequency1 || i==T::frequency2 || i==T::frequency3) return String(roundToInt(T::hz(value)))+" Hz";
                if (i==T::gain1 || i==T::gain2 || i==T::gain3) return String(T::gainDb(value),1)+" dB";
                if (i==T::q1 || i==T::q2 || i==T::q3) return String(T::quality(value),2);
                if (i==T::ceiling) return String(-12.+12.*value,1)+" dB";
                if (i==T::roomType) return StringArray{"Room","Plate","Hall"}[roundToInt(value*2)];
                if (i==T::roomColour) return StringArray{"Clean","Vintage","Lush"}[roundToInt(value*2)];
                if (i==T::roomSync) return String(value>=.5 ? "On" : "Off");
                if (i==T::delta) return String(value>.5 ? "On" : "Off");
                if (i==T::clipStyle) {
                    constexpr const char* types[]{"Tube","Tape","Iron"};
                    return String(types[int(std::round(value*2))]);
                }
                if (i==T::saturationStyle || i==T::vocalStyle) {
                    constexpr const char* types[]{"Warm","Tape","Grit","Fold"};
                    return String(types[int(std::round(value*3))]);
                }
                return String(roundToInt(value*100))+"%";
            };
        }
        setPage(pedals);
    }
    ~StompToneView() override { board.toneStage().monitorSpectrum(false); }

    void setPage(Page next) {
        page=next;
        board.toneStage().monitorSpectrum(page!=pedals);
        setVisible(page!=pedals);
        graph.setVisible(page!=pedals);
        title.setVisible(page!=pedals);
        match.setVisible(page!=pedals);
        readout.setVisible(page!=pedals);
        for (auto* c:std::initializer_list<juce::Component*>{&source,&goal,&learn,&saturate}) c->setVisible(page==eq);
        tracking.setVisible(page==vocals);
        for (auto& control:controls) control.setVisible(false);
        for (auto& label:labels) label.setVisible(false);
        for (auto i:members()) {
            controls[size_t(i)].setVisible(true);
            labels[size_t(i)].setVisible(true);
        }
        graph.editable=page==eq;
        title.setText(pageName(next),juce::dontSendNotification);
        resized();
    }
    static const char* pageName(Page p) {
        constexpr const char* names[]{"Pedals","Vocals","Vintage","Master Mix","EQ","Limit/Clip","Basshead"};
        return names[int(p)];
    }

    void refresh() {
        using namespace juce;
        if (const auto code=board.toneStage().takeLearned();code!=0) {
            learning=false;
            if (code<0) readout.setText("No input detected. Play audio and try Learn again.",dontSendNotification);
            else {
                const int first=(code&15)-1,second=((code>>4)&15)-1,goal=(code>>8)-1;
                const auto set=[&](int band,int index,float level) {
                    board.setTone(C(T::frequency1+band*3),float(T::hzValue(T::centres[size_t(index)])));
                    board.setTone(C(T::gain1+band*3),.5f+level/36.f);
                    board.setTone(C(T::q1+band*3),level>0 ? .06f : .22f);
                };
                board.setTone(T::gain1,.5f);board.setTone(T::gain2,.5f);board.setTone(T::gain3,.5f);
                if (goal==2) set(2,first,2.6f);
                else {
                    set(0,first,-3.5f);
                    if (second>=0) set(1,second,-2.2f);
                }
                readout.setText("Learned bands are ready to adjust.",dontSendNotification);
            }
        }
        if (page==limit || page==master) {
            const auto& meter=board.toneStage();
            readout.setText("Sample peak "+String(meter.samplePeakDb(),1)+" dBFS   •   RMS "+
                            String(meter.rmsDb(),1)+" dBFS   •   Reduction "+String(meter.reductionDb(),1)+" dB",
                            dontSendNotification);
        } else if (page!=eq && !learning) {
            readout.setText("Live spectrum and EQ response", dontSendNotification);
        }
        graph.repaint();
    }

    void resized() override {
        auto area=getLocalBounds().reduced(14,9);
        auto row=area.removeFromTop(28);
        match.setBounds(row.removeFromRight(70).reduced(1));
        if (page==vocals) tracking.setBounds(row.removeFromRight(88).reduced(1));
        title.setBounds(row);
        const auto ids=members();
        const int columns=getWidth()>630 ? 8 : 6;
        const int rows=std::max(1,(int(ids.size())+columns-1)/columns);
        const int controlsHeight=rows*54+(page==eq ? 28 : 0)+23;
        const int graphHeight=std::min(std::clamp(area.getHeight()*45/100,53,240),
                                       std::max(35,area.getHeight()-controlsHeight));
        graph.setBounds(area.removeFromTop(graphHeight).reduced(0,2));
        if (page==eq) {
            auto guide=area.removeFromTop(28);
            source.setBounds(guide.removeFromLeft(guide.getWidth()/4).reduced(1));
            goal.setBounds(guide.removeFromLeft(guide.getWidth()/3).reduced(1));
            learn.setBounds(guide.removeFromLeft(guide.getWidth()/2).reduced(1));
            saturate.setBounds(guide.reduced(1));
        }
        readout.setBounds(area.removeFromBottom(20));
        area.removeFromTop(3);
        for (int y=0;y<rows;++y) {
            auto controlsRow=area.removeFromTop(area.getHeight()/(rows-y));
            const int cells=std::min(columns,int(ids.size())-y*columns);
            for (int x=0;x<cells;++x) {
                auto cell=controlsRow.removeFromLeft(controlsRow.getWidth()/(cells-x)).reduced(2);
                const int i=int(ids[size_t(y*columns+x)]);
                labels[size_t(i)].setBounds(cell.removeFromTop(std::min(17,cell.getHeight()/3)));
                controls[size_t(i)].setBounds(cell);
            }
        }
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        const auto area=getLocalBounds().toFloat();
        g.setColour(Colour(0xff1b1921));g.fillRoundedRectangle(area,9);
        g.setColour(Colour(0xff735738));g.drawRoundedRectangle(area.reduced(1.f),9,1.f);
    }

private:
    std::vector<C> members() const {
        switch (page) {
            case vocals:return {T::vocalTone,T::vocalDrive,T::vocalStyle,T::vocalAir,T::vocalRoom,T::roomType,T::roomColour,
                                T::roomPreDelay,T::roomDecay,T::roomDucking,T::roomSync};
            case vintage:return {T::era,T::age,T::space,T::drive,T::noise,T::wobble,T::wear,T::digital,T::tone,T::vintageMix};
            case master:return {T::low,T::body,T::high,T::compress,T::masterDrive,T::width,T::masterClip,T::masterMix};
            case eq:return {T::frequency1,T::gain1,T::q1,T::frequency2,T::gain2,T::q2,T::frequency3,T::gain3,T::q3,
                            T::lowDrive,T::midDrive,T::highDrive,T::silk,T::saturationStyle,
                            T::atmosSpace,T::atmosMotion,T::atmosColour,T::atmosMix};
            case limit:return {T::clipDrive,T::lowProtect,T::clipStyle,T::clipTone,T::ceiling,T::punch,T::delta,T::clipMix};
            case bass:return {T::weight,T::bite,T::attack,T::presence,T::bassGlue,T::bassClip,T::bassMix};
            case pedals:return {};
        }
        return {};
    }
    Pedalboard& board;
    Graph graph;
    Page page=pedals;
    bool learning=false;
    juce::Label title,readout;
    juce::ComboBox source,goal;
    juce::TextButton learn{"Learn EQ"},saturate{"Set Saturation"},tracking{"Tracking"},match{"Level Match"};
    std::array<juce::Slider,T::count> controls;
    std::array<juce::Label,T::count> labels;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>,T::count> attachments;
};
}
