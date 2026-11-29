#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

// Zona para arrastrar el WAV generado hacia la playlist de FL Studio
class DragHandle : public juce::Component
{
public:
    std::function<juce::File()> getFile;

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff3a6ea5));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText ("Arrastra el audio a FL Studio", getLocalBounds(), juce::Justification::centred);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 6 || getFile == nullptr)
            return;

        auto f = getFile();
        if (f.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles (
                juce::StringArray { f.getFullPathName() }, false, this);
    }
};

class SongForgeEditor : public juce::AudioProcessorEditor
{
public:
    explicit SongForgeEditor (SongForgeProcessor&);
    ~SongForgeEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void generate();

    SongForgeProcessor& proc;

    juce::Label styleLabel, lyricsLabel, durLabel, status;
    juce::TextEditor styleBox, lyricsBox;
    juce::Slider durSlider;
    juce::TextButton generateBtn { "Generar" }, playBtn { "Reproducir" }, stopBtn { "Parar" };
    DragHandle drag;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongForgeEditor)
};
