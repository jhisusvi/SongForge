#pragma once
// Actualizaciones de Pillo Studio: consulta la ultima version publicada en GitHub (release "pillo-latest"),
// descarga el instalador y lo ejecuta en silencio.
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <regex>

#ifndef PILLO_VERSION
 #define PILLO_VERSION "0.0.0"
#endif

namespace updater
{
    struct Settings { juce::String repo, token; };
    struct Info
    {
        bool ok = false, newer = false;
        juce::String version, url, assetName, error, pageUrl;
    };

    inline juce::File settingsFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PilloStudio").getChildFile ("update.json");
    }
    inline Settings load()
    {
        Settings s;
        const auto v = juce::JSON::parse (settingsFile());
        s.repo = v.getProperty ("repo", "").toString().trim();
        s.token = v.getProperty ("token", "").toString().trim();
        return s;
    }
    inline void save (const Settings& s)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("repo", s.repo);
        o->setProperty ("token", s.token);
        settingsFile().getParentDirectory().createDirectory();
        settingsFile().replaceWithText (juce::JSON::toString (juce::var (o)));
    }
    // "usuario/repo" a partir de lo que pegue el usuario (acepta la URL completa)
    inline juce::String normaliseRepo (juce::String t)
    {
        t = t.trim().replace ("https://github.com/", "").replace ("http://github.com/", "").trimCharactersAtEnd ("/");
        if (t.endsWithIgnoreCase (".git")) t = t.dropLastCharacters (4);
        return t.containsChar ('/') ? t : juce::String();
    }
    inline int compareVersions (const juce::String& a, const juce::String& b)
    {
        auto pa = juce::StringArray::fromTokens (a, ".", ""), pb = juce::StringArray::fromTokens (b, ".", "");
        for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
        {
            const int x = i < pa.size() ? pa[i].getIntValue() : 0, y = i < pb.size() ? pb[i].getIntValue() : 0;
            if (x != y) return x < y ? -1 : 1;
        }
        return 0;
    }
    inline juce::String headers (const Settings& s, const char* accept)
    {
        juce::String h = juce::String ("Accept: ") + accept + "\r\nUser-Agent: PilloStudio\r\n";
        if (s.token.isNotEmpty()) h += "Authorization: Bearer " + s.token + "\r\n";
        return h;
    }

    // Consulta en un hilo; el callback llega en el hilo de la interfaz.
    inline void check (Settings s, std::function<void (Info)> done)
    {
        juce::Thread::launch ([s, done]
        {
            Info info;
            int status = 0;
            juce::URL u ("https://api.github.com/repos/" + s.repo + "/releases/tags/pillo-latest");
            auto stream = u.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                   .withExtraHeaders (headers (s, "application/vnd.github+json"))
                                                   .withConnectionTimeoutMs (10000)
                                                   .withStatusCode (&status));
            if (stream == nullptr)
                info.error = "No pude conectar con GitHub. Revisa tu internet.";
            else if (status == 404)
                info.error = "No encontre la version publicada. Comprueba el nombre del repositorio (usuario/nombre). "
                             "Si el repositorio es privado, escribe tambien un token de acceso.";
            else if (status != 200)
                info.error = "GitHub respondio con el codigo " + juce::String (status) + ".";
            else
            {
                const auto v = juce::JSON::parse (stream->readEntireStreamAsString());
                const std::string name = v.getProperty ("name", "").toString().toStdString();
                std::smatch m;
                if (std::regex_search (name, m, std::regex ("([0-9]+\\.[0-9]+(\\.[0-9]+)?)")))
                    info.version = juce::String (m[1].str());
                info.pageUrl = v.getProperty ("html_url", "").toString();
                if (auto* assets = v.getProperty ("assets", {}).getArray())
                    for (auto& a : *assets)
                        if (a.getProperty ("name", "").toString().endsWithIgnoreCase (".exe"))
                        {
                            info.assetName = a.getProperty ("name", "").toString();
                            info.url = s.token.isNotEmpty() ? a.getProperty ("url", "").toString()
                                                            : a.getProperty ("browser_download_url", "").toString();
                            break;
                        }
                if (info.version.isEmpty() || info.url.isEmpty())
                    info.error = "La version publicada no tiene instalador todavia.";
                else
                {
                    info.ok = true;
                    info.newer = compareVersions (PILLO_VERSION, info.version) < 0;
                }
            }
            juce::MessageManager::callAsync ([done, info] { done (info); });
        });
    }

    // Descarga el instalador en un hilo. onDone: archivo y error ("" = bien)
    inline void download (Settings s, Info info, std::function<void (juce::String)> onProgress,
                          std::function<void (juce::File, juce::String)> onDone)
    {
        juce::Thread::launch ([s, info, onProgress, onDone]
        {
            auto finish = [onDone] (juce::File f, juce::String err)
            {
                juce::MessageManager::callAsync ([onDone, f, err] { onDone (f, err); });
            };
            int status = 0;
            juce::URL u (info.url);
            auto stream = u.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                   .withExtraHeaders (headers (s, "application/octet-stream"))
                                                   .withConnectionTimeoutMs (15000)
                                                   .withNumRedirectsToFollow (6)
                                                   .withStatusCode (&status));
            if (stream == nullptr || (status != 0 && status != 200))
            {
                finish ({}, "No pude descargar el instalador (codigo " + juce::String (status) + ").");
                return;
            }
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PilloStudioUpdate");
            dir.createDirectory();
            const auto file = dir.getChildFile (info.assetName.isNotEmpty() ? info.assetName : juce::String ("PilloStudio-Setup.exe"));
            file.deleteFile();
            juce::FileOutputStream out (file);
            if (! out.openedOk()) { finish ({}, "No pude escribir el instalador en la carpeta temporal."); return; }
            const juce::int64 total = stream->getTotalLength();
            juce::int64 got = 0, lastReport = 0;
            char buf[65536];
            while (! stream->isExhausted())
            {
                const int n = stream->read (buf, (int) sizeof (buf));
                if (n <= 0) break;
                out.write (buf, (size_t) n);
                got += n;
                if (got - lastReport > 512 * 1024)
                {
                    lastReport = got;
                    const juce::String msg = total > 0 ? "Descargando actualizacion: " + juce::String ((int) (got * 100 / total)) + " %"
                                                       : "Descargando actualizacion: " + juce::String (got / 1048576) + " MB";
                    juce::MessageManager::callAsync ([onProgress, msg] { onProgress (msg); });
                }
            }
            out.flush();
            if (got < 100000 || (total > 0 && got < total))
            {
                finish ({}, "La descarga se corto. Vuelve a intentarlo.");
                return;
            }
            finish (file, {});
        });
    }
}
