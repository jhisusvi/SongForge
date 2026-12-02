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
                   std::function<void (juce::File, juce::String)> onDone);   // onDone: archivo, error ("" = bien)

    // Separa un audio en voz/bateria/bajo/otros (Demucs). onDone: archivos (vocals, drums, bass, other) y error
    void separate (const juce::File& wav,
                   std::function<void (juce::String)> onStatus,
                   std::function<void (std::map<juce::String, juce::File>, juce::String)> onDone);

    // Cambia la voz de 'source' por la de 'reference' (Seed-VC). onDone: archivo resultante, error
    void convertVoice (const juce::File& source, const juce::File& reference,
                       std::function<void (juce::String)> onStatus,
                       std::function<void (juce::File, juce::String)> onDone);

private:
    struct State
    {
        std::atomic<bool> busy { false }, helloSent { false };
    };
    std::shared_ptr<State> state;
    static juce::String ensureServer (State& st, const std::function<void (const juce::String&)>& say);
};
