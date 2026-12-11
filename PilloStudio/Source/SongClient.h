#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <memory>
#include <functional>
#include <map>

// Peticion de cancion para el servidor local de SongForge
struct SongRequest
{
    juce::String style, lyrics;
    double duration = 60.0;
    int vocal = 0;            // 0 auto, 1 hombre, 2 mujer
    bool autoSeparate = false;   // al terminar: separar en voz/bateria/bajo/otros
    juce::String profile;         // perfil de artista cuya voz se usa al cambiar la voz ("" = voz activa)
    bool autoVoice = false;      // ademas: cambiar la voz con la voz activa del modulo de Voces
    bool cloud = false;          // generar en la nube (Modal) en vez de con ACE-Step en tu PC
    juce::String title, exclude;  // titulo (nombre del canal) y estilos que no quieres
    bool instrumental = false, autoDuration = false, maxMode = false;   // maxMode: la IA planifica la cancion (mas calidad)
    float weirdness = 30.0f, styleInfluence = 50.0f;                   // 0-100 (solo con maxMode)
    int versions = 1;                                                    // 1 o 2 versiones
    float variety = 50.0f;                                               // 0-100: cuanto cambian las versiones entre si
    juce::String sampleQuery;      // modo Sencillo: descripcion; la IA de canciones escribe estilo y letra
    juce::String referenceAudio;   // audio de referencia (toma su estilo y sonido)
    juce::String voiceId;          // voz entrenada del modulo de Voces que se pone al terminar ("" = la activa)
};

// Habla con el servidor local de SongForge (127.0.0.1:8765): lo enciende si hace falta y genera.
// Todos los callbacks llegan en el hilo de la interfaz.
class SongClient
{
public:
    SongClient();
    ~SongClient();

    bool isBusy() const { return state->busy.load(); }
    void generate (const SongRequest& req,
                   std::function<void (juce::String)> onStatus,
                   std::function<void (juce::Array<juce::File>, juce::String)> onDone);   // onDone: versiones generadas, error ("" = bien)

    // Separa un audio en voz/bateria/bajo/otros (Demucs). onDone: archivos (vocals, drums, bass, other) y error
    // model "voz_limpia": voz principal limpia (Roformer: sin instrumental, coros ni reverb) -> vocals, backing, other
    void separate (const juce::File& wav,
                   std::function<void (juce::String)> onStatus,
                   std::function<void (std::map<juce::String, juce::File>, juce::String)> onDone,
                   const juce::String& model = "htdemucs");

    // Cambio de voz (Seed-VC). 'reference' = muestra de la voz destino.
    struct VoiceOptions
    {
        juce::String checkpoint, config;     // modelo entrenado (vacio = modelo base)
        int semitones = 0;                   // transposicion
        int steps = 30;                      // calidad (mas pasos = mejor y mas lento)
        bool f0 = true;                      // true para voz cantada
        float formant = 0.0f;                // -50..50: voz mas madura (-) o mas juvenil (+)
    };
    void convertVoice (const juce::File& source, const juce::File& reference, const VoiceOptions& opt,
                       std::function<void (juce::String)> onStatus,
                       std::function<void (juce::File, juce::String)> onDone);

    // Texto a voz con las voces de Windows. onDone: archivo wav y error
    void speak (const juce::String& text, const juce::String& voiceName, int rate,
                std::function<void (juce::String)> onStatus,
                std::function<void (juce::File, juce::String)> onDone);
    // Dictado: pasa una grabacion corta a texto (Whisper en tu PC). onDone: texto y error
    void transcribe (const juce::File& wav, const juce::String& prompt,
                     std::function<void (juce::String)> onStatus,
                     std::function<void (juce::String, juce::String)> onDone);
    // Pillo Canta: voz cantada -> notas (+ letra en silabas). onDone: respuesta {notes:[{start,len,pitch,lyric}], text, note} y error
    void melody (const juce::File& wav, double bpm, bool lyrics,
                 std::function<void (juce::String)> onStatus,
                 std::function<void (juce::var, juce::String)> onDone);
    // Pillo Canta: notas + letra (json) -> voz guia cantada. onDone: wav y error
    void sing (const juce::String& json,
               std::function<void (juce::String)> onStatus,
               std::function<void (juce::File, juce::String)> onDone);
    // Lista de voces de Windows instaladas: "Nombre|es-ES"
    void ttsVoices (std::function<void (juce::StringArray)> onDone);

    // Entrenamiento de una voz (el servidor lo hace en segundo plano; se consulta con trainStatus)
    void startTraining (const juce::String& name, const juce::File& datasetDir, int steps, bool singing,
                        std::function<void (juce::String)> onStatus,
                        std::function<void (juce::String)> onDone,           // onDone: error ("" = arrancado)
                        bool cloud = false);                                 // true = en la nube (Modal), mas rapido
    void trainStatus (std::function<void (juce::var)> onDone);               // var vacio si no hay respuesta
    void stopTraining();

private:
    struct State
    {
        std::atomic<bool> busy { false }, helloSent { false };
    };
    std::shared_ptr<State> state;
    static juce::String ensureServer (State& st, const std::function<void (const juce::String&)>& say);
    // POST con reintento: si el servidor es una version vieja ("Not Found") lo reinicia y repite
    static bool callServer (State& st, const std::function<void (const juce::String&)>& say,
                            const juce::String& path, const juce::String& body, int timeoutMs, juce::var& reply);
};
