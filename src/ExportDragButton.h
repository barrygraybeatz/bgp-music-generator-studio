#pragma once
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace bgp {
class ExportDragButton final : public juce::TextButton {
public:
    explicit ExportDragButton(const juce::String& label) : TextButton(label) {}
    std::function<void()> exportDrag;
    void mouseDrag(const juce::MouseEvent& event) override {
        if (event.getDistanceFromDragStart() < 6 || dragged) return;
        dragged = true;
        setState(buttonNormal);
        if (exportDrag) exportDrag();
    }
    void mouseDown(const juce::MouseEvent& event) override {
        dragged = false;
        TextButton::mouseDown(event);
    }
    void mouseUp(const juce::MouseEvent& event) override {
        if (dragged) {
            setState(buttonNormal);
            return;
        }
        TextButton::mouseUp(event);
    }
private:
    bool dragged = false;
};
}
