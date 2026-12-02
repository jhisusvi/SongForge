#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <functional>

// Una nota MIDI (tiempos en negras/beats)
struct Note
{
    double start = 0.0;
    double len = 1.0;
    int pitch = 60;
    int vel = 100;
    bool selected = false;     // solo para la interfaz del piano roll
};

// Una pista: audio estereo en memoria + controles de mezcla.
struct Track
{
    juce::String name;
    juce::AudioBuffer<float> clip;          // 2 canales, a la frecuencia del dispositivo
    std::atomic<int>   length { 0 };        // muestras con audio
    std::atomic<float> gainDb { 0.0f };
    std::atomic<bool>  mute   { false };
    std::atomic<float> reverb { 0.0f };     // 0..1
    std::atomic<bool>  solo   { false };
    std::atomic<float> pan    { 0.0f };     // -1 (izq) .. +1 (der)
    std::atomic<juce::uint32> colour { 0 }; // 0 = color por defecto
    std::atomic<bool>  armed  { false };    // lista para grabar
    static constexpr int maxInserts = 8;
    std::unique_ptr<juce::AudioPluginInstance> inserts[maxInserts];   // plugins VST3 de efecto
    juce::CriticalSection fxLock;
    std::atomic<bool> insertBypass[maxInserts];
    std::atomic<float> meterL { 0.0f }, meterR { 0.0f };   // pico desde la ultima lectura (la interfaz lo pone a 0)
    // Pista de instrumento (plugin VST3 + notas MIDI)
    std::atomic<bool> isInstrument { false };
    std::unique_ptr<juce::AudioPluginInstance> instrument;
    juce::CriticalSection instLock;
    std::vector<Note> notes;
    mutable juce::CriticalSection noteLock;
    juce::MidiMessageCollector live;                 // notas tocadas con el teclado
    double openStart[128];                           // notas que se estan grabando (beats), -1 = ninguna
    Track() { for (auto& x : openStart) x = -1.0; for (auto& b : insertBypass) b = false; }
    juce::Reverb verb;
    float lastWet = -1.0f;
    juce::AudioBuffer<float> undoClip;      // copia previa a la ultima edicion (deshacer audio)
    int undoLen = -1;
    juce::CriticalSection lock;             // protege 'clip' al reemplazarlo
};

// Motor de audio: reproduce, graba y mezcla las pistas.
class Engine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int maxTracks = 16;
    static constexpr double maxRecordSeconds = 240.0;

    Engine();
    ~Engine() override;

    juce::String init();                    // devuelve "" si todo va bien
    juce::AudioDeviceManager& getDeviceManager() { return dm; }

    void play()   { playing = true; }
    void stop()   { playing = false; recording = false; panic = true; }
    void rewind() { pos = 0; panic = true; }
    bool startRecording();                  // false si no hay pista armada
    bool isPlaying() const   { return playing.load(); }
    bool isRecording() const { return recording.load(); }
    double getSampleRate() const { return sampleRate; }
    double getPositionSeconds() const { return (double) pos.load() / sampleRate; }
    void setPositionFraction (double seconds) { pos = (juce::int64) (seconds * sampleRate); panic = true; }
    double getLongestSeconds() const;

    bool importFile (int trackIndex, const juce::File& file);
    bool saveTrackWav (int trackIndex, const juce::File& file);   // audio del canal a WAV 24 bits

    // Edicion de audio (muestras). Todas guardan un paso para "deshacer audio".
    bool deleteRange (int trackIndex, juce::int64 from, juce::int64 to);    // borra y cierra el hueco
    bool silenceRange (int trackIndex, juce::int64 from, juce::int64 to);   // deja el hueco en silencio
    bool shiftTrack (int trackIndex, juce::int64 deltaSamples);             // mueve todo el audio
    bool undoAudio (int trackIndex);

    // Proyectos: un archivo .pillo (JSON) + carpeta "<nombre>_audio" con un WAV por pista
    bool saveProject (const juce::File& file);
    bool loadProject (const juce::File& file);
    bool exportMix (const juce::File& file);
    void clearTrack (int trackIndex);

    std::array<Track, maxTracks> tracks;
    std::atomic<int> activeTracks { 4 };
    int getNumTracks() const { return activeTracks.load(); }
    bool addTrack();                        // false si ya hay el maximo
    bool removeTrack (int trackIndex);      // borra el canal y sube los de abajo; false si es el unico

    // Plugins VST3 (efectos en la pista)
    juce::AudioPluginFormatManager pluginFormats;
    juce::KnownPluginList knownPlugins;
    juce::File getPluginDataDir() const;
    void loadKnownPlugins();
    void saveKnownPlugins();
    juce::String setInsert (int track, int slot, const juce::PluginDescription& desc, const juce::MemoryBlock* state = nullptr);  // "" = bien
    void removeInsert (int track, int slot);
    juce::AudioPluginInstance* getInsert (int track, int slot);
    int countInserts (int track) const;

    // Instrumentos (VST3) y notas MIDI
    juce::String setInstrument (int track, const juce::PluginDescription& desc, const juce::MemoryBlock* state = nullptr);
    void removeInstrument (int track);
    juce::AudioPluginInstance* getInstrument (int track);
    std::vector<Note> getNotes (int track) const;
    void setNotes (int track, std::vector<Note> n);
    std::atomic<int> noteVersion { 0 };
    void noteOn (int track, int pitch, int vel = 100);
    void noteOff (int track, int pitch);
    void recordNoteOn (int track, int pitch);
    void recordNoteOff (int track, int pitch);
    void closeOpenNotes();
    std::atomic<bool> panic { false };

    // Master: filtro de graves, compresor suave, ganancia y limitador
    std::atomic<bool>  masterOn { false };
    std::atomic<float> masterMakeupDb { 0.0f };
    std::atomic<float> masterTarget { -14.0f };      // LUFS objetivo
    std::atomic<float> masterFaderDb { 0.0f };       // fader del master (siempre activo)
    std::atomic<float> masterMeterL { 0.0f }, masterMeterR { 0.0f };
    std::atomic<int>   forceSolo { -1 };             // solo para analisis offline
    // Renderiza el proyecto sin tiempo real. soloTrack<0: todo. sink devuelve false para cancelar.
    void renderOffline (int soloTrack, bool withMaster, const std::function<bool (const float*, const float*, int)>& sink);
    void clearInserts();
    std::atomic<double> bpm { 120.0 };
    std::atomic<float>  inputGainDb { 0.0f };
    std::atomic<float>  inputPeak   { 0.0f };    // 0..1, ya con la ganancia aplicada
    std::atomic<bool>   metronome   { false };

    // IA / UI: instantanea de los controles para poder deshacer
    struct Snapshot { float gain[maxTracks]; bool mute[maxTracks]; float reverb[maxTracks]; float pan[maxTracks]; double bpm; };
    Snapshot takeSnapshot() const;
    void restoreSnapshot (const Snapshot&);

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                           float* const* out, int numOut, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}

private:
    void mixBlock (float* outL, float* outR, int n, juce::int64 start, bool running = true, bool blocking = true, bool useMaster = true);
    void applyMaster (float* l, float* r, int n, bool doReset);
    void prepareMaster();
    using MasterChain = juce::dsp::ProcessorChain<juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>,
                                                  juce::dsp::Compressor<float>, juce::dsp::Gain<float>, juce::dsp::Limiter<float>>;
    MasterChain masterChain;
    float lastMakeup = 1000.0f;
    float lastFaderGain = 1.0f;
    void renderInstrument (Track& t, float* l, float* r, int m, juce::int64 base, bool running, bool doPanic);
    std::unique_ptr<juce::AudioPluginInstance> createPrepared (const juce::PluginDescription&, const juce::MemoryBlock*, juce::String& err);
    juce::CriticalSection renderLock;
    void addClick (float* outL, float* outR, int n, juce::int64 start);
    static void pushUndo (Track& t);        // con t.lock tomado

    juce::AudioDeviceManager dm;
    juce::AudioFormatManager formats;
    juce::AudioBuffer<float> scratch { 2, 16384 };
    juce::AudioBuffer<float> fxBuf { 8, 16384 };
    std::atomic<bool> playing { false }, recording { false };
    std::atomic<juce::int64> pos { 0 };
    double sampleRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};
