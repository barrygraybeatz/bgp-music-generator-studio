#pragma once

#include "ForgeLayers.h"

namespace bgp {
class ForgeLayersView final : public juce::Component, public juce::FileDragAndDropTarget {
public:
    std::function<void()> beforeEdit;
    std::function<void(int,const ForgeLayer&)> changed;
    std::function<void(int,const juce::File&)> dropped;
    std::function<void(int)> browse, exportTable;

    ForgeLayersView() {
        using namespace juce;
        for (int i=0;i<int(selectLayer.size());++i) {
            auto& button=selectLayer[size_t(i)];
            button.onClick=[this,i] { selected=i; refresh(); };
            addAndMakeVisible(button);
        }
        for (auto* item:std::initializer_list<Component*>{&enable,&source,&morph,&frameMenu,&load,&save,&generate,&detail,&preview})
            addAndMakeVisible(item);
        enable.setButtonText("Enable Layer");
        enable.onClick=[this] {
            remember();
            edit([&](ForgeLayer& l) { l.enabled=enable.getToggleState(); });
        };
        source.addItemList({"Wavetable","Sample","Loop Slices"},1);
        source.onChange=[this] {
            remember();
            edit([&](ForgeLayer& l) { l.source=source.getSelectedId()-1; });
        };
        morph.addItemList({"Linear Morph","Smooth Morph","Stepped Frames"},1);
        morph.onChange=[this] {
            remember();
            edit([&](ForgeLayer& l) { l.morph=morph.getSelectedId()-1; });
        };
        frameMenu.addItemList({"Frame 1","Frame 2","Frame 3","Frame 4"},1);
        frameMenu.setSelectedId(1,dontSendNotification);
        frameMenu.onChange=[this] { frame=frameMenu.getSelectedId()-1; refresh(); };
        load.onClick=[this] { if (browse) browse(selected); };
        save.onClick=[this] { if (exportTable) exportTable(selected); };
        generate.onClick=[this] { generateFrame(); };
        addDial(0,"Level",0,100,1,&ForgeLayer::level);
        addDial(1,"Pan",-100,100,1,&ForgeLayer::pan);
        addDial(2,"Transpose",-36,36,1,&ForgeLayer::transpose);
        addDial(3,"Attack (ms)",1,500,1,&ForgeLayer::attack);
        addDial(4,"Release (ms)",5,1000,1,&ForgeLayer::release);
        addDial(5,"Frame Position",0,100,1,&ForgeLayer::position);
        addDial(6,"Frame Motion",0,100,1,&ForgeLayer::motion);
        addDial(7,"Root (MIDI)",0,127,1,&ForgeLayer::root);
        addDial(8,"Slices",2,16,1,&ForgeLayer::slices);
        addDial(9,"First Slice",1,16,1,&ForgeLayer::slice,1);
        for (size_t i=0;i<harmonics.size();++i) {
            auto& dial=harmonics[i];
            dial.setName("Harmonic "+String(int(i)+1));
            dial.setSliderStyle(Slider::LinearVertical);
            dial.setRange(-100,100,1);
            dial.setTextBoxStyle(Slider::TextBoxBelow,false,42,19);
            dial.onDragStart=[this] { remember(); };
            dial.onValueChange=[this,i] { edit([&](ForgeLayer& l) { l.frames[size_t(frame)][i]=int(harmonics[i].getValue()); },true); };
            addAndMakeVisible(dial);
            harmonicLabels[i].setText(String(int(i)+1),dontSendNotification);
            harmonicLabels[i].setJustificationType(Justification::centred);
            addAndMakeVisible(harmonicLabels[i]);
        }
        frameMenu.setName("Wavetable frame");
        source.setName("Layer source");
        preview.layer=[this]() -> const ForgeLayer& { return bank.layers[size_t(selected)]; };
        preview.frame=[this] { return frame; };
        refresh();
    }

    void sync(const ForgeLayers& next) { bank=next; refresh(); }
    const ForgeLayer& current(int index) const { return bank.layers[size_t(index)]; }
    void generateFrame() {
        if (current(selected).source!=ForgeLayer::wavetable) return;
        remember();
        edit([&](ForgeLayer& l) {
            auto& partial=l.frames[size_t(frame)];
            auto& random=juce::Random::getSystemRandom();
            for (size_t i=0;i<partial.size();++i)
                partial[i]=i==0 ? 80+random.nextInt(21) : (random.nextInt(181)-90)/int(i);
        },true);
    }

    bool isInterestedInFileDrag(const juce::StringArray& files) override {
        return files.size()==1 && juce::File::isAbsolutePath(files[0]) &&
               juce::File(files[0]).hasFileExtension("wav;aif;aiff;flac;ogg;mp3");
    }
    void filesDropped(const juce::StringArray& files,int,int) override {
        if (isInterestedInFileDrag(files) && dropped) dropped(selected,juce::File(files[0]));
    }

    void resized() override {
        auto body=getLocalBounds().reduced(12);
        auto tabs=body.removeFromTop(38);
        for (size_t i=0;i<selectLayer.size();++i)
            selectLayer[i].setBounds(tabs.removeFromLeft(tabs.getWidth()/int(selectLayer.size()-i)).reduced(3));
        auto controls=body.removeFromTop(38);
        enable.setBounds(controls.removeFromLeft(145).reduced(2));
        source.setBounds(controls.removeFromLeft(151).reduced(2));
        load.setBounds(controls.removeFromLeft(116).reduced(2));
        detail.setBounds(controls.reduced(6,0));
        auto knobs=body.removeFromTop(100);
        const int width=std::max(1,knobs.getWidth()/10);
        for (size_t i=0;i<dials.size();++i) {
            auto cell=knobs.removeFromLeft(width).reduced(2,0);
            labels[i].setBounds(cell.removeFromTop(21));
            dials[i].setBounds(cell);
        }
        auto edits=body.removeFromTop(36);
        frameMenu.setBounds(edits.removeFromLeft(112).reduced(2));
        morph.setBounds(edits.removeFromLeft(137).reduced(2));
        generate.setBounds(edits.removeFromLeft(140).reduced(2));
        save.setBounds(edits.removeFromLeft(120).reduced(2));
        auto bars=body.removeFromRight(body.getWidth()/3);
        for (size_t i=0;i<harmonics.size();++i) {
            auto col=bars.removeFromLeft(bars.getWidth()/int(harmonics.size()-i)).reduced(2,1);
            harmonicLabels[i].setBounds(col.removeFromBottom(20));
            harmonics[i].setBounds(col);
        }
        preview.setBounds(body.reduced(3,5));
    }

private:
    class Preview final : public juce::Component {
    public:
        std::function<const ForgeLayer&()> layer;
        std::function<int()> frame;
        void paint(juce::Graphics& g) override {
            if (!layer) return;
            const auto& l=layer();
            const auto box=getLocalBounds().toFloat().reduced(4);
            g.setColour(juce::Colour(0xff101011));
            g.fillRoundedRectangle(box,6);
            g.setColour(juce::Colour(0xff493628));
            g.drawHorizontalLine(int(box.getCentreY()),box.getX(),box.getRight());
            if (l.source!=ForgeLayer::wavetable && (!l.sample || l.sample->mono.empty())) {
                g.setColour(juce::Colours::white);
                g.drawText("Drop an audio file here",getLocalBounds(),juce::Justification::centred);
                return;
            }
            juce::Path wave;
            const int pixels=std::max(2,int(box.getWidth()));
            for (int i=0;i<pixels;++i) {
                const auto ratio=double(i)/(pixels-1);
                const auto value=l.source==ForgeLayer::wavetable ? l.cycle(ratio,frame(),ForgeLayer::partials)
                    : l.sample->mono[size_t(ratio*(l.sample->mono.size()-1))];
                const auto x=box.getX()+float(i), y=box.getCentreY()-float(value)*box.getHeight()*.46f;
                if (i==0) wave.startNewSubPath(x,y); else wave.lineTo(x,y);
            }
            g.setColour(juce::Colour(0xffffa862));
            g.strokePath(wave,juce::PathStrokeType(1.7f));
            if (l.source==ForgeLayer::slicer) {
                g.setColour(juce::Colour(0xffc18355));
                for (int i=1;i<l.slices;++i)
                    g.drawVerticalLine(int(box.getX()+box.getWidth()*i/l.slices),box.getY(),box.getBottom());
            }
        }
    };

    void remember() { if (beforeEdit) beforeEdit(); }

    template<class Update> void edit(Update update,bool rebuild=false) {
        auto& layer=bank.layers[size_t(selected)];
        update(layer);
        layer.slice=std::min(layer.slice,layer.slices-1);
        if (rebuild) layer.rebuild();
        if (changed) changed(selected,layer);
        refresh();
    }

    void addDial(size_t i,const char* label,int lo,int hi,int step,int ForgeLayer::*member,int offset=0) {
        using namespace juce;
        auto& dial=dials[i];
        members[i]=member;
        offsets[i]=offset;
        labels[i].setText(label,dontSendNotification);
        labels[i].setJustificationType(Justification::centred);
        dial.setName(label);
        dial.setRange(lo,hi,step);
        dial.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        dial.setTextBoxStyle(Slider::TextBoxBelow,false,52,18);
        dial.onDragStart=[this] { remember(); };
        dial.onValueChange=[this,i,member,offset] {
            edit([&](ForgeLayer& l) { l.*member=int(dials[i].getValue())-offset; });
        };
        addAndMakeVisible(labels[i]);
        addAndMakeVisible(dial);
    }

    void refresh() {
        using namespace juce;
        const auto& l=bank.layers[size_t(selected)];
        const bool table=l.source==ForgeLayer::wavetable;
        for (size_t i=0;i<selectLayer.size();++i) {
            selectLayer[i].setButtonText("Layer "+String(int(i)+1)+(bank.layers[i].enabled ? "  •" : ""));
            selectLayer[i].setToggleState(int(i)==selected,dontSendNotification);
        }
        enable.setToggleState(l.enabled,dontSendNotification);
        source.setSelectedId(l.source+1,dontSendNotification);
        morph.setSelectedId(l.morph+1,dontSendNotification);
        load.setButtonText(table ? "Import WAV" : "Load Audio");
        detail.setText(table ? "Edit the harmonics of each frame and morph between them."
                             : l.sample ? l.file.getFileName() : "Drop audio or use Load Audio.",dontSendNotification);
        for (auto* control:std::initializer_list<Component*>{&frameMenu,&morph,&generate,&save}) control->setVisible(table);
        for (size_t i=0;i<dials.size();++i) {
            const bool visible=i<5 || (i<7 && table) || (i==7 && !table) || (i>=8 && l.source==ForgeLayer::slicer);
            dials[i].setVisible(visible);
            labels[i].setVisible(visible);
            dials[i].setValue(l.*members[i]+offsets[i],dontSendNotification);
        }
        for (size_t i=0;i<harmonics.size();++i) {
            harmonics[i].setVisible(table);
            harmonicLabels[i].setVisible(table);
            harmonics[i].setValue(l.frames[size_t(frame)][i],dontSendNotification);
        }
        preview.repaint();
    }

    ForgeLayers bank;
    int selected=0,frame=0;
    std::array<juce::TextButton,6> selectLayer;
    juce::ToggleButton enable;
    juce::ComboBox source,morph,frameMenu;
    juce::TextButton load,save{"Export WAV"},generate{"Generate Frame"};
    juce::Label detail;
    Preview preview;
    std::array<juce::Slider,10> dials;
    std::array<juce::Label,10> labels;
    std::array<int ForgeLayer::*,10> members{};
    std::array<int,10> offsets{};
    std::array<juce::Slider,ForgeLayer::partials> harmonics;
    std::array<juce::Label,ForgeLayer::partials> harmonicLabels;
};
}
