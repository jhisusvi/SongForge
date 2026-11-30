#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Tema claro: fondo blanco y escala de grises.
namespace theme
{
    inline const juce::Colour bg      (0xffffffff);
    inline const juce::Colour panel   (0xfff1f1f1);
    inline const juce::Colour panelDk (0xffe0e0e0);
    inline const juce::Colour line    (0xffc8c8c8);
    inline const juce::Colour text    (0xff1c1c1c);
    inline const juce::Colour muted   (0xff7a7a7a);
    inline const juce::Colour wave    (0xff3a3a3a);
    inline const juce::Colour waveBg  (0xfffafafa);
    inline const juce::Colour strong  (0xff111111);
}

class GreyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GreyLookAndFeel()
    {
        setColourScheme (juce::LookAndFeel_V4::getLightColourScheme());
        using namespace theme;
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::DocumentWindow::textColourId, text);
        setColour (juce::TextButton::buttonColourId, panelDk);
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff444444));
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, strong);
        setColour (juce::ToggleButton::tickDisabledColourId, muted);
        setColour (juce::Slider::thumbColourId, juce::Colour (0xff333333));
        setColour (juce::Slider::trackColourId, juce::Colour (0xff8c8c8c));
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xffd4d4d4));
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, bg);
        setColour (juce::Slider::textBoxOutlineColourId, line);
        setColour (juce::Label::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xfff7f7f7));
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xff666666));
        setColour (juce::TextEditor::highlightColourId, juce::Colour (0xffcfcfcf));
        setColour (juce::TextEditor::highlightedTextColourId, text);
        setColour (juce::CaretComponent::caretColourId, text);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xffa8a8a8));
    }
};
