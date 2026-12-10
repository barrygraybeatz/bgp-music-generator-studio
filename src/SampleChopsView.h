#pragma once
#include "ContentLocation.h"
#include "Library.h"
#include "DrumPad.h"
#include "SampleChops.h"
#include "SampleAnalysis.h"

namespace bgp {
class SampleChopsView : public juce::Component {
public:
    juce::ComboBox output;
    std::function<void()> selectedPadChanged;
    int selectedPad() const { return selected; }
    void flashPads(unsigned hits) {
        for (int i=0;i<16;++i)
            if (hits & (1u<<(i + bankOffset()))) pads[size_t(i)].flash();
    }
    explicit SampleChopsView(Library& files) : library(files) {
        using namespace juce;
        for (auto* control : std::initializer_list<Component*>{&browse, &method, &count, &bpm, &chop, &reverse, &status, &output, &padBank, &undo, &randomize, &pitch, &level, &lofi, &tape, &detected})
            addAndMakeVisible(*control);
        method.addItemList({"Even slices", "Transient slices", "Quarter-note grid", "Eighth-note grid",
                            "Sixteenth-note grid", "Eighth-note triplets"}, 1);
        method.setSelectedId(1);
        for (const int n : {4, 8, 12, 16, 32}) count.addItem(String(n) + " pads", n);
        count.setSelectedId(16);
        count.setName("Chop pad count");
        count.onChange=[this] { resized(); };
        bpm.setRange(40, 240, 1);
        bpm.setValue(120);
        bpm.setTextValueSuffix(" BPM");
        bpm.setTextBoxStyle(Slider::TextBoxLeft, false, 64, 22);
        browse.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Load a sample to chop", bgp::installedInstrumentFolder(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [this](const FileChooser& browser) { if (browser.getResult().existsAsFile()) load(browser.getResult()); });
        };
        chop.onClick = [this] { autoChop(); };
        padBank.addItemList({"Pads 1–16", "Pads 17–32"}, 1);
        padBank.setSelectedId(1);
        padBank.onChange = [this] { selected = -1; if (selectedPadChanged) selectedPadChanged(); refresh(); };
        const auto slider=[this](juce::Slider& s,double lo,double hi,double step,const juce::String& name,const juce::String& suffix) {
            s.setRange(lo,hi,step);
            s.setName(name);
            s.setTextValueSuffix(suffix);
            s.setTextBoxStyle(Slider::TextBoxRight,false,52,20);
        };
        slider(pitch,-ChopBank::maxPitch,ChopBank::maxPitch,1,"Pad pitch"," st");
        slider(level,ChopBank::minLevel,ChopBank::maxLevel,1,"Pad level"," dB");
        slider(lofi,0,1,.01,"Lo-Fi","");
        slider(tape,0,1,.01,"Tape","");
        pitch.onValueChange=[this] { if (!updating && selected>=0) { remember(); bank.pitch[size_t(selected)]=(signed char)pitch.getValue(); publish(bank); } };
        level.onValueChange=[this] { if (!updating && selected>=0) { remember(); bank.levelDb[size_t(selected)]=(signed char)level.getValue(); publish(bank); } };
        lofi.onValueChange=[this] { if (!updating && bank.count) { bank.lofi=float(lofi.getValue()); publish(bank); } };
        tape.onValueChange=[this] { if (!updating && bank.count) { bank.tape=float(tape.getValue()); publish(bank); } };
        randomize.onClick=[this] {
            if (bank.count==0) return;
            remember();
            bank.randomize(++seed);
            publish(bank);
            refresh();
        };
        undo.onClick = [this] {
            if (!canUndo) return;
            bank = previous;
            canUndo = false;
            selected = -1;
            if (selectedPadChanged) selectedPadChanged();
            publish(bank);
            refresh();
        };
        reverse.onClick = [this] {
            if (selected < 0) return;
            remember();
            bank.reverse[size_t(selected)] = reverse.getToggleState();
            publish(bank);
            refresh();
        };
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[size_t(i)];
            pad.number = i + 1;
            pad.onClick = [this, i] {
                selected = i + bankOffset();
                if (selectedPadChanged) selectedPadChanged();
                refresh();
                trigger(selected);
                pads[size_t(i)].flash();
            };
            addAndMakeVisible(pad);
        }
        refresh();
    }

    std::function<void(const ChopBank&)> publish;
    std::function<void(int)> trigger;
    const juce::File& loadedFile() const { return sourceFile; }
    void restoreBank(const ChopBank& saved,const juce::File& file) {
        bank=saved;
        previous={};
        canUndo=false;
        sourceFile=file;
        filename=file.getFileName();
        selected=-1;
        if (count.indexOfItemId(bank.count)>=0) count.setSelectedId(bank.count,juce::dontSendNotification);
        refresh();
        resized();
    }
    void load(const juce::File& file) {
        juce::String error;
        Sample sample;
        if (!library.readChopSample(file, sample, error)) {
            status.setText(error, juce::dontSendNotification);
            return;
        }
        bank = {};
        previous = {};
        const auto found=analyseSample(sample);
        bank.source = std::make_shared<const Sample>(std::move(sample));
        if (found.tempo>=40 && found.tempo<=240) bpm.setValue(found.tempo,juce::dontSendNotification);
        detectedText=found.tempo>0 || found.key>=0 ? "Detected: "+(found.tempo>0 ? juce::String(found.tempo)+" BPM" : juce::String("no tempo"))
                         +(found.key>=0 ? "  key "+keyName(found.key)+" "+juce::String(scaleNames[size_t(std::clamp(found.scale,0,27))]) : juce::String()) : "Detected: none";
        canUndo = false;
        sourceFile=file;
        filename = file.getFileName();
        autoChop();
    }
    bool hasSample() const { return bank.source && !bank.source->mono.empty(); }
    bool generateChops() {
        if (!hasSample()) return false;
        autoChop();
        return true;
    }
    void setTempo(double tempo,bool fromHost=false) {
        bpm.setEnabled(!fromHost);
        if (fromHost || bank.count==0) bpm.setValue(tempo,juce::dontSendNotification);
    }

    void setDefaultSliceCount(int slices) { count.setSelectedId(slices,juce::dontSendNotification); }

    void setRackLayout(bool active) {
        if (rackLayout==active) return;
        rackLayout=active;
        resized();
        repaint();
    }

    void resized() override {
        auto area = getLocalBounds().reduced(16, 9);
        auto row = area.removeFromTop(38);
        const int unit = row.getWidth() / 10;
        browse.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        method.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        count.setBounds(row.removeFromLeft(unit).reduced(3));
        bpm.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        chop.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        reverse.setBounds(row.reduced(3));
        auto shaping=area.removeFromTop(26);
        const int cell=shaping.getWidth()/6;
        randomize.setBounds(shaping.removeFromLeft(cell).reduced(2,0));
        pitch.setBounds(shaping.removeFromLeft(cell).reduced(2,0));
        level.setBounds(shaping.removeFromLeft(cell).reduced(2,0));
        lofi.setBounds(shaping.removeFromLeft(cell).reduced(2,0));
        tape.setBounds(shaping.removeFromLeft(cell).reduced(2,0));
        detected.setBounds(shaping.reduced(2,0));
        auto info=area.removeFromTop(26);
        output.setBounds(info.removeFromRight(info.getWidth()/4).reduced(3,0));
        undo.setBounds(info.removeFromRight(55).reduced(2,0));
        padBank.setBounds(info.removeFromRight(125).reduced(2,0));
        status.setBounds(info);
        if (rackLayout) {
            const int columns=16;
            auto padRow=area.removeFromBottom(53);
            waveform=area.reduced(3,5);
            for (int i=0;i<16;++i) {
                const int left=padRow.getX()+padRow.getWidth()*i/columns;
                const int right=padRow.getX()+padRow.getWidth()*(i+1)/columns;
                pads[size_t(i)].setBounds(i<columns ? juce::Rectangle<int>(left,padRow.getY(),right-left,53).reduced(3)
                                                   : juce::Rectangle<int>());
            }
            return;
        }
        const int pitch = std::min(area.getHeight() / 4, area.getWidth() / 8);
        auto padArea = area.removeFromLeft(pitch * 4 + 14).withTrimmedRight(14);
        waveform = area.reduced(3, 8);
        for (int i = 0; i < 16; ++i) {
            const int column = i % 4, rowFromBottom = i / 4;
            const int x = padArea.getX() + column * pitch;
            const int y = padArea.getY() + (3 - rowFromBottom) * pitch;
            pads[size_t(i)].setBounds(juce::Rectangle<int>(x, y, pitch, pitch).reduced(std::max(2, pitch / 16)));
        }
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(StudioLook::surfaceFor(*this,Colour(0xff141416),.13f));
        g.setColour(Colour(0xffd4af37));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 7, 1);
        g.setColour(Colour(0xff080808));
        g.fillRect(waveform);
        if (bank.count == 0) return;
        const auto& data = bank.source->mono;
        const auto xAt = [&](size_t frame) { return float(waveform.getX()) + float(frame) / float(data.size()) * float(waveform.getWidth()); };
        const float y = float(waveform.getCentreY());
        if (selected >= 0) {
            const auto i = size_t(selected);
            g.setColour(Colour(0xff47100e));
            g.fillRect(xAt(bank.edges[i]), float(waveform.getY()), xAt(bank.edges[i+1])-xAt(bank.edges[i]), float(waveform.getHeight()));
        }
        for (int x = 0; x < waveform.getWidth(); ++x) {
            const auto begin = size_t(x) * data.size() / size_t(waveform.getWidth());
            const auto end = std::max(begin + 1, size_t(x + 1) * data.size() / size_t(waveform.getWidth()));
            const auto peak = std::minmax_element(data.begin() + begin, data.begin() + end);
            const auto height = float(waveform.getHeight()) * 0.46f;
            g.setColour(Colour(0xffe8b850));
            g.drawVerticalLine(waveform.getX()+x, y - std::clamp(*peak.second,-1.0f,1.0f) * height,
                               y - std::clamp(*peak.first,-1.0f,1.0f) * height);
        }
        for (int i = 1; i <= bank.count; ++i) {
            g.setColour(rackLayout && i%2==0 ? Colour(0xff9cd749) : Colour(0xffef9f35));
            g.drawLine(xAt(bank.edges[size_t(i)]), float(waveform.getY()),
                       xAt(bank.edges[size_t(i)]), float(waveform.getBottom()));
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!waveform.contains(e.getPosition()) || waveform.getWidth() <= 0 || bank.count == 0) return;
        const auto where = frameAt(e.x);
        const auto tolerance = std::max<size_t>(1, bank.source->mono.size() * 8 / size_t(waveform.getWidth()));
        for (int i = 1; i <= bank.count; ++i) {
            const auto edge = bank.edges[size_t(i)];
            if (std::max(edge, where) - std::min(edge, where) <= tolerance) {
                remember();
                dragging = i;
                return;
            }
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging < 0 && selected>=0 && selected<bank.count && waveform.contains(e.getMouseDownPosition())
            && e.getDistanceFromDragStart()>8) {
            const auto file=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("HITMAKER-chop-"+juce::String(selected+1)+".wav");
            if (writeChop(bank,selected,file)) juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false);
            return;
        }
        if (dragging < 1 || waveform.getWidth() <= 0) return;
        const auto i = size_t(dragging);
        const auto upper = dragging == bank.count ? bank.source->mono.size() : bank.edges[i+1] - 1;
        bank.edges[i] = std::clamp(frameAt(e.x), bank.edges[i-1] + 1, upper);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if (dragging < 1) return;
        dragging = -1;
        publish(bank);
        refresh();
    }

    double tempo() const { return bpm.getValue(); }
    static bool writeChop(const ChopBank& chops,int pad,const juce::File& file) {
        if (!chops.source || pad<0 || pad>=chops.count) return false;
        const int channels=chops.source->right.empty() ? 1 : 2;
        const int frames=int(std::ceil(chops.seconds(pad)*chops.source->rate));
        if (frames<=0) return false;
        juce::AudioBuffer<float> result(channels,frames);
        for (int i=0;i<frames;++i)
            for (int c=0;c<channels;++c) result.setSample(c,i,chops.at(pad,double(i)/chops.source->rate,c));
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> output=file.createOutputStream();
        if (!output) return false;
        juce::WavAudioFormat format;
        auto writer=format.createWriterFor(output,juce::AudioFormatWriterOptions{}
            .withSampleRate(chops.source->rate).withNumChannels(channels).withBitsPerSample(24));
        return writer && writer->writeFromAudioSampleBuffer(result,0,frames);
    }

private:
    Library& library;
    juce::File sourceFile;
    ChopBank bank, previous;
    juce::String filename;
    juce::Rectangle<int> waveform;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<DrumPad, 16> pads;
    juce::TextButton browse{"Drop / Browse Sample"}, chop{"Auto Chop"};
    juce::ComboBox method, count;
    juce::ComboBox padBank;
    juce::TextButton undo{"Undo"};
    juce::Slider bpm;
    juce::ToggleButton reverse{"Reverse Pad"};
    juce::Label status, detected;
    juce::TextButton randomize{"Randomize"};
    juce::Slider pitch, level, lofi, tape;
    juce::String detectedText;
    uint32_t seed=0;
    bool updating=false;
    static juce::String keyName(int key) {
        static const char* names[]{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        return names[((key%12)+12)%12];
    }
    int selected = -1, dragging = -1;
    bool rackLayout=false, canUndo=false;

    int bankOffset() const { return padBank.getSelectedId() == 2 ? 16 : 0; }
    void remember() { previous = bank; canUndo = bank.count > 0; }
    size_t frameAt(int x) const {
        return size_t(std::clamp(x-waveform.getX(),0,waveform.getWidth())) * bank.source->mono.size() / size_t(waveform.getWidth());
    }
    void autoChop() {
        remember();
        bank.slice(ChopMode(method.getSelectedId()-1), count.getSelectedId(), bpm.getValue());
        selected = -1;
        if (selectedPadChanged) selectedPadChanged();
        publish(bank);
        refresh();
        resized();
    }
    void refresh() {
        using namespace juce;
        chop.setEnabled(bank.count != 0);
        undo.setEnabled(canUndo);
        reverse.setEnabled(selected >= 0);
        updating=true;
        randomize.setEnabled(bank.count!=0);
        pitch.setEnabled(selected>=0);
        level.setEnabled(selected>=0);
        pitch.setValue(selected>=0 ? bank.pitch[size_t(selected)] : 0,dontSendNotification);
        level.setValue(selected>=0 ? bank.levelDb[size_t(selected)] : 0,dontSendNotification);
        lofi.setValue(bank.lofi,dontSendNotification);
        tape.setValue(bank.tape,dontSendNotification);
        detected.setText(detectedText,dontSendNotification);
        updating=false;
        reverse.setToggleState(selected >= 0 && bank.reverse[size_t(selected)], dontSendNotification);
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[size_t(i)];
            const int index = i + bankOffset();
            pad.number = index + 1;
            pad.voice = index >= bank.count ? "Empty" : bank.reverse[size_t(index)] ? "Reverse" : "Slice";
            pad.setButtonText("Pad " + String(index + 1) + " " + pad.voice);
            pad.selected = index == selected;
            pad.repaint();
            pad.setEnabled(index < bank.count);
        }
        status.setText(bank.count ? filename + "   |   Drag markers to trim   |   MIDI notes 36–67"
                                 : sourceFile != File{} ? "Could not restore source or slice data: " + filename
                                 : "Drop a WAV or AIFF (including external stems), or browse. Maximum 60 seconds / 8M frames.",
                       dontSendNotification);
        repaint();
    }
};
}
