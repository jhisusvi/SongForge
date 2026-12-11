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
    bool muted = false;        // nota silenciada (no suena)
    bool selected = false;     // solo para la interfaz del piano roll
};

// Punto de automatizacion (tiempo en segundos; valor en dB para volumen, -1..1 para pan)
struct AutoPoint
{
    double t = 0.0;
    float v = 0.0f;
};

// Canal de una plantilla de proyecto
struct TemplateTrack
{
    juce::String name;
    juce::uint32 colour = 0;
    bool midi = false;          // canal de instrumento (sin plugin cargado)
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
    std::atomic<int>   outTo  { -1 };       // salida: -1 = master, otro numero = canal al que se envia (ruteo)
    // Envios auxiliares: una copia de la senal a otro canal (bus), antes o despues del fader
    static constexpr int maxSends = 4;
    std::atomic<int>   sendTo[maxSends] { -1, -1, -1, -1 };
    std::atomic<float> sendDb[maxSends] { -12.0f, -12.0f, -12.0f, -12.0f };
    std::atomic<bool>  sendPre[maxSends] { false, false, false, false };
    static constexpr int maxInserts = 15;
    std::unique_ptr<juce::AudioPluginInstance> inserts[maxInserts];   // plugins VST3 de efecto
    juce::CriticalSection fxLock;
    std::atomic<bool> insertBypass[maxInserts];
    std::atomic<float> meterL { 0.0f }, meterR { 0.0f };   // pico desde la ultima lectura (la interfaz lo pone a 0)
    // Pista de instrumento (plugin VST3 + notas MIDI)
    std::atomic<bool> isInstrument { false };
    std::atomic<int> transpose { 0 };                // semitonos al reproducir las notas de este canal
    std::unique_ptr<juce::AudioPluginInstance> instrument;
    juce::CriticalSection instLock;
    std::vector<Note> notes;
    mutable juce::CriticalSection noteLock;
    juce::MidiMessageCollector live;                 // notas tocadas con el teclado
    double openStart[128];                           // notas que se estan grabando (beats), -1 = ninguna
    Track() { for (auto& x : openStart) x = -1.0; for (auto& b : insertBypass) b = false; }
    juce::Reverb verb;
    float lastWet = -1.0f;
    // Clips: trozos de audio que se mueven, recortan y solapan sin tocar el original.
    // El canal suena con 'clip', que es la mezcla de los clips (se recalcula al editarlos).
    // Sin clips (vector vacio) el canal es un solo audio, como antes.
    struct Region
    {
        std::shared_ptr<juce::AudioBuffer<float>> src;   // audio original (2 canales)
        juce::int64 pos = 0, off = 0, len = 0;           // en la linea de tiempo / dentro del original / duracion
        float gainDb = 0.0f;
        int fadeIn = 0, fadeOut = 0;                      // muestras
        bool muted = false;
        int takeGroup = 0, takeIdx = 0;                   // clip de tomas (grabacion en bucle): cual suena
    };
    // Tomas de una grabacion en bucle: todas alineadas desde 'start' (mismo 'off' en cada una)
    struct TakeGroup { int id = 0; juce::int64 start = 0; std::vector<std::shared_ptr<juce::AudioBuffer<float>>> takes; };
    std::vector<TakeGroup> takeGroups;
    std::shared_ptr<std::vector<float>> recStream;       // lo grabado en esta pasada (mono, seguido)
    std::vector<Region> recBase;                         // clips que habia al empezar a grabar
    std::vector<Region> regions;
    std::atomic<int> rev { 0 };
    std::atomic<int> latency { 0 }, pathLatency { 0 };   // retraso de sus plugins / hasta el master (lo compensa el motor)              // sube cada vez que cambia el audio (la interfaz redibuja la onda)
    // Paso de deshacer: el audio entero, solo el tramo tocado (rangeAt >= 0) o solo los clips (fromRegions)
    struct Snap { juce::AudioBuffer<float> buf; int len = 0; std::vector<Region> regions; bool fromRegions = false; int rangeAt = -1; };
    std::vector<Snap> undoStack, redoStack;  // deshacer / rehacer audio (max 5 pasos)
    // Limpieza y compresor del canal
    std::atomic<bool>  hpfOn { false };      // filtro de graves a 80 Hz
    std::atomic<float> comp  { 0.0f };       // 0 = apagado .. 1 = fuerte
    juce::IIRFilter hpfL, hpfR;
    double hpfSr = 0.0;
    float compEnv = 0.0f;
    // Automatizacion
    std::atomic<bool> autoVolOn { false }, autoPanOn { false };
    std::vector<AutoPoint> autoVol, autoPan;
    // Automatizacion de parametros de plugins (valores 0..1). slot = -1: el instrumento del canal
    struct ParamLane { int slot = 0; int param = 0; juce::String name; std::vector<AutoPoint> pts; bool on = false; float last = -1.0f; };
    std::vector<ParamLane> paramLanes;      // protegido por autoLock
    juce::CriticalSection autoLock;
    juce::CriticalSection lock;             // protege 'clip' al reemplazarlo
};

// Motor de audio: reproduce, graba y mezcla las pistas.
class Engine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int maxTracks = 32;
    static constexpr double maxRecordSeconds = 240.0;

    Engine();
    ~Engine() override;

    juce::String init();                    // devuelve "" si todo va bien
    juce::AudioDeviceManager& getDeviceManager() { return dm; }

    void play()   { playing = true; }
    void stop()
    {
        const bool wasRec = recording.load();
        playing = false; recording = false; panic = true;
        drainRecording();
        if (wasRec) finishRecording();
    }
    // Bucle y pinchado (punch): tramo [loopA, loopB) en muestras
    std::atomic<bool> loopOn { false }, punchOn { false };
    std::atomic<juce::int64> loopA { 0 }, loopB { 0 };
    void setLoop (double fromSec, double toSec)
    {
        loopA = (juce::int64) (juce::jmax (0.0, juce::jmin (fromSec, toSec)) * sampleRate);
        loopB = (juce::int64) (juce::jmax (fromSec, toSec) * sampleRate);
    }
    bool hasLoopRange() const { return loopB.load() - loopA.load() > (juce::int64) (0.1 * sampleRate); }
    bool setRegionTake (int trackIndex, int region, int take);       // en un clip de tomas: cual suena
    int takeCount (int trackIndex, int group) const;
    void drainRecording();      // pasa lo grabado del microfono a las pistas armadas (fuera del hilo de audio)
    void rewind() { pos = 0; panic = true; }
    bool startRecording();                  // false si no hay pista armada
    bool isPlaying() const   { return playing.load(); }
    bool isRecording() const { return recording.load(); }
    double getSampleRate() const { return sampleRate; }

    // Pillo Canta: melodia guia (suena al reproducir mientras la ventana esta abierta) y nota de prueba al tocar el teclado
    struct GuideNote { double start, len; int pitch; };
    void setGuideNotes (std::vector<GuideNote> n)
    {
        std::sort (n.begin(), n.end(), [] (const GuideNote& a, const GuideNote& b) { return a.start < b.start; });
        const juce::SpinLock::ScopedLockType sl (guideLock);
        guideNotes = std::move (n);
    }
    // curva de tono dibujada (semitonos, 32 valores por tiempo)
    void setGuidePitchCurve (std::vector<float> semis)
    {
        const juce::SpinLock::ScopedLockType sl (guideLock);
        guideSemis = std::move (semis);
    }
    void auditionNote (int pitch, double seconds = 0.5) { auditionPitch = pitch; auditionLeft = (int) (seconds * sampleRate); }
    std::atomic<bool> guideOn { false };
    std::atomic<float> guideLevel { 0.3f };
    // Pillo Canta: voz de referencia que suena con la reproduccion, y silenciar el proyecto
    void setGuideReference (juce::AudioBuffer<float>&& b)
    {
        const juce::SpinLock::ScopedLockType sl (guideLock);
        guideRef = std::move (b);
    }
    std::atomic<bool> guideRefOn { false }, cantaMuteProject { false };
    // Escucha previa externa (Voces mixtas): suena aparte del proyecto, con o sin el proyecto debajo
    struct PreviewRenderer
    {
        virtual ~PreviewRenderer() = default;
        virtual bool exclusive() const = 0;                       // true: silencia el proyecto mientras suena
        virtual void render (float* L, float* R, int n, double sampleRate) = 0;
    };
    void setPreview (PreviewRenderer* r) { const juce::SpinLock::ScopedLockType sl (previewLock); preview = r; }
    // Dictado para Jhivi: copia el microfono (sin grabar en ningun canal) mientras esta activo
    void startDictation() { dictFifo.reset(); dictating = true; }
    void stopDictation()  { dictating = false; }
    bool isDictating() const { return dictating.load(); }
    void readDictation (std::vector<float>& dest)       // se llama desde la interfaz: pasa lo captado a 'dest'
    {
        int s1, n1, s2, n2;
        const int n = dictFifo.getNumReady();
        dictFifo.prepareToRead (n, s1, n1, s2, n2);
        dest.insert (dest.end(), dictRing.begin() + s1, dictRing.begin() + s1 + n1);
        if (n2 > 0) dest.insert (dest.end(), dictRing.begin() + s2, dictRing.begin() + s2 + n2);
        dictFifo.finishedRead (n1 + n2);
    }
    int getRecordLatencySamples() const { return recLatency.load(); }
    double getPositionSeconds() const { return (double) pos.load() / sampleRate; }
    void setPositionFraction (double seconds) { pos = (juce::int64) (seconds * sampleRate); panic = true; }
    double getLongestSeconds() const;

    bool importFile (int trackIndex, const juce::File& file);
    bool saveTrackWav (int trackIndex, const juce::File& file, double maxSeconds = 0.0, double startSeconds = 0.0);   // audio del canal a WAV 24 bits

    // Edicion de audio (muestras). Todas guardan un paso para "deshacer audio".
    bool deleteRange (int trackIndex, juce::int64 from, juce::int64 to);    // borra y cierra el hueco
    bool silenceRange (int trackIndex, juce::int64 from, juce::int64 to);   // deja el hueco en silencio
    bool shiftTrack (int trackIndex, juce::int64 deltaSamples);             // mueve todo el audio
    bool undoAudio (int trackIndex);
    bool redoAudio (int trackIndex);
    bool copyRange (int trackIndex, juce::int64 from, juce::int64 to);                 // al portapapeles de audio
    bool cutRange (int trackIndex, juce::int64 from, juce::int64 to);
    bool pasteAt (int trackIndex, juce::int64 at);                                     // inserta el portapapeles
    bool hasAudioClipboard() const { return audioClipboard.getNumSamples() > 0; }
    bool duplicateRange (int trackIndex, juce::int64 from, juce::int64 to);            // copia justo despues
    bool gainRange (int trackIndex, juce::int64 from, juce::int64 to, double db);
    bool fadeRange (int trackIndex, juce::int64 from, juce::int64 to, bool fadeIn);
    bool reverseRange (int trackIndex, juce::int64 from, juce::int64 to);
    bool normalizeRange (int trackIndex, juce::int64 from, juce::int64 to, double peakDb);
    // Quitar ruido: primero se toma una muestra de solo ruido (antes de que empiece el audio), luego se limpia un tramo
    bool captureNoiseProfile (int trackIndex, juce::int64 from, juce::int64 to);
    bool hasNoiseProfile() const { return ! noiseProf.empty(); }
    bool denoiseRange (int trackIndex, juce::int64 from, juce::int64 to);
    // Poner la voz a tiempo: detecta donde empieza cada silaba/frase y la mueve a la rejilla del tempo (gridBeats: 1 = negra, 0.5 = corchea, 0.25 = semicorchea)
    bool alignToTempo (int trackIndex, juce::int64 from, juce::int64 to, double gridBeats, int& moved);
    std::vector<float> noiseProf;
    // Clips (indices segun getRegions). Todas guardan un paso para "deshacer audio".
    std::vector<Track::Region> getRegions (int trackIndex) const;   // canal sin clips con audio: devuelve uno que lo cubre todo
    bool hasRegions (int trackIndex) const;
    bool moveRegion (int trackIndex, int region, juce::int64 newPos);
    bool moveRegionToTrack (int fromTrack, int region, int toTrack, juce::int64 newPos);
    bool trimRegion (int trackIndex, int region, juce::int64 newStart, juce::int64 newEnd);
    bool setRegionFades (int trackIndex, int region, int fadeIn, int fadeOut);
    bool setRegionGain (int trackIndex, int region, float db);
    bool setRegionMuted (int trackIndex, int region, bool muted);
    bool splitRegion (int trackIndex, juce::int64 at);              // divide el clip de arriba que pasa por 'at'
    bool deleteRegion (int trackIndex, int region);
    bool duplicateRegion (int trackIndex, int region);
    bool consolidateRegions (int trackIndex);                        // une todo en un solo audio
    bool commitRegions (int trackIndex, std::vector<Track::Region> regs, bool undo = true);
    // Reemplaza todo el audio de la pista (con paso de deshacer)
    bool replaceAudio (int trackIndex, const juce::AudioBuffer<float>& buf, int length);
    bool getAudioCopy (int trackIndex, juce::AudioBuffer<float>& dest, int& length);
    juce::AudioBuffer<float> audioClipboard;
    // Automatizacion
    void setAutomation (int trackIndex, bool pan, std::vector<AutoPoint> pts, bool enabled);
    std::vector<AutoPoint> getAutomation (int trackIndex, bool pan, bool& enabled);
    // Automatizacion de un parametro de plugin (slot -1 = instrumento); pts vacio y enabled false la quita
    void setParamAutomation (int trackIndex, int slot, int param, std::vector<AutoPoint> pts, bool enabled);
    std::vector<AutoPoint> getParamAutomation (int trackIndex, int slot, int param, bool& enabled);
    std::vector<Track::ParamLane> getParamLanes (int trackIndex);
    juce::AudioProcessorParameter* getPluginParam (int trackIndex, int slot, int param);

    // Proyectos: un archivo .pillo (JSON) + carpeta "<nombre>_audio" con un WAV por pista
    bool saveProject (const juce::File& file);
    bool loadProject (const juce::File& file);
    bool exportMix (const juce::File& file);
    void newProject (const std::vector<TemplateTrack>& chans, double newBpm);   // proyecto nuevo desde una plantilla
    void clearTrack (int trackIndex);

    std::array<Track, maxTracks> tracks;
    std::atomic<int> activeTracks { 4 };
    int getNumTracks() const { return activeTracks.load(); }
    bool addTrack();                        // false si ya hay el maximo
    bool setRoute (int from, int to);            // ruteo de salida de un canal (to = -1 master); false si crearia un ciclo
    bool setSend (int from, int slot, int to, float db, bool pre);   // to = -1 quita el envio; false si crearia un ciclo
    bool reaches (int from, int to) const;                           // 'from' llega a 'to' por salidas o envios
    int getRoute (int track) const { return (track >= 0 && track < maxTracks) ? tracks[(size_t) track].outTo.load() : -1; }
    bool removeTrack (int trackIndex);      // borra el canal y sube los de abajo; false si es el unico

    // Plugins VST3 (efectos en la pista)
    juce::AudioPluginFormatManager pluginFormats;
    juce::KnownPluginList knownPlugins;
    juce::Array<juce::PluginDescription> pluginTypes() const;   // internos de Pillo + VST3 encontrados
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
    // Clonar un audio con un instrumento propio: mode 0 = Pillo Bass con el timbre ajustado, 1 = Pillo Sampler con una nota del audio.
    // Se llama desde el hilo de la interfaz, tras sacar las notas. Devuelve "" si todo va bien.
    juce::String setupCloneInstrument (int dstTrack, int mode, const juce::AudioBuffer<float>& src, int len, const std::vector<Note>& notes);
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
    // Tono del master (5 bandas, dB): graves 120 Hz, 400 Hz, 1.6 kHz, 5 kHz, agudos 10 kHz. Lo usa la mezcla automatica con referencia
    static constexpr int masterEqBands = 5;
    std::atomic<float> masterEq[masterEqBands] { { 0.0f }, { 0.0f }, { 0.0f }, { 0.0f }, { 0.0f } };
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
    struct Snapshot { float gain[maxTracks]; bool mute[maxTracks]; float reverb[maxTracks]; float pan[maxTracks]; bool hpf[maxTracks]; float comp[maxTracks]; double bpm; };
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
    using EqFilter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    EqFilter masterEqF[masterEqBands];
    float lastEq[masterEqBands] { 1000.0f, 1000.0f, 1000.0f, 1000.0f, 1000.0f };
    float lastMakeup = 1000.0f;
    float lastFaderGain = 1.0f;
    void renderInstrument (Track& t, float* l, float* r, int m, juce::int64 base, bool running, bool doPanic);
    std::unique_ptr<juce::AudioPluginInstance> createPrepared (const juce::PluginDescription&, const juce::MemoryBlock*, juce::String& err);
    juce::CriticalSection renderLock;
    void addClick (float* outL, float* outR, int n, juce::int64 start);
    void renderGuide (float* outL, float* outR, int n, juce::int64 start, bool running);
    juce::SpinLock guideLock;
    std::vector<GuideNote> guideNotes;
    juce::AudioBuffer<float> guideRef;
    juce::SpinLock previewLock;
    PreviewRenderer* preview = nullptr;
    std::vector<float> guideSemis;
    std::atomic<int> auditionPitch { -1 }, auditionLeft { 0 };
    double guidePhase = 0.0, guideHz = 0.0;
    float guideEnv = 0.0f;
    static void pushUndo (Track& t);        // con t.lock tomado (une los clips: la edicion es sobre el audio que suena)
    static void pushUndoRange (Track& t, int a, int b);   // igual, pero guarda solo el tramo [a,b) (cambios sin mover el audio)
    std::vector<Track::Region> ensureRegions (const Track& t) const;   // con el lock puesto
    void renderRegions (const std::vector<Track::Region>& regs, juce::AudioBuffer<float>& out, int& len) const;
    bool readAudio (const juce::File& file, juce::AudioBuffer<float>& dst);

    juce::AudioDeviceManager dm;
    juce::AudioFormatManager formats;
    struct DevSaver : juce::ChangeListener
    {
        juce::File file;
        juce::AudioDeviceManager* dm = nullptr;
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            if (dm == nullptr) return;
            if (auto x = dm->createStateXml()) { file.getParentDirectory().createDirectory(); x->writeTo (file); }
        }
    } devSaver;
    juce::AudioBuffer<float> scratch { 2, 16384 };
    juce::AudioBuffer<float> busBuf { 2 * maxTracks, 16384 };   // entradas de los canales que reciben otros canales
    juce::AudioBuffer<float> fxBuf { 8, 16384 };
    std::atomic<bool> playing { false }, recording { false };
    std::atomic<juce::int64> pos { 0 };
    // Cola del microfono: el hilo de audio solo copia a este buffer (sin bloqueos), asi no se pierden trozos al grabar
    static constexpr int recFifoSize = 960000;
    juce::AbstractFifo recFifo { recFifoSize };
    std::vector<float> recRing = std::vector<float> ((size_t) recFifoSize, 0.0f);
    std::atomic<juce::int64> recFirstPos { 0 };
    juce::int64 recStartPos = 0, recA = 0, recB = 0;
    bool recLoop = false, recPunch = false;
    int nextTakeGroup = 1;
    juce::int64 recTimeline (juce::int64 streamIdx, int& pass) const;   // donde cae en la linea de tiempo lo grabado
    void finishRecording();
    juce::int64 recDrained = 0;
    juce::CriticalSection recDrainLock;
    std::atomic<int> recOverruns { 0 };
    static constexpr int dictFifoSize = 480000;
    juce::AbstractFifo dictFifo { dictFifoSize };
    std::vector<float> dictRing = std::vector<float> ((size_t) dictFifoSize, 0.0f);
    std::atomic<bool> dictating { false };
    std::atomic<int> recLatency { 0 };       // muestras compensadas en la ultima grabacion
    struct Drainer : public juce::Timer
    {
        Engine& e;
        explicit Drainer (Engine& en) : e (en) { startTimer (15); }
        ~Drainer() override { stopTimer(); }
        void timerCallback() override { e.drainRecording(); }
    } drainer { *this };
    // Informacion de transporte para los plugins (tempo, posicion): Vital y otros sincronizan LFO/delay con el BPM del proyecto
    struct Head : public juce::AudioPlayHead
    {
        Engine& e;
        explicit Head (Engine& en) : e (en) {}
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i;
            const double bpm = juce::jmax (30.0, e.bpm.load());
            const juce::int64 p = e.pos.load();
            const double secs = (double) p / juce::jmax (1.0, e.sampleRate);
            i.setBpm (bpm);
            i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            i.setTimeInSamples (p);
            i.setTimeInSeconds (secs);
            i.setPpqPosition (secs * bpm / 60.0);
            i.setIsPlaying (e.playing.load());
            i.setIsRecording (e.recording.load());
            return i;
        }
    } head { *this };
    double sampleRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};
