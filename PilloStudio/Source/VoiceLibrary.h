#pragma once
#include <juce_core/juce_core.h>

// Biblioteca de voces del usuario: ~/SongForge/voices/voices.json
//   "sample"  = voz a partir de una muestra limpia (cambio de voz al instante)
//   "trained" = voz entrenada (modelo propio, mejor parecido)
//   "training"= se esta entrenando ahora
struct VoiceModel
{
    juce::String id, name, kind = "sample", sample, checkpoint, config;
    bool singing = true;
    int pitch = 0, quality = 50;      // ajustes guardados con "Guardar cambios"
};

class VoiceLibrary
{
public:
    static juce::File folder()
    {
        auto f = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("voices");
        f.createDirectory();
        return f;
    }

    VoiceLibrary() { load(); }

    juce::Array<VoiceModel> voices;
    juce::String activeId;

    VoiceModel* find (const juce::String& id)
    {
        for (auto& v : voices) if (v.id == id) return &v;
        return nullptr;
    }
    VoiceModel* active()
    {
        if (auto* v = find (activeId)) return v;
        return nullptr;
    }

    VoiceModel& add (const juce::String& name, const juce::String& kind)
    {
        VoiceModel v;
        v.id = "v" + juce::String (juce::Time::currentTimeMillis());
        v.name = name;
        v.kind = kind;
        voices.add (v);
        if (activeId.isEmpty()) activeId = v.id;
        save();
        return voices.getReference (voices.size() - 1);
    }

    void remove (const juce::String& id)
    {
        for (int i = voices.size(); --i >= 0;)
            if (voices[i].id == id)
            {
                folder().getChildFile (id).deleteRecursively();
                voices.remove (i);
            }
        if (activeId == id) activeId = voices.isEmpty() ? juce::String() : voices[0].id;
        save();
    }

    void save() const
    {
        auto* root = new juce::DynamicObject();
        root->setProperty ("active", activeId);
        juce::Array<juce::var> arr;
        for (auto& v : voices)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", v.id);       o->setProperty ("name", v.name);
            o->setProperty ("kind", v.kind);   o->setProperty ("sample", v.sample);
            o->setProperty ("checkpoint", v.checkpoint); o->setProperty ("config", v.config);
            o->setProperty ("singing", v.singing);
            o->setProperty ("pitch", v.pitch);  o->setProperty ("quality", v.quality);
            arr.add (juce::var (o));
        }
        root->setProperty ("voices", arr);
        folder().getChildFile ("voices.json").replaceWithText (juce::JSON::toString (juce::var (root)));
    }

    void load()
    {
        voices.clear();
        const auto root = juce::JSON::parse (folder().getChildFile ("voices.json"));
        activeId = root["active"].toString();
        if (auto* arr = root["voices"].getArray())
            for (auto& o : *arr)
            {
                VoiceModel v;
                v.id = o["id"].toString();           v.name = o["name"].toString();
                v.kind = o["kind"].toString();       v.sample = o["sample"].toString();
                v.checkpoint = o["checkpoint"].toString(); v.config = o["config"].toString();
                v.singing = (bool) o.getProperty ("singing", true);
                v.pitch = (int) o.getProperty ("pitch", 0);  v.quality = (int) o.getProperty ("quality", 50);
                if (v.id.isNotEmpty()) voices.add (v);
            }
        if (find (activeId) == nullptr)
            activeId = voices.isEmpty() ? juce::String() : voices[0].id;
    }
};
