#include "VoiceStudio.h"
#include "DspCore.h"

// Herramientas del modulo de voces: voces mixtas, texto a voz, armonias y guardar cambios.

namespace
{
    juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

    juce::File harmonyFile() { return VoiceLibrary::folder().getChildFile ("harmony.json"); }

    void showDialog (const juce::String& title, juce::Component* content, int w, int h)
    {
        content->setSize (w, h);
        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = title;
        o.dialogBackgroundColour = theme::bg;
        o.content.setOwned (content);
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    void closeParentDialog (juce::Component* c)
    {
        if (auto* dw = c->findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    }

    void styleLabel (juce::Label& l, const juce::String& text, bool muted = false)
    {
        l.setText (text, juce::dontSendNotification);
        if (muted) l.setColour (juce::Label::textColourId, theme::muted);
    }

    void styleSlider (juce::Slider& s, double lo, double hi, double step, double v, int boxW = 56)
    {
        s.setRange (lo, hi, step);
        s.setValue (v, juce::dontSendNotification);
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, boxW, 22);
        s.setWantsKeyboardFocus (false);
    }
}

//==============================================================================
std::vector<VoiceStudio::HarmSetting> VoiceStudio::loadHarmony()
{
    std::vector<HarmSetting> out (4);
    out[0] = { true, 4, -4.0f, -0.3f, 0, 0 };
    out[1] = { true, 7, -5.0f, 0.3f, 12, 4 };
    out[2] = { false, -12, -7.0f, -0.5f, 0, 0 };
    out[3] = { false, 12, -8.0f, 0.5f, 18, -4 };
    const auto root = juce::JSON::parse (harmonyFile());
    if (auto* arr = root["harmonies"].getArray())
        for (int i = 0; i < juce::jmin (4, arr->size()); ++i)
        {
            auto& o = arr->getReference (i);
            auto& h = out[(size_t) i];
            h.on = (bool) o.getProperty ("on", h.on);
            h.semis = juce::jlimit (-12, 12, (int) o.getProperty ("semis", h.semis));
            h.gainDb = (float) (double) o.getProperty ("gain", h.gainDb);
            h.pan = (float) (double) o.getProperty ("pan", h.pan);
            h.delayMs = juce::jlimit (0, 60, (int) o.getProperty ("delay", h.delayMs));
            h.detuneCents = juce::jlimit (-50, 50, (int) o.getProperty ("detune", h.detuneCents));
        }
    return out;
}

void VoiceStudio::saveHarmony (const std::vector<HarmSetting>& hs)
{
    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> arr;
    for (auto& h : hs)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("on", h.on);          o->setProperty ("semis", h.semis);
        o->setProperty ("gain", h.gainDb);    o->setProperty ("pan", h.pan);
        o->setProperty ("delay", h.delayMs);  o->setProperty ("detune", h.detuneCents);
        arr.add (juce::var (o));
    }
    root->setProperty ("harmonies", arr);
    harmonyFile().replaceWithText (juce::JSON::toString (juce::var (root)));
}

void VoiceStudio::saveChanges()
{
    auto* v = library.active();
    if (v == nullptr)
    {
        hooks.showProblem (T ("Guardar cambios"), T ("No hay ninguna voz elegida."));
        return;
    }
    v->pitch = (int) pitchSlider.getValue();
    v->quality = (int) qualitySlider.getValue();
    v->singing = singToggle.getToggleState();
    library.save();
    voiceList.repaint();
    log (T ("Cambios guardados en la voz \"") + v->name + T ("\" (transposici\xc3\xb3n, calidad y tipo de voz)."));
    hooks.setStatus (T ("Cambios guardados en la voz \"") + v->name + "\".");
}

//==============================================================================
// Varias voces -> una referencia mezclada segun los porcentajes
bool VoiceStudio::buildWeightedReference (const juce::Array<juce::File>& files, const std::vector<float>& weights, const juce::File& dest)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    const double outRate = 44100.0, totalCap = 30.0;
    float sum = 0.0f;
    for (auto w : weights) sum += w;
    if (sum <= 0.0f) return false;
    std::vector<float> out;
    for (int k = 0; k < files.size(); ++k)
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (files[k]));
        if (r == nullptr || r->sampleRate <= 0.0 || r->lengthInSamples < 2000) continue;
        const double secs = juce::jmax (2.0, totalCap * (double) weights[(size_t) k] / (double) sum);
        const int n = (int) std::min<long long> ((long long) r->lengthInSamples, (long long) (secs * r->sampleRate));
        juce::AudioBuffer<float> b ((int) juce::jmax (1u, r->numChannels), n);
        r->read (&b, 0, n, 0, true, true);
        std::vector<float> mono ((size_t) n, 0.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i) mono[(size_t) i] += b.getSample (ch, i) / (float) b.getNumChannels();
        const double ratio = r->sampleRate / outRate;
        const int outN = (int) (n / ratio);
        std::vector<float> res ((size_t) juce::jmax (1, outN), 0.0f);
        juce::LagrangeInterpolator li;
        li.process (ratio, mono.data(), res.data(), outN);
        out.insert (out.end(), res.begin(), res.end());
        out.insert (out.end(), (size_t) (0.12 * outRate), 0.0f);
    }
    if (out.size() < 4000) return false;
    dest.getParentDirectory().createDirectory();
    dest.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (dest), outRate, 1, 16, {}, 0));
    if (w == nullptr) return false;
    const float* chans[1] = { out.data() };
    return w->writeFromFloatArrays (chans, 1, (int) out.size());
}

//==============================================================================
// Crear armonias: mode 0 = rapido (cambia el tono de una copia), 1 = con la voz activa (IA)
void VoiceStudio::createHarmonies (int track, std::vector<HarmSetting> hs, int mode)
{
    std::vector<HarmSetting> on;
    for (auto& h : hs) if (h.on) on.push_back (h);
    if (on.empty())
    {
        hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("Activa al menos una armon\xc3\xad" "a."));
        return;
    }
    if (converting || client.isBusy())
    {
        hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("Hay otra tarea de voz en curso. Espera a que termine."));
        return;
    }
    if (track < 0 || track >= engine.getNumTracks())
    {
        hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("No hay ning\xc3\xban canal con audio."));
        return;
    }
    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output");
    dir.createDirectory();
    const auto src = dir.getChildFile ("pillo_arm_src_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
    if (! engine.saveTrackWav (track, src))
    {
        hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("No pude preparar el audio del canal."));
        return;
    }
    const auto baseName = engine.tracks[(size_t) track].name;

    if (mode == 1)
    {
        auto* v = library.active();
        if (v == nullptr)
        {
            src.deleteFile();
            hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("Elige una voz en la lista para hacer las armon\xc3\xad" "as con IA."));
            return;
        }
        std::vector<int> shifts;
        for (auto& h : on) shifts.push_back (h.semis);
        harmApply = on;
        converting = true;
        const bool f0 = v->kind == "trained" ? v->singing : singToggle.getToggleState();
        log (T ("Armon\xc3\xad" "as con IA de \"") + baseName + T ("\" con la voz \"") + v->name + "\"...");
        runConversion (src, baseName, v->id, shifts, 0, (int) qualitySlider.getValue(), f0);
        return;
    }

    converting = true;
    log (T ("Creando ") + juce::String ((int) on.size()) + T (" armon\xc3\xad" "as r\xc3\xa1pidas de \"") + baseName + "\"...");
    hooks.setStatus (T ("Creando armon\xc3\xad" "as..."));
    juce::Component::SafePointer<VoiceStudio> sp (this);
    juce::Thread::launch ([sp, src, dir, on, baseName]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (src));
        if (r == nullptr)
        {
            juce::MessageManager::callAsync ([sp, src]
            {
                if (sp == nullptr) return;
                sp->converting = false;
                src.deleteFile();
                sp->hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("No pude leer el audio del canal."));
            });
            return;
        }
        const double sr = r->sampleRate;
        const int n = (int) r->lengthInSamples;
        juce::AudioBuffer<float> in ((int) juce::jmax (1u, r->numChannels), n);
        r->read (&in, 0, n, 0, true, true);
        std::vector<float> l ((size_t) n), rr ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            l[(size_t) i] = in.getSample (0, i);
            rr[(size_t) i] = in.getSample (in.getNumChannels() > 1 ? 1 : 0, i);
        }
        const auto stamp = juce::Time::currentTimeMillis();
        int k = 0;
        for (auto& h : on)
        {
            std::vector<float> ol, orr;
            dspcore::pitchShift (l, rr, (double) h.semis + (double) h.detuneCents / 100.0, ol, orr);
            const int d = (int) (h.delayMs * 0.001 * sr);
            juce::AudioBuffer<float> out (2, n + d);
            out.clear();
            for (int i = 0; i < n; ++i) { out.setSample (0, i + d, ol[(size_t) i]); out.setSample (1, i + d, orr[(size_t) i]); }
            const auto wavFile = dir.getChildFile ("pillo_arm_" + juce::String (stamp) + "_" + juce::String (k) + ".wav");
            bool wrote = false;
            {
                juce::WavAudioFormat fmt;
                std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wavFile), sr, 2, 24, {}, 0));
                if (w != nullptr) wrote = w->writeFromAudioSampleBuffer (out, 0, n + d);
            }
            const auto label = baseName.substring (0, 12) + T (" arm ") + juce::String (h.semis > 0 ? "+" : "") + juce::String (h.semis);
            const bool last = (k == (int) on.size() - 1);
            juce::MessageManager::callAsync ([sp, wavFile, wrote, label, h, last, src]
            {
                if (sp == nullptr) return;
                int ch = -1;
                if (wrote && sp->hooks.addChannel) ch = sp->hooks.addChannel (label, wavFile);
                if (ch >= 0 && ch < sp->engine.getNumTracks())
                {
                    auto& tr = sp->engine.tracks[(size_t) ch];
                    tr.gainDb = h.gainDb;
                    tr.pan = h.pan;
                    if (sp->hooks.syncChannels) sp->hooks.syncChannels();
                }
                sp->log (ch >= 0 ? T ("Listo: canal \"") + label + "\"" : T ("No pude crear la armon\xc3\xad" "a ") + label);
                sp->refreshTracks();
                if (last)
                {
                    sp->converting = false;
                    src.deleteFile();
                    sp->hooks.setStatus (T ("Armon\xc3\xad" "as terminadas."));
                }
            });
            ++k;
        }
    });
}

//==============================================================================
// VOCES MIXTAS
class VoiceStudio::MixPanel : public juce::Component
{
public:
    explicit MixPanel (VoiceStudio& o) : owner (&o)
    {
        styleLabel (head, T ("Elige de 2 a 4 voces y el porcentaje de cada una. Se crea una voz nueva que mezcla sus timbres."));
        head.setColour (juce::Label::textColourId, theme::muted);
        addAndMakeVisible (head);
        for (auto& v : o.library.voices)
            if (v.kind != "training" && v.sample.isNotEmpty()) ids.add (v.id), names.add (v.name);
        for (int i = 0; i < 4; ++i)
        {
            auto& box = voiceBox[i];
            box.addItem (T ("(ninguna)"), 1);
            for (int j = 0; j < ids.size(); ++j) box.addItem (names[j], j + 2);
            box.setSelectedId (i < 2 && ids.size() > i ? i + 2 : 1, juce::dontSendNotification);
            styleSlider (pct[i], 0, 100, 1, i < 2 ? 50 : 0, 60);
            pct[i].setTextValueSuffix (" %");
            addAndMakeVisible (box);
            addAndMakeVisible (pct[i]);
        }
        styleLabel (nameLabel, T ("Nombre de la voz nueva:"));
        nameEd.setText (T ("Voz mixta"));
        createBtn.setButtonText (T ("Crear voz mixta"));
        closeBtn.setButtonText (T ("Cerrar"));
        addAndMakeVisible (nameLabel);
        addAndMakeVisible (nameEd);
        addAndMakeVisible (createBtn);
        addAndMakeVisible (closeBtn);
        createBtn.onClick = [this] { create(); };
        closeBtn.onClick = [this] { closeParentDialog (this); };
        styleLabel (note, T ("Funciona con voces de muestra o entrenadas (usa su audio de referencia). Es una mezcla aproximada: pru\xc3\xa9" "bala con 'Probar voz'."), true);
        note.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (note);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        head.setBounds (r.removeFromTop (40));
        r.removeFromTop (4);
        for (int i = 0; i < 4; ++i)
        {
            auto row = r.removeFromTop (34);
            voiceBox[i].setBounds (row.removeFromLeft (230));
            row.removeFromLeft (10);
            pct[i].setBounds (row);
            r.removeFromTop (6);
        }
        r.removeFromTop (6);
        nameLabel.setBounds (r.removeFromTop (22));
        nameEd.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        note.setBounds (r.removeFromTop (34));
        auto row = r.removeFromBottom (36);
        closeBtn.setBounds (row.removeFromRight (110));
        row.removeFromRight (8);
        createBtn.setBounds (row.removeFromRight (180));
    }

private:
    void create()
    {
        if (owner == nullptr) return;
        juce::Array<juce::File> files;
        std::vector<float> w;
        for (int i = 0; i < 4; ++i)
        {
            const int id = voiceBox[i].getSelectedId();
            if (id < 2 || pct[i].getValue() <= 0.0) continue;
            auto* v = owner->library.find (ids[id - 2]);
            if (v == nullptr) continue;
            const juce::File f (v->sample);
            if (! f.existsAsFile()) continue;
            files.add (f);
            w.push_back ((float) pct[i].getValue());
        }
        if (files.size() < 2)
        {
            owner->hooks.showProblem (T ("Voces mixtas"), T ("Elige al menos 2 voces distintas con un porcentaje mayor que 0."));
            return;
        }
        const auto name = nameEd.getText().trim().isEmpty() ? T ("Voz mixta") : nameEd.getText().trim();
        auto& lib = owner->library;
        const auto id = lib.add (name.substring (0, 30), "sample").id;
        const auto dest = VoiceLibrary::folder().getChildFile (id).getChildFile ("reference.wav");
        if (! VoiceStudio::buildWeightedReference (files, w, dest))
        {
            lib.remove (id);
            owner->voiceList.updateContent();
            owner->hooks.showProblem (T ("Voces mixtas"), T ("No pude leer los audios de esas voces."));
            return;
        }
        lib.find (id)->sample = dest.getFullPathName();
        lib.activeId = id;
        lib.save();
        owner->voiceList.updateContent();
        owner->voiceList.selectRow (lib.voices.size() - 1);
        owner->log (T ("Voz mixta creada: ") + name + " (" + juce::String (files.size()) + " voces).");
        owner->hooks.setStatus (T ("Voz mixta creada: ") + name);
        closeParentDialog (this);
    }

    juce::Component::SafePointer<VoiceStudio> owner;
    juce::StringArray ids, names;
    juce::Label head, nameLabel, note;
    juce::ComboBox voiceBox[4];
    juce::Slider pct[4];
    juce::TextEditor nameEd;
    juce::TextButton createBtn, closeBtn;
};

void VoiceStudio::openMixDialog()
{
    if (library.voices.size() < 2)
    {
        hooks.showProblem (T ("Voces mixtas"), T ("Necesitas al menos 2 voces en la lista (crea voces con una muestra)."));
        return;
    }
    showDialog (T ("Voces mixtas"), new MixPanel (*this), 560, 400);
}

//==============================================================================
// TEXTO A VOZ
class VoiceStudio::TtsPanel : public juce::Component
{
public:
    explicit TtsPanel (VoiceStudio& o) : owner (&o)
    {
        styleLabel (head, T ("Escribe el texto: se genera una voz hablada y, si quieres, se pasa por una de tus voces."));
        head.setColour (juce::Label::textColourId, theme::muted);
        addAndMakeVisible (head);
        text.setMultiLine (true, true);
        text.setReturnKeyStartsNewLine (true);
        text.setFont (juce::FontOptions (15.0f));
        addAndMakeVisible (text);
        styleLabel (sysLabel, T ("Voz base de Windows:"));
        styleLabel (rateLabel, T ("Velocidad:"));
        styleLabel (targetLabel, T ("Pasar por esta voz:"));
        styleLabel (qualLabel, T ("Calidad:"));
        for (auto* l : { &sysLabel, &rateLabel, &targetLabel, &qualLabel }) addAndMakeVisible (l);
        sysBox.addItem (T ("(cargando voces...)"), 1);
        sysBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (sysBox);
        targetBox.addItem (T ("(sin cambiar: voz de Windows)"), 1);
        for (auto& v : o.library.voices)
            if (v.kind != "training") { ids.add (v.id); targetBox.addItem (v.name, ids.size() + 1); }
        targetBox.setSelectedId (o.library.active() != nullptr && ids.indexOf (o.library.activeId) >= 0 ? ids.indexOf (o.library.activeId) + 2 : 1,
                                 juce::dontSendNotification);
        addAndMakeVisible (targetBox);
        styleSlider (rate, -6, 6, 1, 0);
        styleSlider (quality, 10, 100, 5, o.qualitySlider.getValue());
        addAndMakeVisible (rate);
        addAndMakeVisible (quality);
        createBtn.setButtonText (T ("Crear voz hablada"));
        closeBtn.setButtonText (T ("Cerrar"));
        addAndMakeVisible (createBtn);
        addAndMakeVisible (closeBtn);
        styleLabel (note, T ("Es voz hablada (no cantada). Para cantar, usa 'Cambiar voz' sobre una voz cantada."), true);
        note.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (note);
        createBtn.onClick = [this] { create(); };
        closeBtn.onClick = [this] { closeParentDialog (this); };

        juce::Component::SafePointer<TtsPanel> self (this);
        o.client.ttsVoices ([self] (juce::StringArray vs)
        {
            if (self == nullptr) return;
            self->sysBox.clear (juce::dontSendNotification);
            self->sysBox.addItem (T ("(predeterminada)"), 1);
            int pick = 1;
            for (int i = 0; i < vs.size(); ++i)
            {
                const auto nm = vs[i].upToFirstOccurrenceOf ("|", false, false);
                const auto cu = vs[i].fromFirstOccurrenceOf ("|", false, false);
                self->sysBox.addItem (nm + " (" + cu + ")", i + 2);
                self->sysNames.add (nm);
                if (pick == 1 && cu.startsWithIgnoreCase ("es")) pick = i + 2;
            }
            self->sysBox.setSelectedId (pick, juce::dontSendNotification);
        });
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        head.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        text.setBounds (r.removeFromTop (130));
        r.removeFromTop (10);
        sysLabel.setBounds (r.removeFromTop (20));
        sysBox.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        rateLabel.setBounds (r.removeFromTop (20));
        rate.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        targetLabel.setBounds (r.removeFromTop (20));
        targetBox.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        qualLabel.setBounds (r.removeFromTop (20));
        quality.setBounds (r.removeFromTop (26));
        r.removeFromTop (6);
        note.setBounds (r.removeFromTop (20));
        auto row = r.removeFromBottom (36);
        closeBtn.setBounds (row.removeFromRight (110));
        row.removeFromRight (8);
        createBtn.setBounds (row.removeFromRight (200));
    }

private:
    void create()
    {
        if (owner == nullptr) return;
        const auto txt = text.getText().trim();
        if (txt.isEmpty())
        {
            owner->hooks.showProblem (T ("Texto a voz"), T ("Escribe primero el texto."));
            return;
        }
        if (owner->client.isBusy() || owner->converting)
        {
            owner->hooks.showProblem (T ("Texto a voz"), T ("Hay otra tarea de IA en curso. Espera a que termine."));
            return;
        }
        const int sysIdx = sysBox.getSelectedId() - 2;
        const auto sysName = (sysIdx >= 0 && sysIdx < sysNames.size()) ? sysNames[sysIdx] : juce::String();
        const int tid = targetBox.getSelectedId();
        const juce::String voiceId = tid >= 2 ? ids[tid - 2] : juce::String();
        const int steps = (int) quality.getValue();
        juce::Component::SafePointer<VoiceStudio> sp (owner);
        const auto label = txt.substring (0, 14);
        owner->log (T ("Texto a voz: \"") + txt.substring (0, 40) + "\"...");
        owner->converting = true;
        owner->client.speak (txt, sysName, (int) rate.getValue(),
            [sp] (juce::String m) { if (sp != nullptr) { sp->log (m); sp->hooks.setStatus (m); } },
            [sp, voiceId, steps, label] (juce::File wav, juce::String err)
            {
                if (sp == nullptr) return;
                if (err.isNotEmpty())
                {
                    sp->converting = false;
                    sp->log ("ERROR: " + err);
                    sp->hooks.showProblem (T ("Texto a voz"), err);
                    return;
                }
                auto* v = voiceId.isNotEmpty() ? sp->library.find (voiceId) : nullptr;
                if (v == nullptr)
                {
                    sp->converting = false;
                    const int ch = sp->hooks.addChannel ? sp->hooks.addChannel (T ("Texto: ") + label, wav) : -1;
                    sp->log (ch >= 0 ? T ("Listo: canal \"Texto: ") + label + "\"" : T ("No pude crear el canal."));
                    sp->refreshTracks();
                    return;
                }
                SongClient::VoiceOptions opt;
                opt.steps = steps;
                opt.f0 = false;
                if (v->kind == "trained") { opt.checkpoint = v->checkpoint; opt.config = v->config; }
                const auto vname = v->name;
                sp->log (T ("Pasando el texto por la voz \"") + vname + "\"...");
                sp->client.convertVoice (wav, juce::File (v->sample), opt,
                    [sp] (juce::String m) { if (sp != nullptr) { sp->log (m); sp->hooks.setStatus (m); } },
                    [sp, label, vname, wav] (juce::File out, juce::String e2)
                    {
                        if (sp == nullptr) return;
                        sp->converting = false;
                        if (e2.isNotEmpty())
                        {
                            sp->log ("ERROR: " + e2);
                            sp->hooks.showProblem (T ("Texto a voz"), e2);
                            return;
                        }
                        const auto nm = T ("Texto: ") + label.substring (0, 10) + " - " + vname.substring (0, 10);
                        const int ch = sp->hooks.addChannel ? sp->hooks.addChannel (nm, out) : -1;
                        sp->log (ch >= 0 ? T ("Listo: canal \"") + nm + "\"" : T ("Convertido, pero no pude crear el canal."));
                        sp->refreshTracks();
                    });
            });
    }

    juce::Component::SafePointer<VoiceStudio> owner;
    juce::StringArray ids, sysNames;
    juce::Label head, sysLabel, rateLabel, targetLabel, qualLabel, note;
    juce::TextEditor text;
    juce::ComboBox sysBox, targetBox;
    juce::Slider rate, quality;
    juce::TextButton createBtn, closeBtn;
};

void VoiceStudio::openTtsDialog()
{
    showDialog (T ("Texto a voz"), new TtsPanel (*this), 560, 520);
}

//==============================================================================
// ARMONIAS
class VoiceStudio::HarmPanel : public juce::Component
{
public:
    explicit HarmPanel (VoiceStudio& o) : owner (&o)
    {
        styleLabel (head, T ("Crea hasta 4 armon\xc3\xad" "as del canal elegido. Cada una va a un canal nuevo que puedes seguir editando."));
        head.setColour (juce::Label::textColourId, theme::muted);
        addAndMakeVisible (head);
        styleLabel (srcLabel, T ("Canal:"));
        styleLabel (modeLabel, T ("Modo:"));
        styleLabel (presetLabel, T ("Plantilla:"));
        for (auto* l : { &srcLabel, &modeLabel, &presetLabel }) addAndMakeVisible (l);
        for (int i = 0; i < o.srcBox.getNumItems(); ++i) srcBox.addItem (o.srcBox.getItemText (i), i + 1);
        srcBox.setSelectedId (juce::jmax (1, o.srcBox.getSelectedItemIndex() + 1), juce::dontSendNotification);
        addAndMakeVisible (srcBox);
        modeBox.addItem (T ("R\xc3\xa1pido: cambia el tono de una copia"), 1);
        modeBox.addItem (T ("Con la voz activa (IA): m\xc3\xa1s natural, m\xc3\xa1s lento"), 2);
        modeBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (modeBox);
        presetBox.addItem (T ("(a mi gusto)"), 1);
        presetBox.addItem (T ("Tercera y quinta (+4, +7)"), 2);
        presetBox.addItem (T ("Tercera menor y quinta (+3, +7)"), 3);
        presetBox.addItem (T ("Solo tercera (+4)"), 4);
        presetBox.addItem (T ("Octava arriba y abajo (+12, -12)"), 5);
        presetBox.addItem (T ("Coro ancho (+4, +7, -5, +12)"), 6);
        presetBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (presetBox);
        presetBox.onChange = [this] { applyPreset (presetBox.getSelectedId()); };

        const char* heads[] = { "Activa", "Tono (semitonos)", "Volumen (dB)", "Pan", "Retraso (ms)", "Fino (cents)" };
        for (int c = 0; c < 6; ++c) { styleLabel (colHead[c], T (heads[c]), true); colHead[c].setFont (juce::FontOptions (12.0f)); addAndMakeVisible (colHead[c]); }
        const auto hs = VoiceStudio::loadHarmony();
        for (int i = 0; i < 4; ++i)
        {
            on[i].setButtonText ("#" + juce::String (i + 1));
            on[i].setToggleState (hs[(size_t) i].on, juce::dontSendNotification);
            styleSlider (semis[i], -12, 12, 1, hs[(size_t) i].semis, 44);
            styleSlider (gain[i], -24, 0, 0.5, hs[(size_t) i].gainDb, 50);
            styleSlider (pan[i], -1, 1, 0.05, hs[(size_t) i].pan, 46);
            styleSlider (delay[i], 0, 60, 1, hs[(size_t) i].delayMs, 40);
            styleSlider (detune[i], -50, 50, 1, hs[(size_t) i].detuneCents, 40);
            for (auto* c : std::initializer_list<juce::Component*> { &on[i], &semis[i], &gain[i], &pan[i], &delay[i], &detune[i] })
                addAndMakeVisible (c);
        }
        createBtn.setButtonText (T ("Crear armon\xc3\xad" "as"));
        saveBtn.setButtonText (T ("Guardar ajustes"));
        closeBtn.setButtonText (T ("Cerrar"));
        for (auto* b : { &createBtn, &saveBtn, &closeBtn }) addAndMakeVisible (b);
        styleLabel (note, T ("Retraso y fino hacen que suenen como otra persona (solo en modo r\xc3\xa1pido). El volumen y el pan se aplican al canal creado."), true);
        note.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (note);
        createBtn.onClick = [this] { create(); };
        saveBtn.onClick = [this]
        {
            VoiceStudio::saveHarmony (collect());
            if (owner != nullptr) owner->hooks.setStatus (T ("Ajustes de armon\xc3\xad" "as guardados."));
        };
        closeBtn.onClick = [this] { closeParentDialog (this); };
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        head.setBounds (r.removeFromTop (22));
        r.removeFromTop (6);
        {
            auto row = r.removeFromTop (28);
            srcLabel.setBounds (row.removeFromLeft (50));
            srcBox.setBounds (row.removeFromLeft (230));
            row.removeFromLeft (14);
            presetLabel.setBounds (row.removeFromLeft (64));
            presetBox.setBounds (row);
        }
        r.removeFromTop (6);
        {
            auto row = r.removeFromTop (28);
            modeLabel.setBounds (row.removeFromLeft (50));
            modeBox.setBounds (row.removeFromLeft (360));
        }
        r.removeFromTop (10);
        const int w = r.getWidth();
        const int cw[6] = { 60, w * 22 / 100, w * 20 / 100, w * 17 / 100, w * 15 / 100, 0 };
        auto layoutRow = [&] (juce::Rectangle<int> row, std::function<juce::Component* (int)> get)
        {
            for (int c = 0; c < 6; ++c)
            {
                const int cwid = (c == 5) ? row.getWidth() : cw[c];
                if (auto* comp = get (c)) comp->setBounds (row.removeFromLeft (cwid).reduced (2, 0));
            }
        };
        layoutRow (r.removeFromTop (18), [this] (int c) -> juce::Component* { return &colHead[c]; });
        for (int i = 0; i < 4; ++i)
        {
            r.removeFromTop (4);
            layoutRow (r.removeFromTop (30), [this, i] (int c) -> juce::Component*
            {
                switch (c) { case 0: return &on[i]; case 1: return &semis[i]; case 2: return &gain[i]; case 3: return &pan[i];
                             case 4: return &delay[i]; default: return &detune[i]; }
            });
        }
        r.removeFromTop (10);
        note.setBounds (r.removeFromTop (34));
        auto row = r.removeFromBottom (36);
        closeBtn.setBounds (row.removeFromRight (100));
        row.removeFromRight (8);
        saveBtn.setBounds (row.removeFromRight (150));
        row.removeFromRight (8);
        createBtn.setBounds (row.removeFromRight (170));
    }

private:
    std::vector<HarmSetting> collect() const
    {
        std::vector<HarmSetting> out (4);
        for (int i = 0; i < 4; ++i)
        {
            auto& h = out[(size_t) i];
            h.on = on[i].getToggleState();
            h.semis = (int) semis[i].getValue();
            h.gainDb = (float) gain[i].getValue();
            h.pan = (float) pan[i].getValue();
            h.delayMs = (int) delay[i].getValue();
            h.detuneCents = (int) detune[i].getValue();
        }
        return out;
    }

    void applyPreset (int id)
    {
        static const int sets[][4] = { {}, { 4, 7, 0, 0 }, { 3, 7, 0, 0 }, { 4, 0, 0, 0 }, { 12, -12, 0, 0 }, { 4, 7, -5, 12 } };
        static const int counts[] = { 0, 2, 2, 1, 2, 4 };
        if (id < 2 || id > 6) return;
        for (int i = 0; i < 4; ++i)
        {
            const bool used = i < counts[id - 1];
            on[i].setToggleState (used, juce::dontSendNotification);
            if (used)
            {
                semis[i].setValue (sets[id - 1][i], juce::dontSendNotification);
                gain[i].setValue (-4.0 - i, juce::dontSendNotification);
                pan[i].setValue (i % 2 == 0 ? -0.3 : 0.3, juce::dontSendNotification);
                delay[i].setValue (i * 6, juce::dontSendNotification);
                detune[i].setValue (i % 2 == 0 ? 0 : 4, juce::dontSendNotification);
            }
        }
    }

    void create()
    {
        if (owner == nullptr) return;
        const int idx = srcBox.getSelectedId() - 1;
        if (idx < 0 || idx >= owner->srcTracks.size())
        {
            owner->hooks.showProblem (T ("Armon\xc3\xad" "as"), T ("No hay ning\xc3\xban canal con audio."));
            return;
        }
        auto hs = collect();
        VoiceStudio::saveHarmony (hs);
        owner->createHarmonies (owner->srcTracks[idx], hs, modeBox.getSelectedId() == 2 ? 1 : 0);
    }

    juce::Component::SafePointer<VoiceStudio> owner;
    juce::Label head, srcLabel, modeLabel, presetLabel, note, colHead[6];
    juce::ComboBox srcBox, modeBox, presetBox;
    juce::ToggleButton on[4];
    juce::Slider semis[4], gain[4], pan[4], delay[4], detune[4];
    juce::TextButton createBtn, saveBtn, closeBtn;
};

void VoiceStudio::openHarmonyDialog()
{
    refreshTracks();
    showDialog (T ("Armon\xc3\xad" "as"), new HarmPanel (*this), 700, 470);
}
