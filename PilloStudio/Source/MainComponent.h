#pragma once
#include "Engine.h"
#include "Jhivi.h"

// Una fila de pista: nombre, armar (R), silenciar (M), importar (+), volumen, reverb y forma de onda.
class TrackStrip : public juce::Component
{
public:
    TrackStrip (Engine& e, int index);

    void syncFromTrack();
    void setViewSeconds (double s) { viewSeconds = s; repaint(); }
    juce::Rectangle<int> waveBounds() const;
    std::function<void (double seconds)> onSeek;
    std::function<void (int)> onImport;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    Engine& engine;
    int idx;
    double viewSeconds = 30.0;

    juce::Label nameLabel, volLabel, revLabel;
    juce::ToggleButton armBtn { "R" }, muteBtn { "M" };
    juce::TextButton importBtn { "+" };
    juce::Slider volSlider, revSlider;

    juce::Array<float> peaks;
    int cachedLen = -1, cachedW = -1;
    void rebuildPeaks (int width);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackStrip)
};

class MainComponent : public juce::Component, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void toggleRecord();
    void importInto (int track);
    void exportMix();
    void showAudioSettings();
    void sendChat();
    void addChat (const juce::String& who, const juce::String& text);
    void syncAll();

    Engine engine;
    Jhivi jhivi { engine };

    juce::Image logo, avatar;
    juce::OwnedArray<TrackStrip> strips;

    juce::TextButton rewindBtn { "|<" }, playBtn { "Play" }, stopBtn { "Stop" }, recBtn { "Rec" };
    juce::TextButton exportBtn { "Exportar mezcla" }, audioBtn { "Audio..." };
    juce::Label timeLabel, bpmCaption, bpmLabel, statusLabel;

    juce::Label jhiviTitle;
    juce::TextEditor chatLog, chatInput;
    juce::TextButton sendBtn { "Enviar" };

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> tracksArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
