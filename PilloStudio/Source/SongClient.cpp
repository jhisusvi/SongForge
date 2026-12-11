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

    bool postJson (const juce::String& path, const juce::String& body, int timeoutMs, juce::var& reply)
    {
        juce::URL url = juce::URL ("http://127.0.0.1:8765" + path).withPOSTData (body);
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders ("Content-Type: application/json")
                           .withConnectionTimeoutMs (timeoutMs);
        if (auto stream = url.createInputStream (options))
        {
            reply = juce::JSON::parse (stream->readEntireStreamAsString());
            return true;
        }
        return false;
    }

    // Apaga solo el proceso que escucha en el puerto 8765 (el servidor viejo)
    void killServer()
    {
        juce::ChildProcess p;
        if (p.start ("powershell -NoProfile -Command \"Get-NetTCPConnection -LocalPort 8765 -State Listen -ErrorAction SilentlyContinue "
                     "| ForEach-Object { Stop-Process -Id $_.OwningProcess -Force }\"", 0))
            p.waitForProcessToFinish (15000);
        for (int i = 0; i < 20 && serverAlive (500); ++i)
            juce::Thread::sleep (500);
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
        obj->setProperty ("exclude", r.exclude);
        obj->setProperty ("other", juce::String());
        obj->setProperty ("duration", r.duration);
        obj->setProperty ("auto_duration", r.autoDuration);
        obj->setProperty ("vocal_gender", juce::String (genders[juce::jlimit (0, 2, r.vocal)]));
        obj->setProperty ("max_mode", r.maxMode);
        obj->setProperty ("weirdness", (double) r.weirdness);
        obj->setProperty ("style_influence", (double) r.styleInfluence);
        obj->setProperty ("versions", juce::jlimit (1, 2, r.versions));
        obj->setProperty ("instrumental", r.instrumental);
        obj->setProperty ("variety", (double) r.variety);
        obj->setProperty ("sample_query", r.sampleQuery);
        obj->setProperty ("reference_audio", r.referenceAudio);
        obj->setProperty ("cloud", r.cloud);
        return juce::JSON::toString (juce::var (obj));
    }
}

bool SongClient::callServer (State& st, const std::function<void (const juce::String&)>& say,
                             const juce::String& path, const juce::String& body, int timeoutMs, juce::var& reply)
{
    bool ok = postJson (path, body, timeoutMs, reply);
    if (ok && reply["detail"].toString() == "Not Found")
    {
        say ("El servidor era una version antigua; lo reinicio...");
        killServer();
        st.helloSent = false;
        if (ensureServer (st, say).isNotEmpty())
            return false;
        ok = postJson (path, body, timeoutMs, reply);
    }
    return ok;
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
                           std::function<void (std::map<juce::String, juce::File>, juce::String)> onDone,
                           const juce::String& model)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;

    auto st = state;
    juce::Thread::launch ([st, wav, onStatus, onDone, model]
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

        say (model == "voz_limpia"
                 ? juce::String::fromUTF8 ("Sacando la voz limpia (3 pasadas: voz, sin coros, sin reverb)... un par de minutos.")
                 : juce::String ("Separando las pistas... puede tardar uno o dos minutos."));
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("path", wav.getFullPathName());
        obj->setProperty ("model", model);
        juce::var reply;
        if (callServer (*st, say, "/separate", juce::JSON::toString (juce::var (obj)), 20 * 60 * 1000, reply))
        {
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

void SongClient::convertVoice (const juce::File& source, const juce::File& reference, const VoiceOptions& opt,
                               std::function<void (juce::String)> onStatus,
                               std::function<void (juce::File, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;

    auto st = state;
    juce::Thread::launch ([st, source, reference, opt, onStatus, onDone]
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
        obj->setProperty ("steps", opt.steps);
        obj->setProperty ("f0", opt.f0);
        obj->setProperty ("semitones", opt.semitones);
        obj->setProperty ("formant", (double) opt.formant);
        obj->setProperty ("checkpoint", opt.checkpoint);
        obj->setProperty ("config", opt.config);
        juce::var reply;
        if (callServer (*st, say, "/convert", juce::JSON::toString (juce::var (obj)), 60 * 60 * 1000, reply))
        {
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

void SongClient::melody (const juce::File& wav, double bpm, bool lyrics,
                         std::function<void (juce::String)> onStatus,
                         std::function<void (juce::var, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;
    auto st = state;
    juce::Thread::launch ([st, wav, bpm, lyrics, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m) { juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); }); };
        auto finish = [st, onDone] (const juce::var& v, const juce::String& err)
        {
            st->busy = false;
            juce::MessageManager::callAsync ([onDone, v, err] { onDone (v, err); });
        };
        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty()) { finish ({}, err); return; }
        say (lyrics ? juce::String::fromUTF8 ("Pasando la voz a notas y sacando la letra... (1-2 min)")
                    : juce::String::fromUTF8 ("Pasando la voz a notas..."));
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("path", wav.getFullPathName());
        obj->setProperty ("bpm", bpm);
        obj->setProperty ("lyrics", lyrics);
        juce::var reply;
        if (callServer (*st, say, "/melody", juce::JSON::toString (juce::var (obj)), 30 * 60 * 1000, reply))
        {
            if (reply["notes"].isArray()) finish (reply, {});
            else finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}

void SongClient::sing (const juce::String& json,
                       std::function<void (juce::String)> onStatus,
                       std::function<void (juce::File, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;
    auto st = state;
    juce::Thread::launch ([st, json, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m) { juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); }); };
        auto finish = [st, onDone] (const juce::File& f, const juce::String& err)
        {
            st->busy = false;
            juce::MessageManager::callAsync ([onDone, f, err] { onDone (f, err); });
        };
        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty()) { finish ({}, err); return; }
        say (juce::String::fromUTF8 ("Creando la voz gu\xc3\xad" "a cantada (s\xc3\xadlabas + melod\xc3\xad" "a)..."));
        juce::var reply;
        if (callServer (*st, say, "/sing", json, 30 * 60 * 1000, reply))
        {
            const auto path = reply["path"].toString();
            if (path.isNotEmpty())
            {
                if (reply["note"].toString().isNotEmpty()) say (reply["note"].toString().trim());
                finish (juce::File (path), {});
            }
            else finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}

void SongClient::speak (const juce::String& text, const juce::String& voiceName, int rate,
                        std::function<void (juce::String)> onStatus,
                        std::function<void (juce::File, juce::String)> onDone)
{
    bool expected = false;
    if (! state->busy.compare_exchange_strong (expected, true))
        return;
    auto st = state;
    juce::Thread::launch ([st, text, voiceName, rate, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m) { juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); }); };
        auto finish = [st, onDone] (const juce::File& f, const juce::String& err)
        {
            st->busy = false;
            juce::MessageManager::callAsync ([onDone, f, err] { onDone (f, err); });
        };
        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty()) { finish ({}, err); return; }
        say ("Generando la voz hablada...");
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("text", text);
        obj->setProperty ("voice", voiceName);
        obj->setProperty ("rate", rate);
        juce::var reply;
        if (callServer (*st, say, "/tts", juce::JSON::toString (juce::var (obj)), 5 * 60 * 1000, reply))
        {
            const auto path = reply["path"].toString();
            if (path.isNotEmpty()) finish (juce::File (path), {});
            else finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}

void SongClient::ttsVoices (std::function<void (juce::StringArray)> onDone)
{
    auto st = state;
    juce::Thread::launch ([st, onDone]
    {
        juce::StringArray out;
        const auto err = ensureServer (*st, [] (const juce::String&) {});
        if (err.isEmpty())
        {
            juce::var reply;
            if (callServer (*st, [] (const juce::String&) {}, "/tts_voices", "{}", 40000, reply))
                if (auto* arr = reply["voices"].getArray())
                    for (auto& v : *arr) out.add (v.toString());
        }
        juce::MessageManager::callAsync ([onDone, out] { onDone (out); });
    });
}

void SongClient::startTraining (const juce::String& name, const juce::File& datasetDir, int steps, bool singing,
                                std::function<void (juce::String)> onStatus,
                                std::function<void (juce::String)> onDone, bool cloud)
{
    auto st = state;
    juce::Thread::launch ([st, name, datasetDir, steps, singing, onStatus, onDone, cloud]
    {
        auto say = [onStatus] (const juce::String& m)
        {
            juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); });
        };
        auto finish = [onDone] (const juce::String& err)
        {
            juce::MessageManager::callAsync ([onDone, err] { onDone (err); });
        };
        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty())
        {
            finish (err);
            return;
        }
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("name", name);
        obj->setProperty ("dataset", datasetDir.getFullPathName());
        obj->setProperty ("steps", steps);
        obj->setProperty ("singing", singing);
        obj->setProperty ("cloud", cloud);
        juce::var reply;
        if (callServer (*st, say, "/train", juce::JSON::toString (juce::var (obj)), 60 * 1000, reply))
            finish (reply["started"].toString() == "1" || (bool) reply["started"] ? juce::String()
                                                                                 : "Error del servidor: " + reply["detail"].toString());
        else
            finish ("No pude hablar con el servidor local.");
    });
}

void SongClient::trainStatus (std::function<void (juce::var)> onDone)
{
    juce::Thread::launch ([onDone]
    {
        juce::var reply;
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (3000);
        if (auto s = juce::URL ("http://127.0.0.1:8765/train_status").createInputStream (opts))
            reply = juce::JSON::parse (s->readEntireStreamAsString());
        juce::MessageManager::callAsync ([onDone, reply] { onDone (reply); });
    });
}

void SongClient::stopTraining()
{
    juce::Thread::launch ([] { juce::var r; postJson ("/train_stop", "{}", 5000, r); });
}

void SongClient::generate (const SongRequest& req,
                           std::function<void (juce::String)> onStatus,
                           std::function<void (juce::Array<juce::File>, juce::String)> onDone)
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
        auto finish = [st, onDone] (const juce::Array<juce::File>& f, const juce::String& err)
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
                           .withConnectionTimeoutMs (45 * 60 * 1000);    // la primera vez en la nube descarga los modelos

        if (auto stream = url.createInputStream (options))
        {
            auto reply = juce::JSON::parse (stream->readEntireStreamAsString());
            juce::Array<juce::File> files;
            if (auto* arr = reply["paths"].getArray())
                for (auto& p : *arr) files.add (juce::File (p.toString()));
            if (files.isEmpty() && reply["path"].toString().isNotEmpty()) files.add (juce::File (reply["path"].toString()));
            if (! files.isEmpty())
                finish (files, {});
            else
                finish ({}, "Error del servidor: " + reply["detail"].toString());
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}

void SongClient::transcribe (const juce::File& wav, const juce::String& prompt,
                             std::function<void (juce::String)> onStatus,
                             std::function<void (juce::String, juce::String)> onDone)
{
    // no usa el indicador de "ocupado": se puede dictar mientras se genera una cancion
    auto st = state;
    juce::Thread::launch ([st, wav, prompt, onStatus, onDone]
    {
        auto say = [onStatus] (const juce::String& m) { juce::MessageManager::callAsync ([onStatus, m] { onStatus (m); }); };
        auto finish = [onDone] (const juce::String& text, const juce::String& err)
        {
            juce::MessageManager::callAsync ([onDone, text, err] { onDone (text, err); });
        };
        const auto err = ensureServer (*st, say);
        if (err.isNotEmpty()) { finish ({}, err); return; }
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("path", wav.getFullPathName());
        obj->setProperty ("lang", juce::String ("es"));
        obj->setProperty ("prompt", prompt);
        juce::var reply;
        if (callServer (*st, say, "/stt", juce::JSON::toString (juce::var (obj)), 3 * 60 * 1000, reply))
        {
            if (reply.hasProperty ("text")) finish (reply["text"].toString().trim(), {});
            else finish ({}, reply["detail"].toString().isNotEmpty() ? reply["detail"].toString() : juce::String ("Respuesta rara del servidor."));
        }
        else
            finish ({}, "No pude hablar con el servidor local.");
    });
}
