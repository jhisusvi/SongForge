#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Engine.h"
#include "SongClient.h"
#include "VoiceLibrary.h"
#include "Theme.h"
#include "NativeOwner.h"
#include "VoiceMixLab.h"

// Modulo de voces (estilo Audimee): biblioteca de voces, entrenar una voz propia y convertir un canal a esa voz.
class VoiceStudio : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    struct Hooks
    {
        std::function<int (const juce::String& name, const juce::File& wav)> addChannel;      // crea un canal con ese audio
        std::function<void (const juce::String&)> setStatus;
        std::function<void()> syncChannels;                                                  // refresca los canales en pantalla
        std::function<void (const juce::String& title, const juce::String& msg)> showProblem;
    };

    VoiceStudio (Engine& e, SongClient& sc, Hooks h);
    ~VoiceStudio() override;

    VoiceLibrary library;

    void refreshTracks();                                   // actualiza la lista de canales con audio
    bool hasUsableVoice();
    // Convierte un canal con la voz activa y las opciones de la pantalla. false si no puede empezar.
    bool convertTrack (int track, double maxSeconds = 0.0);      // maxSeconds > 0: solo una prueba corta
    // Crea una voz a partir de una muestra (archivo) y la deja activa
    void addSampleVoice (const juce::File& sample, const juce::String& name);

    // Ajuste de una armonia (hasta 4 a la vez)
    struct HarmSetting
    {
        bool on = false;
        int semis = 0;           // semitonos
        float gainDb = -4.0f;    // volumen respecto al original
        float pan = 0.0f;        // -1..1
        int delayMs = 0;         // retraso para que suene mas natural
        int detuneCents = 0;     // desafinado fino
    };
    static std::vector<HarmSetting> loadHarmony();
    static void saveHarmony (const std::vector<HarmSetting>&);

    void openMixDialog();       // voces mixtas (hasta 4 voces)
    void openTtsDialog();       // texto a voz
    void openHarmonyDialog();   // armonias con opciones
    void saveChanges();         // guarda los ajustes de la voz activa

    class MixLabWindow;
    class TtsPanel;
    class HarmPanel;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { if (isVisible()) refreshTracks(); }

private:
    Engine& engine;
    SongClient& client;
    Hooks hooks;

    juce::Label title, srcLabel, hint;
    juce::ListBox voiceList { "voces", this };
    bool trainCloud = false;                  // entrenar en la nube (Modal) en vez de en la tarjeta grafica
    juce::TextButton newSampleBtn { "+ Voz con una muestra" }, trainBtn { "+ Entrenar una voz" }, deleteBtn { "Borrar voz" },
                     stopTrainBtn { "Parar entrenamiento" }, convertBtn { "CONVERTIR" };
    juce::TextButton mixBtn { "Voces mixtas..." }, ttsBtn { "Texto a voz..." }, harmBtn { "Armonias..." }, saveBtn { "Guardar voz" };
    std::vector<HarmSetting> harmApply;      // armonias en curso (modo IA)
    void createHarmonies (int track, std::vector<HarmSetting> hs, int mode);   // mode 0 rapido, 1 con la voz activa (IA)
    std::unique_ptr<juce::DocumentWindow> mixWindow;
    static bool slotsFromRecipe (const juce::File& f, mixlab::Slot* s);
    SongClient::VoiceOptions optionsFor (const VoiceModel& v, int semis, float formant);
    void convertMixRecipe (const juce::File& src, std::array<mixlab::Slot, 4> slots, const juce::String& channelName);
    static bool buildWeightedReference (const juce::Array<juce::File>& files, const std::vector<float>& weights, const juce::File& dest);
    juce::TextButton testBtn { "Probar voz (10 s)" }, exportBtn { "Exportar voz" }, importBtn { "Importar voz" }, addSamplesBtn { "+ Muestras a esta voz" };
    double trainFrac = -1.0;
    int trainStep = 0, trainSteps = 0;
    void exportVoice();
    void importVoice();
    void addSampleVoiceFiles (const juce::Array<juce::File>& files, const juce::String& name);
    static bool buildReference (const juce::Array<juce::File>& files, const juce::File& dest);
    juce::ComboBox srcBox;
    juce::Label pitchLabel, qualityLabel;
    juce::Slider pitchSlider, qualitySlider;
    juce::ToggleButton singToggle { "Voz cantada (sigue la melodia)" }, harmToggle { "Crear armonias (+4 y +7 semitonos)" };
    juce::TextEditor logBox;
    juce::Array<int> srcTracks;
    std::unique_ptr<juce::FileChooser> chooser;
    bool statusBusy = false, converting = false;

    void log (const juce::String& line);
    void startTrainDialog();
    void trainFrom (const juce::String& voiceName, std::vector<juce::File> files, int steps, bool singing, bool tempFiles);
    void pollTraining();
    void runConversion (const juce::File& tempSrc, const juce::String& baseName, juce::String voiceId,
                        std::vector<int> shifts, size_t index, int steps, bool f0);

    // ListBoxModel
    int getNumRows() override { return library.voices.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int row) override;

    void timerCallback() override { pollTraining(); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoiceStudio)
};

class VoiceWindow : public juce::DocumentWindow
{
public:
    VoiceWindow() : juce::DocumentWindow ("Modulo de voces", juce::Colour (0xffe8e8e8),
                                          juce::DocumentWindow::allButtons) {}
    void init (VoiceStudio* content)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (content, true);
        setResizable (true, false);
        setResizeLimits (820, 520, 2000, 1400);
        centreWithSize (980, 620);
        setVisible (true);
        pillo::attachToOwner (*this);
    }
    void closeButtonPressed() override { setVisible (false); }
};
