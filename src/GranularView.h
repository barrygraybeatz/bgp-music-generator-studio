#pragma once
#include "Granular.h"
#include "Library.h"
#include "StudioLook.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace bgp {
class GranularView final : public juce::Component, private juce::MidiKeyboardStateListener, private juce::Timer {
public:
    std::function<void(const GranularStack&)> play;
    std::function<void()> stop;
    std::function<void(const GranularStack&)> prepareKeys;
    std::function<void(int,int)> key;
    explicit GranularView(Library& library) : library(library) {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&browse,&ambient,&phase,&freeze,&silence,&save,&stem,&mute,&lock,&status})
            addAndMakeVisible(*c);
        addAndMakeVisible(keyboard);
        keyboard.setAvailableRange(36,84);
        keyboard.setWantsKeyboardFocus(true);
        keyState.addListener(this);
        browse.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Load a granular source",File{},"*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [this](const FileChooser& dialog) { if (dialog.getResult().existsAsFile()) load(dialog.getResult()); });
        };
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
        for (size_t layer=0;layer<stack.layers.size();++layer) {
            auto& source=stack.layers[layer].source;
            source.rate=24000;
            source.mono.resize(48000);
            for (size_t i=0;i<source.mono.size();++i) {
                const double t=i/source.rate;
                constexpr int phrase[]{0,7,10,7,3,7,12,10};
                constexpr int melody[]{12,15,19,17,15,10,7,10};
                const auto step=std::min(7,int(t*4));
                const double root=layer==2 ? 293.66 : 146.83*std::exp2((layer==0 ? phrase[step] : melody[step])/12.0);
                const double beat=t*4-step;
                const double motion=layer==2 ? 1.0 : std::min(1.0,beat*32)*std::exp(-beat*(layer==0?2.5:1.3));
                source.mono[i]=float(motion*(0.24*std::sin(t*root*6.283185+1.8*std::sin(t*(62.8+layer*12)))
                                    +0.15*std::sin(t*root*9.42478)+0.09*std::sin(t*root*12.56637)));
            }
        }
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

    ~GranularView() override { keyState.removeListener(this); }
    void keyboardActive(bool active) {
        if (active) syncKeyboardSound();
        else {
            stopTimer();
            keyState.allNotesOff(0);
        }
    }

    void load(const juce::File& file) {
        juce::String problem;
        if (!library.readSample(file,texture().source,problem)) {
            status.setText(problem,juce::dontSendNotification);
            return;
        }
        stop();
        sourceNames[selected]=file.getFileName();
        showSource();
        repaint();
        syncKeyboardSound();
    }

    void generate() {
        stopTimer();
        updateTexture();
        for (size_t i=0;i<stack.layers.size();++i) {
            if (stack.locked[i] || stack.muted[i]) continue;
            auto& layer=stack.layers[i];
            ++layer.seed;
            if (layer.mode!=2)
                layer.frame=std::clamp(layer.frame+random.nextDouble()*0.3-0.15,0.0,1.0);
        }
        syncLayer();
        play(stack);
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
        int remaining=7;
        for (auto* button : {&browse,&ambient,&phase,&freeze,&silence,&save,&stem})
            button->setBounds(row.removeFromLeft(row.getWidth()/remaining--).reduced(3));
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
        g.fillAll(Colour(0xff100d0c));
        StudioLook::strokeGold(g,getLocalBounds().toFloat().reduced(1),6,1.3f);
        g.setColour(Colour(0xff050405));
        g.fillRoundedRectangle(waveform.toFloat(),5);
        const auto& data=texture().source.mono;
        g.setColour(Colour(0xffe9ae4d));
        for (int x=0;x<waveform.getWidth();++x) {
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
    juce::MidiKeyboardComponent keyboard{keyState,juce::MidiKeyboardComponent::horizontalKeyboard};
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
    std::array<juce::String,3> sourceNames{"Built-in phrase","Built-in melody","Built-in texture"};
    juce::ToggleButton mute{"Mute Layer"}, lock{"Lock Reroll"};
    juce::TextButton stem{"Export Layer WAV"};
    GranularTexture& texture() { return stack.layers[selected]; }
    void audition() { stopTimer(); updateTexture(); play(stack); }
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
        status.setText(sourceNames[selected]+"  |  Click or drag on the waveform to choose a frame",juce::dontSendNotification);
    }

    void chooseExport(int exportLayer=-1) {
        using namespace juce;
        chooser=std::make_unique<FileChooser>("Export granular texture",File{}.getChildFile("HITMAKER Texture.wav"),"*.wav");
        chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
            [this,exportLayer](const FileChooser& dialog) {
                if (dialog.getResult()==File{}) return;
                updateTexture();
                const auto file=dialog.getResult().withFileExtension(".wav");
                status.setText(writeTexture(file,exportLayer) ? "Exported "+file.getFileName() : "Could not export "+file.getFileName(),dontSendNotification);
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
