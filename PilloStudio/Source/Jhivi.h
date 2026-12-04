#pragma once
#include "Engine.h"
#include <vector>

// Jhivi (fase 1): entiende ordenes en espanol y mueve los controles del DAW.
// Mas adelante este "cerebro" se sustituye por un modelo de lenguaje local;
// las acciones sobre el DAW (volumen, reverb, grabar...) seguiran siendo las mismas.
class Jhivi
{
public:
    explicit Jhivi (Engine& e) : engine (e) {}

    // Ejecuta la orden y devuelve la respuesta de Jhivi.
    juce::String handle (const juce::String& text);
    void clearUndo() { undoStack.clear(); }
    void pushUndo() { undoStack.push_back (engine.takeSnapshot()); if (undoStack.size() > 30) undoStack.erase (undoStack.begin()); }

    std::function<void()> onChanged;        // la interfaz se actualiza (sliders, botones)
    std::function<void()> onStartRecord;
    // pide a la interfaz generar musica con IA (estilo, segundos); devuelve lo que Jhivi contesta
    std::function<juce::String (const juce::String& style, double seconds)> onGenerate;
    // mezcla y/o master automaticos; target = LUFS (ej. -14)
    std::function<juce::String (bool mix, bool master, double target)> onAutoMix;    // pide a la interfaz iniciar la grabacion

    // separa el canal indicado (indice) en voz/bateria/bajo/otros
    std::function<juce::String (int track)> onSeparate;
    // convierte el audio del canal en notas (piano roll)
    std::function<juce::String (int track)> onToMidi;
    // abre el piano roll de un canal de instrumento/MIDI
    std::function<juce::String (int track)> onOpenRoll;
    // crea una melodia (y acordes) en una tonalidad; rootPc 0..11 (Do=0)
    std::function<juce::String (int rootPc, bool minor, int bars, bool withChords)> onMelody;
    // pone una letra y un estilo en el panel de Generar cancion
    std::function<juce::String (const juce::String& style, const juce::String& lyrics)> onLyrics;
    // crea armonias: copias del canal subidas/bajadas los semitonos indicados, cada una en un canal nuevo
    std::function<juce::String (int track, std::vector<int> semitones)> onHarmonies;
    // cambia la voz de un canal por otra (conversion de voz)
    std::function<juce::String (int track)> onConvertVoice;

    // --- cerebro con modelo de lenguaje local ---
    bool lastUnderstood = true;                 // false si las reglas no entendieron la orden
    juce::String describeState() const;         // estado del DAW para el modelo
    // Ejecuta acciones en JSON (lista de objetos {"do": ...}); devuelve lo que se hizo, una linea por accion
    juce::String applyActions (const juce::var& actions);

private:
    int findTrack (const juce::StringArray& words, const juce::String& norm, bool& all) const;
    Engine& engine;
    std::vector<Engine::Snapshot> undoStack;
};
