#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

// Procesador de audio: guarda el audio generado y lo reproduce (vista previa).
// La generación con IA NO ocurre aquí: se pide a un servidor local (server/server.py).
class SongForgeProcessor : public juce::AudioProcessor
{
public:
    SongForgeProcessor();
    ~SongForgeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SongForge"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Carga un WAV generado, lo remuestrea a la frecuencia del host y prepara la reproducción.
    void loadAudioFile (const juce::File& file);
    void play()  { readPos = 0; playing = true; }
    void stop()  { playing = false; }

    // Datos del formulario (se guardan con el proyecto de FL Studio)
    juce::String style, lyrics, exclude, other;
    double duration = 60.0;
    bool autoDuration = false;
    int vocalGender = 0;            // 0 = auto, 1 = hombre, 2 = mujer
    bool maxMode = false;
    double weirdness = 30.0;        // 0-100
    double styleInfluence = 50.0;   // 0-100
    juce::File lastFile;

    // Arranque automatico del servidor local (SongForge + ACE-Step), sin ventanas.
    // 0 = sin iniciar, 1 = iniciando, 2 = listo, 3 = fallo
    void ensureServer();
    int getServerPhase() const        { return server->phase.load(); }
    juce::String getServerMessage() const
    {
        const juce::ScopedLock sl (server->lock);
        return server->message;
    }

private:
    struct ServerState
    {
        std::atomic<int> phase { 0 };
        std::atomic<bool> helloSent { false };
        juce::CriticalSection lock;
        juce::String message;
    };
    std::shared_ptr<ServerState> server = std::make_shared<ServerState>();

    juce::AudioFormatManager formats;
    juce::AudioBuffer<float> clip;
    juce::CriticalSection clipLock;
    std::atomic<bool> playing { false };
    int readPos = 0;
    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongForgeProcessor)
};
