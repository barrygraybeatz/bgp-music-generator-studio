#pragma once
#include "StudioLook.h"
#include "SynthRack.h"

namespace bgp {
class SynthRackView final : public juce::Component {
public:
    std::function<void(const SynthRackSettings&)> onEdit;
    SynthRackView() {
        using namespace juce;
        for (auto* c : std::initializer_list<Component*>{&earlier,&later,&amount,&mix,&selectedLabel,&amountLabel,&mixLabel})
            addAndMakeVisible(*c);
        amountLabel.setText("Amount",dontSendNotification);
        mixLabel.setText("Wet / Dry",dontSendNotification);
        for (auto* knob : {&amount,&mix}) {
            knob->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            knob->setRange(0,100,1);
            knob->setTextBoxStyle(Slider::TextBoxBelow,false,62,22);
            knob->setTextValueSuffix("%");
        }
        for (size_t i=0;i<cards.size();++i) {
            addAndMakeVisible(cards[i]);
            cards[i].onClick=[this,i] { selected=settings.order[i]; sync(settings); };
        }
        amount.onValueChange=[this] { settings.amount[selected]=int(amount.getValue()); publish(); };
        mix.onValueChange=[this] { settings.wet[selected]=int(mix.getValue()); publish(); };
        earlier.onClick=[this] { move(-1); };
        later.onClick=[this] { move(1); };
        sync(settings);
    }

    void sync(const SynthRackSettings& patch) {
        using namespace juce;
        settings=patch;
        const int index=position();
        earlier.setEnabled(index>0);
        later.setEnabled(index+1<int(cards.size()));
        for (size_t i=0;i<cards.size();++i) {
            const auto fx=settings.order[i];
            cards[i].setButtonText(String(int(i)+1)+"  "+SynthRackSettings::names[fx]);
            cards[i].setColour(TextButton::buttonColourId,Colour(fx==selected ? 0xff841912 :
                                settings.wet[fx] ? 0xff554013 : 0xff1d1916));
        }
        selectedLabel.setText(SynthRackSettings::names[selected],dontSendNotification);
        amountLabel.setText(selected==SynthRackSettings::granular ? "Grain Character" : "Amount",dontSendNotification);
        amount.setValue(settings.amount[selected],dontSendNotification);
        mix.setValue(settings.wet[selected],dontSendNotification);
    }

    void resized() override {
        auto area=getLocalBounds().reduced(15);
        auto row=area.removeFromTop(std::min(46,area.getHeight()/3));
        for (size_t i=0;i<cards.size();++i)
            cards[i].setBounds(row.removeFromLeft(row.getWidth()/int(cards.size()-i)).reduced(3));
        area.removeFromTop(8);
        auto left=area.removeFromLeft(area.getWidth()/3);
        selectedLabel.setBounds(left.removeFromTop(27));
        auto order=left.removeFromTop(32);
        earlier.setBounds(order.removeFromLeft(order.getWidth()/2).reduced(3));
        later.setBounds(order.reduced(3));
        auto amountArea=area.removeFromLeft(area.getWidth()/2);
        amountLabel.setBounds(amountArea.removeFromTop(23));
        mixLabel.setBounds(area.removeFromTop(23));
        amount.setBounds(amountArea);
        mix.setBounds(area);
        for (auto* label : {&selectedLabel,&amountLabel,&mixLabel}) label->setJustificationType(juce::Justification::centred);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff101012));
        StudioLook::strokeGold(g,getLocalBounds().toFloat().reduced(2),6,1.3f);
    }

private:
    SynthRackSettings settings;
    int selected=0;
    std::array<juce::TextButton,SynthRackSettings::size> cards;
    juce::TextButton earlier{"Move Earlier"},later{"Move Later"};
    juce::Slider amount,mix;
    juce::Label selectedLabel,amountLabel,mixLabel;

    int position() const {
        return int(std::find(settings.order.begin(),settings.order.end(),selected)-settings.order.begin());
    }
    void move(int shift) {
        const int from=position(), to=from+shift;
        if (to<0 || to>=int(settings.order.size())) return;
        std::swap(settings.order[from],settings.order[to]);
        publish();
    }
    void publish() {
        sync(settings);
        if (onEdit) onEdit(settings);
    }
};
}
