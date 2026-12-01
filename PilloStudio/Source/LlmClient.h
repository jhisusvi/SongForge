#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include <functional>

// Habla con Ollama (modelo de lenguaje local, 127.0.0.1:11434). Los callbacks llegan en el hilo de la interfaz.
class LlmClient
{
public:
    bool isBusy() const { return busy->load(); }
    // Pide una respuesta en JSON. onDone: texto del modelo, error ("" = bien)
    void ask (const juce::String& system, const juce::String& user,
              std::function<void (juce::String, juce::String)> onDone);
private:
    std::shared_ptr<std::atomic<bool>> busy = std::make_shared<std::atomic<bool>> (false);
};
