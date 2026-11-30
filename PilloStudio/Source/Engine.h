#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>

// Una pista: audio estereo en memoria + controles de mezcla.
struct Track
{
    juce::String name;
    juce::AudioBuffer<float> clip;          // 2 canales, a la frecuencia del dispositivo
    std::atomic<int>   length { 0 };        // muestras con audio
    std::atomic<float> gainDb { 0.0f };
    std::atomic<bool>  mute   { false };
    std::atomic<float> reverb { 0.0f };     // 0..1
    std::atomic<bool>  armed  { false };    // lista para grabar
    juce::Reverb verb;
    float lastWet = -1.0f;
    juce::CriticalSection lock;             // protege 'clip' al reemplazarlo
};

// Motor de audio: reproduce, graba y mezcla las pistas.
class Engine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int numTracks = 4;
    static constexpr double maxRecordSeconds = 240.0;

    Engine();
    ~Engine() override;

    juce::String init();                    // devuelve "" si todo va bien
    juce::AudioDeviceManager& getDeviceManager() { return dm; }

    void play()   { playing = true; }
    void stop()   { playing = false; recording = false; }
    void rewind() { pos = 0; }
    bool startRecording();                  // false si no hay pista armada
    bool isPlaying() const   { return playing.load(); }
    bool isRecording() const { return recording.load(); }
    double getSampleRate() const { return sampleRate; }
    double getPositionSeconds() const { return (double) pos.load() / sampleRate; }
    void setPositionFraction (double seconds) { pos = (juce::int64) (seconds * sampleRate); }
    double getLongestSeconds() const;

    bool importFile (int trackIndex, const juce::File& file);
    bool exportMix (const juce::File& file);
    void clearTrack (int trackIndex);

    std::array<Track, numTracks> tracks;
    std::atomic<double> bpm { 120.0 };

    // IA / UI: instantanea de los controles para poder deshacer
    struct Snapshot { float gain[numTracks]; bool mute[numTracks]; float reverb[numTracks]; double bpm; };
    Snapshot takeSnapshot() const;
    void restoreSnapshot (const Snapshot&);

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                           float* const* out, int numOut, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}

private:
    void mixBlock (float* outL, float* outR, int n, juce::int64 start);

    juce::AudioDeviceManager dm;
    juce::AudioFormatManager formats;
    juce::AudioBuffer<float> scratch { 2, 16384 };
    std::atomic<bool> playing { false }, recording { false };
    std::atomic<juce::int64> pos { 0 };
    double sampleRate = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};
