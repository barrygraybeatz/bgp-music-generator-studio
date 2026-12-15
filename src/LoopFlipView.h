#pragma once
#include "ContentLocation.h"
#include "ExportDragButton.h"
#include "LoopFlip.h"
#include <utility>
#include "StudioLook.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace bgp {
class LoopFlipView : public juce::Component {
public:
    std::function<void(Sample)> audition;
    std::function<void()> close,requestSource;
    std::function<bool(const juce::File&,double)> printed;
    LoopFlipView() {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&back,&align,&half,&twice,&useSource,&sync,&bars,&slices,
                &tight,&flip,&play,&stop,&original,&undo,&redo,&keep,&takes,&reverse,&rest,&lock,&solo,&mode,&effect,&save,&drag,&print})
            addAndMakeVisible(*c);
        for (const int n : {1,2,4,8,16}) bars.addItem(String(n)+" bars",n);
        bars.addItem("Auto bars",17); bars.setSelectedId(17);
        for (const int n : {4,8,16,32}) slices.addItem(String(n)+" slices",n);
        slices.setSelectedId(16);
        mode.addItemList({"Resample","Stretch","Pitch","Grain"},1);
        mode.setSelectedId(1);
        takes.setTextWhenNothingSelected("Saved Variations");
        effect.addItemList({"Effect Off","Drive","Bit Crush","Delay","Reverb","Granular",
                            "Stutter 1/8","Stutter 1/8T","Stutter 1/16","Chorus","Flanger","Compression","Filter Sweep"},1);
        effect.setSelectedId(1, dontSendNotification);
        effect.setName("Selected chop effect");
        sliders[16].setEnabled(false);
        for (size_t i=0;i<sliders.size();++i) {
            auto& s=sliders[i];
            s.setName(names[i]);
            s.setSliderStyle(Slider::LinearHorizontal);
            s.setTextBoxStyle(Slider::TextBoxRight,false,47,20);
            addAndMakeVisible(s);
        }
        setSlider(0,40,240,120,.01); setSlider(1,40,240,120,.01);
        setSlider(2,0,100,55); setSlider(3,0,100,25); setSlider(4,0,100,0);
        setSlider(5,0,100,25); setSlider(6,0,100,40);
        setSlider(7,-24,24,0); setSlider(8,-45,45,0); setSlider(9,5,100,100);
        setSlider(10,1,8,1); setSlider(11,0,100,0); setSlider(12,0,100,0);
        setSlider(13,-24,24,0); setSlider(14,-100,100,0); setSlider(15,-36,12,0); setSlider(16,0,100,50);
        sliders[16].onValueChange=[this] { editStep(); };
        effect.onChange=[this] { editStep(); };
        for (size_t i=7;i<=12;++i) sliders[i].onValueChange=[this] { editStep(); };
        mode.onChange=[this] { editStep(); };
        for (auto* s : std::array<Slider*,2>{&sliders[0],&sliders[1]}) s->onValueChange=[this] { repaint(); };
        bars.onChange=[this] { repaint(); };
        tight.onClick=[this] { repaint(); };
        slices.onChange=[this] { selected=std::min(selected,slices.getSelectedId()-1); syncStep(); repaint(); };
        back.onClick=[this] {
            if (headerTabs) { if (requestSource) requestSource(); }
            else { stopPreview(); if (close) close(); }
        };
        align.onClick=[this] { if (source) { checkpoint(); engine.align(*source); syncSettings(); } repaint(); };
        half.onClick=[this] { sliders[0].setValue(sliders[0].getValue()/2); };
        twice.onClick=[this] { sliders[0].setValue(sliders[0].getValue()*2); };
        useSource.onClick=[this] { sliders[1].setValue(sliders[0].getValue()); };
        sync.onClick=[this] { sliders[1].setValue(hostBpm); };
        flip.onClick=[this] {
            if (!source || source->mono.empty()) return;
            checkpoint();
            readSettings();
            engine.generate(amount(2),amount(3),amount(4),amount(5),amount(6),uint32_t(Random::getSystemRandom().nextInt()));
            syncStep(); repaint();
        };
        play.onClick=[this] { playPreview(); };
        stop.onClick=[this] { stopPreview(); };
        original.onClick=[this] {
            if (!source || !audition) return;
            audition(*source);
        };
        undo.onClick=[this] { historyMove(past,future); };
        redo.onClick=[this] { historyMove(future,past); };
        keep.onClick=[this] {
            if (!source || source->mono.empty() || saved.size()>=32) return;
            readSettings();
            saved.push_back(engine);
            const int id=int(saved.size());
            takes.addItem("Variation "+String(id),id);
            takes.setSelectedId(id,dontSendNotification);
        };
        takes.onChange=[this] {
            const int id=takes.getSelectedId();
            if (id<=0 || size_t(id)>saved.size()) return;
            checkpoint();
            engine=saved[size_t(id-1)];
            syncSettings();
            syncStep(); repaint();
        };
        reverse.onClick=[this] { toggle(&LoopFlip::Step::reverse); };
        rest.onClick=[this] { toggle(&LoopFlip::Step::rest); };
        lock.onClick=[this] { toggle(&LoopFlip::Step::locked); };
        solo.onClick=[this] {
            if (!audition) return;
            readSettings();
            auto isolated=engine;
            for (int i=0;i<isolated.settings.slices;++i)
                if (i!=selected) isolated.pattern[size_t(i)].rest=true;
            if (source) audition(isolated.render(*source));
        };
        save.onClick=[this] {
            if (!source || source->mono.empty()) return;
            chooser=std::make_unique<FileChooser>("Save flipped loop",installedInstrumentFolder().getChildFile("HITMAKER Loop.wav"),"*.wav");
            Component::SafePointer<LoopFlipView> safe(this);
            chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles |
                FileBrowserComponent::warnAboutOverwriting,[safe](const FileChooser& dialog) {
                if (safe && dialog.getResult()!=File{} && !safe->write(dialog.getResult().withFileExtension(".wav")))
                    AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Save WAV","The flip could not be saved.");
            });
        };
        print.onClick=[this] {
            if (!source || !printed) return;
            const auto folder=userContentFolder("Sounds").getChildFile("Chop Deck Prints");
            if (folder.createDirectory().wasOk()) {
                const auto file=folder.getNonexistentChildFile("Loop Flip",".wav",true);
                if (write(file) && printed(file,engine.settings.targetBpm)) return;
            }
            AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Print & Re-Chop",
                                             "The rendered loop could not be loaded onto the pads.");
        };
        drag.exportDrag=[this] { dragOut(); };
        drag.onClick=save.onClick;
        engine.reset();
    }

    void useHeaderTabs(bool enabled) {
        headerTabs=enabled;
        back.setButtonText(enabled ? "Load Sample" : "Sampler");
        flip.setButtonText(enabled ? "Generate Flip" : "Flip Loop");
    }
    void shutdown() { chooser.reset(); stopPreview(); }
    void generate() { if (flip.onClick) flip.onClick(); }
    void varyArrangement() {
        if (!source || source->mono.empty()) return;
        checkpoint();
        std::vector<int> candidates;
        for (int i=0;i<engine.settings.slices;++i) {
            const auto& step=engine.pattern[size_t(i)];
            if (!step.locked && !step.rest) candidates.push_back(i);
        }
        if (candidates.empty()) return;
        auto& random=juce::Random::getSystemRandom();
        const int first=candidates[size_t(random.nextInt(int(candidates.size())))];
        auto& step=engine.pattern[size_t(first)];
        candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](int i) {
            return engine.pattern[size_t(i)].slice==step.slice;
        }),candidates.end());
        if (candidates.empty()) {
            step.repeat=step.repeat==2 ? 3 : 2;
        } else {
            auto& other=engine.pattern[size_t(candidates[size_t(random.nextInt(int(candidates.size())))])];
            std::swap(step.slice,other.slice);
        }
        syncStep();
        repaint();
    }
    bool writeMidi(const juce::File& file) {
        using namespace juce;
        if (!source) return false;
        readSettings();
        const auto cut=engine.chopLayout(*source);
        if (cut.count==0) return false;
        const double bpm=engine.settings.targetBpm;
        constexpr double ppq=960;
        const double division=4*ppq*cut.bars/cut.count;
        MidiMessageSequence notes;
        notes.addEvent(MidiMessage::tempoMetaEvent(roundToInt(60.e6/bpm)));
        for (int i=0;i<cut.count;++i) {
            const auto& step=engine.pattern[size_t(i)];
            if (step.rest) continue;
            const int pitch=36+std::clamp(step.slice,0,cut.count-1);
            const int repeats=std::clamp(step.repeat,1,8);
            const auto stepStart=i*division+(engine.settings.tight ? 0. : step.nudge*bpm*ppq/60.);
            const auto hitLength=division/repeats;
            for (int hit=0;hit<repeats;++hit) {
                const auto start=std::max(0.,stepStart+hit*hitLength);
                const auto end=std::min(4*ppq*cut.bars,start+hitLength*step.gate);
                if (end<=start) continue;
                notes.addEvent(MidiMessage::noteOn(1,pitch,uint8(100)),start);
                notes.addEvent(MidiMessage::noteOff(1,pitch),end);
            }
        }
        MidiFile midi;
        midi.setTicksPerQuarterNote(int(ppq));
        midi.addTrack(notes);
        TemporaryFile temporary(file);
        auto stream=temporary.getFile().createOutputStream();
        if (!stream || !midi.writeTo(*stream,0)) return false;
        stream.reset();
        return temporary.overwriteTargetFileWithTemporary();
    }
    void playPreview() {
        if (!source || source->mono.empty() || !audition) return;
        audition(render());
    }
    void stopPreview() {
        if (audition) audition({});
    }


    void setSource(const Sample& audio,double sourceTempo) {
        if (audition) audition({});
        source=&audio;
        engine=LoopFlip{};
        engine.reset();
        engine.settings.sourceBpm=sourceTempo>0 ? sourceTempo : 120;
        engine.settings.targetBpm=hostBpm;
        past.clear(); future.clear(); saved.clear(); takes.clear(juce::dontSendNotification);
        selected=0;
        syncSettings(); syncStep(); repaint();
    }
    void setTempo(double newTempo,bool follows) {
        hostBpm=newTempo;
        if (follows) sliders[1].setValue(newTempo,juce::dontSendNotification);
    }

    void resized() override {
        auto area=getLocalBounds().reduced(9,5);
        layout(area.removeFromTop(27),{&back,&align,&half,&twice,&useSource,&sync,&bars,&slices,&tight});
        layout(area.removeFromTop(28),{&sliders[0],&sliders[1],&flip,&play,&stop,&original,&undo,&redo,&keep,&takes});
        input=area.removeFromTop(std::max(25,area.getHeight()/5)).reduced(1);
        timeline=area.removeFromTop(std::min(100,std::max(54,area.getHeight()/3))).reduced(1);
        layout(area.removeFromBottom(25),{&reverse,&rest,&lock,&solo,&mode,&effect,&save,&drag,&print});
        layout(area.removeFromTop(area.getHeight()/2),{&sliders[2],&sliders[3],&sliders[4],&sliders[5],&sliders[6],
            &sliders[13],&sliders[14],&sliders[15]});
        layout(area,{&sliders[7],&sliders[8],&sliders[9],&sliders[10],&sliders[11],&sliders[12],&sliders[16]});
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(Colour(0xff111611));
        g.setFont(FontOptions(12.f));
        for (size_t i=0;i<sliders.size();++i) {
            const auto box=sliders[i].getBounds();
            g.setColour(Colour(0xffdcf5ce));
            g.drawFittedText(names[i],box.withHeight(13).translated(3,-3),Justification::centredLeft,1);
        }
        for (auto panel : {input,timeline}) {
            g.setColour(Colour(0xff070b08)); g.fillRect(panel);
        }
        if (!source || source->mono.empty()) {
            g.setColour(Colours::white); g.drawFittedText("Load a loop in the sampler",input,Justification::centred,1);
            return;
        }
        const auto& audio=source->mono;
        for (int x=0;x<input.getWidth();++x) {
            const auto first=size_t(x)*audio.size()/size_t(input.getWidth());
            const auto end=std::max(first+1,size_t(x+1)*audio.size()/size_t(input.getWidth()));
            const auto peaks=std::minmax_element(audio.begin()+first,audio.begin()+end);
            g.setColour(Colour(0xff85cd62));
            g.drawVerticalLine(input.getX()+x,input.getCentreY()-*peaks.second*input.getHeight()*.46f,
                                 input.getCentreY()-*peaks.first*input.getHeight()*.46f);
        }
        const int marker=input.getX()+int(engine.settings.downbeat*source->rate/audio.size()*input.getWidth());
        g.setColour(Colour(0xffe6ffa2));
        g.drawVerticalLine(marker,float(input.getY()),float(input.getBottom()));
        g.drawText("Beat 1",marker+3,input.getY(),48,14,Justification::centredLeft);
        auto preview=engine;
        updateSettings(preview.settings);
        const auto cut=preview.chopLayout(*source);
        for (int i=0;i<cut.count;++i) {
            const auto& step=engine.pattern[size_t(i)];
            const auto tile=chopPadBounds(i,cut.count).reduced(1);
            g.setColour(Colour(i==selected ? 0xff345432 : 0xff18261a));
            g.fillRect(tile);
            g.setColour(Colour(step.locked ? 0xffffd57b : 0xffb5e898));
            if (step.rest) {
                g.drawFittedText("Rest",tile.reduced(1),Justification::centred,1);
                continue;
            }
            const int assigned=std::clamp(step.slice,0,cut.count-1);
            const auto label=String(assigned+1)+(step.reverse ? " R" : "");
            auto body=tile.reduced(3,2);
            g.drawFittedText(label,body.removeFromTop(12),Justification::centred,1);
            const auto frame=[&](int edge) {
                return std::min(audio.size(),size_t(std::floor(
                    std::max(0.,cut.start+cut.edges[size_t(edge)])*source->rate)));
            };
            drawChopWave(g,body.withTrimmedBottom(3),audio,frame(assigned),frame(assigned+1),step.reverse);
            if (step.effect) {
                g.setColour(Colour(0xff84fc78));
                g.fillRect(tile.withY(tile.getBottom()-3).withHeight(1).reduced(2,0));
            }
        }
    }
    void mouseDown(const juce::MouseEvent& event) override {
        if (input.contains(event.getPosition())) mouseDrag(event);
        const int pad=chopPadAt(event.getPosition());
        if (pad<0) return;
        dragStep=selected=pad;
        syncStep(); repaint();
    }
    void mouseDrag(const juce::MouseEvent& event) override {
        if (!source || !input.contains(event.getMouseDownPosition())) return;
        engine.settings.downbeat=double(std::clamp(event.x-input.getX(),0,input.getWidth()-1))
            /input.getWidth()*source->mono.size()/source->rate;
        repaint();
    }
    void mouseUp(const juce::MouseEvent& event) override {
        const int from=std::exchange(dragStep,-1);
        const int to=chopPadAt(event.getPosition());
        if (from<0 || to<0) return;
        if (to==from || engine.pattern[size_t(from)].locked || engine.pattern[size_t(to)].locked) return;
        checkpoint();
        std::swap(engine.pattern[size_t(from)],engine.pattern[size_t(to)]);
        selected=to; syncStep(); repaint();
    }
    void mouseDoubleClick(const juce::MouseEvent& event) override {
        if (input.contains(event.getPosition())) { engine.settings.downbeat=0; repaint(); }
    }

private:
    const Sample* source=nullptr;
    LoopFlip engine;
    std::vector<LoopFlip> past,future,saved;
    juce::Rectangle<int> input,timeline;
    double hostBpm=120;
    bool headerTabs=false;
    int selected=0,dragStep=-1;
    juce::TextButton back{"Sampler"},align{"Auto Align"},half{"Half BPM"},twice{"Double BPM"},useSource{"Use Source BPM"},
        sync{"Match Project"},flip{"Flip Loop"},play{"Play Flip"},stop{"Stop"},original{"Play Original"},undo{"Undo"},redo{"Redo"},
        keep{"Keep Variation"},reverse{"Reverse"},rest{"Rest"},lock{"Lock Slice"},solo{"Audition Slice"},save{"Save WAV"};
    ExportDragButton drag{"Drag WAV"};
    juce::ToggleButton tight{"Tight Grid"};
    juce::ComboBox bars,slices,takes,mode,effect;
    std::array<juce::Slider,17> sliders;
    static constexpr std::array names{"Source BPM","Project BPM","Rearrange","Reverse Chance","Morph","Pocket","Variation",
        "Slice Pitch","Nudge ms","Gate","Repeat","Filter","Tape Stop","Tune","Fine","Level dB","Slice FX Mix"};
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> chopPadBounds(int index,int count) const {
        const int rows=count>=16 ? 2 : 1;
        const int columns=count/rows;
        const int column=index%columns, row=index/columns;
        const int x=timeline.getX()+column*timeline.getWidth()/columns;
        const int y=timeline.getY()+row*timeline.getHeight()/rows;
        return {x,y,timeline.getX()+(column+1)*timeline.getWidth()/columns-x,
                    timeline.getY()+(row+1)*timeline.getHeight()/rows-y};
    }

    int chopPadAt(juce::Point<int> position) const {
        if (!source || source->mono.empty() || !timeline.contains(position)) return -1;
        const int count=slices.getSelectedId();
        for (int i=0;i<count;++i)
            if (chopPadBounds(i,count).contains(position)) return i;
        return -1;
    }

    static void drawChopWave(juce::Graphics& g,juce::Rectangle<int> box,
                             const std::vector<float>& samples,size_t start,size_t end,bool reverse) {
        if (box.isEmpty() || start>=end) return;
        const size_t length=end-start, width=size_t(box.getWidth());
        const auto mid=float(box.getCentreY());
        const float scale=box.getHeight()*.46f;
        for (size_t x=0;x<width;++x) {
            const size_t bin=reverse ? width-1-x : x;
            const size_t first=start+bin*length/width;
            const size_t last=std::max(first+1,start+(bin+1)*length/width);
            float low=0.f,high=0.f;
            const auto stride=std::max<size_t>(1,(last-first)/32);
            for (size_t f=first;f<last;f+=stride) {
                low=std::min(low,samples[f]);
                high=std::max(high,samples[f]);
            }
            g.drawVerticalLine(box.getX()+int(x),mid-std::min(1.f,high)*scale-.5f,
                mid-std::max(-1.f,low)*scale+.5f);
        }
    }

    static void layout(juce::Rectangle<int> row,std::initializer_list<juce::Component*> items) {
        int left=int(items.size());
        for (auto* item : items) {
            auto box=row.removeFromLeft(row.getWidth()/left--).reduced(2,1);
            if (dynamic_cast<juce::Slider*>(item)) box.removeFromTop(10);
            item->setBounds(box);
        }
    }
    void setSlider(size_t i,double min,double max,double value,double interval=1) {
        sliders[i].setRange(min,max,interval);
        sliders[i].setValue(value,juce::dontSendNotification);
    }
    float value(size_t i) const { return float(sliders[i].getValue()); }
    float amount(size_t i) const { return value(i)*.01f; }
    void readSettings() { updateSettings(engine.settings); }
    void updateSettings(LoopFlip::Settings& s) const {
        s.sourceBpm=value(0); s.targetBpm=value(1);
        s.bars=bars.getSelectedId()==17 ? 0 : bars.getSelectedId();
        s.slices=slices.getSelectedId(); s.tight=tight.getToggleState();
        s.tune=value(13); s.fine=value(14); s.level=value(15);
    }
    void syncSettings() {
        const auto& s=engine.settings;
        sliders[0].setValue(s.sourceBpm,juce::dontSendNotification);
        sliders[1].setValue(s.targetBpm,juce::dontSendNotification);
        bars.setSelectedId(s.bars ? s.bars : 17,juce::dontSendNotification);
        slices.setSelectedId(s.slices,juce::dontSendNotification);
        selected=std::min(selected,s.slices-1);
        tight.setToggleState(s.tight,juce::dontSendNotification);
        sliders[13].setValue(s.tune,juce::dontSendNotification);
        sliders[14].setValue(s.fine,juce::dontSendNotification);
        sliders[15].setValue(s.level,juce::dontSendNotification);
    }
    void checkpoint() {
        readSettings();
        if (past.size()>=32) past.erase(past.begin());
        past.push_back(engine);
        future.clear();
    }
    void historyMove(std::vector<LoopFlip>& from,std::vector<LoopFlip>& to) {
        if (from.empty()) return;
        readSettings();
        to.push_back(engine);
        engine=from.back(); from.pop_back();
        syncSettings(); syncStep(); repaint();
    }
    void toggle(bool LoopFlip::Step::*field) {
        checkpoint();
        auto& step=engine.pattern[size_t(selected)];
        step.*field=!(step.*field);
        syncStep(); repaint();
    }
    void syncStep() {
        using namespace juce;
        const auto& s=engine.pattern[size_t(selected)];
        mode.setSelectedId(s.mode+1,dontSendNotification);
        effect.setSelectedId(s.effect+1,dontSendNotification);
        sliders[16].setValue(s.effectMix*100,dontSendNotification);
        sliders[16].setEnabled(s.effect!=0);
        for (auto [button,on]:std::array{std::pair{&reverse,s.reverse},std::pair{&rest,s.rest},std::pair{&lock,s.locked}})
            button->setToggleState(on,dontSendNotification);
        const std::array values{s.pitch,s.nudge*1000,s.gate*100,float(s.repeat),s.filter*100,s.tape*100};
        for (size_t i=0;i<values.size();++i) sliders[7+i].setValue(values[i],dontSendNotification);
    }
    void editStep() {
        checkpoint();
        auto& s=engine.pattern[size_t(selected)];
        s.mode=mode.getSelectedId()-1; s.pitch=value(7); s.nudge=value(8)*.001f; s.gate=amount(9);
        s.repeat=int(value(10)); s.filter=amount(11); s.tape=amount(12);
        s.effect=std::max(0,effect.getSelectedId()-1);
        s.effectMix=amount(16);
        sliders[16].setEnabled(s.effect!=0);
        repaint();
    }
    juce::TextButton print{"Print & Re-Chop"};
    Sample render() {
        readSettings();
        return source ? engine.render(*source) : Sample{};
    }
    bool write(const juce::File& file) {
        using namespace juce;
        const auto audio=render();
        if (audio.mono.empty()) return false;
        TemporaryFile temporary(file);
        std::unique_ptr<OutputStream> stream=temporary.getFile().createOutputStream();
        if (!stream) return false;
        WavAudioFormat format;
        auto writer=format.createWriterFor(stream,AudioFormatWriterOptions{}
            .withSampleRate(audio.rate).withNumChannels(1).withBitsPerSample(24));
        if (!writer) return false;
        const float* channels[]{audio.mono.data()};
        if (!writer->writeFromFloatArrays(channels,1,int(audio.mono.size()))) return false;
        writer.reset();
        return temporary.overwriteTargetFileWithTemporary();
    }
    void dragOut() {
        using namespace juce;
        const auto folder=File::getSpecialLocation(File::tempDirectory).getChildFile("HITMAKER Drag Exports");
        if (folder.createDirectory().failed()) return;
        const auto file=folder.getNonexistentChildFile("HITMAKER-Loop Flip",".wav",false);
        if (write(file) && DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,&drag))
            return;
        file.deleteFile();
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"Drag WAV","Drag is unavailable here. Use Save WAV to export.");
    }
};
}
