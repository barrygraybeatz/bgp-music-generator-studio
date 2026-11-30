#pragma once
#include "Granular.h"
#include "Library.h"
#include "StudioLook.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace bgp {
class GranularView final : public juce::Component {
public:
    std::function<void(const GranularTexture&)> play;
    std::function<void()> stop;
    explicit GranularView(Library& library) : library(library) {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&browse,&ambient,&phase,&freeze,&silence,&save,&status})
            addAndMakeVisible(*c);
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
        const char* names[]{"Frame position","Grain size (ms)","Scatter","Pitch (semitones)"};
        for (int i=0;i<4;++i) {
            labels[i].setText(names[i],dontSendNotification);
            addAndMakeVisible(labels[i]);
            knobs[i].setName(names[i]);
            knobs[i].setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knobs[i].setTextBoxStyle(Slider::TextBoxBelow,false,62,19);
            knobs[i].onValueChange = [this] { repaint(); };
            addAndMakeVisible(knobs[i]);
        }
        knobs[0].setRange(0,100,1);
        knobs[1].setRange(18,350,1);
        knobs[2].setRange(0,100,1);
        knobs[3].setRange(-24,24,1);
        texture.source.rate=24000;
        texture.source.mono.resize(48000);
        for (size_t i=0;i<texture.source.mono.size();++i) {
            const double t=i / texture.source.rate;
            texture.source.mono[i]=float(0.24*std::sin(t*691.15+1.8*std::sin(t*83.88))
                                         +0.15*std::sin(t*1036.73)+0.09*std::sin(t*1382.3));
        }
        knobs[0].setValue(35,dontSendNotification);
        applyMode(0);
        showSource();
    }

    void load(const juce::File& file) {
        juce::String problem;
        if (!library.readSample(file,texture.source,problem)) {
            status.setText(problem,juce::dontSendNotification);
            return;
        }
        stop();
        sourceName=file.getFileName();
        showSource();
        repaint();
    }

    void generate() {
        updateTexture();
        ++texture.seed;
        play(texture);
    }

    void exportWav() { chooseExport(); }

    void resized() override {
        auto area=getLocalBounds().reduced(14);
        auto row=area.removeFromTop(37);
        int remaining=6;
        for (auto* button : {&browse,&ambient,&phase,&freeze,&silence,&save})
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
        const auto& data=texture.source.mono;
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
    GranularTexture texture;
    juce::String sourceName{"Built-in source"};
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
        generate();
    }

    void applyMode(int mode) {
        using namespace juce;
        texture.mode=mode;
        knobs[1].setValue(mode==0 ? 180 : mode==1 ? 65 : 115);
        knobs[2].setValue(mode==0 ? 66 : mode==1 ? 23 : 1);
        knobs[3].setValue(mode==0 ? -5 : 0);
        int i=0;
        for (auto* button : {&ambient,&phase,&freeze})
            button->setColour(TextButton::buttonColourId,Colour(i++==mode ? 0xff790c09 : 0xff171717));
        repaint();
    }

    void updateTexture() {
        texture.frame=knobs[0].getValue()*0.01;
        texture.grain=knobs[1].getValue()*0.001;
        texture.scatter=knobs[2].getValue()*0.01;
        texture.pitch=knobs[3].getValue();
    }

    void showSource() {
        status.setText(sourceName+"  |  Click or drag on the waveform to choose a frame",juce::dontSendNotification);
    }

    void chooseExport() {
        using namespace juce;
        chooser=std::make_unique<FileChooser>("Export granular texture",File{}.getChildFile("HITMAKER Texture.wav"),"*.wav");
        chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
            [this](const FileChooser& dialog) {
                if (dialog.getResult()==File{}) return;
                updateTexture();
                const auto file=dialog.getResult().withFileExtension(".wav");
                status.setText(writeTexture(file) ? "Exported "+file.getFileName() : "Could not export "+file.getFileName(),dontSendNotification);
            });
    }

    bool writeTexture(const juce::File& file) {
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
                const auto pair=texture.at(double(start+i)/rate);
                for (int c=0;c<2;++c) block.setSample(c,i,float(pair[c]));
            }
            if (!writer->writeFromAudioSampleBuffer(block,0,count)) return false;
        }
        writer.reset();
        return temporary.overwriteTargetFileWithTemporary();
    }
};
}
