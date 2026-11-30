#pragma once
#include "Engine.h"
#include "Jhivi.h"

// Una fila de pista: nombre, armar (R), silenciar (M), importar (+), volumen, reverb y forma de onda.
// Raton sobre la onda: clic = mover el cursor, arrastrar = seleccionar tramo, Shift+arrastrar = mover el audio.
class TrackStrip : public juce::Component
{
public:
    TrackStrip (Engine& e, int index);

    void syncFromTrack();
    void setViewSeconds (double s) { viewSeconds = s; repaint(); }
    void setSelection (bool active, double a, double b) { selActive = active; selA = a; selB = b; repaint(); }
    void setSelectedTrack (bool s) { isSelected = s; repaint(); }
    juce::Rectangle<int> waveBounds() const;

    std::function<void (double seconds)> onSeek;
    std::function<void (int track, double a, double b)> onSelect;   // b < 0: quitar seleccion
    std::function<void (int track, double deltaSeconds)> onShift;
    std::function<void (int)> onImport;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    double xToSeconds (int x) const;

    Engine& engine;
    int idx;
    double viewSeconds = 30.0;

    juce::Label nameLabel, volLabel, revLabel;
    juce::ToggleButton armBtn { "R" }, muteBtn { "M" };
    juce::TextButton importBtn { "+" };
    juce::Slider volSlider, revSlider;

    bool selActive = false, isSelected = false;
    double selA = 0.0, selB = 0.0;
    bool dragging = false, shifting = false, selecting = false;
    int dragStartX = 0, shiftPx = 0;

    juce::Array<float> peaks;
    int cachedLen = -1, cachedW = -1;
    double cachedView = -1.0;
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
    void saveProject();
    void openProject();
    void showAudioSettings();
    void sendChat();
    void addChat (const juce::String& who, const juce::String& text);
    void syncAll();
    void setStatus (const juce::String& s) { statusLabel.setText (s, juce::dontSendNotification); }
    double viewSeconds() const;
    bool selectionRange (juce::int64& a, juce::int64& b) const;

    Engine engine;
    Jhivi jhivi { engine };

    juce::Image logo, avatar;
    juce::OwnedArray<TrackStrip> strips;

    juce::TextButton rewindBtn { "|<" }, playBtn { "Play" }, stopBtn { "Stop" }, recBtn { "Rec" };
    juce::TextButton metroBtn { "Metronomo" };
    juce::TextButton audioBtn { "Audio..." }, saveBtn { "Guardar" }, openBtn { "Abrir" }, exportBtn { "Exportar mezcla" };
    juce::TextButton delBtn { "Borrar tramo" }, silBtn { "Silenciar tramo" }, undoBtn { "Deshacer audio" };
    juce::Label timeLabel, bpmCaption, bpmLabel, statusLabel, inLabel;
    juce::Slider inGainSlider;

    juce::Label jhiviTitle;
    juce::TextEditor chatLog, chatInput;
    juce::TextButton sendBtn { "Enviar" };

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> tracksArea, meterArea;

    int selTrack = -1, lastEdited = -1;
    double selA = 0.0, selB = 0.0;
    int clipHold = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
