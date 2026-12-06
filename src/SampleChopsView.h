#pragma once
#include "ContentLocation.h"
#include "Library.h"
#include "DrumPad.h"
#include "SampleChops.h"

namespace bgp {
class SampleChopsView : public juce::Component {
public:
    juce::ComboBox output;
    std::function<void()> selectedPadChanged;
    int selectedPad() const { return selected; }
    explicit SampleChopsView(Library& files) : library(files) {
        using namespace juce;
        for (auto* control : std::initializer_list<Component*>{&browse, &method, &count, &bpm, &chop, &reverse, &status, &output})
            addAndMakeVisible(*control);
        method.addItemList({"Even slices", "Transient slices", "Quarter-note grid", "Eighth-note grid",
                            "Sixteenth-note grid", "Eighth-note triplets"}, 1);
        method.setSelectedId(1);
        for (const int n : {4, 8, 12, 16}) count.addItem(String(n) + " pads", n);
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
        reverse.onClick = [this] {
            if (selected < 0) return;
            bank.reverse[size_t(selected)] = reverse.getToggleState();
            publish(bank);
            refresh();
        };
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[size_t(i)];
            pad.number = i + 1;
            pad.onClick = [this, i] {
                selected = i;
                if (selectedPadChanged) selectedPadChanged();
                refresh();
                trigger(i);
                auto& hit = pads[size_t(i)];
                hit.setToggleState(true, dontSendNotification);
                Component::SafePointer<DrumPad> safe(&hit);
                Timer::callAfterDelay(120, [safe] {
                    if (safe != nullptr) safe->setToggleState(false, dontSendNotification);
                });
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
        sourceFile=file;
        filename=file.getFileName();
        selected=-1;
        refresh();
        resized();
    }
    void load(const juce::File& file) {
        juce::String error;
        if (!library.readSample(file, bank.source, error)) {
            status.setText(error + " (WAV/AIFF, up to 10 seconds)", juce::dontSendNotification);
            return;
        }
        sourceFile=file;
        filename = file.getFileName();
        autoChop();
    }
    bool hasSample() const { return !bank.source.mono.empty(); }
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
        auto info=area.removeFromTop(26);
        output.setBounds(info.removeFromRight(info.getWidth()/4).reduced(3,0));
        status.setBounds(info);
        if (rackLayout) {
            const int columns=std::max(8,bank.count);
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
        const auto& data = bank.source.mono;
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
        if (!waveform.contains(e.getPosition()) || bank.count == 0) return;
        const auto where = frameAt(e.x);
        const auto tolerance = std::max<size_t>(1, bank.source.mono.size() * 8 / size_t(waveform.getWidth()));
        for (int i = 1; i <= bank.count; ++i) {
            const auto edge = bank.edges[size_t(i)];
            if (std::max(edge, where) - std::min(edge, where) <= tolerance) {
                dragging = i;
                return;
            }
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging < 1) return;
        const auto i = size_t(dragging);
        const auto upper = dragging == bank.count ? bank.source.mono.size() : bank.edges[i+1] - 1;
        bank.edges[i] = std::clamp(frameAt(e.x), bank.edges[i-1] + 1, upper);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if (dragging < 1) return;
        dragging = -1;
        publish(bank);
    }

private:
    Library& library;
    juce::File sourceFile;
    ChopBank bank;
    juce::String filename;
    juce::Rectangle<int> waveform;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<DrumPad, 16> pads;
    juce::TextButton browse{"Drop / Browse Sample"}, chop{"Auto Chop"};
    juce::ComboBox method, count;
    juce::Slider bpm;
    juce::ToggleButton reverse{"Reverse Pad"};
    juce::Label status;
    int selected = -1, dragging = -1;
    bool rackLayout=false;

    size_t frameAt(int x) const {
        return size_t(std::clamp(x-waveform.getX(),0,waveform.getWidth())) * bank.source.mono.size() / size_t(waveform.getWidth());
    }
    void autoChop() {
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
        reverse.setEnabled(selected >= 0);
        reverse.setToggleState(selected >= 0 && bank.reverse[size_t(selected)], dontSendNotification);
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[size_t(i)];
            pad.voice = i >= bank.count ? "Empty" : bank.reverse[size_t(i)] ? "Reverse" : "Slice";
            pad.setButtonText("Pad " + String(i + 1) + " " + pad.voice);
            pad.selected = i == selected;
            pad.repaint();
            pad.setEnabled(i < bank.count);
        }
        status.setText(bank.count ? filename + "   |   Drag red markers to trim   |   MIDI notes 36–51"
                                 : "Drop a WAV or AIFF here, or use Browse Sample. Maximum 10 seconds.",
                       dontSendNotification);
        repaint();
    }
};
}
