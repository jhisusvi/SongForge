#include "LlmClient.h"

namespace
{
    const char* base = "http://127.0.0.1:11434";

    juce::String readConfig (const juce::String& key)
    {
        auto cfg = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                       .getChildFile ("SongForge").getChildFile ("config.ini");
        for (auto& line : juce::StringArray::fromLines (cfg.loadFileAsString()))
            if (line.startsWith (key + "="))
                return line.fromFirstOccurrenceOf ("=", false, false).trim();
        return {};
    }

    bool listModels (juce::String& out, int timeoutMs)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (timeoutMs);
        if (auto s = juce::URL (juce::String (base) + "/api/tags").createInputStream (opts))
        {
            out = s->readEntireStreamAsString();
            return true;
        }
        return false;
    }
}

void LlmClient::ask (const juce::String& system, const juce::String& user,
                     std::function<void (juce::String, juce::String)> onDone)
{
    bool expected = false;
    if (! busy->compare_exchange_strong (expected, true))
        return;

    auto flag = busy;
    juce::Thread::launch ([flag, system, user, onDone]
    {
        auto finish = [flag, onDone] (const juce::String& text, const juce::String& err)
        {
            flag->store (false);
            juce::MessageManager::callAsync ([onDone, text, err] { onDone (text, err); });
        };

        auto model = readConfig ("llm_model");
        if (model.isEmpty())
            model = "qwen2.5:3b";

        juce::String tags;
        if (! listModels (tags, 1000))
        {
            juce::ChildProcess p;      // si Ollama esta instalado pero apagado, lo enciendo
            if (! p.start ("cmd.exe /c ollama serve", 0))
            {
                finish ({}, "Ollama no esta instalado. Ejecuta Instalar_Cerebro.bat");
                return;
            }
            bool up = false;
            for (int i = 0; i < 25 && ! up; ++i)
            {
                juce::Thread::sleep (1000);
                up = listModels (tags, 1000);
            }
            if (! up)
            {
                finish ({}, "Ollama no arranco. Ejecuta Instalar_Cerebro.bat");
                return;
            }
        }
        const auto modelBase = model.upToFirstOccurrenceOf (":", false, false);
        bool have = false;
        const auto parsedTags = juce::JSON::parse (tags);
        const auto modelList = parsedTags["models"];
        if (auto* arr = modelList.getArray())
            for (auto& m : *arr)
            {
                const auto nm = m["name"].toString();
                if (nm == model || (! model.contains (":") && nm.startsWith (modelBase + ":")))
                    have = true;
            }
        if (! have)
        {
            finish ({}, "Falta el modelo " + model + ". Ejecuta Instalar_Cerebro.bat");
            return;
        }

        auto* body = new juce::DynamicObject();
        body->setProperty ("model", model);
        juce::Array<juce::var> msgs;
        auto addMsg = [&msgs] (const char* role, const juce::String& content)
        {
            auto* m = new juce::DynamicObject();
            m->setProperty ("role", juce::String (role));
            m->setProperty ("content", content);
            msgs.add (juce::var (m));
        };
        addMsg ("system", system);
        addMsg ("user", user);
        body->setProperty ("messages", msgs);
        body->setProperty ("stream", false);
        body->setProperty ("format", juce::String ("json"));
        body->setProperty ("keep_alive", juce::String ("1m"));      // libera la GPU pronto para ACE-Step
        auto* opt = new juce::DynamicObject();
        opt->setProperty ("temperature", 0.1);
        opt->setProperty ("num_ctx", 3072);
        opt->setProperty ("num_predict", 1400);
        body->setProperty ("options", juce::var (opt));

        juce::URL url = juce::URL (juce::String (base) + "/api/chat").withPOSTData (juce::JSON::toString (juce::var (body)));
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders ("Content-Type: application/json")
                           .withConnectionTimeoutMs (180 * 1000);
        if (auto stream = url.createInputStream (options))
        {
            auto reply = juce::JSON::parse (stream->readEntireStreamAsString());
            const auto content = reply["message"]["content"].toString();
            if (content.isNotEmpty())
                finish (content, {});
            else
                finish ({}, "Respuesta vacia del modelo: " + reply["error"].toString());
        }
        else
            finish ({}, "No pude hablar con Ollama.");
    });
}
