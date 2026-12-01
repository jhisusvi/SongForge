#include "Jhivi.h"

namespace
{
    juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

    juce::String normalise (juce::String s)
    {
        s = s.toLowerCase();
        const char* from[] = { "\xc3\xa1", "\xc3\xa9", "\xc3\xad", "\xc3\xb3", "\xc3\xba", "\xc3\xbc", "\xc3\xb1" };
        const char* to[]   = { "a", "e", "i", "o", "u", "u", "n" };
        for (int i = 0; i < 7; ++i)
            s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
        return s;
    }
}

int Jhivi::findTrack (const juce::StringArray& words, const juce::String& norm, bool& all) const
{
    all = norm.contains ("todo") || norm.contains ("todas") || norm.contains ("las pistas");
    if (all)
        return -1;

    // por el nombre que le hayas puesto al canal
    for (int i = 0; i < engine.getNumTracks(); ++i)
    {
        const auto nm = normalise (engine.tracks[(size_t) i].name).trim();
        if (nm.length() >= 3 && norm.contains (nm))
            return i;
    }

    for (int i = 0; i < words.size(); ++i)
        if ((words[i] == "pista" || words[i] == "track" || words[i] == "canal") && i + 1 < words.size())
        {
            const int n = words[i + 1].getIntValue();
            if (n >= 1 && n <= engine.getNumTracks())
                return n - 1;
        }

    if (norm.contains ("voz") || norm.contains ("cantante") || norm.contains ("vocal")) return 0;
    if (norm.contains ("instrumental") || norm.contains ("base") || norm.contains ("beat")) return 1;
    if (norm.contains ("coro")) return 2;
    if (norm.contains ("extra")) return 3;
    return -1;
}

juce::String Jhivi::handle (const juce::String& text)
{
    const juce::String n = normalise (text.trim());
    const auto words = juce::StringArray::fromTokens (n, U(" ,.;:!?\xc2\xbf\xc2\xa1"), "");
    auto has = [&] (const char* w) { return words.contains (juce::String (w)); };
    auto sub = [&] (const char* s) { return n.contains (s); };

    bool all = false;
    int target = findTrack (words, n, all);
    auto name = [&] (int i) { return engine.tracks[(size_t) i].name; };
    auto forTargets = [&] (auto&& fn, int fallback)
    {
        if (all) { for (int i = 0; i < engine.getNumTracks(); ++i) fn (i); return juce::String ("todas las pistas"); }
        const int i = target >= 0 ? target : fallback;
        fn (i);
        return name (i);
    };

    if (n.isEmpty())
        return U("Dime qu\xc3\xa9 quieres hacer. Por ejemplo: \"sube la voz\" o \"m\xc3\xa1s reverb a la voz\".");

    // --- deshacer ---
    if (sub ("deshac"))
    {
        if (undoStack.empty())
            return "No hay nada que deshacer.";
        engine.restoreSnapshot (undoStack.back());
        undoStack.pop_back();
        if (onChanged) onChanged();
        return U("Hecho, deshice el \xc3\xbaltimo cambio.");
    }

    // --- separar pistas (stems) ---
    if (onSeparate && (sub ("separa") || sub ("stems") || sub ("extrae la voz") || sub ("saca la voz") || sub ("aisla")))
    {
        int t = target;
        if (t < 0)
            for (int i = engine.getNumTracks() - 1; i >= 0; --i)
                if (engine.tracks[(size_t) i].length.load() > 0 && ! engine.tracks[(size_t) i].isInstrument.load()) { t = i; break; }
        if (t < 0)
            return U ("No hay ning\xc3\xban canal con audio para separar.");
        return onSeparate (t);
    }

    // --- mezcla / master automaticos ---
    if (onAutoMix && (sub ("mezcla automatica") || sub ("automezcla") || sub ("auto mezcla") || sub ("mezcla y master")
                      || sub ("mezcla profesional") || sub ("masteriza") || sub ("master automatico") || sub ("mastering")))
    {
        const bool mix = sub ("mezcl");
        const bool master = ! (sub ("sin master") || sub ("solo la mezcla") || sub ("solo mezcla"));
        double target = -14.0;
        for (int i = 0; i < words.size(); ++i)
        {
            const int v = words[i].getIntValue();
            if (v <= -5 && v >= -30) target = v;
            if (words[i] == "menos" && i + 1 < words.size())
            {
                const int m = words[i + 1].getIntValue();
                if (m >= 5 && m <= 30) target = -m;
            }
        }
        return onAutoMix (mix, master, target);
    }

    // --- mezcla rapida ---
    if (sub ("mezcla rapida") || sub ("mezcla basica") || sub ("mezclalo"))
    {
        if (engine.getNumTracks() < 3)
            return U ("Necesito al menos 3 canales para la mezcla r\xc3\xa1pida.");
        pushUndo();
        engine.tracks[0].gainDb = 0.0f;  engine.tracks[0].reverb = 0.15f;  engine.tracks[0].mute = false;
        engine.tracks[1].gainDb = -4.0f; engine.tracks[1].reverb = 0.0f;   engine.tracks[1].mute = false;
        engine.tracks[2].gainDb = -3.0f; engine.tracks[2].reverb = 0.25f;  engine.tracks[2].mute = false;
        if (onChanged) onChanged();
        return U("Mezcla r\xc3\xa1pida lista: voz al frente con un poco de reverb, instrumental 4 dB m\xc3\xa1s baja y coros con m\xc3\xa1s ambiente. Dime si quieres ajustar algo.");
    }

    // --- nuevo canal ---
    if (sub ("nueva pista") || sub ("nuevo canal") || sub ("otra pista") || sub ("otro canal")
        || sub ("agrega una pista") || sub ("agrega un canal") || sub ("anade una pista") || sub ("anade un canal")
        || sub ("crea una pista") || sub ("crea un canal"))
    {
        if (! engine.addTrack())
            return U ("Ya tienes el m\xc3\xa1ximo de canales (") + juce::String (Engine::maxTracks) + ").";
        if (onChanged) onChanged();
        return U ("Listo, a\xc3\xb1" "adi el canal \"") + engine.tracks[(size_t) engine.getNumTracks() - 1].name + "\".";
    }

    // --- generar musica con IA ---
    {
        static const char* verbs[] = { "hazme", "haz", "genera", "generame", "crea", "creame", "componme", "compon", "quiero", "necesito", "dame" };
        static const char* fillers[] = { "hazme", "haz", "genera", "generame", "crea", "creame", "componme", "compon", "quiero",
                                         "necesito", "dame", "me", "un", "una", "uno", "unos", "unas", "por", "favor", "que", "suene", "como" };
        bool starts = false;
        for (auto* v : verbs) starts = starts || (words.size() > 0 && words[0] == v);
        const bool music = has ("cancion") || has ("beat") || has ("instrumental") || has ("tema") || has ("musica")
                           || has ("base") || has ("ritmo") || has ("melodia") || has ("rola");
        const bool mixing = sub ("mezcla") || sub ("volumen") || sub ("reverb") || sub ("sube") || sub ("baja")
                            || sub ("fuerte") || sub ("suave") || sub ("silencia") || sub ("pista") || sub ("canal");
        if (starts && music && ! mixing && onGenerate)
        {
            auto toks = juce::StringArray::fromTokens (text.trim(), " ", "");
            toks.removeEmptyStrings();
            while (toks.size() > 0)
            {
                bool drop = false;
                for (auto* f : fillers) drop = drop || normalise (toks[0]) == f;
                if (! drop) break;
                toks.remove (0);
            }
            double secs = 60.0;
            for (int i = 0; i + 1 < words.size(); ++i)
            {
                const int num = words[i].getIntValue();
                if (num > 0 && words[i + 1].startsWith ("seg")) secs = num;
                if (num > 0 && words[i + 1].startsWith ("min")) secs = num * 60.0;
            }
            secs = juce::jlimit (10.0, 240.0, secs);
            auto style = toks.joinIntoString (" ").trim();
            if (style.isEmpty())
                return U ("\xc2\xbf" "De qu\xc3\xa9 estilo la quieres? Por ejemplo: \"hazme un beat de hiphop 80s\".");
            const bool wantsVoice = sub ("con voz") || sub ("con letra") || sub ("cantada") || sub ("cantante");
            if (! wantsVoice && (has ("beat") || has ("instrumental") || has ("base") || has ("ritmo") || has ("melodia")))
                style += ", instrumental";
            return onGenerate (style, secs);
        }
    }

    // --- solo ---
    if (has ("solo") && (sub ("quita") || sub ("desactiva") || sub ("sin solo") || sub ("apaga")))
    {
        for (auto& t : engine.tracks) t.solo = false;
        if (onChanged) onChanged();
        return U ("Solo desactivado, se oye todo.");
    }
    if (has ("solo") && (target >= 0 || sub ("solo la") || sub ("solo el") || sub ("solo en") || sub ("solo a")))
    {
        const int i = target >= 0 ? target : 0;
        for (auto& t : engine.tracks) t.solo = false;
        engine.tracks[(size_t) i].solo = true;
        if (onChanged) onChanged();
        return "Solo en \"" + engine.tracks[(size_t) i].name + U ("\". Dime \"quita el solo\" para volver a o\xc3\xadr todo.");
    }

    // --- silenciar / activar ---
    if (sub ("desmut") || sub ("unmute") || sub ("quita el silencio") || has ("activa") || has ("activar"))
    {
        pushUndo();
        auto who = forTargets ([&] (int i) { engine.tracks[(size_t) i].mute = false; }, 0);
        if (onChanged) onChanged();
        return "Activado: " + who + ".";
    }
    if (sub ("silenci") || has ("mute") || has ("mutea"))
    {
        pushUndo();
        auto who = forTargets ([&] (int i) { engine.tracks[(size_t) i].mute = true; }, 0);
        if (onChanged) onChanged();
        return "Silenciado: " + who + ".";
    }

    // --- transporte ---
    if (sub ("grab"))
    {
        const int i = target >= 0 ? target : 0;
        for (auto& t : engine.tracks) t.armed = false;
        engine.tracks[(size_t) i].armed = true;
        if (onChanged) onChanged();
        if (onStartRecord) onStartRecord();
        return "Grabando en \"" + name (i) + U("\". P\xc3\xa1rame con \"stop\" cuando termines.");
    }
    if (sub ("stop") || sub ("deten") || sub ("alto") || sub ("pausa") || (has ("para") && words.size() <= 2))
    {
        engine.stop();
        if (onChanged) onChanged();
        return "Parado.";
    }
    if (sub ("principio") || sub ("inicio") || sub ("rebobin") || sub ("desde el cero"))
    {
        engine.rewind();
        if (onChanged) onChanged();
        return U("Volv\xc3\xad al principio.");
    }
    if (sub ("reproduc") || has ("play") || sub ("dale play") || sub ("ponlo") || sub ("escuch"))
    {
        engine.play();
        if (onChanged) onChanged();
        return "Reproduciendo.";
    }

    // --- tempo ---
    if (sub ("bpm") || sub ("tempo"))
    {
        int value = 0;
        for (auto& w : words)
            if (w.containsOnly ("0123456789") && w.getIntValue() >= 40 && w.getIntValue() <= 300)
                value = w.getIntValue();
        if (value == 0)
            return U("\xc2\xbf" "A cu\xc3\xa1ntos BPM? Por ejemplo: \"pon 95 bpm\".");
        pushUndo();
        engine.bpm = value;
        if (onChanged) onChanged();
        return "Tempo a " + juce::String (value) + " BPM.";
    }

    // --- metronomo ---
    if (sub ("metron"))
    {
        const bool off = sub ("apaga") || sub ("quita") || sub ("desactiva") || sub ("sin metron") || sub ("para el");
        engine.metronome = ! off;
        if (onChanged) onChanged();
        return engine.metronome.load() ? U("Metr\xc3\xb3nomo activado.") : U("Metr\xc3\xb3nomo apagado.");
    }

    // --- reverb ---
    if (sub ("reverb") || sub ("ambiente") || sub ("eco"))
    {
        pushUndo();
        const bool remove = sub ("sin reverb") || sub ("quita") || sub ("elimina");
        const bool less = sub ("menos") || has ("baja") || sub ("reduce") || sub ("disminuye");
        const float delta = remove ? -1.0f : (less ? -0.15f : 0.15f);
        float last = 0.0f;
        auto who = forTargets ([&] (int i)
        {
            auto& t = engine.tracks[(size_t) i];
            t.reverb = juce::jlimit (0.0f, 1.0f, remove ? 0.0f : t.reverb.load() + delta);
            last = t.reverb.load();
        }, 0);
        if (onChanged) onChanged();
        return "Reverb de " + who + " al " + juce::String (juce::roundToInt (last * 100.0f)) + " %.";
    }

    // --- volumen ---
    const bool tooLow  = sub ("muy baj") || sub ("esta baj") || sub ("se oye poco") || sub ("no se oye") || sub ("mas fuerte") || sub ("mas alto") || has ("sube") || sub ("aumenta") || sub ("subele");
    const bool tooHigh = sub ("muy alt") || sub ("muy fuerte") || sub ("esta alt") || sub ("mas bajo") || sub ("mas suave") || has ("baja") || sub ("reduce") || sub ("disminuye") || sub ("bajale");
    if (tooLow || tooHigh || sub ("volumen"))
    {
        if (! (tooLow || tooHigh))
            return U("\xc2\xbfSubo o bajo el volumen? Por ejemplo: \"sube la voz\" o \"baja la instrumental\".");
        // "muy baja/muy alta" describen el problema; "sube/baja" son la orden
        const bool up = (sub ("muy baj") || sub ("esta baj") || sub ("se oye poco") || sub ("no se oye")) ? true
                      : (sub ("muy alt") || sub ("muy fuerte") || sub ("esta alt")) ? false
                      : tooLow && ! (has ("baja") || sub ("mas bajo") || sub ("reduce"));
        float amount = 3.0f;
        if (sub ("mucho") || sub ("bastante")) amount = 6.0f;
        if (sub ("poco") || sub ("ligera") || sub ("tantito")) amount = 1.5f;
        pushUndo();
        float last = 0.0f;
        auto who = forTargets ([&] (int i)
        {
            auto& t = engine.tracks[(size_t) i];
            t.gainDb = juce::jlimit (-60.0f, 6.0f, t.gainDb.load() + (up ? amount : -amount));
            last = t.gainDb.load();
        }, 0);
        if (onChanged) onChanged();
        return juce::String (up ? U("Sub\xc3\xad ") : U("Baj\xc3\xa9 ")) + who + " " + juce::String (amount, 1) + " dB (ahora " + juce::String (last, 1) + " dB).";
    }

    if (sub ("hola") || sub ("buenas"))
        return U("\xc2\xa1Hola! Soy Jhivi. Puedo mover el volumen, la reverb, silenciar pistas, grabar y reproducir. Prueba: \"haz una mezcla r\xc3\xa1pida\".");

    return U("Todav\xc3\xad" "a no entiendo esa orden. Prueba con: \"sube la voz\", \"m\xc3\xa1s reverb a la voz\", \"silencia la instrumental\", \"graba\", \"stop\", \"pon 95 bpm\", \"mezcla r\xc3\xa1pida\" o \"deshacer\".");
}
