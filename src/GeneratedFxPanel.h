#pragma once
#include "Pedalboard.h"

namespace bgp {
class GeneratedFxPanel final : public juce::Component {
public:
    explicit GeneratedFxPanel(Pedalboard& owner):board(owner) {
        setName("FX Chain");
        addAndMakeVisible(active);
        addAndMakeVisible(category);
        addAndMakeVisible(generate);
        addAndMakeVisible(prompt);
        addAndMakeVisible(apply);
        category.setName("FX category");
        for (size_t i=0;i<GeneratedFx::categories.size();++i)
            category.addItem(GeneratedFx::categories[i],int(i)+1);
        category.setSelectedId(1,juce::dontSendNotification);
        activeAttachment=std::make_unique<juce::ButtonParameterAttachment>(board.generatedChainEnabled(),active);
        generate.onClick=[this] {
            board.loadGeneratedChain(GeneratedFx::preset(std::max(0,category.getSelectedId()-1),2+take++));
        };
        prompt.setName("Describe an FX chain");
        prompt.setTextToShowWhenEmpty("Try: wide stadium vocal",juce::Colour(0xffada6ba));
        prompt.setColour(juce::TextEditor::backgroundColourId,juce::Colour(0xff252232));
        prompt.setColour(juce::TextEditor::textColourId,juce::Colours::white);
        const auto applyPrompt=[this] {
            const auto description=prompt.getText().trim();
            if (description.isNotEmpty()) board.loadGeneratedChain(GeneratedFx::parse(description.toStdString()));
        };
        apply.onClick=prompt.onReturnKey=applyPrompt;

        for (size_t i=0;i<titles.size();++i) {
            addAndMakeVisible(titles[i]);
            titles[i].setText(GeneratedFx::moduleNames[i],juce::dontSendNotification);
            titles[i].setColour(juce::Label::textColourId,juce::Colour(0xffddd1fa));
            addAndMakeVisible(bypass[i]);
            bypass[i].setButtonText("Bypass");
            bypass[i].setName(juce::String(GeneratedFx::moduleNames[i])+" bypass");
            bypassAttachments[i]=std::make_unique<juce::ButtonParameterAttachment>(
                board.generatedModuleBypass(GeneratedFx::Module(i)),bypass[i]);
        }
        for (size_t i=0;i<controls.size();++i) {
            addAndMakeVisible(labels[i]);
            addAndMakeVisible(controls[i]);
            const auto control=GeneratedFx::Control(i);
            auto& slider=controls[i];
            const auto& spec=GeneratedFx::specs[i];
            labels[i].setText(spec.label,juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            slider.setName(spec.label);
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,63,21);
            slider.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(0xffa469e7));
            slider.setColour(juce::Slider::thumbColourId,juce::Colour(0xffedd8ff));
            sliders[i]=std::make_unique<juce::SliderParameterAttachment>(board.generatedControl(control),slider);
            slider.textFromValueFunction=[control](double value) {
                const int step=int(std::lround(value));
                switch (control) {
                    case GeneratedFx::filterMode: return juce::String(std::array<const char*,3>{"Low Pass","High Pass","Band Pass"}[size_t(std::clamp(step,0,2))]);
                    case GeneratedFx::modulationType: return juce::String(std::array<const char*,3>{"Chorus","Flanger","Tape"}[size_t(std::clamp(step,0,2))]);
                    case GeneratedFx::division: return juce::String(std::array<const char*,4>{"1/4","1/8","1/8D","1/16"}[size_t(std::clamp(step,0,3))]);
                    case GeneratedFx::pingPong: return juce::String(step>0 ? "On" : "Off");
                    default: return juce::String(value,std::abs(value)>=10 ? 0 : 2);
                }
            };
            slider.updateText();
        }
        setSize(780,655);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff191624));
        g.setColour(juce::Colour(0xff31273e));
        for (const auto& row:backgrounds) g.fillRoundedRectangle(row.toFloat(),6.f);
    }
    void resized() override {
        auto area=getLocalBounds().reduced(12);
        auto header=area.removeFromTop(31);
        active.setBounds(header.removeFromLeft(150));
        category.setBounds(header.removeFromLeft(340).reduced(3,1));
        generate.setBounds(header.reduced(3,1));
        auto text=area.removeFromTop(32);
        apply.setBounds(text.removeFromRight(134).reduced(3,1));
        prompt.setBounds(text.reduced(3,1));
        constexpr std::array<int,7> starts{0,7,12,18,22,27,GeneratedFx::count};
        for (size_t i=0;i<titles.size();++i) {
            auto row=area.removeFromTop(area.getHeight()/int(titles.size()-i)).reduced(1,3);
            backgrounds[i]=row;
            auto label=row.removeFromLeft(135).reduced(4,3);
            titles[i].setBounds(label.removeFromTop(23));
            bypass[i].setBounds(label.removeFromTop(27));
            for (int j=starts[i];j<starts[i+1];++j) {
                auto cell=row.removeFromLeft(row.getWidth()/(starts[i+1]-j)).reduced(3,3);
                labels[size_t(j)].setBounds(cell.removeFromTop(19));
                controls[size_t(j)].setBounds(cell);
            }
        }
    }
private:
    Pedalboard& board;
    unsigned take=0;
    juce::ComboBox category;
    juce::TextEditor prompt;
    juce::ToggleButton active{"Chain Active"};
    juce::TextButton generate{"Generate FX Chain"},apply{"Apply Prompt"};
    std::array<juce::Label,GeneratedFx::modules> titles;
    std::array<juce::ToggleButton,GeneratedFx::modules> bypass;
    std::array<juce::Rectangle<int>,GeneratedFx::modules> backgrounds;
    std::array<juce::Label,GeneratedFx::count> labels;
    std::array<juce::Slider,GeneratedFx::count> controls;
    std::unique_ptr<juce::ButtonParameterAttachment> activeAttachment;
    std::array<std::unique_ptr<juce::ButtonParameterAttachment>,GeneratedFx::modules> bypassAttachments;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>,GeneratedFx::count> sliders;
};
}
