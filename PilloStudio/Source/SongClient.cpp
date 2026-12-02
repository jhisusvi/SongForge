#include "SongClient.h"

namespace
{
    bool serverAlive (int timeoutMs)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (timeoutMs);
        if (auto s = juce::URL ("http://127.0.0.1:8765/health").createInputStream (opts))
            return s->readEntireStreamAsString().contains ("ok");
        return false;
    }

    void postEmpty (const char* path, int timeoutMs)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                        .withConnectionTimeoutMs (timeoutMs);
        auto s = juce::URL (juce::String ("http://127.0.0.1:8765") + path).withPOSTData ("{}").createInputStream (opts);
        if (s != nullptr)
            s->readEntireStreamAsString();
    }

    juce::String readConfig (const juce::String& key)
    {
        auto cfg = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                       .getChildFile ("SongForge").getChildFile ("config.ini");
        for (auto& line : juce::StringArray::fromLines (cfg.loadFileAsString()))
            if (line.startsWith (key + "="))
                return line.fromFirstOccurrenceOf ("=", false, false).trim();
        return {};
    }

    juce::String buildBody (const SongRequest& r)
    {
        static const char* genders[] = { "auto", "male", "female" };
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("style", r.style);
        obj->setProperty ("lyrics", r.lyrics);
        obj->setProperty ("exclude", juce::String());
        obj->setProperty ("other", juce::String());
        obj->setProperty ("duration", r.duration);
        obj->setProperty ("auto_duration", false);
        obj->setProperty ("vocal_gender", juce::String (genders[juce::jlimit (0, 2, r.vocal)]));
        obj->setProperty ("max_mode", false);
        obj->setProperty ("weirdness", 30.0);
        obj->setProperty ("style_influence", 50.0);
        return juce::JSON::toString (juce::var (obj));
    }
}

SongClient::SongClient() : state (std::make_shared<State>()) {}

SongClient::~SongClient()
{
    // Avisa al servidor: si no queda ningun cliente, se apaga solo (junto a ACE-Step).
    if (state->helloSent.exchange (false))
        postEmpty ("/bye", 1500);
}

juce::String SongClient::ensureServer (State& st, const std::function<void (const juce::String&)>& say)
{
    if (! serverAlive (1000))
    {
        say ("Encendiendo el servidor de IA...");
        const auto dir = readConfig ("server_dir");
        const auto bat = juce::File (dir).getChildFile ("Arrancar_Servidor.bat");
        if (dir.isEmpty() || ! bat.existsAsFile())
            return "Falta configurar SongForge: ejecuta Instalar_Autoarranque.bat (o enciende el servidor a mano).";
        juce::ChildProcess process;
        process.start ("cmd.exe /c \"\"" + bat.getFullPathName() + "\"\"", 0);

        bool up = false;
        for (int i = 0; i < 90 && ! up; ++i)
        {
            juce::Thread::sleep (1000);
            up = serverAlive (1000);
        }
        if (! up)
            return "El servidor no arranco. Revisa ~/SongForge/server.log";
    }
    if (! st.helloSent.exchange (true))
        postEmpty ("/hello", 2000);
    return {};
}

void SongClient::separate (const juce::File& wav,
                           std::function<void (juce::String)> onStatus,
                           std::function<void (std::map<juce::String, juce::File>, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;

    auto st = state;
    juce::Thread::launch ([st, wav, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m)
        {
            juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); });
        };
        auto finish = [st, onDone] (std::map<juce::String, juce::File> files, const juce::String& err)
        {
            st->busy = false;
            juce::MessageManager::callAsync ([onDone, files, err] { onDone (files, err); });
        };

        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty())
        {
            finish ({}, err);
            return;
        }

        say ("Separando las pistas... puede tardar uno o dos minutos.");
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("path", wav.getFullPathName());
        obj->setProperty ("model", juce::String ("htdemucs"));
        juce::URL url = juce::URL ("http://127.0.0.1:8765/separate").withPOSTData (juce::JSON::toString (juce::var (obj)));
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders ("Content-Type: application/json")
                           .withConnectionTimeoutMs (20 * 60 * 1000);
        if (auto stream = url.createInputStream (options))
        {
            auto reply = juce::JSON::parse (stream->readEntireStreamAsString());
            std::map<juce::String, juce::File> files;
            if (auto* d = reply["stems"].getDynamicObject())
                for (auto& p : d->getProperties())
                    files[p.name.toString()] = juce::File (p.value.toString());
            if (! files.empty())
                finish (files, {});
            else
                finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}

void SongClient::convertVoice (const juce::File& source, const juce::File& reference,
                               std::function<void (juce::String)> onStatus,
                               std::function<void (juce::File, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;

    auto st = state;
    juce::Thread::launch ([st, source, reference, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m)
        {
            juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); });
        };
        auto finish = [st, onDone] (const juce::File& f, const juce::String& err)
        {
            st->busy = false;
            juce::MessageManager::callAsync ([onDone, f, err] { onDone (f, err); });
        };

        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty())
        {
            finish ({}, err);
            return;
        }
        say ("Cambiando la voz... la primera vez descarga modelos y puede tardar bastante.");
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("source", source.getFullPathName());
        obj->setProperty ("target", reference.getFullPathName());
        obj->setProperty ("steps", 30);
        obj->setProperty ("f0", true);
        juce::URL url = juce::URL ("http://127.0.0.1:8765/convert").withPOSTData (juce::JSON::toString (juce::var (obj)));
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders ("Content-Type: application/json")
                           .withConnectionTimeoutMs (60 * 60 * 1000);
        if (auto stream = url.createInputStream (options))
        {
            auto reply = juce::JSON::parse (stream->readEntireStreamAsString());
            const auto path = reply["path"].toString();
            if (path.isNotEmpty())
                finish (juce::File (path), {});
            else
                finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}

void SongClient::generate (const SongRequest& req,
                           std::function<void (juce::String)> onStatus,
                           std::function<void (juce::File, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;

    auto st = state;
    juce::Thread::launch ([st, req, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m)
        {
            juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); });
        };
        auto finish = [st, onDone] (const juce::File& f, const juce::String& err)
        {
            st->busy = false;
            juce::MessageManager::callAsync ([onDone, f, err] { onDone (f, err); });
        };

        {
            const auto err = ensureServer (*st, say);
            if (err.isNotEmpty())
            {
                finish ({}, err);
                return;
            }
        }

        say ("Generando la cancion... puede tardar unos minutos.");
        juce::URL url = juce::URL ("http://127.0.0.1:8765/generate").withPOSTData (buildBody (req));
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders ("Content-Type: application/json")
                           .withConnectionTimeoutMs (15 * 60 * 1000);

        if (auto stream = url.createInputStream (options))
        {
            auto reply = juce::JSON::parse (stream->readEntireStreamAsString());
            const auto path = reply["path"].toString();
            if (path.isNotEmpty())
                finish (juce::File (path), {});
            else
                finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}
