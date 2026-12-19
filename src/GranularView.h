#pragma once
#include "ContentLocation.h"
#include "Granular.h"
#include "SmartPreset.h"
#include "Library.h"
#include "StudioLook.h"
#include "MidiFeedbackKeyboard.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace bgp {
class GranularView final : public juce::Component, private juce::MidiKeyboardStateListener, private juce::Timer {
public:
    std::function<void(const GranularStack&)> play;
    std::function<void()> stop;
    std::function<void(const GranularStack&)> prepareKeys;
    std::function<void(int,int)> key;
    std::function<void()> usePreset;
    explicit GranularView(Library& library) : library(library) {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&browse,&ambient,&phase,&freeze,&silence,&save,&stem,&mute,&lock,&status})
            addAndMakeVisible(*c);
        addAndMakeVisible(keyboard);
        keyboard.setAvailableRange(36,84);
        keyboard.setWantsKeyboardFocus(true);
        keyState.addListener(this);
        browse.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Load a granular source",bgp::installedInstrumentFolder(),"*.wav;*.aif;*.aiff");
            const Component::SafePointer<GranularView> safe(this);
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [safe](const FileChooser& dialog) {
                    if (safe && dialog.getResult().existsAsFile()) safe->load(dialog.getResult());
                });
        };
        addChildComponent(preset);
        preset.onClick=[this] { if (usePreset) usePreset(); };
        ambient.onClick = [this] { setMode(0); };
        phase.onClick = [this] { setMode(1); };
        freeze.onClick = [this] { setMode(2); };
        silence.onClick = [this] { stop(); };
        save.onClick = [this] { chooseExport(); };
        stem.onClick = [this] { chooseExport(selected); };
        mute.onClick = [this] {
            stack.muted[selected]=mute.getToggleState();
            audition();
        };
        lock.onClick = [this] { stack.locked[selected]=lock.getToggleState(); };
        for (size_t i=0;i<layerButtons.size();++i) {
            auto& button=layerButtons[i];
            button.setButtonText(layerNames[i]);
            button.onClick=[this,i] {
                updateTexture();
                selected=i;
                syncLayer();
            };
            addAndMakeVisible(button);
        }
        const char* names[]{"Frame position","Grain size (ms)","Scatter","Pitch (semitones)"};
        for (int i=0;i<4;++i) {
            labels[i].setText(names[i],dontSendNotification);
            addAndMakeVisible(labels[i]);
            knobs[i].setName(names[i]);
            knobs[i].setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knobs[i].setTextBoxStyle(Slider::TextBoxBelow,false,62,19);
            knobs[i].onValueChange = [this] { repaint(); startTimer(65); };
            addAndMakeVisible(knobs[i]);
        }
        knobs[0].setRange(0,100,1);
        knobs[1].setRange(18,350,1);
        knobs[2].setRange(0,100,1);
        knobs[3].setRange(-24,24,1);
        for (size_t i=0;i<stack.layers.size();++i) {
            selected=i;
            auto& layer=texture();
            layer.mode=int(i);
            layer.frame=0.22+i*0.23;
            layer.grain=i==0 ? 0.180 : i==1 ? 0.065 : 0.115;
            layer.scatter=i==0 ? 0.66 : i==1 ? 0.23 : 0.01;
            layer.pitch=i==0 ? -5 : i==1 ? 0 : 7;
            layer.seed=unsigned(i+1);
        }
        selected=0;
        syncLayer();
    }

    ~GranularView() override {
        shutdown();
        keyState.removeListener(this);
    }
    void shutdown() {
        stopTimer();
        chooser.reset();
    }
    void showIncomingKeys(const MidiVisualKeys& keys) { keyboard.showIncomingKeys(keys); }
    void keyboardActive(bool active) {
        if (active) syncKeyboardSound();
        else {
            stopTimer();
            keyState.allNotesOff(0);
        }
    }

    void load(const juce::File& file) {
        juce::String problem;
        if (!library.readSampleWindow(file,texture().source,problem,0.,60.)) {
            status.setText(problem,juce::dontSendNotification);
            return;
        }
        stop();
        sourceNames[selected]=file.getFileName();
        showSource();
        repaint();
        syncKeyboardSound();
    }

    void useFactoryPresets() {
        preset.setVisible(true);
    }

    void loadPresetSource(Sample source,const juce::String& name) {
        if (source.mono.empty()) return;
        stop();
        texture().source=std::move(source);
        texture().frame=audibleFrame(texture().source,texture().frame);
        knobs[0].setValue(texture().frame*100,juce::dontSendNotification);
        sourceNames[selected]=name;
        showSource();
        repaint();
        syncKeyboardSound();
    }

    bool hasSourceInLayer() const { return !stack.layers[selected].source.mono.empty(); }

    void generate(bool reshape=false) {
        stopTimer();
        updateTexture();
        for (size_t i=0;i<stack.layers.size();++i) {
            if (stack.locked[i] || stack.muted[i]) continue;
            auto& layer=stack.layers[i];
            ++layer.seed;
            if (reshape && !layer.source.mono.empty()) {
                if (layer.mode!=2) {
                    const auto candidate=std::fmod(layer.frame+.25+random.nextDouble()*.45,1.0);
                    layer.frame=audibleFrame(layer.source,candidate);
                }
                const bool larger=layer.grain<.105;
                layer.grain=larger ? .145+random.nextDouble()*.115
                                  : .022+random.nextDouble()*.042;
                layer.scatter=larger ? .42+random.nextDouble()*.35 : .05+random.nextDouble()*.21;
                const int direction=layer.pitch>=0 ? -1 : 1;
                layer.pitch=direction*(5+random.nextInt(8));
            } else if (layer.mode!=2) {
                layer.frame=std::clamp(layer.frame+random.nextDouble()*0.3-0.15,0.0,1.0);
            }
        }
        syncLayer();
        if (hasSource()) play(stack);
    }

    bool smartLayerLocked() const { return stack.locked[selected]; }

    bool generateSmart(Sample sample,const juce::String& name,const SmartPreset& character,uint32_t seed) {
        if (smartLayerLocked() || sample.mono.empty()) return false;
        GranularTexture layer;
        layer.source=std::move(sample);
        const auto& values=character.values;
        const auto unit=(SynthPatch::randomBipolar(seed,92)+1.)*.5;
        layer.frame=audibleFrame(layer.source,.12+unit*.52);
        layer.grain=.055+values[SmartPreset::weight]*.0013+values[SmartPreset::space]*.00085;
        layer.scatter=std::clamp(values[SmartPreset::texture]*.006+values[SmartPreset::motion]*.003,0.,1.);
        layer.mode=values[SmartPreset::motion]<20 ? 2 : values[SmartPreset::brightness]>61 ? 1 : 0;
        layer.seed=seed;
        SmartPreset::Preview check;
        for (int i=0;i<12000;++i) {
            const auto frame=layer.at(i/12000.);
            check.add(frame[0]/3,frame[1]/3);
        }
        const auto gain=check.gain();
        if (gain==0) return false;
        for (auto& sample:layer.source.mono)
            sample=std::clamp(sample*gain*.001f,-1.f,1.f);
        stop();
        stack.layers[selected]=std::move(layer);
        stack.muted[selected]=false;
        sourceNames[selected]=name;
        syncLayer();
        return true;
    }

    void preview() { audition(); }
    void exportWav() { chooseExport(); }

    void resized() override {
        auto area=getLocalBounds().reduced(14);
        keyboard.setBounds(area.removeFromBottom(std::clamp(area.getHeight()*14/100,29,64)));
        keyboard.setKeyWidth(std::max(12.0f,keyboard.getWidth()/29.0f));
        area.removeFromBottom(4);
        auto layerRow=area.removeFromTop(35);
        const auto width=layerRow.getWidth()/5;
        for (auto& button : layerButtons)
            button.setBounds(layerRow.removeFromLeft(width).reduced(3));
        mute.setBounds(layerRow.removeFromLeft(width).reduced(3));
        lock.setBounds(layerRow.reduced(3));
        auto row=area.removeFromTop(37);
        int remaining=preset.isVisible() ? 8 : 7;
        for (auto* button : {&browse,&preset,&ambient,&phase,&freeze,&silence,&save,&stem})
            if (button->isVisible()) button->setBounds(row.removeFromLeft(row.getWidth()/remaining--).reduced(3));
        status.setBounds(area.removeFromTop(28));
        waveform=area.removeFromTop(area.getHeight()*64/100).reduced(3);
        for (int i=0;i<4;++i) {
            auto cell=area.removeFromLeft(area.getWidth()/(4-i)).reduced(4);
            labels[i].setBounds(cell.removeFromTop(20));
            labels[i].setJustificationType(juce::Justification::centred);
            knobs[i].setBounds(cell);
        }
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        StudioLook::metalPanel(g,getLocalBounds().toFloat().reduced(1),Colour(0xffdd753b));
        g.setColour(Colour(0xff050405));
        g.fillRoundedRectangle(waveform.toFloat(),5);
        const auto& data=texture().source.mono;
        g.setColour(Colour(0xffe9ae4d));
        for (int x=0;!data.empty() && x<waveform.getWidth();++x) {
            const auto first=size_t(x)*data.size()/size_t(waveform.getWidth());
            const auto end=std::max(first+1,size_t(x+1)*data.size()/size_t(waveform.getWidth()));
            const auto peaks=std::minmax_element(data.begin()+first,data.begin()+end);
            const float mid=float(waveform.getCentreY()), scale=waveform.getHeight()*0.45f;
            g.drawVerticalLine(waveform.getX()+x,mid-scale*std::clamp(*peaks.second,-1.0f,1.0f),
                               mid-scale*std::clamp(*peaks.first,-1.0f,1.0f)+1);
        }
        const float x=waveform.getX()+float(knobs[0].getValue()/100)*std::max(0,waveform.getWidth()-1);
        g.setColour(Colour(0xffff422d));
        g.drawLine(x,float(waveform.getY()),x,float(waveform.getBottom()),2);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!waveform.contains(e.getPosition())) return;
        moveFrame(e.x);
        dragging=true;
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (dragging) moveFrame(e.x); }
    void mouseUp(const juce::MouseEvent&) override { dragging=false; }

private:
    Library& library;
    juce::MidiKeyboardState keyState;
    MidiFeedbackKeyboard keyboard{keyState};
    void handleNoteOn(juce::MidiKeyboardState*,int,int note,float velocity) override {
        if (isTimerRunning()) syncKeyboardSound();
        if (key) key(note,std::clamp(juce::roundToInt(velocity*127),1,127));
    }
    void handleNoteOff(juce::MidiKeyboardState*,int,int note,float) override {
        if (key) key(note,0);
    }
    void timerCallback() override { syncKeyboardSound(); }
    void syncKeyboardSound() {
        stopTimer();
        updateTexture();
        if (prepareKeys) prepareKeys(stack);
    }
    GranularStack stack;
    size_t selected=0;
    juce::Random random;
    std::array<juce::TextButton,3> layerButtons;
    inline static constexpr std::array<const char*,3> layerNames{"Phrase","Melody","Texture"};
    std::array<juce::String,3> sourceNames;
    juce::ToggleButton mute{"Mute Layer"}, lock{"Lock Reroll"};
    juce::TextButton stem{"Export Layer WAV"},preset{"Use Current Preset"};
    GranularTexture& texture() { return stack.layers[selected]; }
    static double audibleFrame(const Sample& source,double proposed) {
        if (source.mono.empty()) return proposed;
        constexpr int count=40;
        std::array<double,count> scores{};
        for (int i=0;i<count;++i) {
            for (int n=1;n<=48;++n) {
                const auto position=(double(i)+double(n)/49.0)/count;
                const auto sample=source.mono[size_t(position*source.mono.size())];
                scores[size_t(i)]+=sample*sample;
            }
        }
        const double threshold=*std::max_element(scores.begin(),scores.end())*.12;
        const int closest=std::clamp(int(proposed*count),0,count-1);
        if (scores[size_t(closest)]>=threshold) return proposed;
        for (int offset=1;offset<count;++offset) {
            const int forward=(closest+offset)%count, backward=(closest+count-offset)%count;
            if (scores[size_t(forward)]>=threshold) return (forward+.5)/count;
            if (scores[size_t(backward)]>=threshold) return (backward+.5)/count;
        }
        return proposed;
    }

    bool hasSource() const {
        return std::any_of(stack.layers.begin(),stack.layers.end(),
            [](const auto& layer) { return !layer.source.mono.empty(); });
    }
    void audition() { stopTimer(); updateTexture(); if (hasSource()) play(stack); }
    void syncLayer() {
        using namespace juce;
        const auto& layer=texture();
        knobs[0].setValue(layer.frame*100,dontSendNotification);
        knobs[1].setValue(layer.grain*1000,dontSendNotification);
        knobs[2].setValue(layer.scatter*100,dontSendNotification);
        knobs[3].setValue(layer.pitch,dontSendNotification);
        mute.setToggleState(stack.muted[selected],dontSendNotification);
        lock.setToggleState(stack.locked[selected],dontSendNotification);
        for (size_t i=0;i<layerButtons.size();++i)
            layerButtons[i].setColour(TextButton::buttonColourId,Colour(i==selected ? 0xff790c09 : 0xff171717));
        int mode=0;
        for (auto* button : {&ambient,&phase,&freeze})
            button->setColour(TextButton::buttonColourId,Colour(mode++==layer.mode ? 0xff790c09 : 0xff171717));
        showSource();
        repaint();
    }
    juce::Rectangle<int> waveform;
    bool dragging=false;
    juce::TextButton browse{"Load Sample"}, ambient{"Ambient Cloud"}, phase{"Phase Motion"},
                     freeze{"Frame Maker"}, silence{"Stop Texture"}, save{"Export Texture WAV"};
    juce::Label status;
    std::array<juce::Label,4> labels;
    std::array<juce::Slider,4> knobs;
    std::unique_ptr<juce::FileChooser> chooser;

    void moveFrame(int x) { knobs[0].setValue(100.0*(x-waveform.getX())/std::max(1,waveform.getWidth()-1)); }

    void setMode(int mode) {
        applyMode(mode);
        audition();
    }

    void applyMode(int mode) {
        using namespace juce;
        texture().mode=mode;
        knobs[1].setValue(mode==0 ? 180 : mode==1 ? 65 : 115,dontSendNotification);
        knobs[2].setValue(mode==0 ? 66 : mode==1 ? 23 : 1,dontSendNotification);
        knobs[3].setValue(mode==0 ? -5 : 0,dontSendNotification);
        int i=0;
        for (auto* button : {&ambient,&phase,&freeze})
            button->setColour(TextButton::buttonColourId,Colour(i++==mode ? 0xff790c09 : 0xff171717));
        repaint();
    }

    void updateTexture() {
        texture().frame=knobs[0].getValue()*0.01;
        texture().grain=knobs[1].getValue()*0.001;
        texture().scatter=knobs[2].getValue()*0.01;
        texture().pitch=knobs[3].getValue();
    }

    void showSource() {
        status.setText(sourceNames[selected].isEmpty() ? juce::String("Load a WAV or AIFF sample for this layer.")
            : sourceNames[selected]+"  |  Click or drag on the waveform to choose a frame",juce::dontSendNotification);
    }

    void chooseExport(int exportLayer=-1) {
        using namespace juce;
        if (exportLayer>=0 ? stack.layers[size_t(exportLayer)].source.mono.empty() : !hasSource()) {
            status.setText("Load a sample before exporting.",dontSendNotification);
            return;
        }
        chooser=std::make_unique<FileChooser>("Export granular texture",File{}.getChildFile("HITMAKER Texture.wav"),"*.wav");
        chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
            [safe=Component::SafePointer<GranularView>(this),exportLayer](const FileChooser& dialog) {
                if (!safe || dialog.getResult()==File{}) return;
                safe->updateTexture();
                const auto file=dialog.getResult().withFileExtension(".wav");
                safe->status.setText(safe->writeTexture(file,exportLayer) ? "Exported "+file.getFileName()
                                         : "Could not export "+file.getFileName(),dontSendNotification);
            });
    }

    bool writeTexture(const juce::File& file,int exportLayer) {
        using namespace juce;
        TemporaryFile temporary(file);
        auto output=temporary.getFile().createOutputStream();
        if (!output) return false;
        std::unique_ptr<OutputStream> stream=std::move(output);
        constexpr int rate=44100;
        WavAudioFormat wav;
        auto writer=wav.createWriterFor(stream,AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
        if (!writer) return false;
        AudioBuffer<float> block(2,512);
        for (int start=0;start<int(GranularTexture::duration*rate);start+=block.getNumSamples()) {
            const auto count=std::min(block.getNumSamples(),int(GranularTexture::duration*rate)-start);
            for (int i=0;i<count;++i) {
                const auto pair=stack.at(double(start+i)/rate,exportLayer);
                for (int c=0;c<2;++c) block.setSample(c,i,float(pair[c]));
            }
            if (!writer->writeFromAudioSampleBuffer(block,0,count)) return false;
        }
        writer.reset();
        return temporary.overwriteTargetFileWithTemporary();
    }
};
}
