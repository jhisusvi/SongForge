#include "VoiceStudio.h"
#include "DspCore.h"
#include <deque>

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
        if (v == nullptr || v->kind == "mix")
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
// VOCES MIXTAS (laboratorio en directo)
namespace
{
    juce::File mixLabDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output").getChildFile ("mezcla_voces");
        d.createDirectory();
        return d;
    }
    juce::File mixLabState() { return VoiceLibrary::folder().getChildFile ("mezcla_ultima.json"); }

    bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, (unsigned int) b.getNumChannels(), 24, {}, 0));
        return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    juce::var slotsToVar (const mixlab::Slot* s)
    {
        juce::Array<juce::var> arr;
        for (int i = 0; i < 4; ++i) arr.add (s[i].toVar());
        auto* o = new juce::DynamicObject();
        o->setProperty ("version", 1);
        o->setProperty ("voices", arr);
        return juce::var (o);
    }
    bool slotsFromVar (const juce::var& v, mixlab::Slot* s)
    {
        auto* arr = v["voices"].getArray();
        if (arr == nullptr) return false;
        for (int i = 0; i < 4 && i < arr->size(); ++i) s[i].fromVar (arr->getReference (i));
        return true;
    }
    juce::String mmss (double sec) { const int t = (int) sec; return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); }
}

SongClient::VoiceOptions VoiceStudio::optionsFor (const VoiceModel& v, int semis, float formant)
{
    SongClient::VoiceOptions opt;
    opt.semitones = semis;
    opt.steps = (int) qualitySlider.getValue();
    opt.f0 = v.kind == "trained" ? v.singing : singToggle.getToggleState();
    opt.formant = formant;
    if (v.kind == "trained") { opt.checkpoint = v.checkpoint; opt.config = v.config; }
    return opt;
}

// Convierte 'src' con cada voz de la mezcla (una tras otra) y crea un canal con el resultado
void VoiceStudio::convertMixRecipe (const juce::File& src, std::array<mixlab::Slot, 4> slots, const juce::String& channelName)
{
    struct Job { juce::File src; std::array<mixlab::Slot, 4> slots; juce::String name; std::array<juce::AudioBuffer<float>, 4> outs; int idx = -1; };
    auto job = std::make_shared<Job>();
    job->src = src; job->slots = slots; job->name = channelName;
    const auto gains = mixlab::shareGains (slots.data());
    int count = 0;
    for (int i = 0; i < 4; ++i) if (gains[(size_t) i] > 0.0f && library.find (slots[(size_t) i].voiceId) != nullptr) ++count;
    if (count == 0)
    {
        hooks.showProblem (T ("Voces mixtas"), T ("La mezcla no tiene ninguna voz con porcentaje."));
        return;
    }
    converting = true;
    juce::Component::SafePointer<VoiceStudio> sp (this);
    auto step = std::make_shared<std::function<void()>>();
    *step = [sp, job, step, gains]
    {
        if (sp == nullptr) return;
        while (++job->idx < 4)
            if (gains[(size_t) job->idx] > 0.0f && sp->library.find (job->slots[(size_t) job->idx].voiceId) != nullptr) break;
        if (job->idx >= 4)
        {
            const double sr = sp->engine.getSampleRate();
            auto mix = mixlab::renderMix (job->outs, job->slots.data(), sr);
            const auto out = mixLabDir().getChildFile ("mezcla_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
            sp->converting = false;
            if (! writeWav (out, mix, sr))
            {
                sp->hooks.showProblem (T ("Voces mixtas"), T ("No pude guardar la mezcla."));
                return;
            }
            const int ch = sp->hooks.addChannel ? sp->hooks.addChannel (job->name, out) : -1;
            if (sp->hooks.syncChannels) sp->hooks.syncChannels();
            sp->refreshTracks();
            sp->log (T ("Voz mixta lista: ") + job->name + (ch >= 0 ? T (" (canal nuevo)") : juce::String()));
            sp->hooks.setStatus (T ("Voz mixta lista en un canal nuevo."));
            return;
        }
        const auto& sl = job->slots[(size_t) job->idx];
        auto* v = sp->library.find (sl.voiceId);
        const auto opt = sp->optionsFor (*v, sl.semis, sl.formant);
        const auto vname = v->name;
        sp->log (T ("Voces mixtas: convirtiendo con \"") + vname + "\"...");
        sp->hooks.setStatus (T ("Voces mixtas: convirtiendo con ") + vname + "...");
        sp->client.convertVoice (job->src, juce::File (v->sample), opt,
            [sp] (juce::String m) { if (sp != nullptr) sp->log (m); },
            [sp, job, step] (juce::File out, juce::String err)
            {
                if (sp == nullptr) return;
                if (err.isNotEmpty() || ! mixlab::loadMono (out, sp->engine.getSampleRate(), job->outs[(size_t) job->idx]))
                {
                    sp->converting = false;
                    sp->hooks.showProblem (T ("Voces mixtas"), err.isNotEmpty() ? err : T ("No pude leer la voz convertida."));
                    return;
                }
                (*step)();
            });
    };
    (*step)();
}

class VoiceStudio::MixLabWindow : public juce::DocumentWindow
{
public:
    explicit MixLabWindow (VoiceStudio& o)
        : juce::DocumentWindow (T ("Voces mixtas"), juce::Colour (0xff111317), juce::DocumentWindow::allButtons), owner (&o)
    {
        juce::StringArray names, ids;
        for (auto& v : o.library.voices)
            if (v.kind != "training" && v.kind != "mix" && v.sample.isNotEmpty()) ids.add (v.id), names.add (v.name);
        mixlab::Slot init[4];
        bool haveInit = false;
        if (auto st = juce::JSON::parse (mixLabState()); st.isObject()) haveInit = slotsFromVar (st, init);
        if (! haveInit)
            for (int i = 0; i < 2 && i < ids.size(); ++i) { init[i].voiceId = ids[i]; init[i].percent = 50; }
        for (auto& sl : init) if (! ids.contains (sl.voiceId)) sl.voiceId = {};
        panel = new mixlab::MixLabPanel (names, ids, init);
        setUsingNativeTitleBar (true);
        setContentOwned (panel, true);
        setResizable (true, false);
        setResizeLimits (1040, 720, 2400, 1600);
        centreWithSize (1180, 800);

        juce::StringArray tn;
        for (int t = 0; t < o.engine.getNumTracks(); ++t)
            if (o.engine.tracks[(size_t) t].length.load() > 0) { trackIdx.add (t); tn.add (o.engine.tracks[(size_t) t].name); }
        panel->setTracks (tn);
        o.engine.setPreview (&panel->player);

        panel->onClose = [this] { closeButtonPressed(); };
        panel->onLoadFile = [this] { loadFile(); };
        panel->onPickTrack = [this] (int k) { pickTrack (k); };
        panel->onPrepare = [this] (int i) { prepare (i); };
        panel->onSaveVoice = [this] { saveVoice(); };
        panel->onCreateChannel = [this] { createChannel(); };
        setVisible (true);
        pillo::attachToOwner (*this);
    }
    ~MixLabWindow() override
    {
        if (owner != nullptr) owner->engine.setPreview (nullptr);
        mixLabState().replaceWithText (juce::JSON::toString (slotsToVar (panel->slots)));
    }
    void closeButtonPressed() override
    {
        panel->player.playing = false;
        if (owner != nullptr) owner->engine.setPreview (nullptr);
        juce::Component::SafePointer<VoiceStudio> sp (owner.getComponent());
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->mixWindow = nullptr; });
    }

private:
    juce::Component::SafePointer<VoiceStudio> owner;
    mixlab::MixLabPanel* panel = nullptr;
    juce::Array<int> trackIdx;
    juce::File sampleFile = mixLabDir().getChildFile ("muestra.wav");
    juce::File fullFile;            // audio completo (archivo) o vacio si es un canal
    int fullTrack = -1;             // canal de origen
    bool trimmed = false;           // la muestra es solo un trozo del original
    std::deque<int> queue;
    std::unique_ptr<juce::FileChooser> chooser;

    void setSample (const juce::String& label, double fullSeconds)
    {
        juce::AudioBuffer<float> mono;
        if (! mixlab::loadMono (sampleFile, owner->engine.getSampleRate(), mono))
        {
            owner->hooks.showProblem (T ("Voces mixtas"), T ("No pude leer la muestra."));
            return;
        }
        juce::Array<float> pk;
        const int n = mono.getNumSamples(), bins = 600;
        for (int b = 0; b < bins; ++b)
        {
            const int a = n * b / bins, e = juce::jmax (a + 1, n * (b + 1) / bins);
            pk.add (juce::jmin (1.0f, mono.getMagnitude (0, a, juce::jmin (n, e) - a) * 1.2f));
        }
        const double secs = (double) n / owner->engine.getSampleRate();
        panel->player.playing = false;
        panel->player.setSource (std::move (mono));
        for (int i = 0; i < 4; ++i) { panel->player.clearVoice (i); panel->slots[i].state = 0; }
        queue.clear();
        panel->view.peaks = pk;
        panel->view.seconds = secs;
        trimmed = fullSeconds > secs + 0.5;
        panel->sampleName = label + T ("  \xc2\xb7  ") + mmss (secs) + (trimmed ? T (" (de ") + mmss (fullSeconds) + ")" : juce::String());
        panel->refreshCards();
        panel->view.repaint();
    }

    void loadFile()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Muestra de la canci\xc3\xb3n (voz)"), juce::File(), "*.wav;*.mp3;*.flac;*.ogg;*.aiff");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile() || owner == nullptr) return;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr) { owner->hooks.showProblem (T ("Voces mixtas"), T ("No pude abrir ese audio.")); return; }
            const double full = (double) r->lengthInSamples / r->sampleRate;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) std::min<long long> ((long long) r->lengthInSamples, (long long) (30.0 * r->sampleRate)));
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            if (! writeWav (sampleFile, b, r->sampleRate)) return;
            fullFile = f; fullTrack = -1;
            setSample (f.getFileName(), full);
        });
    }

    void pickTrack (int k)
    {
        if (owner == nullptr || k < 0 || k >= trackIdx.size()) return;
        const int t = trackIdx[k];
        auto& e = owner->engine;
        const double full = (double) e.tracks[(size_t) t].length.load() / e.getSampleRate();
        double start = e.getPositionSeconds();
        if (start + 5.0 > full) start = 0.0;
        if (! e.saveTrackWav (t, sampleFile, 30.0, start))
        {
            owner->hooks.showProblem (T ("Voces mixtas"), T ("No pude leer el audio de ese canal."));
            return;
        }
        fullFile = juce::File(); fullTrack = t;
        setSample (e.tracks[(size_t) t].name + T (" desde ") + mmss (start), full);
        if (start > 0.0) trimmed = true;
    }

    void prepare (int i)
    {
        if (owner == nullptr) return;
        if (panel->player.source().getNumSamples() == 0)
        {
            owner->hooks.showProblem (T ("Voces mixtas"), T ("Primero carga una muestra de la canci\xc3\xb3n o elige un canal."));
            return;
        }
        if (owner->library.find (panel->slots[i].voiceId) == nullptr)
        {
            owner->hooks.showProblem (T ("Voces mixtas"), T ("Elige una voz en esa tarjeta."));
            return;
        }
        if (panel->slots[i].state == 1) return;
        panel->slots[i].state = 1;
        panel->slots[i].progress = 0;
        queue.push_back (i);
        panel->refreshCards();
        pump();
    }

    void pump()
    {
        if (owner == nullptr || queue.empty() || owner->converting || owner->client.isBusy()) return;
        const int i = queue.front();
        queue.pop_front();
        const auto sl = panel->slots[i];
        auto* v = owner->library.find (sl.voiceId);
        if (v == nullptr) { panel->slots[i].state = 0; pump(); return; }
        owner->converting = true;
        juce::Component::SafePointer<MixLabWindow> me (this);
        juce::Component::SafePointer<VoiceStudio> sp (owner.getComponent());
        owner->hooks.setStatus (T ("Voces mixtas: preparando ") + v->name + "...");
        owner->client.convertVoice (sampleFile, juce::File (v->sample), owner->optionsFor (*v, sl.semis, sl.formant),
            [sp] (juce::String m) { if (sp != nullptr) sp->log (m); },
            [me, sp, i, sl] (juce::File out, juce::String err)
            {
                if (sp != nullptr) sp->converting = false;
                if (me == nullptr || sp == nullptr) return;
                juce::AudioBuffer<float> mono;
                if (err.isNotEmpty() || ! mixlab::loadMono (out, sp->engine.getSampleRate(), mono))
                {
                    me->panel->slots[i].state = 0;
                    me->panel->refreshCards();
                    sp->hooks.showProblem (T ("Voces mixtas"), err.isNotEmpty() ? err : T ("No pude leer la voz convertida."));
                }
                else
                {
                    const bool same = me->panel->slots[i].sameConversion (sl);
                    me->panel->player.setVoice (i, std::move (mono));
                    me->panel->slots[i].state = same ? 2 : 3;
                    me->panel->refreshCards();
                    sp->hooks.setStatus (T ("Voces mixtas: voz preparada."));
                }
                me->pump();
            });
    }

    bool checkReady()
    {
        const auto g = mixlab::shareGains (panel->slots);
        bool any = false;
        for (int i = 0; i < 4; ++i)
        {
            if (g[(size_t) i] <= 0.0f) continue;
            any = true;
        }
        if (! any) owner->hooks.showProblem (T ("Voces mixtas"), T ("Dale porcentaje al menos a una voz."));
        return any;
    }

    void saveVoice()
    {
        if (owner == nullptr || ! checkReady()) return;
        const auto name = panel->nameEd.getText().trim().isEmpty() ? T ("Voz mixta") : panel->nameEd.getText().trim().substring (0, 30);
        auto& lib = owner->library;
        const auto id = lib.add (name, "mix").id;
        const auto dest = VoiceLibrary::folder().getChildFile (id).getChildFile ("receta.json");
        dest.getParentDirectory().createDirectory();
        mixlab::Slot keep[4];
        for (int i = 0; i < 4; ++i) { keep[i] = panel->slots[i]; keep[i].solo = false; }
        dest.replaceWithText (juce::JSON::toString (slotsToVar (keep)));
        lib.find (id)->sample = dest.getFullPathName();
        lib.activeId = id;
        lib.save();
        owner->voiceList.updateContent();
        owner->voiceList.selectRow (lib.voices.size() - 1);
        owner->log (T ("Voz mixta guardada: ") + name + T (". Ya puedes usarla con CONVERTIR."));
        owner->hooks.setStatus (T ("Voz mixta guardada: ") + name);
    }

    void createChannel()
    {
        if (owner == nullptr || ! checkReady()) return;
        const auto name = panel->nameEd.getText().trim().isEmpty() ? T ("Voz mixta") : panel->nameEd.getText().trim().substring (0, 24);
        const auto g = mixlab::shareGains (panel->slots);
        bool allReady = true;
        for (int i = 0; i < 4; ++i)
            if (g[(size_t) i] > 0.0f && (panel->slots[i].state != 2 || panel->player.voice (i).getNumSamples() == 0)) allReady = false;
        if (! trimmed && allReady)
        {
            // la muestra es todo el audio: se mezcla ya, sin volver a convertir
            std::array<juce::AudioBuffer<float>, 4> outs;
            for (int i = 0; i < 4; ++i) if (g[(size_t) i] > 0.0f) outs[(size_t) i].makeCopyOf (panel->player.voice (i));
            const double sr = owner->engine.getSampleRate();
            auto mix = mixlab::renderMix (outs, panel->slots, sr);
            const auto out = mixLabDir().getChildFile ("mezcla_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
            if (writeWav (out, mix, sr) && owner->hooks.addChannel)
            {
                owner->hooks.addChannel (name, out);
                if (owner->hooks.syncChannels) owner->hooks.syncChannels();
                owner->hooks.setStatus (T ("Voz mixta lista en un canal nuevo."));
            }
            return;
        }
        if (owner->converting || owner->client.isBusy())
        {
            owner->hooks.showProblem (T ("Voces mixtas"), T ("Hay otra tarea de voz en curso. Espera a que termine."));
            return;
        }
        juce::File src = fullFile;
        if (fullTrack >= 0)
        {
            src = mixLabDir().getChildFile ("completo_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
            if (! owner->engine.saveTrackWav (fullTrack, src))
            {
                owner->hooks.showProblem (T ("Voces mixtas"), T ("No pude leer el audio del canal."));
                return;
            }
        }
        if (! src.existsAsFile()) src = sampleFile;
        std::array<mixlab::Slot, 4> sl;
        for (int i = 0; i < 4; ++i) sl[(size_t) i] = panel->slots[i];
        owner->hooks.setStatus (T ("Voces mixtas: convirtiendo la canci\xc3\xb3n completa con cada voz..."));
        owner->convertMixRecipe (src, sl, name);
    }
};

void VoiceStudio::openMixDialog()
{
    int usable = 0;
    for (auto& v : library.voices) if (v.kind != "training" && v.kind != "mix" && v.sample.isNotEmpty()) ++usable;
    if (usable == 0)
    {
        hooks.showProblem (T ("Voces mixtas"), T ("Necesitas al menos una voz en la lista (crea voces con una muestra o entr\xc3\xa9nala)."));
        return;
    }
    if (mixWindow != nullptr) { mixWindow->toFront (true); return; }
    mixWindow = std::make_unique<MixLabWindow> (*this);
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
            if (v.kind != "training" && v.kind != "mix") { ids.add (v.id); targetBox.addItem (v.name, ids.size() + 1); }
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
