#include "Engine.h"
#include "BuiltIn.h"
#include <algorithm>
#include <map>

static void trimUndo (std::vector<Track::Snap>& st);

Engine::Engine()
{
    formats.registerBasicFormats();
    pluginFormats.addDefaultFormats();
    const char* names[4] = { "Voz", "Instrumental", "Coros", "Extra" };
    for (int i = 0; i < maxTracks; ++i)
        tracks[(size_t) i].name = i < 4 ? juce::String (names[i]) : "Pista " + juce::String (i + 1);
}

Engine::~Engine()
{
    dm.removeChangeListener (&devSaver);
    dm.removeAudioCallback (this);
    dm.closeAudioDevice();
    clearInserts();
    for (int i = 0; i < maxTracks; ++i)
        removeInstrument (i);
}

juce::String Engine::init()
{
    loadKnownPlugins();
    // se recuerda la tarjeta elegida (ASIO, WASAPI...) entre sesiones
    const auto stateFile = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("dispositivo_audio.xml");
    std::unique_ptr<juce::XmlElement> saved;
    if (stateFile.existsAsFile()) saved = juce::XmlDocument::parse (stateFile);
    auto err = dm.initialise (1, 2, saved.get(), true);   // 1 entrada (microfono), 2 salidas
    if (err.isNotEmpty() && saved != nullptr)
        err = dm.initialiseWithDefaultDevices (1, 2);       // la tarjeta guardada no esta: la de siempre
    devSaver.file = stateFile;
    devSaver.dm = &dm;
    dm.addChangeListener (&devSaver);
    dm.addAudioCallback (this);
    return err;
}

void Engine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device != nullptr)
        sampleRate = device->getCurrentSampleRate();
    {
        const juce::ScopedLock rl (renderLock);
        prepareMaster();
    }
    for (auto& t : tracks)
    {
        t.verb.setSampleRate (sampleRate);
        t.verb.reset();
        t.lastWet = -1.0f;
        t.live.reset (sampleRate);
        {
            const juce::ScopedLock il (t.instLock);
            if (t.instrument != nullptr)
            {
                t.instrument->setRateAndBufferSizeDetails (sampleRate, scratch.getNumSamples());
                t.instrument->prepareToPlay (sampleRate, scratch.getNumSamples());
            }
        }
        const juce::ScopedLock sl (t.fxLock);
        for (auto& p : t.inserts)
            if (p != nullptr)
            {
                p->setRateAndBufferSizeDetails (sampleRate, scratch.getNumSamples());
                p->prepareToPlay (sampleRate, scratch.getNumSamples());
            }
    }
}

double Engine::getLongestSeconds() const
{
    int longest = 0;
    for (auto& t : tracks)
        longest = juce::jmax (longest, t.length.load());
    double secs = (double) longest / sampleRate;
    for (auto& t : tracks)
        if (t.isInstrument.load())
        {
            const juce::ScopedLock sl (t.noteLock);
            for (auto& n : t.notes)
                secs = juce::jmax (secs, (n.start + n.len) * 60.0 / juce::jmax (30.0, bpm.load()));
        }
    return secs;
}

bool Engine::startRecording()
{
    bool any = false;
    for (auto& t : tracks)
        any = any || t.armed.load();
    if (! any)
        return false;

    const int start = (int) pos.load();
    const int needed = start + (int) (maxRecordSeconds * sampleRate);

    for (auto& t : tracks)
    {
        if (! t.armed.load() || t.isInstrument.load())
            continue;
        const juce::ScopedLock sl (t.lock);
        // lo de antes se guarda como clips: la grabacion queda encima como un clip nuevo (no se borra nada)
        t.recBase = ensureRegions (t);
        t.recStream = std::make_shared<std::vector<float>> ((size_t) (maxRecordSeconds * sampleRate), 0.0f);
        if (t.clip.getNumChannels() != 2 || t.clip.getNumSamples() < needed)
            t.clip.setSize (2, needed, true, true, false);   // conserva lo que ya habia
    }
    {
        const juce::ScopedLock dl (recDrainLock);
        recFifo.reset();
        recDrained = 0;
        // compensacion de latencia: la voz entra tarde por el trayecto microfono -> Pillo -> auriculares, asi que
        // se coloca antes en la linea de tiempo lo que tardan en entrar y salir los datos
        int lat = 0;
        if (auto* dev = dm.getCurrentAudioDevice())
            lat = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples();
        recLatency = lat;
        recFirstPos = pos.load() - lat;
        recStartPos = pos.load();
        recLoop = loopOn.load() && hasLoopRange();
        recPunch = punchOn.load() && hasLoopRange();
        recA = loopA.load(); recB = loopB.load();
        if (recLoop && (recStartPos < recA || recStartPos >= recB))
        {
            pos = recA;                          // la grabacion en bucle empieza al principio del bucle
            recStartPos = recA;
            recFirstPos = recA - lat;
        }
        recOverruns = 0;
    }
    recording = true;
    playing = true;
    return true;
}

void Engine::drainRecording()
{
    const juce::ScopedLock dl (recDrainLock);
    const int n = recFifo.getNumReady();
    if (n <= 0)
        return;
    int s1, n1, s2, n2;
    recFifo.prepareToRead (n, s1, n1, s2, n2);
    const juce::int64 start = recFirstPos.load() + recDrained;
    for (auto& t : tracks)
    {
        if (! t.armed.load() || t.isInstrument.load())
            continue;
        const juce::ScopedLock sl (t.lock);
        const int size = t.clip.getNumSamples();
        if (size < 1 || t.clip.getNumChannels() < 2)
            continue;
        float* c0 = t.clip.getWritePointer (0);
        float* c1 = t.clip.getWritePointer (1);
        int last = t.length.load();
        auto* stream = t.recStream.get();
        const juce::int64 s0 = start - recFirstPos.load();      // indice dentro de lo grabado
        auto put = [&] (int from, int cnt, juce::int64 sIdx)
        {
            for (int i = 0; i < cnt; ++i)
            {
                const float v = recRing[(size_t) (from + i)];
                const juce::int64 si = sIdx + i;
                if (stream != nullptr && si >= 0 && si < (juce::int64) stream->size()) (*stream)[(size_t) si] = v;
                int pass = 0;
                const juce::int64 idx = recTimeline (si, pass);
                if (idx < 0) continue;
                if (idx >= size) continue;
                if (recPunch && (idx < recA || idx >= recB)) continue;
                c0[idx] = c1[idx] = v;                          // para verlo mientras se graba
                last = juce::jmax (last, (int) idx + 1);
            }
        };
        put (s1, n1, s0);
        put (s2, n2, s0 + n1);
        t.length = last;
        ++t.rev;
    }
    recFifo.finishedRead (n1 + n2);
    recDrained += n1 + n2;
}

juce::int64 Engine::recTimeline (juce::int64 si, int& pass) const
{
    juce::int64 u = recFirstPos.load() + si;     // ya compensado: lo que se canto con la musica en ese punto
    pass = 0;
    if (recLoop && recB > recA && u >= recB)
    {
        const juce::int64 L = recB - recA;
        pass = 1 + (int) ((u - recB) / L);
        u = recA + (u - recB) % L;
    }
    return u;
}

// Al parar: lo grabado pasa a ser un clip (o un clip de tomas si se grabo en bucle) encima de lo que habia
void Engine::finishRecording()
{
    const juce::ScopedLock dl (recDrainLock);
    const juce::int64 total = recDrained;
    for (int ti = 0; ti < activeTracks.load(); ++ti)
    {
        auto& t = tracks[(size_t) ti];
        std::shared_ptr<std::vector<float>> stream;
        std::vector<Track::Region> base;
        {
            const juce::ScopedLock sl (t.lock);
            stream = std::move (t.recStream);
            t.recStream = nullptr;
            base = std::move (t.recBase);
            t.recBase.clear();
        }
        if (stream == nullptr || t.isInstrument.load()) continue;
        const juce::int64 n = std::min<juce::int64> (total, (juce::int64) stream->size());
        auto regs = base;
        if (n > (juce::int64) (0.05 * sampleRate))
        {
            if (recLoop)
            {
                const juce::int64 L = recB - recA;
                int maxPass = 0;
                recTimeline (n - 1, maxPass);
                Track::TakeGroup grp;
                grp.id = nextTakeGroup++;
                grp.start = recA;
                for (int k = 0; k <= maxPass; ++k)
                    grp.takes.push_back (std::make_shared<juce::AudioBuffer<float>> (2, (int) L));
                for (auto& b : grp.takes) b->clear();
                std::vector<juce::int64> filled ((size_t) maxPass + 1, 0);
                for (juce::int64 si = 0; si < n; ++si)
                {
                    int pass = 0;
                    const juce::int64 u = recTimeline (si, pass);
                    if (u < recA || u >= recB) continue;
                    const float v = (*stream)[(size_t) si];
                    grp.takes[(size_t) pass]->setSample (0, (int) (u - recA), v);
                    grp.takes[(size_t) pass]->setSample (1, (int) (u - recA), v);
                    ++filled[(size_t) pass];
                }
                // las vueltas casi vacias (se paro al empezar una) no cuentan como toma
                for (int k = (int) grp.takes.size() - 1; k >= 0 && grp.takes.size() > 1; --k)
                    if (filled[(size_t) k] < (juce::int64) (0.5 * sampleRate))
                    {
                        grp.takes.erase (grp.takes.begin() + k);
                        filled.erase (filled.begin() + k);
                    }
                // suena la ultima vuelta completa (una a medias se queda como toma para elegirla si quieres)
                int pick = (int) grp.takes.size() - 1;
                while (pick > 0 && filled[(size_t) pick] < (juce::int64) ((double) L * 0.95)) --pick;
                Track::Region r;
                r.takeGroup = grp.id;
                r.takeIdx = pick;
                r.src = grp.takes[(size_t) pick];
                r.pos = recA; r.off = 0; r.len = L;
                regs.push_back (r);
                const juce::ScopedLock sl (t.lock);
                t.takeGroups.push_back (std::move (grp));
            }
            else
            {
                juce::int64 first = recFirstPos.load(), a = 0, b = n;
                if (first < 0) a = -first;                           // lo de antes del cero no cabe
                if (recPunch)
                {
                    a = juce::jmax (a, recA - first);
                    b = juce::jmin (b, recB - first);
                }
                if (b - a > (juce::int64) (0.05 * sampleRate))
                {
                    auto src = std::make_shared<juce::AudioBuffer<float>> (2, (int) (b - a));
                    for (int ch = 0; ch < 2; ++ch)
                        src->copyFrom (ch, 0, stream->data() + a, (int) (b - a));
                    Track::Region r;
                    r.src = src; r.pos = first + a; r.off = 0; r.len = b - a;
                    regs.push_back (r);
                }
            }
        }
        // deshacer vuelve a lo de antes de grabar
        juce::AudioBuffer<float> out;
        int len = 0;
        renderRegions (regs, out, len);
        const juce::ScopedLock sl (t.lock);
        Track::Snap sn;
        sn.regions = base;
        sn.fromRegions = true;
        t.undoStack.push_back (std::move (sn));
        trimUndo (t.undoStack);
        t.redoStack.clear();
        t.regions = std::move (regs);
        t.clip = std::move (out);
        t.length = len;
        ++t.rev;
    }
}

bool Engine::setRegionTake (int ti, int idx, int k)
{
    if (ti < 0 || ti >= maxTracks) return false;
    std::vector<Track::Region> regs;
    {
        const juce::ScopedLock sl (tracks[(size_t) ti].lock);
        regs = tracks[(size_t) ti].regions;
        if (idx < 0 || idx >= (int) regs.size() || regs[(size_t) idx].takeGroup == 0) return false;
        for (auto& g : tracks[(size_t) ti].takeGroups)
            if (g.id == regs[(size_t) idx].takeGroup)
            {
                if (k < 0 || k >= (int) g.takes.size()) return false;
                regs[(size_t) idx].src = g.takes[(size_t) k];
                regs[(size_t) idx].takeIdx = k;
            }
    }
    return commitRegions (ti, std::move (regs));
}

int Engine::takeCount (int ti, int group) const
{
    if (ti < 0 || ti >= maxTracks || group == 0) return 0;
    const juce::ScopedLock sl (tracks[(size_t) ti].lock);
    for (auto& g : tracks[(size_t) ti].takeGroups) if (g.id == group) return (int) g.takes.size();
    return 0;
}

bool Engine::readAudio (const juce::File& file, juce::AudioBuffer<float>& dst)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const int numIn = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> src ((int) juce::jmax (1u, reader->numChannels), numIn);
    reader->read (&src, 0, numIn, 0, true, true);

    const double ratio = reader->sampleRate / sampleRate;
    const int numOut = (int) ((double) numIn / ratio);
    dst.setSize (2, numOut);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.process (ratio, src.getReadPointer (juce::jmin (ch, src.getNumChannels() - 1)),
                        dst.getWritePointer (ch), numOut);
    }
    return true;
}

bool Engine::importFile (int trackIndex, const juce::File& file)
{
    if (trackIndex < 0 || trackIndex >= maxTracks)
        return false;
    juce::AudioBuffer<float> dst;
    if (! readAudio (file, dst))
        return false;
    auto& t = tracks[(size_t) trackIndex];
    const juce::ScopedLock sl (t.lock);
    t.regions.clear();
    ++t.rev;
    t.clip = std::move (dst);
    t.length = t.clip.getNumSamples();
    return true;
}

void Engine::clearTrack (int trackIndex)
{
    auto& t = tracks[(size_t) trackIndex];
    const juce::ScopedLock sl (t.lock);
    t.length = 0;
    t.clip.setSize (2, 0);
    t.regions.clear();
    t.takeGroups.clear();
    ++t.rev;
    t.undoStack.clear();
    t.redoStack.clear();
}

bool Engine::removeTrack (int index)
{
    const int n = activeTracks.load();
    if (n <= 1 || index < 0 || index >= n)
        return false;
    stop();

    const juce::ScopedLock rl (renderLock);       // el audio espera mientras reordeno
    for (int j = index; j < n; ++j)
    {
        auto& d = tracks[(size_t) j];
        const bool last = (j == n - 1);
        {
            const juce::ScopedLock a (d.lock);
            if (last)
            {
                d.clip.setSize (2, 0);
                d.regions.clear();
                d.takeGroups.clear();
                d.undoStack.clear();
                d.redoStack.clear();
                d.length = 0;
            }
        }
        if (last)
        {
            d.name = "Canal " + juce::String (j + 1);
            d.gainDb = 0.0f; d.mute = false; d.reverb = 0.0f; d.solo = false; d.pan = 0.0f;
            d.colour = 0; d.armed = false; d.isInstrument = false;
            d.hpfOn = false; d.comp = 0.0f; d.autoVolOn = false; d.autoPanOn = false; d.outTo = -1;
            for (int k = 0; k < Track::maxSends; ++k) { d.sendTo[k] = -1; d.sendDb[k] = -12.0f; d.sendPre[k] = false; }
            { const juce::ScopedLock al (d.autoLock); d.autoVol.clear(); d.autoPan.clear(); d.paramLanes.clear(); }
            for (int k = 0; k < Track::maxInserts; ++k)
            {
                const juce::ScopedLock fl (d.fxLock);
                d.inserts[k].reset();
                d.insertBypass[k] = false;
            }
            {
                const juce::ScopedLock il (d.instLock);
                d.instrument.reset();
            }
            {
                const juce::ScopedLock nl (d.noteLock);
                d.notes.clear();
            }
        }
        else
        {
            auto& s = tracks[(size_t) j + 1];
            d.name = s.name;
            {
                const juce::ScopedLock a (d.lock);
                const juce::ScopedLock b (s.lock);
                d.clip = std::move (s.clip);
                d.regions = std::move (s.regions);
                d.takeGroups = std::move (s.takeGroups);
                s.takeGroups.clear();
                ++d.rev;
                s.regions.clear();
                d.undoStack = std::move (s.undoStack);
                d.redoStack = std::move (s.redoStack);
                s.undoStack.clear(); s.redoStack.clear();
                d.length = s.length.load();
            }
            d.gainDb = s.gainDb.load(); d.mute = s.mute.load(); d.reverb = s.reverb.load(); d.solo = s.solo.load();
            d.pan = s.pan.load(); d.colour = s.colour.load(); d.armed = s.armed.load(); d.isInstrument = s.isInstrument.load();
            d.hpfOn = s.hpfOn.load(); d.comp = s.comp.load(); d.autoVolOn = s.autoVolOn.load(); d.autoPanOn = s.autoPanOn.load();
            d.outTo = s.outTo.load();
            for (int k = 0; k < Track::maxSends; ++k) { d.sendTo[k] = s.sendTo[k].load(); d.sendDb[k] = s.sendDb[k].load(); d.sendPre[k] = s.sendPre[k].load(); }
            {
                const juce::ScopedLock a (d.autoLock);
                const juce::ScopedLock b (s.autoLock);
                d.autoVol = s.autoVol; d.autoPan = s.autoPan; d.paramLanes = s.paramLanes;
            }
            for (int k = 0; k < Track::maxInserts; ++k)
            {
                const juce::ScopedLock a (d.fxLock);
                const juce::ScopedLock b (s.fxLock);
                d.inserts[k] = std::move (s.inserts[k]);
                d.insertBypass[k] = s.insertBypass[k].load();
            }
            {
                const juce::ScopedLock a (d.instLock);
                const juce::ScopedLock b (s.instLock);
                d.instrument = std::move (s.instrument);
            }
            {
                const juce::ScopedLock a (d.noteLock);
                const juce::ScopedLock b (s.noteLock);
                d.notes = std::move (s.notes);
                s.notes.clear();
            }
        }
        d.lastWet = -1.0f;
        d.verb.reset();
        for (auto& x : d.openStart) x = -1.0;
        d.meterL = 0.0f; d.meterR = 0.0f;
    }
    for (int j = 0; j < maxTracks; ++j)        // las salidas que apuntaban a canales movidos se corrigen
    {
        const int v = tracks[(size_t) j].outTo.load();
        if (v == index) tracks[(size_t) j].outTo = -1;
        else if (v > index) tracks[(size_t) j].outTo = v - 1;
        for (int k = 0; k < Track::maxSends; ++k)
        {
            const int sv = tracks[(size_t) j].sendTo[k].load();
            if (sv == index) tracks[(size_t) j].sendTo[k] = -1;
            else if (sv > index) tracks[(size_t) j].sendTo[k] = sv - 1;
        }
    }
    activeTracks = n - 1;
    panic = true;
    ++noteVersion;
    return true;
}

bool Engine::reaches (int from, int to) const
{
    // busqueda por salidas y envios (el grafo no tiene ciclos)
    const int nAct = activeTracks.load();
    bool seen[maxTracks] = {};
    int stack[maxTracks * (Track::maxSends + 1) + 1];
    int sp = 0;
    stack[sp++] = from;
    while (sp > 0)
    {
        const int c = stack[--sp];
        if (c == to) return true;
        if (c < 0 || c >= nAct || seen[c]) continue;
        seen[c] = true;
        auto& t = tracks[(size_t) c];
        const int o = t.outTo.load();
        if (o >= 0 && o < nAct && o != c) stack[sp++] = o;
        for (int k = 0; k < Track::maxSends; ++k)
        {
            const int d = t.sendTo[k].load();
            if (d >= 0 && d < nAct && d != c) stack[sp++] = d;
        }
    }
    return false;
}

bool Engine::setRoute (int from, int to)
{
    if (from < 0 || from >= maxTracks) return false;
    if (to < 0) { tracks[(size_t) from].outTo = -1; return true; }
    if (to >= activeTracks.load() || to == from) return false;
    if (reaches (to, from)) return false;       // si desde 'to' se llega a 'from', habria un ciclo
    tracks[(size_t) from].outTo = to;
    return true;
}

bool Engine::setSend (int from, int slot, int to, float db, bool pre)
{
    if (from < 0 || from >= maxTracks || slot < 0 || slot >= Track::maxSends) return false;
    auto& t = tracks[(size_t) from];
    if (to >= 0)
    {
        if (to >= activeTracks.load() || to == from || reaches (to, from)) return false;
    }
    t.sendDb[slot] = juce::jlimit (-60.0f, 6.0f, db);
    t.sendPre[slot] = pre;
    t.sendTo[slot] = to < 0 ? -1 : to;
    return true;
}

bool Engine::addTrack()
{
    const int n = activeTracks.load();
    if (n >= maxTracks)
        return false;
    activeTracks = n + 1;
    return true;
}

Engine::Snapshot Engine::takeSnapshot() const
{
    Snapshot s {};
    for (int i = 0; i < maxTracks; ++i)
    {
        s.gain[i]   = tracks[(size_t) i].gainDb.load();
        s.mute[i]   = tracks[(size_t) i].mute.load();
        s.reverb[i] = tracks[(size_t) i].reverb.load();
        s.pan[i]    = tracks[(size_t) i].pan.load();
        s.hpf[i]    = tracks[(size_t) i].hpfOn.load();
        s.comp[i]   = tracks[(size_t) i].comp.load();
    }
    s.bpm = bpm.load();
    return s;
}

void Engine::restoreSnapshot (const Snapshot& s)
{
    for (int i = 0; i < maxTracks; ++i)
    {
        tracks[(size_t) i].gainDb = s.gain[i];
        tracks[(size_t) i].mute   = s.mute[i];
        tracks[(size_t) i].reverb = s.reverb[i];
        tracks[(size_t) i].pan    = s.pan[i];
        tracks[(size_t) i].hpfOn  = s.hpf[i];
        tracks[(size_t) i].comp   = s.comp[i];
    }
    bpm = s.bpm;
}

// Suma todas las pistas (con volumen, mute y reverb) en outL/outR (ya puestos a cero).
// running=false: el transporte esta parado; solo suenan los instrumentos (teclado en vivo).
static float autoValueAt (const std::vector<AutoPoint>& pts, double t);

// Mueve los parametros automatizados de un plugin al momento 'sec' (se llama justo antes de procesarlo)
static void applyParamLanes (Track& t, int slot, juce::AudioPluginInstance* p, double sec)
{
    if (p == nullptr || t.paramLanes.empty()) return;
    const juce::ScopedTryLock al (t.autoLock);
    if (! al.isLocked()) return;
    const auto& params = p->getParameters();
    for (auto& ln : t.paramLanes)
    {
        if (ln.slot != slot || ! ln.on || ln.pts.empty() || ln.param < 0 || ln.param >= params.size()) continue;
        const float v = juce::jlimit (0.0f, 1.0f, autoValueAt (ln.pts, sec));
        if (std::abs (v - ln.last) > 1.0e-4f)
        {
            params[ln.param]->setValue (v);
            ln.last = v;
        }
    }
}

static float autoValueAt (const std::vector<AutoPoint>& pts, double t)
{
    if (pts.empty()) return 0.0f;
    if (t <= pts.front().t) return pts.front().v;
    if (t >= pts.back().t)  return pts.back().v;
    for (size_t i = 1; i < pts.size(); ++i)
        if (t <= pts[i].t)
        {
            const double span = pts[i].t - pts[i - 1].t;
            const double f = span > 1.0e-9 ? (t - pts[i - 1].t) / span : 1.0;
            return (float) (pts[i - 1].v + (pts[i].v - pts[i - 1].v) * f);
        }
    return pts.back().v;
}

void Engine::mixBlock (float* outL, float* outR, int n, juce::int64 start, bool running, bool blocking, bool useMaster)
{
    builtin::hostBpm().store (bpm.load());
    if (blocking)
        renderLock.enter();
    else if (! renderLock.tryEnter())
        return;
    struct Releaser { juce::CriticalSection& c; ~Releaser() { c.exit(); } } releaser { renderLock };

    juce::ScopedNoDenormals noDenormals;
    const bool doPanic = panic.exchange (false);

    bool anySolo = false;
    for (auto& t : tracks)
        anySolo = anySolo || t.solo.load();

    // ruteo: los canales que envian a otros se procesan antes (por niveles) y se suman a la entrada del destino
    const int fs = forceSolo.load();
    int order[maxTracks];
    bool active[maxTracks];
    {
        int level[maxTracks];
        const int nAct = activeTracks.load();
        auto nexts = [&] (int c, int* out) -> int      // destinos de un canal: salida + envios
        {
            int k = 0;
            const int o = tracks[(size_t) c].outTo.load();
            if (o >= 0 && o < nAct && o != c) out[k++] = o;
            for (int sIdx = 0; sIdx < Track::maxSends; ++sIdx)
            {
                const int d = tracks[(size_t) c].sendTo[sIdx].load();
                if (d >= 0 && d < nAct && d != c) out[k++] = d;
            }
            return k;
        };
        // nivel = camino mas largo hasta el master: los que mandan se procesan antes que los que reciben
        for (int ti = 0; ti < maxTracks; ++ti) { level[ti] = -1; order[ti] = ti; active[ti] = (fs < 0 && ! anySolo); }
        for (int pass = 0; pass <= maxTracks; ++pass)
        {
            bool changed = false;
            for (int ti = 0; ti < maxTracks; ++ti)
            {
                int nx[Track::maxSends + 1];
                const int cnt = ti < nAct ? nexts (ti, nx) : 0;
                int lv = 0;
                for (int k = 0; k < cnt; ++k) lv = juce::jmax (lv, juce::jmax (0, level[nx[k]]) + 1);
                if (lv != level[ti]) { level[ti] = lv; changed = true; }
            }
            if (! changed) break;
        }
        std::stable_sort (order, order + maxTracks, [&] (int a, int b) { return level[a] > level[b]; });
        if (fs >= 0 || anySolo)           // un canal en solo deja sonar tambien los canales a los que manda
        {
            int stack[maxTracks * (Track::maxSends + 1) + 1];
            int sp = 0;
            for (int ti = 0; ti < maxTracks; ++ti)
                if (fs >= 0 ? ti == fs : tracks[(size_t) ti].solo.load()) stack[sp++] = ti;
            while (sp > 0)
            {
                const int c = stack[--sp];
                if (active[c]) continue;
                active[c] = true;
                int nx[Track::maxSends + 1];
                const int cnt = c < nAct ? nexts (c, nx) : 0;
                for (int k = 0; k < cnt && sp < maxTracks * (Track::maxSends + 1); ++k) if (! active[nx[k]]) stack[sp++] = nx[k];
            }
        }
    }

    // compensacion de latencia: cada canal lee su audio (y sus notas) por delante tanto como tarda en llegar al master
    // (sus plugins + los de los buses por los que pasa), asi todo suena junto y en su sitio
    juce::int64 pathLat[maxTracks];
    int ownLat[maxTracks];
    {
        const int nAct = activeTracks.load();
        for (int ti = 0; ti < maxTracks; ++ti)
        {
            auto& t = tracks[(size_t) ti];
            int lt = t.latency.load();
            {
                const juce::ScopedTryLock fl (t.fxLock);
                if (fl.isLocked())
                {
                    lt = 0;
                    for (int si = 0; si < Track::maxInserts; ++si)
                        if (auto& p = t.inserts[si]; p != nullptr && ! p->isSuspended() && ! t.insertBypass[si].load())
                            lt += juce::jmax (0, p->getLatencySamples());
                }
            }
            if (t.isInstrument.load())
            {
                const juce::ScopedTryLock il (t.instLock);
                if (il.isLocked() && t.instrument != nullptr) lt += juce::jmax (0, t.instrument->getLatencySamples());
            }
            ownLat[ti] = juce::jlimit (0, (int) sampleRate * 2, lt);
            t.latency = ownLat[ti];
        }
        for (int ti = 0; ti < maxTracks; ++ti)
        {
            juce::int64 pl = ownLat[ti];
            int cur = ti;
            for (int hop = 0; hop < maxTracks; ++hop)
            {
                const int nx = tracks[(size_t) cur].outTo.load();
                if (nx < 0 || nx >= nAct || nx == cur) break;
                cur = nx;
                pl += ownLat[cur];
            }
            pathLat[ti] = pl;
            tracks[(size_t) ti].pathLatency = (int) pl;
        }
    }

    int done = 0;
    while (done < n)
    {
        const int m = juce::jmin (n - done, scratch.getNumSamples());
        float* l = scratch.getWritePointer (0);
        float* r = scratch.getWritePointer (1);
        bool busUsed[maxTracks] = {};
        for (int ch = 0; ch < busBuf.getNumChannels(); ++ch)
            juce::FloatVectorOperations::clear (busBuf.getWritePointer (ch), m);

        // sidechain entre canales (Pillo Hueco): audio de cada canal en este trozo, antes de sus efectos
        {
            auto& hub = builtin::sideChain();
            const int nt = juce::jmin (maxTracks, builtin::SideChainHub::maxT);
            hub.numTracks = nt;
            hub.len = juce::jmin (m, hub.buf.getNumSamples());
            for (int ti = 0; ti < nt; ++ti)
            {
                auto& t = tracks[(size_t) ti];
                float* d0 = hub.buf.getWritePointer (2 * ti);
                float* d1 = hub.buf.getWritePointer (2 * ti + 1);
                if (t.isInstrument.load()) continue;           // los instrumentos se copian al renderizarse
                bool got = false;
                if (running && active[ti])
                {
                    const juce::ScopedTryLock sl (t.lock);
                    const int len = t.length.load();
                    if (sl.isLocked() && len > 0 && t.clip.getNumChannels() >= 2)
                    {
                        const float* c0 = t.clip.getReadPointer (0);
                        const float* c1 = t.clip.getReadPointer (1);
                        const juce::int64 base = start + done + pathLat[ti];
                        for (int i = 0; i < hub.len.load(); ++i)
                        {
                            const juce::int64 idx = base + i;
                            const bool inside = idx >= 0 && idx < len;
                            d0[i] = inside ? c0[idx] : 0.0f;
                            d1[i] = inside ? c1[idx] : 0.0f;
                        }
                        got = true;
                    }
                }
                if (! got)
                {
                    juce::FloatVectorOperations::clear (d0, hub.len.load());
                    juce::FloatVectorOperations::clear (d1, hub.len.load());
                }
            }
        }

        for (int oi = 0; oi < maxTracks; ++oi)
        {
            const int ti = order[oi];
            auto& t = tracks[(size_t) ti];
            if (! active[ti])
                continue;

            const juce::int64 base = start + done;
            const juce::int64 readAt = base + pathLat[ti];       // por delante: compensa la latencia de su camino

            if (t.isInstrument.load())
            {
                if (running)
                {
                    const juce::ScopedTryLock il (t.instLock);
                    if (il.isLocked()) applyParamLanes (t, -1, t.instrument.get(), (double) readAt / sampleRate);
                }
                renderInstrument (t, l, r, m, readAt, running, doPanic && done == 0);
                if (ti < builtin::SideChainHub::maxT && m <= builtin::sideChain().buf.getNumSamples())
                {
                    juce::FloatVectorOperations::copy (builtin::sideChain().buf.getWritePointer (2 * ti), l, m);
                    juce::FloatVectorOperations::copy (builtin::sideChain().buf.getWritePointer (2 * ti + 1), r, m);
                }
            }
            else
            {
                const bool hasBus = busUsed[ti];
                if (! running && ! hasBus)
                    continue;
                bool got = false;
                if (running)
                {
                    const juce::ScopedTryLock sl (t.lock);
                    const int len = t.length.load();
                    if (sl.isLocked() && len > 0 && t.clip.getNumChannels() >= 2)
                    {
                        const float* c0 = t.clip.getReadPointer (0);
                        const float* c1 = t.clip.getReadPointer (1);
                        for (int i = 0; i < m; ++i)
                        {
                            const juce::int64 idx = readAt + i;
                            const bool inside = idx >= 0 && idx < len;
                            l[i] = inside ? c0[idx] : 0.0f;
                            r[i] = inside ? c1[idx] : 0.0f;
                        }
                        got = true;
                    }
                }
                if (! got)
                {
                    if (! hasBus)
                        continue;
                    juce::FloatVectorOperations::clear (l, m);
                    juce::FloatVectorOperations::clear (r, m);
                }
            }
            if (busUsed[ti])                         // lo que otros canales envian a este
            {
                juce::FloatVectorOperations::add (l, busBuf.getReadPointer (2 * ti), m);
                juce::FloatVectorOperations::add (r, busBuf.getReadPointer (2 * ti + 1), m);
            }

            // efectos VST3 (antes del fader)
            {
                const juce::ScopedTryLock fl (t.fxLock);
                if (fl.isLocked())
                    for (int si = 0; si < Track::maxInserts; ++si)
                    {
                        auto& p = t.inserts[si];
                        if (p == nullptr || p->isSuspended() || t.insertBypass[si].load())
                            continue;
                        const int chans = juce::jlimit (2, fxBuf.getNumChannels(),
                                                        juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));
                        for (int ch = 0; ch < chans; ++ch)
                        {
                            float* d = fxBuf.getWritePointer (ch);
                            if (ch == 0)      juce::FloatVectorOperations::copy (d, l, m);
                            else if (ch == 1) juce::FloatVectorOperations::copy (d, r, m);
                            else              juce::FloatVectorOperations::clear (d, m);
                        }
                        // con automatizacion se procesa a trozos de 128 muestras para que los cambios sean suaves y puntuales
                        bool laned = false;
                        if (running && ! t.paramLanes.empty())
                        {
                            const juce::ScopedTryLock al (t.autoLock);
                            if (al.isLocked())
                                for (auto& ln : t.paramLanes) laned = laned || (ln.slot == si && ln.on);
                        }
                        const int sub = laned ? 128 : m;
                        for (int off = 0; off < m; off += sub)
                        {
                            const int k = juce::jmin (sub, m - off);
                            if (laned) applyParamLanes (t, si, p.get(), (double) (readAt + off + k / 2) / sampleRate);
                            float* ptrs[16];
                            for (int ch = 0; ch < chans && ch < 16; ++ch) ptrs[ch] = fxBuf.getWritePointer (ch) + off;
                            juce::AudioBuffer<float> view (ptrs, juce::jmin (chans, 16), k);
                            juce::MidiBuffer midi;
                            p->processBlock (view, midi);
                        }
                        juce::FloatVectorOperations::copy (l, fxBuf.getReadPointer (0), m);
                        juce::FloatVectorOperations::copy (r, fxBuf.getReadPointer (juce::jmin (1, chans - 1)), m);
                    }
            }

            // limpieza de graves y compresor del canal
            if (t.hpfOn.load())
            {
                if (t.hpfSr != sampleRate)
                {
                    t.hpfL.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 80.0));
                    t.hpfR.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 80.0));
                    t.hpfSr = sampleRate;
                }
                t.hpfL.processSamples (l, m);
                t.hpfR.processSamples (r, m);
            }
            const float compAmt = t.comp.load();
            if (compAmt > 0.01f)
            {
                const float thr = -10.0f - 16.0f * compAmt;
                const float ratio = 1.5f + 3.5f * compAmt;
                const float makeup = -thr * (1.0f - 1.0f / ratio) * 0.45f;
                const float ca = std::exp (-1.0f / (0.008f * (float) sampleRate));
                const float cr = std::exp (-1.0f / (0.12f * (float) sampleRate));
                float env = t.compEnv;
                for (int i = 0; i < m; ++i)
                {
                    const float lvl = juce::jmax (std::abs (l[i]), std::abs (r[i]));
                    env = lvl > env ? ca * env + (1.0f - ca) * lvl : cr * env + (1.0f - cr) * lvl;
                    const float db = juce::Decibels::gainToDecibels (env, -100.0f);
                    const float over = db - thr;
                    const float gr = (over > 0.0f ? -over * (1.0f - 1.0f / ratio) : 0.0f) + makeup;
                    const float g = juce::Decibels::decibelsToGain (gr);
                    l[i] *= g; r[i] *= g;
                }
                t.compEnv = env;
            }

            // envios antes del fader (solo los corta el mute)
            auto doSends = [&] (bool pre)
            {
                if (t.mute.load()) return;
                for (int k = 0; k < Track::maxSends; ++k)
                {
                    const int d = t.sendTo[k].load();
                    if (d < 0 || d >= activeTracks.load() || d == ti || t.sendPre[k].load() != pre || ! active[d]) continue;
                    const float g = juce::Decibels::decibelsToGain (t.sendDb[k].load(), -60.0f);
                    if (g <= 0.0f) continue;
                    juce::FloatVectorOperations::addWithMultiply (busBuf.getWritePointer (2 * d), l, g, m);
                    juce::FloatVectorOperations::addWithMultiply (busBuf.getWritePointer (2 * d + 1), r, g, m);
                    busUsed[d] = true;
                }
            };
            doSends (true);

            const float baseDb = t.gainDb.load();
            const float basePan = t.pan.load();
            float db0 = baseDb, db1 = baseDb, pn0 = basePan, pn1 = basePan;
            if (t.autoVolOn.load() || t.autoPanOn.load())
            {
                const juce::ScopedTryLock al (t.autoLock);
                if (al.isLocked())
                {
                    const juce::int64 autoAt = readAt - ownLat[ti];   // lo que sale de sus plugins corresponde a este momento
                    const double t0 = (double) autoAt / sampleRate, t1 = (double) (autoAt + m) / sampleRate;
                    if (t.autoVolOn.load() && ! t.autoVol.empty())
                    {
                        db0 = baseDb + autoValueAt (t.autoVol, t0);
                        db1 = baseDb + autoValueAt (t.autoVol, t1);
                    }
                    if (t.autoPanOn.load() && ! t.autoPan.empty())
                    {
                        pn0 = autoValueAt (t.autoPan, t0);
                        pn1 = autoValueAt (t.autoPan, t1);
                    }
                }
            }
            const bool muted = t.mute.load();
            const float gA = muted ? 0.0f : juce::Decibels::decibelsToGain (db0);
            const float gB = muted ? 0.0f : juce::Decibels::decibelsToGain (db1);
            for (int i = 0; i < m; ++i)
            {
                const float f = (float) (i + 1) / (float) m;
                const float gain = gA + (gB - gA) * f;
                const float pn = juce::jlimit (-1.0f, 1.0f, pn0 + (pn1 - pn0) * f);
                const float gl = pn > 0.0f ? 1.0f - pn : 1.0f;
                const float gr = pn < 0.0f ? 1.0f + pn : 1.0f;
                l[i] *= gain * gl;
                r[i] *= gain * gr;
            }

            doSends (false);                         // envios despues del fader

            const float wet = t.reverb.load();
            if (wet > 0.001f)
            {
                if (wet != t.lastWet)
                {
                    juce::Reverb::Parameters p;
                    p.roomSize = 0.55f;
                    p.damping  = 0.5f;
                    p.wetLevel = wet * 0.5f;
                    p.dryLevel = 1.0f;
                    p.width    = 1.0f;
                    t.verb.setParameters (p);
                    t.lastWet = wet;
                }
                t.verb.processStereo (l, r, m);
            }

            float pl = 0.0f, pr = 0.0f;
            const int dst = t.outTo.load();
            const bool toBus = dst >= 0 && dst < activeTracks.load() && dst != ti && active[dst];
            for (int i = 0; i < m; ++i)
            {
                pl = juce::jmax (pl, std::abs (l[i]));
                pr = juce::jmax (pr, std::abs (r[i]));
                if (! toBus)
                {
                    outL[done + i] += l[i];
                    outR[done + i] += r[i];
                }
            }
            if (toBus)
            {
                juce::FloatVectorOperations::add (busBuf.getWritePointer (2 * dst), l, m);
                juce::FloatVectorOperations::add (busBuf.getWritePointer (2 * dst + 1), r, m);
                busUsed[dst] = true;
            }
            if (pl > t.meterL.load()) t.meterL = pl;
            if (pr > t.meterR.load()) t.meterR = pr;
        }
        done += m;
    }

    if (useMaster)
    {
        if (masterOn.load())
            applyMaster (outL, outR, n, doPanic);

        const float g = juce::Decibels::decibelsToGain (masterFaderDb.load(), -80.0f);
        if (g != 1.0f || lastFaderGain != 1.0f)
        {
            for (int i = 0; i < n; ++i)
            {
                const float gi = lastFaderGain + (g - lastFaderGain) * (float) (i + 1) / (float) n;
                outL[i] *= gi;
                outR[i] *= gi;
            }
            lastFaderGain = g;
        }
        float pl = 0.0f, pr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            pl = juce::jmax (pl, std::abs (outL[i]));
            pr = juce::jmax (pr, std::abs (outR[i]));
        }
        if (pl > masterMeterL.load()) masterMeterL = pl;
        if (pr > masterMeterR.load()) masterMeterR = pr;
    }
}

void Engine::prepareMaster()
{
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) 8192, (juce::uint32) 2 };
    masterChain.prepare (spec);
    masterChain.get<0>().state = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate, 30.0f);
    auto& comp = masterChain.get<1>();
    comp.setThreshold (-16.0f);
    comp.setRatio (1.8f);
    comp.setAttack (30.0f);
    comp.setRelease (250.0f);
    masterChain.get<2>().setRampDurationSeconds (0.05);
    auto& lim = masterChain.get<3>();
    lim.setThreshold (-1.0f);
    lim.setRelease (80.0f);
    lastMakeup = 1000.0f;
    for (int b = 0; b < masterEqBands; ++b)
    {
        masterEqF[b].prepare (spec);
        lastEq[b] = 1000.0f;
    }
}

void Engine::applyMaster (float* l, float* r, int n, bool doReset)
{
    if (doReset)
    {
        masterChain.reset();
        for (auto& f : masterEqF) f.reset();
    }
    {
        static const float freq[masterEqBands] = { 120.0f, 400.0f, 1600.0f, 5000.0f, 10000.0f };
        for (int b = 0; b < masterEqBands; ++b)
        {
            const float g = masterEq[b].load();
            if (g != lastEq[b])
            {
                const float gain = juce::Decibels::decibelsToGain (g);
                masterEqF[b].state = b == 0 ? juce::dsp::IIR::Coefficients<float>::makeLowShelf (sampleRate, freq[b], 0.7f, gain)
                                   : b == masterEqBands - 1 ? juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, freq[b], 0.7f, gain)
                                   : juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, freq[b], 0.9f, gain);
                lastEq[b] = g;
            }
            if (std::abs (g) > 0.01f)
            {
                float* ch[2] = { l, r };
                juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
                juce::dsp::ProcessContextReplacing<float> ctx (blk);
                masterEqF[b].process (ctx);
            }
        }
    }
    const float mk = masterMakeupDb.load();
    if (mk != lastMakeup)
    {
        masterChain.get<2>().setGainDecibels (mk);
        lastMakeup = mk;
    }
    int done = 0;
    while (done < n)
    {
        const int m = juce::jmin (8192, n - done);
        float* ch[2] = { l + done, r + done };
        juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) m);
        juce::dsp::ProcessContextReplacing<float> ctx (blk);
        masterChain.process (ctx);
        done += m;
    }
}

void Engine::renderOffline (int soloTrack, bool withMaster, const std::function<bool (const float*, const float*, int)>& sink)
{
    stop();
    const juce::int64 total = (juce::int64) (getLongestSeconds() * sampleRate) + (juce::int64) sampleRate;
    forceSolo = soloTrack;
    panic = true;
    for (auto& t : tracks) { t.verb.reset(); t.lastWet = -1.0f; }

    juce::AudioBuffer<float> block (2, 8192);
    for (juce::int64 p = 0; p < total; p += block.getNumSamples())
    {
        const int n = (int) std::min<juce::int64> (block.getNumSamples(), total - p);
        block.clear();
        mixBlock (block.getWritePointer (0), block.getWritePointer (1), n, p, true, true, withMaster);
        if (! sink (block.getReadPointer (0), block.getReadPointer (1), n))
            break;
    }
    forceSolo = -1;
    panic = true;
    for (auto& t : tracks) { t.verb.reset(); t.lastWet = -1.0f; }
}

// Genera el audio de una pista de instrumento: notas del piano roll (si suena el transporte) + teclado en vivo.
void Engine::renderInstrument (Track& t, float* l, float* r, int m, juce::int64 base, bool running, bool doPanic)
{
    juce::FloatVectorOperations::clear (l, m);
    juce::FloatVectorOperations::clear (r, m);

    const juce::ScopedTryLock il (t.instLock);
    if (! il.isLocked() || t.instrument == nullptr || t.instrument->isSuspended())
        return;
    auto& p = *t.instrument;

    juce::MidiBuffer midi;
    if (doPanic)
    {
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        midi.addEvent (juce::MidiMessage::allSoundOff (1), 0);
    }
    t.live.removeNextBlockOfMessages (midi, m);

    if (running)
    {
        const juce::ScopedTryLock nl (t.noteLock);
        if (nl.isLocked())
        {
            const double secPerBeat = 60.0 / juce::jmax (30.0, bpm.load());
            for (auto& n : t.notes)      // primero los finales, para que una nota pueda repetirse
            {
                const juce::int64 ne = (juce::int64) ((n.start + n.len) * secPerBeat * sampleRate);
                if (ne >= base && ne < base + m)
                    midi.addEvent (juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, n.pitch + t.transpose.load())), (int) (ne - base));
            }
            for (auto& n : t.notes)
            {
                if (n.muted) continue;
                const juce::int64 ns = (juce::int64) (n.start * secPerBeat * sampleRate);
                if (ns >= base && ns < base + m)
                    midi.addEvent (juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, n.pitch + t.transpose.load()), (juce::uint8) juce::jlimit (1, 127, n.vel)), (int) (ns - base));
            }
        }
    }

    const int chans = juce::jlimit (2, fxBuf.getNumChannels(),
                                    juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()));
    for (int ch = 0; ch < chans; ++ch)
        juce::FloatVectorOperations::clear (fxBuf.getWritePointer (ch), m);
    juce::AudioBuffer<float> view (fxBuf.getArrayOfWritePointers(), chans, m);
    p.processBlock (view, midi);

    juce::FloatVectorOperations::copy (l, fxBuf.getReadPointer (0), m);
    juce::FloatVectorOperations::copy (r, fxBuf.getReadPointer (p.getTotalNumOutputChannels() > 1 ? 1 : 0), m);
}

void Engine::addClick (float* outL, float* outR, int n, juce::int64 start)
{
    const juce::int64 beatLen = (juce::int64) (sampleRate * 60.0 / juce::jmax (30.0, bpm.load()));
    const int clickLen = (int) (0.04 * sampleRate);
    if (beatLen <= clickLen)
        return;
    for (int i = 0; i < n; ++i)
    {
        const juce::int64 idx = start + i;
        const int phase = (int) (idx % beatLen);
        if (phase >= clickLen)
            continue;
        const double t = (double) phase / sampleRate;
        const bool accent = ((idx / beatLen) % 4) == 0;
        const float s = (float) (std::sin (juce::MathConstants<double>::twoPi * (accent ? 1600.0 : 1000.0) * t)
                                 * std::exp (-t * 110.0) * 0.35);
        outL[i] += s;
        outR[i] += s;
    }
}

void Engine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                               float* const* out, int numOut, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::clear (out[ch], numSamples);

    // Medidor de entrada: siempre activo, para ver el nivel antes de grabar
    const float inGain = juce::Decibels::decibelsToGain (inputGainDb.load());
    float blockPeak = 0.0f;
    if (numIn > 0 && in[0] != nullptr)
        for (int i = 0; i < numSamples; ++i)
            blockPeak = juce::jmax (blockPeak, std::abs (in[0][i]) * inGain);
    inputPeak = juce::jmax (blockPeak, inputPeak.load() * 0.92f);

    // Dictado para Jhivi: copia del microfono a su propia cola
    if (dictating.load() && numIn > 0 && in[0] != nullptr)
    {
        int s1, n1, s2, n2;
        dictFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) dictRing[(size_t) (s1 + i)] = juce::jlimit (-1.0f, 1.0f, in[0][i] * inGain);
        for (int i = 0; i < n2; ++i) dictRing[(size_t) (s2 + i)] = juce::jlimit (-1.0f, 1.0f, in[0][n1 + i] * inGain);
        dictFifo.finishedWrite (n1 + n2);
    }

    if (numOut < 2 || out[0] == nullptr || out[1] == nullptr)
        return;

    const bool running = playing.load();
    const juce::int64 p = pos.load();

    // Grabacion: el microfono se copia a una cola sin bloqueos; drainRecording() la pasa a las pistas armadas
    if (running && recording.load() && numIn > 0 && in[0] != nullptr)
    {
        int s1, n1, s2, n2;
        recFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
        if (n1 + n2 == numSamples)
        {
            for (int i = 0; i < n1; ++i) recRing[(size_t) (s1 + i)] = juce::jlimit (-1.0f, 1.0f, in[0][i] * inGain);
            for (int i = 0; i < n2; ++i) recRing[(size_t) (s2 + i)] = juce::jlimit (-1.0f, 1.0f, in[0][n1 + i] * inGain);
            recFifo.finishedWrite (numSamples);
        }
        else
            ++recOverruns;
    }

    // bucle: al llegar al final del tramo se sigue desde el principio dentro del mismo bloque
    const juce::int64 la = loopA.load(), lb = loopB.load();
    const bool wrap = running && loopOn.load() && lb - la > (juce::int64) (0.1 * sampleRate) && p < lb && p + numSamples > lb;
    const int firstPart = wrap ? (int) (lb - p) : numSamples;
    mixBlock (out[0], out[1], firstPart, p, running, false);
    if (wrap)
    {
        panic = true;                          // notas colgadas de la vuelta anterior
        mixBlock (out[0] + firstPart, out[1] + firstPart, numSamples - firstPart, la, running, false);
    }
    if (cantaMuteProject.load() && numOut >= 2 && out[0] != nullptr && out[1] != nullptr)
    {
        juce::FloatVectorOperations::clear (out[0], numSamples);
        juce::FloatVectorOperations::clear (out[1], numSamples);
    }
    if (numOut >= 2 && out[0] != nullptr && out[1] != nullptr)
        renderGuide (out[0], out[1], numSamples, p, running);
    {
        const juce::SpinLock::ScopedLockType sl (previewLock);
        if (preview != nullptr)
        {
            if (preview->exclusive())
            {
                juce::FloatVectorOperations::clear (out[0], numSamples);
                juce::FloatVectorOperations::clear (out[1], numSamples);
            }
            preview->render (out[0], out[1], numSamples, sampleRate);
        }
    }
    if (! running)
        return;
    if (metronome.load())
        addClick (out[0], out[1], numSamples, p);

    pos = wrap ? la + (numSamples - firstPart) : p + numSamples;
}

// Pillo Canta: voz guia sencilla (seno con un poco de armonicos), con ataque/salida suaves y portamento corto
void Engine::renderGuide (float* L, float* R, int n, juce::int64 p, bool running)
{
    const bool notesOn = running && guideOn.load();
    int aud = auditionLeft.load();
    const bool refOn = running && guideRefOn.load();
    if (! notesOn && ! refOn && aud <= 0 && guideEnv < 1.0e-4f)
        return;
    const juce::SpinLock::ScopedTryLockType sl (guideLock);
    if (! sl.isLocked())
        return;
    if (refOn && guideRef.getNumChannels() > 0)
    {
        const int len = guideRef.getNumSamples();
        const float* a = guideRef.getReadPointer (0);
        const float* b = guideRef.getReadPointer (juce::jmin (1, guideRef.getNumChannels() - 1));
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 idx = p + i;
            if (idx < 0 || idx >= len) continue;
            L[i] += a[idx]; R[i] += b[idx];
        }
    }
    if (! notesOn && aud <= 0 && guideEnv < 1.0e-4f)
        return;
    const double sr = sampleRate, spb = 60.0 / juce::jmax (30.0, bpm.load());
    const float lvl = guideLevel.load();
    const int audP = auditionPitch.load();
    const float att = 1.0f / (float) (0.012 * sr), rel = 1.0f / (float) (0.07 * sr);
    const double glide = 1.0 - std::exp (-1.0 / (0.03 * sr));
    int pitch = -1;
    for (int i = 0; i < n; ++i)
    {
        if ((i & 31) == 0)
        {
            pitch = -1;
            if (aud > 0) pitch = audP;
            else if (notesOn)
            {
                const double beat = (double) (p + i) / sr / spb;
                for (auto& g : guideNotes)
                {
                    if (g.start > beat) break;
                    if (beat < g.start + g.len - 0.03) pitch = g.pitch;
                }
            }
        }
        if (aud > 0) --aud;
        const bool on = pitch >= 0;
        if (on)
        {
            double semis = 0.0;
            if (aud <= 0 && ! guideSemis.empty())
            {
                const double x = (double) (p + i) / sr / spb * 32.0;
                const int k = (int) x;
                if (k >= 0 && k < (int) guideSemis.size()) semis = guideSemis[(size_t) k];
            }
            const double target = 440.0 * std::pow (2.0, (pitch + semis - 69) / 12.0);
            guideHz = guideHz <= 0.0 || guideEnv < 1.0e-3f ? target : guideHz + (target - guideHz) * glide;
            guideEnv = juce::jmin (1.0f, guideEnv + att);
        }
        else guideEnv = juce::jmax (0.0f, guideEnv - rel);
        if (guideEnv <= 0.0f || guideHz <= 0.0) continue;
        guidePhase += guideHz / sr;
        if (guidePhase >= 1.0) guidePhase -= 1.0;
        const double ph = guidePhase * juce::MathConstants<double>::twoPi;
        const float v = (float) (std::sin (ph) + 0.28 * std::sin (2.0 * ph) + 0.1 * std::sin (3.0 * ph)) * 0.7f * lvl * guideEnv;
        L[i] += v; R[i] += v;
    }
    auditionLeft = aud;
}

//==============================================================================
// Edicion de audio
// Historial: hasta 100 pasos por canal, sin pasar de ~768 MB de audio guardado (se olvidan los mas viejos)
static void trimUndo (std::vector<Track::Snap>& st)
{
    auto bytes = [&st]
    {
        size_t b = 0;
        for (auto& sn : st) b += (size_t) sn.buf.getNumChannels() * (size_t) sn.buf.getNumSamples() * sizeof (float);
        return b;
    };
    while (st.size() > 100 || (st.size() > 1 && bytes() > (size_t) 768 * 1024 * 1024))
        st.erase (st.begin());
}

void Engine::pushUndoRange (Track& t, int a, int b)
{
    Track::Snap sn;
    sn.len = t.length.load();
    sn.regions = t.regions;
    sn.rangeAt = a;
    ++t.rev;
    t.regions.clear();
    sn.buf.setSize (2, juce::jmax (1, b - a));
    for (int ch = 0; ch < 2 && b > a && t.clip.getNumChannels() >= 2; ++ch)
        sn.buf.copyFrom (ch, 0, t.clip, ch, a, b - a);
    t.undoStack.push_back (std::move (sn));
    trimUndo (t.undoStack);
    t.redoStack.clear();
}

void Engine::pushUndo (Track& t)
{
    const int len = t.length.load();
    Track::Snap sn;
    sn.len = len;
    sn.regions = t.regions;          // al deshacer vuelven los clips
    ++t.rev;
    t.regions.clear();               // la edicion se hace sobre el audio que suena: los clips se unen
    sn.buf.setSize (2, juce::jmax (1, len));
    for (int ch = 0; ch < 2 && len > 0 && t.clip.getNumChannels() >= 2; ++ch)
        sn.buf.copyFrom (ch, 0, t.clip, ch, 0, len);
    t.undoStack.push_back (std::move (sn));
    trimUndo (t.undoStack);
    t.redoStack.clear();
}

bool Engine::deleteRange (int ti, juce::int64 from, juce::int64 to)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    const int len = t.length.load();
    const int a = (int) std::clamp<juce::int64> (from, 0, len);
    const int b = (int) std::clamp<juce::int64> (to, a, len);
    if (b <= a || t.clip.getNumChannels() < 2)
        return false;
    pushUndo (t);
    const int tailN = len - b;
    if (tailN > 0)
    {
        juce::AudioBuffer<float> tail (2, tailN);
        for (int ch = 0; ch < 2; ++ch)
            tail.copyFrom (ch, 0, t.clip, ch, b, tailN);
        for (int ch = 0; ch < 2; ++ch)
            t.clip.copyFrom (ch, a, tail, ch, 0, tailN);
    }
    t.clip.clear (len - (b - a), b - a);
    t.length = len - (b - a);
    return true;
}

bool Engine::silenceRange (int ti, juce::int64 from, juce::int64 to)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    const int len = t.length.load();
    const int a = (int) std::clamp<juce::int64> (from, 0, len);
    const int b = (int) std::clamp<juce::int64> (to, a, len);
    if (b <= a || t.clip.getNumChannels() < 2)
        return false;
    pushUndoRange (t, a, b);
    t.clip.clear (a, b - a);
    return true;
}

bool Engine::shiftTrack (int ti, juce::int64 delta)
{
    auto& t = tracks[(size_t) ti];
    if (hasRegions (ti))
    {
        // con clips: se mueven todos los clips (los que se salen por el principio se recortan)
        std::vector<Track::Region> regs;
        { const juce::ScopedLock sl (t.lock); regs = t.regions; }
        for (auto& r : regs)
        {
            r.pos += delta;
            if (r.pos < 0) { const auto cut = std::min<juce::int64> (-r.pos, r.len - 1); r.off += cut; r.len -= cut; r.pos = 0; }
        }
        return delta != 0 && commitRegions (ti, std::move (regs));
    }
    const juce::ScopedLock sl (t.lock);
    const int len = t.length.load();
    if (delta == 0 || len <= 0 || t.clip.getNumChannels() < 2)
        return false;
    pushUndo (t);

    if (delta > 0)
    {
        const int newLen = len + (int) delta;
        juce::AudioBuffer<float> tmp (2, len);
        for (int ch = 0; ch < 2; ++ch)
            tmp.copyFrom (ch, 0, t.clip, ch, 0, len);
        if (t.clip.getNumSamples() < newLen)
            t.clip.setSize (2, newLen, true, true, false);
        t.clip.clear (0, (int) delta);
        for (int ch = 0; ch < 2; ++ch)
            t.clip.copyFrom (ch, (int) delta, tmp, ch, 0, len);
        t.length = newLen;
    }
    else
    {
        const int drop = (int) std::min<juce::int64> (-delta, len);
        const int tailN = len - drop;
        if (tailN > 0)
        {
            juce::AudioBuffer<float> tmp (2, tailN);
            for (int ch = 0; ch < 2; ++ch)
                tmp.copyFrom (ch, 0, t.clip, ch, drop, tailN);
            for (int ch = 0; ch < 2; ++ch)
                t.clip.copyFrom (ch, 0, tmp, ch, 0, tailN);
        }
        t.clip.clear (tailN, drop);
        t.length = tailN;
    }
    return true;
}

// Mezcla los clips: cada clip tapa a los de debajo; sus fundidos dejan ver lo de debajo (fundido cruzado)
static void renderRegs (const std::vector<Track::Region>& regs, juce::AudioBuffer<float>& out, int& len)
{
    juce::int64 end = 0;
    for (auto& r : regs) end = std::max (end, r.pos + r.len);
    len = (int) std::min<juce::int64> (end, (juce::int64) 0x7fffffff);
    out.setSize (2, juce::jmax (1, len));
    out.clear();
    for (auto& r : regs)
    {
        if (r.muted || r.src == nullptr || r.len <= 0) continue;
        const float g = juce::Decibels::decibelsToGain (r.gainDb);
        const int n = (int) r.len, fi = juce::jmin (r.fadeIn, n), fo = juce::jmin (r.fadeOut, n);
        const int srcCh = r.src->getNumChannels();
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* in = r.src->getReadPointer (juce::jmin (ch, srcCh - 1)) + r.off;
            float* o = out.getWritePointer (ch) + r.pos;
            for (int i = 0; i < n; ++i)
            {
                float env = 1.0f;
                if (i < fi) env = std::sin (juce::MathConstants<float>::halfPi * (float) i / (float) fi);
                if (n - 1 - i < fo) env = juce::jmin (env, std::sin (juce::MathConstants<float>::halfPi * (float) (n - 1 - i) / (float) fo));
                o[i] = env >= 1.0f ? in[i] * g : o[i] * (1.0f - env) + in[i] * g * env;
            }
        }
    }
}

static void restoreSnap (Track& t, const Track::Snap& sn)
{
    ++t.rev;
    t.regions = sn.regions;
    if (sn.rangeAt >= 0)
    {
        const int n = sn.buf.getNumSamples();
        if (t.clip.getNumChannels() != 2 || t.clip.getNumSamples() < sn.rangeAt + n)
            t.clip.setSize (2, sn.rangeAt + n, true, true, false);
        for (int ch = 0; ch < 2; ++ch) t.clip.copyFrom (ch, sn.rangeAt, sn.buf, ch, 0, n);
        t.length = sn.len;
        return;
    }
    if (sn.fromRegions)
    {
        int len = 0;
        renderRegs (sn.regions, t.clip, len);
        t.length = len;
        return;
    }
    const int len = sn.len;
    if (t.clip.getNumChannels() != 2 || t.clip.getNumSamples() < len)
        t.clip.setSize (2, juce::jmax (1, len), true, true, false);
    for (int ch = 0; ch < 2 && len > 0; ++ch)
        t.clip.copyFrom (ch, 0, sn.buf, ch, 0, len);
    t.length = len;
}

static Track::Snap currentSnap (const Track& t);

// Estado actual guardado del mismo modo que 'like' (para rehacer lo que se deshace)
static Track::Snap currentSnapLike (const Track& t, const Track::Snap& like)
{
    if (like.rangeAt < 0 || ! t.regions.empty()) return currentSnap (t);
    Track::Snap sn;
    sn.len = t.length.load();
    sn.rangeAt = like.rangeAt;
    const int n = juce::jmin (like.buf.getNumSamples(), juce::jmax (0, t.clip.getNumSamples() - like.rangeAt));
    sn.buf.setSize (2, juce::jmax (1, n));
    for (int ch = 0; ch < 2 && n > 0 && t.clip.getNumChannels() >= 2; ++ch)
        sn.buf.copyFrom (ch, 0, t.clip, ch, like.rangeAt, n);
    return sn;
}

static Track::Snap currentSnap (const Track& t)
{
    Track::Snap sn;
    sn.len = t.length.load();
    sn.regions = t.regions;
    if (! t.regions.empty())
    {
        sn.fromRegions = true;       // basta con los clips: el audio se vuelve a calcular
        return sn;
    }
    sn.buf.setSize (2, juce::jmax (1, sn.len));
    for (int ch = 0; ch < 2 && sn.len > 0 && t.clip.getNumChannels() >= 2; ++ch)
        sn.buf.copyFrom (ch, 0, t.clip, ch, 0, sn.len);
    return sn;
}

//==============================================================================
// Clips
void Engine::renderRegions (const std::vector<Track::Region>& regs, juce::AudioBuffer<float>& out, int& len) const
{
    renderRegs (regs, out, len);
}

std::vector<Track::Region> Engine::ensureRegions (const Track& t) const
{
    if (! t.regions.empty()) return t.regions;
    std::vector<Track::Region> v;
    const int len = juce::jmin (t.length.load(), t.clip.getNumSamples());
    if (len <= 0 || t.clip.getNumChannels() < 2) return v;
    auto src = std::make_shared<juce::AudioBuffer<float>> (2, len);
    for (int ch = 0; ch < 2; ++ch) src->copyFrom (ch, 0, t.clip, ch, 0, len);
    // el silencio del principio no forma parte del clip
    int first = 0;
    while (first < len && std::abs (src->getSample (0, first)) < 1.0e-6f && std::abs (src->getSample (1, first)) < 1.0e-6f) ++first;
    if (first >= len) first = 0;
    Track::Region r;
    r.src = src; r.pos = first; r.off = first; r.len = len - first;
    v.push_back (r);
    return v;
}

std::vector<Track::Region> Engine::getRegions (int ti) const
{
    if (ti < 0 || ti >= maxTracks) return {};
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (! t.regions.empty()) return t.regions;
    std::vector<Track::Region> v;
    const int len = juce::jmin (t.length.load(), t.clip.getNumSamples());
    if (len <= 0 || t.isInstrument.load()) return v;
    int first = 0;                                    // sin copiar: solo para dibujar
    if (t.clip.getNumChannels() >= 2)
        while (first < len && std::abs (t.clip.getSample (0, first)) < 1.0e-6f && std::abs (t.clip.getSample (1, first)) < 1.0e-6f) ++first;
    if (first >= len) first = 0;
    Track::Region r; r.pos = first; r.off = first; r.len = len - first;
    v.push_back (r);
    return v;
}

bool Engine::hasRegions (int ti) const
{
    if (ti < 0 || ti >= maxTracks) return false;
    const juce::ScopedLock sl (tracks[(size_t) ti].lock);
    return ! tracks[(size_t) ti].regions.empty();
}

bool Engine::commitRegions (int ti, std::vector<Track::Region> regs, bool undo)
{
    if (ti < 0 || ti >= maxTracks) return false;
    juce::AudioBuffer<float> out;
    int len = 0;
    renderRegs (regs, out, len);                      // fuera del lock: el audio no se corta mientras se calcula
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (undo)
    {
        t.undoStack.push_back (currentSnap (t));
        trimUndo (t.undoStack);
        t.redoStack.clear();
    }
    t.regions = std::move (regs);
    t.clip = std::move (out);
    t.length = len;
    ++t.rev;
    return true;
}

namespace
{
    template <typename Fn>
    bool editRegions (Engine& e, std::vector<Track::Region> regs, int ti, int idx, Fn fn)
    {
        if (idx < 0 || idx >= (int) regs.size()) return false;
        if (! fn (regs, idx)) return false;
        return e.commitRegions (ti, std::move (regs));
    }
}

#define PILLO_REGS(ti) \
    if (ti < 0 || ti >= maxTracks) return false; \
    std::vector<Track::Region> regs; \
    { const juce::ScopedLock sl (tracks[(size_t) ti].lock); regs = ensureRegions (tracks[(size_t) ti]); }

bool Engine::moveRegion (int ti, int idx, juce::int64 newPos)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [newPos] (std::vector<Track::Region>& v, int i)
    {
        auto r = v[(size_t) i];
        r.pos = std::max<juce::int64> (0, newPos);
        v.erase (v.begin() + i);
        v.push_back (r);                          // el que se mueve queda encima
        return true;
    });
}

bool Engine::moveRegionToTrack (int from, int idx, int to, juce::int64 newPos)
{
    if (to == from) return moveRegion (from, idx, newPos);
    if (to < 0 || to >= activeTracks.load() || tracks[(size_t) to].isInstrument.load()) return false;
    PILLO_REGS (from)
    if (idx < 0 || idx >= (int) regs.size()) return false;
    std::vector<Track::Region> dst;
    { const juce::ScopedLock sl (tracks[(size_t) to].lock); dst = ensureRegions (tracks[(size_t) to]); }
    auto r = regs[(size_t) idx];
    regs.erase (regs.begin() + idx);
    r.pos = std::max<juce::int64> (0, newPos);
    r.takeGroup = 0;                              // las otras tomas se quedan en su canal
    dst.push_back (r);
    return commitRegions (from, std::move (regs)) && commitRegions (to, std::move (dst));
}

bool Engine::trimRegion (int ti, int idx, juce::int64 newStart, juce::int64 newEnd)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [newStart, newEnd] (std::vector<Track::Region>& v, int i)
    {
        auto& r = v[(size_t) i];
        const juce::int64 srcStart = r.pos - r.off;                       // donde quedaria el principio del original
        const juce::int64 srcEnd = srcStart + (r.src != nullptr ? r.src->getNumSamples() : r.off + r.len);
        const juce::int64 a = std::clamp<juce::int64> (newStart, std::max<juce::int64> (0, srcStart), srcEnd - 64);
        const juce::int64 b = std::clamp<juce::int64> (newEnd, a + 64, srcEnd);
        r.off = a - srcStart; r.pos = a; r.len = b - a;
        r.fadeIn = (int) std::min<juce::int64> (r.fadeIn, r.len / 2);
        r.fadeOut = (int) std::min<juce::int64> (r.fadeOut, r.len / 2);
        return true;
    });
}

bool Engine::setRegionFades (int ti, int idx, int fi, int fo)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [fi, fo] (std::vector<Track::Region>& v, int i)
    {
        auto& r = v[(size_t) i];
        r.fadeIn = (int) std::clamp<juce::int64> (fi, 0, r.len);
        r.fadeOut = (int) std::clamp<juce::int64> (fo, 0, r.len - r.fadeIn);
        return true;
    });
}

bool Engine::setRegionGain (int ti, int idx, float db)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [db] (std::vector<Track::Region>& v, int i)
    { v[(size_t) i].gainDb = juce::jlimit (-60.0f, 24.0f, db); return true; });
}

bool Engine::setRegionMuted (int ti, int idx, bool m)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [m] (std::vector<Track::Region>& v, int i)
    { v[(size_t) i].muted = m; return true; });
}

bool Engine::splitRegion (int ti, juce::int64 at)
{
    PILLO_REGS (ti)
    for (int i = (int) regs.size() - 1; i >= 0; --i)
    {
        auto r = regs[(size_t) i];
        if (at <= r.pos + 32 || at >= r.pos + r.len - 32) continue;
        auto left = r, right = r;
        left.len = at - r.pos;
        left.fadeOut = 0;
        left.fadeIn = (int) std::min<juce::int64> (r.fadeIn, left.len);
        right.pos = at; right.off = r.off + left.len; right.len = r.len - left.len;
        right.fadeIn = 0;
        right.fadeOut = (int) std::min<juce::int64> (r.fadeOut, right.len);
        regs[(size_t) i] = left;
        regs.insert (regs.begin() + i + 1, right);
        return commitRegions (ti, std::move (regs));
    }
    return false;
}

bool Engine::deleteRegion (int ti, int idx)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [] (std::vector<Track::Region>& v, int i)
    { v.erase (v.begin() + i); return true; });
}

bool Engine::duplicateRegion (int ti, int idx)
{
    PILLO_REGS (ti)
    return editRegions (*this, std::move (regs), ti, idx, [] (std::vector<Track::Region>& v, int i)
    {
        auto r = v[(size_t) i];
        r.pos += r.len;
        v.push_back (r);
        return true;
    });
}

bool Engine::consolidateRegions (int ti)
{
    if (ti < 0 || ti >= maxTracks) return false;
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (t.regions.empty()) return false;
    t.undoStack.push_back (currentSnap (t));
    t.redoStack.clear();
    t.regions.clear();               // el audio que suena ya es la mezcla de los clips
    ++t.rev;
    return true;
}
#undef PILLO_REGS

bool Engine::undoAudio (int ti)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (t.undoStack.empty())
        return false;
    t.redoStack.push_back (currentSnapLike (t, t.undoStack.back()));
    trimUndo (t.redoStack);
    restoreSnap (t, t.undoStack.back());
    t.undoStack.pop_back();
    return true;
}

bool Engine::redoAudio (int ti)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (t.redoStack.empty())
        return false;
    t.undoStack.push_back (currentSnapLike (t, t.redoStack.back()));
    trimUndo (t.undoStack);
    restoreSnap (t, t.redoStack.back());
    t.redoStack.pop_back();
    return true;
}

// Calcula el tramo valido [a,b) dentro del audio; false si no hay nada
static bool clampRange (const Track& t, juce::int64 from, juce::int64 to, int& a, int& b)
{
    const int len = t.length.load();
    if (t.clip.getNumChannels() < 2 || len <= 0)
        return false;
    a = (int) std::clamp<juce::int64> (from, 0, len);
    b = (int) std::clamp<juce::int64> (to, a, len);
    return b > a;
}

bool Engine::copyRange (int ti, juce::int64 from, juce::int64 to)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    int a, b;
    if (! clampRange (t, from, to, a, b))
        return false;
    audioClipboard.setSize (2, b - a);
    for (int ch = 0; ch < 2; ++ch)
        audioClipboard.copyFrom (ch, 0, t.clip, ch, a, b - a);
    return true;
}

bool Engine::cutRange (int ti, juce::int64 from, juce::int64 to)
{
    return copyRange (ti, from, to) && deleteRange (ti, from, to);
}

// Inserta 'src' en la posicion 'at' (empuja lo que haya despues)
static void insertInto (Track& t, const juce::AudioBuffer<float>& src, int at)
{
    const int len = t.length.load();
    const int n = src.getNumSamples();
    at = juce::jlimit (0, len, at);
    const int newLen = len + n;
    juce::AudioBuffer<float> out (2, juce::jmax (1, newLen));
    out.clear();
    for (int ch = 0; ch < 2; ++ch)
    {
        if (at > 0)   out.copyFrom (ch, 0, t.clip, ch, 0, at);
        out.copyFrom (ch, at, src, juce::jmin (ch, src.getNumChannels() - 1), 0, n);
        if (len - at > 0) out.copyFrom (ch, at + n, t.clip, ch, at, len - at);
    }
    t.clip = std::move (out);
    t.length = newLen;
}

bool Engine::pasteAt (int ti, juce::int64 at)
{
    if (audioClipboard.getNumSamples() <= 0)
        return false;
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (t.clip.getNumChannels() < 2)
        t.clip.setSize (2, 0);
    pushUndo (t);
    insertInto (t, audioClipboard, (int) std::clamp<juce::int64> (at, 0, t.length.load()));
    return true;
}

bool Engine::duplicateRange (int ti, juce::int64 from, juce::int64 to)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    int a, b;
    if (! clampRange (t, from, to, a, b))
        return false;
    juce::AudioBuffer<float> piece (2, b - a);
    for (int ch = 0; ch < 2; ++ch)
        piece.copyFrom (ch, 0, t.clip, ch, a, b - a);
    pushUndo (t);
    insertInto (t, piece, b);
    return true;
}

bool Engine::gainRange (int ti, juce::int64 from, juce::int64 to, double db)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    int a, b;
    if (! clampRange (t, from, to, a, b))
        return false;
    pushUndoRange (t, a, b);
    t.clip.applyGain (a, b - a, (float) juce::Decibels::decibelsToGain (db));
    return true;
}

bool Engine::fadeRange (int ti, juce::int64 from, juce::int64 to, bool fadeIn)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    int a, b;
    if (! clampRange (t, from, to, a, b))
        return false;
    pushUndoRange (t, a, b);
    if (fadeIn) t.clip.applyGainRamp (a, b - a, 0.0f, 1.0f);
    else        t.clip.applyGainRamp (a, b - a, 1.0f, 0.0f);
    return true;
}

bool Engine::reverseRange (int ti, juce::int64 from, juce::int64 to)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    int a, b;
    if (! clampRange (t, from, to, a, b))
        return false;
    pushUndoRange (t, a, b);
    for (int ch = 0; ch < 2; ++ch)
        std::reverse (t.clip.getWritePointer (ch) + a, t.clip.getWritePointer (ch) + b);
    return true;
}

bool Engine::normalizeRange (int ti, juce::int64 from, juce::int64 to, double peakDb)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    int a, b;
    if (! clampRange (t, from, to, a, b))
        return false;
    float peak = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        peak = juce::jmax (peak, t.clip.getMagnitude (ch, a, b - a));
    if (peak < 1.0e-6f)
        return false;
    pushUndoRange (t, a, b);
    t.clip.applyGain (a, b - a, (float) juce::Decibels::decibelsToGain (peakDb) / peak);
    return true;
}

static constexpr int kDnN = 2048, kDnH = 512, kDnBins = kDnN / 2 + 1;

static std::vector<float> dnWindow()
{
    std::vector<float> w ((size_t) kDnN);
    for (int i = 0; i < kDnN; ++i)
        w[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / (float) kDnN));
    return w;
}

bool Engine::captureNoiseProfile (int ti, juce::int64 from, juce::int64 to)
{
    if (ti < 0 || ti >= maxTracks)
        return false;
    auto& t = tracks[(size_t) ti];
    std::vector<float> mono;
    {
        const juce::ScopedLock sl (t.lock);
        int a, b;
        if (! clampRange (t, from, to, a, b) || b - a < kDnN * 2)
            return false;
        mono.resize ((size_t) (b - a));
        const float* l = t.clip.getReadPointer (0);
        const float* r = t.clip.getReadPointer (1);
        for (int i = a; i < b; ++i)
            mono[(size_t) (i - a)] = 0.5f * (l[i] + r[i]);
    }
    juce::dsp::FFT fft (11);
    const auto win = dnWindow();
    std::vector<float> fb ((size_t) kDnN * 2), acc ((size_t) kDnBins, 0.0f);
    int frames = 0;
    for (int s = 0; s + kDnN <= (int) mono.size(); s += kDnH)
    {
        for (int k = 0; k < kDnN; ++k) fb[(size_t) k] = mono[(size_t) (s + k)] * win[(size_t) k];
        for (int k = kDnN; k < kDnN * 2; ++k) fb[(size_t) k] = 0.0f;
        fft.performRealOnlyForwardTransform (fb.data(), true);
        for (int k = 0; k < kDnBins; ++k)
            acc[(size_t) k] += fb[(size_t) k * 2] * fb[(size_t) k * 2] + fb[(size_t) k * 2 + 1] * fb[(size_t) k * 2 + 1];
        ++frames;
    }
    if (frames < 2)
        return false;
    for (auto& v : acc) v = v / (float) frames + 1.0e-12f;
    // un poco de suavizado entre bandas vecinas
    std::vector<float> sm (acc.size());
    for (int k = 0; k < kDnBins; ++k)
        sm[(size_t) k] = (acc[(size_t) juce::jmax (0, k - 1)] + 2.0f * acc[(size_t) k] + acc[(size_t) juce::jmin (kDnBins - 1, k + 1)]) * 0.25f;
    noiseProf = std::move (sm);
    return true;
}

bool Engine::denoiseRange (int ti, juce::int64 from, juce::int64 to)
{
    if (ti < 0 || ti >= maxTracks || noiseProf.empty())
        return false;
    auto& t = tracks[(size_t) ti];
    juce::AudioBuffer<float> work;
    int a = 0, b = 0;
    {
        const juce::ScopedLock sl (t.lock);
        if (! clampRange (t, from, to, a, b) || b - a < kDnN)
            return false;
        work.setSize (2, b - a);
        for (int ch = 0; ch < 2; ++ch)
            work.copyFrom (ch, 0, t.clip, ch, a, b - a);
    }
    const int n = work.getNumSamples();
    const int total = n + kDnN * 2;                  // con relleno al principio y al final
    juce::dsp::FFT fft (11);
    const auto win = dnWindow();
    const float alpha = 2.0f, floorGain = 0.12f;      // resta 2x el ruido, deja como minimo -18 dB
    std::vector<float> fb ((size_t) kDnN * 2), gain ((size_t) kDnBins), padded ((size_t) total), out ((size_t) total);
    for (int ch = 0; ch < 2; ++ch)
    {
        std::fill (padded.begin(), padded.end(), 0.0f);
        std::fill (out.begin(), out.end(), 0.0f);
        std::copy (work.getReadPointer (ch), work.getReadPointer (ch) + n, padded.begin() + kDnN);
        std::fill (gain.begin(), gain.end(), 1.0f);
        for (int s = 0; s + kDnN <= total; s += kDnH)
        {
            for (int k = 0; k < kDnN; ++k) fb[(size_t) k] = padded[(size_t) (s + k)] * win[(size_t) k];
            for (int k = kDnN; k < kDnN * 2; ++k) fb[(size_t) k] = 0.0f;
            fft.performRealOnlyForwardTransform (fb.data(), true);
            for (int k = 0; k < kDnBins; ++k)
            {
                const float p = fb[(size_t) k * 2] * fb[(size_t) k * 2] + fb[(size_t) k * 2 + 1] * fb[(size_t) k * 2 + 1];
                float g = std::sqrt (juce::jmax (floorGain * floorGain, 1.0f - alpha * noiseProf[(size_t) k] / (p + 1.0e-12f)));
                g = 0.5f * gain[(size_t) k] + 0.5f * g;                      // suaviza en el tiempo (menos burbujeo)
                gain[(size_t) k] = g;
            }
            for (int k = 0; k < kDnBins; ++k)
            {
                const float g = (gain[(size_t) juce::jmax (0, k - 1)] + 2.0f * gain[(size_t) k] + gain[(size_t) juce::jmin (kDnBins - 1, k + 1)]) * 0.25f;
                fb[(size_t) k * 2] *= g;
                fb[(size_t) k * 2 + 1] *= g;
            }
            fft.performRealOnlyInverseTransform (fb.data());
            for (int k = 0; k < kDnN; ++k)
                out[(size_t) (s + k)] += fb[(size_t) k] * win[(size_t) k] * 0.5f;
        }
        std::copy (out.begin() + kDnN, out.begin() + kDnN + n, work.getWritePointer (ch));
    }
    {
        const juce::ScopedLock sl (t.lock);
        if (t.length.load() < b)
            return false;
        pushUndoRange (t, a, a + n);
        for (int ch = 0; ch < 2; ++ch)
            t.clip.copyFrom (ch, a, work, ch, 0, n);
    }
    return true;
}

bool Engine::alignToTempo (int ti, juce::int64 from, juce::int64 to, double gridBeats, int& moved)
{
    moved = 0;
    if (ti < 0 || ti >= maxTracks || gridBeats <= 0.0)
        return false;
    auto& t = tracks[(size_t) ti];
    juce::AudioBuffer<float> in;
    int a = 0, b = 0;
    {
        const juce::ScopedLock sl (t.lock);
        if (! clampRange (t, from, to, a, b) || b - a < (int) (sampleRate * 0.5))
            return false;
        in.setSize (2, b - a);
        for (int ch = 0; ch < 2; ++ch)
            in.copyFrom (ch, 0, t.clip, ch, a, b - a);
    }
    const int n = in.getNumSamples();
    const double sr = sampleRate;
    const double gridSec = gridBeats * 60.0 / juce::jmax (30.0, bpm.load());
    const double regionStart = (double) a / sr;

    // --- energia (RMS de 20 ms cada 5 ms, en dB) ---
    const int hop = juce::jmax (1, (int) (sr * 0.005)), win = juce::jmax (hop * 2, (int) (sr * 0.02));
    const int nf = (n - win) / hop;
    if (nf < 20)
        return false;
    std::vector<float> e ((size_t) nf);
    {
        const float* l = in.getReadPointer (0);
        const float* r = in.getReadPointer (1);
        for (int f = 0; f < nf; ++f)
        {
            double s = 0.0;
            for (int i = 0; i < win; ++i) { const double v = 0.5 * ((double) l[f * hop + i] + r[f * hop + i]); s += v * v; }
            e[(size_t) f] = (float) (10.0 * std::log10 (s / win + 1.0e-12));
        }
    }
    auto sorted = e;
    std::sort (sorted.begin(), sorted.end());
    const float floorDb = sorted[sorted.size() / 10], levelDb = sorted[sorted.size() * 9 / 10];
    if (levelDb - floorDb < 12.0f)
        return false;                                              // casi no hay voz que mover
    const float minLevel = floorDb + 0.3f * (levelDb - floorDb);

    // --- ataques: subida fuerte de energia (>= 7 dB en 30 ms) con separacion minima de 120 ms ---
    std::vector<int> onsetF;
    int last = -1000;
    for (int f = 6; f < nf; ++f)
    {
        float mn = e[(size_t) f - 1];
        for (int k = 2; k <= 6; ++k) mn = juce::jmin (mn, e[(size_t) f - k]);
        if (e[(size_t) f] - mn > 7.0f && e[(size_t) f] > minLevel && f - last > 24)
        {
            int g = f;
            while (g > 1 && f - g < 8 && e[(size_t) g - 1] < e[(size_t) g]) --g;
            onsetF.push_back (g);
            last = f;
        }
    }
    if (onsetF.empty())
        return false;

    struct Seg { int src; int shift; int onset; };                           // inicio del trozo (muestras) y cuanto se mueve
    std::vector<Seg> segs;
    segs.push_back ({ 0, 0, 0 });
    const double maxShift = juce::jmin (0.5 * gridSec, 0.08);
    int prevOnsetSample = 0;
    for (int f : onsetF)
    {
        const int onsetSample = juce::jlimit (0, n - 1, f * hop + win - hop);
        const double tAbs = regionStart + (double) onsetSample / sr;
        const double target = std::round (tAbs / gridSec) * gridSec;
        const int shift = (int) std::round (juce::jlimit (-maxShift, maxShift, target - tAbs) * sr);
        // el corte se hace en el punto mas silencioso justo antes del ataque
        int bestF = juce::jmax (0, f - 12);
        for (int k = juce::jmax (0, f - 12); k < f; ++k)
            if (e[(size_t) k] < e[(size_t) bestF]) bestF = k;
        float peakAfter = e[(size_t) f];
        for (int k = f; k < juce::jmin (nf, f + 12); ++k) peakAfter = juce::jmax (peakAfter, e[(size_t) k]);
        if (peakAfter - e[(size_t) bestF] < 12.0f)
            continue;                                           // sin pausa antes del ataque (voz continua): no se corta ahi, se evita el empalme
        int bnd = bestF * hop + win / 2;
        bnd = juce::jlimit (prevOnsetSample + (int) (sr * 0.01), juce::jmax (prevOnsetSample + (int) (sr * 0.01), onsetSample - (int) (sr * 0.01)), bnd);
        if (bnd <= segs.back().src + (int) (sr * 0.02)) continue;
        segs.push_back ({ bnd, shift, onsetSample });
        prevOnsetSample = onsetSample;
        if (shift != 0) ++moved;
    }
    if (moved == 0)
        return false;

    // --- montar el audio con los trozos movidos (fundidos de 6 ms en los cortes) ---
    const int xf = juce::jmax (16, (int) (sr * 0.012));
    juce::AudioBuffer<float> out (2, n);
    out.clear();
    for (size_t k = 0; k < segs.size(); ++k)
    {
        const int s0 = segs[k].src;
        const int sh = segs[k].shift;
        int s1 = n;
        if (k + 1 < segs.size())
        {
            const int nextShift = segs[k + 1].shift;
            s1 = segs[k + 1].src + xf;                               // se solapa xf con el siguiente para el fundido
            if (nextShift < sh) s1 -= (sh - nextShift);              // el siguiente viene antes: se recorta la cola
            else if (nextShift > sh)                                 // el siguiente viene despues: se alarga la cola con el trozo tranquilo previo al ataque
                s1 += juce::jmin (nextShift - sh, juce::jmax (0, segs[k + 1].onset - (int) (sr * 0.005) - segs[k + 1].src));
        }
        s1 = juce::jmin (s1, n);
        if (s1 <= s0) continue;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* src = in.getReadPointer (ch);
            float* dst = out.getWritePointer (ch);
            for (int i = s0; i < s1; ++i)
            {
                const int d = i + sh;
                if (d < 0 || d >= n) continue;
                float g = 1.0f;
                if (k > 0 && i - s0 < xf) g = (float) (i - s0) / (float) xf;                  // entrada suave
                if (k + 1 < segs.size() && s1 - i <= xf) g = juce::jmin (g, (float) (s1 - i) / (float) xf);   // salida suave
                dst[d] += src[i] * g;
            }
        }
    }
    {
        const juce::ScopedLock sl (t.lock);
        if (t.length.load() < b)
            return false;
        pushUndoRange (t, a, a + n);
        for (int ch = 0; ch < 2; ++ch)
            t.clip.copyFrom (ch, a, out, ch, 0, n);
    }
    return true;
}

bool Engine::getAudioCopy (int ti, juce::AudioBuffer<float>& dest, int& length)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    length = t.length.load();
    if (length <= 0 || t.clip.getNumChannels() < 2)
        return false;
    dest.setSize (2, length);
    for (int ch = 0; ch < 2; ++ch)
        dest.copyFrom (ch, 0, t.clip, ch, 0, length);
    return true;
}

bool Engine::replaceAudio (int ti, const juce::AudioBuffer<float>& buf, int length)
{
    if (length <= 0 || buf.getNumChannels() < 2 || buf.getNumSamples() < length)
        return false;
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    pushUndo (t);
    juce::AudioBuffer<float> nb (2, length);
    for (int ch = 0; ch < 2; ++ch)
        nb.copyFrom (ch, 0, buf, ch, 0, length);
    t.clip = std::move (nb);
    t.length = length;
    return true;
}

void Engine::setAutomation (int ti, bool pan, std::vector<AutoPoint> pts, bool enabled)
{
    auto& t = tracks[(size_t) ti];
    std::sort (pts.begin(), pts.end(), [] (const AutoPoint& x, const AutoPoint& y) { return x.t < y.t; });
    {
        const juce::ScopedLock sl (t.autoLock);
        (pan ? t.autoPan : t.autoVol) = std::move (pts);
    }
    (pan ? t.autoPanOn : t.autoVolOn) = enabled;
}

void Engine::setParamAutomation (int ti, int slot, int param, std::vector<AutoPoint> pts, bool enabled)
{
    if (ti < 0 || ti >= maxTracks) return;
    auto& t = tracks[(size_t) ti];
    std::sort (pts.begin(), pts.end(), [] (const AutoPoint& x, const AutoPoint& y) { return x.t < y.t; });
    for (auto& q : pts) q.v = juce::jlimit (0.0f, 1.0f, q.v);
    juce::String name;
    if (auto* pp = getPluginParam (ti, slot, param)) name = pp->getName (60);
    const juce::ScopedLock sl (t.autoLock);
    for (auto it = t.paramLanes.begin(); it != t.paramLanes.end(); ++it)
        if (it->slot == slot && it->param == param)
        {
            if (pts.empty() && ! enabled) { t.paramLanes.erase (it); return; }
            it->pts = std::move (pts); it->on = enabled; it->last = -1.0f;
            if (name.isNotEmpty()) it->name = name;
            return;
        }
    if (pts.empty() && ! enabled) return;
    Track::ParamLane ln;
    ln.slot = slot; ln.param = param; ln.name = name; ln.pts = std::move (pts); ln.on = enabled;
    t.paramLanes.push_back (std::move (ln));
}

std::vector<AutoPoint> Engine::getParamAutomation (int ti, int slot, int param, bool& enabled)
{
    enabled = false;
    if (ti < 0 || ti >= maxTracks) return {};
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.autoLock);
    for (auto& ln : t.paramLanes)
        if (ln.slot == slot && ln.param == param) { enabled = ln.on; return ln.pts; }
    return {};
}

std::vector<Track::ParamLane> Engine::getParamLanes (int ti)
{
    if (ti < 0 || ti >= maxTracks) return {};
    const juce::ScopedLock sl (tracks[(size_t) ti].autoLock);
    return tracks[(size_t) ti].paramLanes;
}

juce::AudioProcessorParameter* Engine::getPluginParam (int ti, int slot, int param)
{
    if (ti < 0 || ti >= maxTracks) return nullptr;
    juce::AudioPluginInstance* p = slot < 0 ? getInstrument (ti) : getInsert (ti, slot);
    if (p == nullptr) return nullptr;
    const auto& ps = p->getParameters();
    return (param >= 0 && param < ps.size()) ? ps[param] : nullptr;
}

std::vector<AutoPoint> Engine::getAutomation (int ti, bool pan, bool& enabled)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.autoLock);
    enabled = (pan ? t.autoPanOn : t.autoVolOn).load();
    return pan ? t.autoPan : t.autoVol;
}

//==============================================================================
// Proyectos
bool Engine::saveTrackWav (int ti, const juce::File& file, double maxSeconds, double startSeconds)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    const int total = t.length.load();
    const int start = juce::jlimit (0, juce::jmax (0, total - 1), (int) (startSeconds * sampleRate));
    int len = total - start;
    if (maxSeconds > 0.0)
        len = juce::jmin (len, (int) (maxSeconds * sampleRate));
    if (len <= 0 || t.clip.getNumChannels() < 2)
        return false;
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (
        wav.createWriterFor (new juce::FileOutputStream (file), sampleRate, 2, 24, {}, 0));
    if (w == nullptr)
        return false;
    return w->writeFromAudioSampleBuffer (t.clip, start, len);
}

bool Engine::saveProject (const juce::File& file)
{
    const auto folderName = file.getFileNameWithoutExtension() + "_audio";
    const auto dir = file.getParentDirectory().getChildFile (folderName);
    dir.createDirectory();

    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 1);
    root->setProperty ("bpm", bpm.load());
    root->setProperty ("inputGainDb", (double) inputGainDb.load());
    root->setProperty ("masterOn", masterOn.load());
    root->setProperty ("masterMakeupDb", (double) masterMakeupDb.load());
    root->setProperty ("masterTarget", (double) masterTarget.load());
    for (int b = 0; b < masterEqBands; ++b)
        root->setProperty ("masterEq" + juce::String (b), (double) masterEq[b].load());
    root->setProperty ("masterFaderDb", (double) masterFaderDb.load());

    juce::Array<juce::var> arr;
    for (int i = 0; i < activeTracks.load(); ++i)
    {
        auto& t = tracks[(size_t) i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", t.name);
        o->setProperty ("gainDb", (double) t.gainDb.load());
        o->setProperty ("mute", t.mute.load());
        o->setProperty ("reverb", (double) t.reverb.load());
        o->setProperty ("pan", (double) t.pan.load());
        o->setProperty ("hpf", t.hpfOn.load());
        o->setProperty ("outTo", t.outTo.load());
        {
            juce::Array<juce::var> sa;
            for (int k = 0; k < Track::maxSends; ++k)
            {
                auto* so = new juce::DynamicObject();
                so->setProperty ("to", t.sendTo[k].load());
                so->setProperty ("db", (double) t.sendDb[k].load());
                so->setProperty ("pre", t.sendPre[k].load());
                sa.add (juce::var (so));
            }
            o->setProperty ("sends", sa);
        }
        o->setProperty ("comp", (double) t.comp.load());
        for (int pn = 0; pn < 2; ++pn)
        {
            bool en = false;
            auto pts = getAutomation (i, pn == 1, en);
            juce::Array<juce::var> pa;
            for (auto& pt : pts) { juce::Array<juce::var> one; one.add (pt.t); one.add ((double) pt.v); pa.add (juce::var (one)); }
            o->setProperty (pn ? "autoPan" : "autoVol", pa);
            o->setProperty (pn ? "autoPanOn" : "autoVolOn", en);
        }
        {
            juce::Array<juce::var> la;
            for (auto& ln : getParamLanes (i))
            {
                auto* lo = new juce::DynamicObject();
                lo->setProperty ("slot", ln.slot); lo->setProperty ("param", ln.param); lo->setProperty ("name", ln.name);
                lo->setProperty ("on", ln.on);
                juce::Array<juce::var> pa;
                for (auto& pt : ln.pts) { juce::Array<juce::var> one; one.add (pt.t); one.add ((double) pt.v); pa.add (juce::var (one)); }
                lo->setProperty ("pts", pa);
                la.add (juce::var (lo));
            }
            if (! la.isEmpty()) o->setProperty ("paramAuto", la);
        }
        if (t.isInstrument.load())
        {
            o->setProperty ("midi", true);
            if (t.instrument != nullptr)
            {
                auto* io = new juce::DynamicObject();
                if (auto xml = t.instrument->getPluginDescription().createXml())
                    io->setProperty ("desc", xml->toString());
                juce::MemoryBlock mb;
                t.instrument->getStateInformation (mb);
                io->setProperty ("state", mb.toBase64Encoding());
                o->setProperty ("instrument", juce::var (io));
            }
            juce::Array<juce::var> na;
            for (auto& nt : getNotes (i))
            {
                juce::Array<juce::var> one;
                one.add (nt.start); one.add (nt.len); one.add (nt.pitch); one.add (nt.vel); one.add (nt.muted ? 1 : 0);
                na.add (juce::var (one));
            }
            o->setProperty ("notes", na);
        }
        {
            juce::Array<juce::var> fxArr;
            for (int s = 0; s < Track::maxInserts; ++s)
                if (auto* p = t.inserts[s].get())
                {
                    auto* fo = new juce::DynamicObject();
                    juce::PluginDescription d = p->getPluginDescription();
                    if (auto xml = d.createXml())
                        fo->setProperty ("desc", xml->toString());
                    juce::MemoryBlock mb;
                    p->getStateInformation (mb);
                    fo->setProperty ("state", mb.toBase64Encoding());
                    fo->setProperty ("slot", s);
                    fo->setProperty ("bypass", t.insertBypass[s].load());
                    fxArr.add (juce::var (fo));
                }
            o->setProperty ("inserts", fxArr);
        }
        o->setProperty ("colour", (juce::int64) t.colour.load());
        o->setProperty ("transpose", t.transpose.load());
        juce::String rel;
        if (t.length.load() > 0)
        {
            rel = folderName + "/track" + juce::String (i + 1) + ".wav";
            if (! saveTrackWav (i, file.getParentDirectory().getChildFile (rel)))
                return false;
        }
        o->setProperty ("audio", rel);
        std::vector<Track::Region> regs;
        std::vector<Track::TakeGroup> groups;
        { const juce::ScopedLock rl (t.lock); regs = t.regions; groups = t.takeGroups; }
        if (! regs.empty())
        {
            juce::Array<juce::var> ca;
            std::vector<const juce::AudioBuffer<float>*> written;
            bool writeOk = true;
            auto relFor = [&] (const juce::AudioBuffer<float>* b) -> juce::String
            {
                int k = 0;
                while (k < (int) written.size() && written[(size_t) k] != b) ++k;
                const auto rel = folderName + "/track" + juce::String (i + 1) + "_clip" + juce::String (k + 1) + ".wav";
                if (k == (int) written.size())
                {
                    written.push_back (b);
                    const auto f = file.getParentDirectory().getChildFile (rel);
                    f.deleteFile();
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sampleRate, 2, 24, {}, 0));
                    if (w == nullptr || ! w->writeFromAudioSampleBuffer (*b, 0, b->getNumSamples())) writeOk = false;
                }
                return rel;
            };
            // tomas que siguen en uso
            juce::Array<juce::var> ga;
            for (auto& g : groups)
            {
                bool used = false;
                for (auto& r : regs) used = used || r.takeGroup == g.id;
                if (! used) continue;
                auto* go = new juce::DynamicObject();
                go->setProperty ("id", g.id);
                go->setProperty ("start", (double) g.start / sampleRate);
                juce::Array<juce::var> sa;
                for (auto& tk : g.takes) sa.add (relFor (tk.get()));
                go->setProperty ("takes", sa);
                ga.add (juce::var (go));
            }
            if (! ga.isEmpty()) o->setProperty ("takeGroups", ga);
            for (auto& r : regs)
            {
                if (r.src == nullptr) continue;
                const auto srcRel = relFor (r.src.get());
                if (! writeOk) return false;
                auto* co = new juce::DynamicObject();
                co->setProperty ("src", srcRel);
                co->setProperty ("pos", (double) r.pos / sampleRate);
                co->setProperty ("off", (double) r.off / sampleRate);
                co->setProperty ("len", (double) r.len / sampleRate);
                co->setProperty ("gain", (double) r.gainDb);
                co->setProperty ("fadeIn", (double) r.fadeIn / sampleRate);
                co->setProperty ("fadeOut", (double) r.fadeOut / sampleRate);
                co->setProperty ("muted", r.muted);
                if (r.takeGroup != 0) { co->setProperty ("takeGroup", r.takeGroup); co->setProperty ("takeIdx", r.takeIdx); }
                ca.add (juce::var (co));
            }
            o->setProperty ("clips", ca);
        }
        arr.add (juce::var (o));
    }
    root->setProperty ("tracks", arr);
    return file.replaceWithText (juce::JSON::toString (juce::var (root)));
}

bool Engine::loadProject (const juce::File& file)
{
    const auto v = juce::JSON::parse (file);
    if (! v.isObject())
        return false;

    stop();
    rewind();
    bpm = (double) v.getProperty ("bpm", 120.0);
    inputGainDb = (float) (double) v.getProperty ("inputGainDb", 0.0);
    masterOn = (bool) v.getProperty ("masterOn", false);
    masterMakeupDb = (float) (double) v.getProperty ("masterMakeupDb", 0.0);
    masterTarget = (float) (double) v.getProperty ("masterTarget", -14.0);
    for (int b = 0; b < masterEqBands; ++b)
        masterEq[b] = (float) (double) v.getProperty ("masterEq" + juce::String (b), 0.0);
    masterFaderDb = (float) (double) v.getProperty ("masterFaderDb", 0.0);

    clearInserts();
    for (int i = 0; i < maxTracks; ++i)
    {
        removeInstrument (i);
        setNotes (i, {});
    }
    if (auto* arr = v.getProperty ("tracks", {}).getArray())
    {
        const int count = juce::jlimit (1, maxTracks, arr->size());
        for (int i = 0; i < maxTracks; ++i)
        {
            auto& t = tracks[(size_t) i];
            t.armed = false;
            t.solo = false;
            if (i >= count)
            {
                clearTrack (i);
                t.outTo = -1;
                continue;
            }
            const auto& o = arr->getReference (i);
            t.name   = o.getProperty ("name", t.name).toString();
            t.gainDb = (float) (double) o.getProperty ("gainDb", 0.0);
            t.mute   = (bool) o.getProperty ("mute", false);
            t.reverb = (float) (double) o.getProperty ("reverb", 0.0);
            t.pan    = (float) (double) o.getProperty ("pan", 0.0);
            t.colour = (juce::uint32) (juce::int64) o.getProperty ("colour", (juce::int64) 0);
            t.transpose = (int) o.getProperty ("transpose", 0);
            t.hpfOn = (bool) o.getProperty ("hpf", false);
            t.outTo = (int) o.getProperty ("outTo", -1);
            for (int k = 0; k < Track::maxSends; ++k)
            {
                const auto* sa = o.getProperty ("sends", {}).getArray();
                const auto sv = (sa != nullptr && k < sa->size()) ? sa->getReference (k) : juce::var();
                t.sendTo[k] = sv.isObject() ? (int) sv.getProperty ("to", -1) : -1;
                t.sendDb[k] = sv.isObject() ? (float) (double) sv.getProperty ("db", -12.0) : -12.0f;
                t.sendPre[k] = sv.isObject() && (bool) sv.getProperty ("pre", false);
            }
            t.comp = (float) (double) o.getProperty ("comp", 0.0);
            for (int pn = 0; pn < 2; ++pn)
            {
                std::vector<AutoPoint> pts;
                if (auto* pa = o.getProperty (pn ? "autoPan" : "autoVol", {}).getArray())
                    for (auto& e : *pa)
                        if (auto* q = e.getArray())
                            if (q->size() >= 2)
                                pts.push_back ({ (double) (*q)[0], (float) (double) (*q)[1] });
                setAutomation (i, pn == 1, std::move (pts), (bool) o.getProperty (pn ? "autoPanOn" : "autoVolOn", false));
            }
            if (o.getProperty ("instrument", {}).isObject() || (bool) o.getProperty ("midi", false))
            {
                t.isInstrument = true;
                const auto io = o.getProperty ("instrument", {});
                juce::PluginDescription d;
                if (io.isObject())
                    if (auto xml = juce::XmlDocument::parse (io.getProperty ("desc", {}).toString()))
                        if (d.loadFromXml (*xml))
                        {
                            juce::MemoryBlock mb;
                            mb.fromBase64Encoding (io.getProperty ("state", {}).toString());
                            setInstrument (i, d, &mb);
                        }
                std::vector<Note> nv;
                if (auto* na = o.getProperty ("notes", {}).getArray())
                    for (auto& e : *na)
                        if (auto* q = e.getArray())
                            if (q->size() >= 4)
                            {
                                Note nt;
                                nt.start = (double) (*q)[0]; nt.len = (double) (*q)[1];
                                nt.pitch = (int) (*q)[2];    nt.vel = (int) (*q)[3];
                                if (q->size() >= 5) nt.muted = (int) (*q)[4] != 0;
                                nv.push_back (nt);
                            }
                setNotes (i, std::move (nv));
            }
            if (auto* fxArr = o.getProperty ("inserts", {}).getArray())
                for (auto& fv : *fxArr)
                {
                    juce::PluginDescription d;
                    if (auto xml = juce::XmlDocument::parse (fv.getProperty ("desc", {}).toString()))
                        if (d.loadFromXml (*xml))
                        {
                            juce::MemoryBlock mb;
                            mb.fromBase64Encoding (fv.getProperty ("state", {}).toString());
                            const int slotIdx = juce::jlimit (0, Track::maxInserts - 1, (int) fv.getProperty ("slot", 0));
                            setInsert (i, slotIdx, d, &mb);
                            tracks[(size_t) i].insertBypass[slotIdx] = (bool) fv.getProperty ("bypass", false);
                        }
                }
            {
                const juce::ScopedLock al (tracks[(size_t) i].autoLock);
                tracks[(size_t) i].paramLanes.clear();
            }
            if (auto* la = o.getProperty ("paramAuto", {}).getArray())
                for (auto& lv : *la)
                {
                    std::vector<AutoPoint> pts;
                    if (auto* pa = lv.getProperty ("pts", {}).getArray())
                        for (auto& e : *pa)
                            if (auto* q = e.getArray(); q != nullptr && q->size() >= 2)
                                pts.push_back ({ (double) (*q)[0], (float) (double) (*q)[1] });
                    const int sl = (int) lv.getProperty ("slot", 0);
                    int pi = (int) lv.getProperty ("param", 0);
                    // si el plugin cambio el orden de sus parametros, se busca por nombre
                    const auto nm = lv.getProperty ("name", {}).toString();
                    if (auto* pp = getPluginParam (i, sl, pi); nm.isNotEmpty() && (pp == nullptr || pp->getName (60) != nm))
                        if (auto* pl = sl < 0 ? getInstrument (i) : getInsert (i, sl))
                            for (int k = 0; k < pl->getParameters().size(); ++k)
                                if (pl->getParameters()[k]->getName (60) == nm) { pi = k; break; }
                    setParamAutomation (i, sl, pi, std::move (pts), (bool) lv.getProperty ("on", true));
                }
            clearTrack (i);
            const auto rel = o.getProperty ("audio", {}).toString();
            if (rel.isNotEmpty())
                importFile (i, file.getParentDirectory().getChildFile (rel));
            if (auto* ca = o.getProperty ("clips", {}).getArray(); ca != nullptr && ! ca->isEmpty())
            {
                std::vector<Track::Region> regs;
                std::map<juce::String, std::shared_ptr<juce::AudioBuffer<float>>> srcs;
                bool ok = true;
                std::vector<Track::TakeGroup> groups;
                if (auto* ga = o.getProperty ("takeGroups", {}).getArray())
                    for (auto& gv : *ga)
                    {
                        Track::TakeGroup g;
                        g.id = (int) gv.getProperty ("id", 0);
                        g.start = (juce::int64) std::llround ((double) gv.getProperty ("start", 0.0) * sampleRate);
                        if (auto* ta = gv.getProperty ("takes", {}).getArray())
                            for (auto& tv : *ta)
                            {
                                auto& sp = srcs[tv.toString()];
                                if (sp == nullptr)
                                {
                                    sp = std::make_shared<juce::AudioBuffer<float>>();
                                    if (! readAudio (file.getParentDirectory().getChildFile (tv.toString()), *sp)) ok = false;
                                }
                                g.takes.push_back (sp);
                            }
                        nextTakeGroup = juce::jmax (nextTakeGroup, g.id + 1);
                        groups.push_back (std::move (g));
                    }
                for (auto& cv : *ca)
                {
                    const auto srcRel = cv.getProperty ("src", {}).toString();
                    auto& sp = srcs[srcRel];
                    if (sp == nullptr)
                    {
                        sp = std::make_shared<juce::AudioBuffer<float>>();
                        if (! readAudio (file.getParentDirectory().getChildFile (srcRel), *sp)) { ok = false; break; }
                    }
                    Track::Region r;
                    r.src = sp;
                    r.pos = (juce::int64) std::llround ((double) cv.getProperty ("pos", 0.0) * sampleRate);
                    r.off = (juce::int64) std::llround ((double) cv.getProperty ("off", 0.0) * sampleRate);
                    r.len = (juce::int64) std::llround ((double) cv.getProperty ("len", 0.0) * sampleRate);
                    r.off = std::clamp<juce::int64> (r.off, 0, sp->getNumSamples());
                    r.len = std::clamp<juce::int64> (r.len, 0, sp->getNumSamples() - r.off);
                    r.gainDb = (float) (double) cv.getProperty ("gain", 0.0);
                    r.fadeIn = (int) ((double) cv.getProperty ("fadeIn", 0.0) * sampleRate);
                    r.fadeOut = (int) ((double) cv.getProperty ("fadeOut", 0.0) * sampleRate);
                    r.muted = (bool) cv.getProperty ("muted", false);
                    r.takeGroup = (int) cv.getProperty ("takeGroup", 0);
                    r.takeIdx = (int) cv.getProperty ("takeIdx", 0);
                    regs.push_back (r);
                }
                if (ok)
                {
                    { const juce::ScopedLock tl (tracks[(size_t) i].lock); tracks[(size_t) i].takeGroups = std::move (groups); }
                    commitRegions (i, std::move (regs), false);
                }   // si falta un archivo se queda el audio unido
            }
        }
        activeTracks = count;
    }
    return true;
}

void Engine::newProject (const std::vector<TemplateTrack>& chans, double newBpm)
{
    stop();
    rewind();
    bpm = newBpm;
    masterOn = false;
    masterMakeupDb = 0.0f;
    masterFaderDb = 0.0f;
    masterTarget = -14.0f;
    for (auto& e : masterEq) e = 0.0f;
    clearInserts();
    const int count = juce::jlimit (1, maxTracks, (int) chans.size());
    for (int i = 0; i < maxTracks; ++i)
    {
        removeInstrument (i);
        setNotes (i, {});
        clearTrack (i);
        auto& t = tracks[(size_t) i];
        t.armed = false; t.solo = false; t.mute = false;
        t.gainDb = 0.0f; t.reverb = 0.0f; t.pan = 0.0f;
        t.hpfOn = false; t.comp = 0.0f; t.outTo = -1;
        for (int k = 0; k < Track::maxSends; ++k) { t.sendTo[k] = -1; t.sendDb[k] = -12.0f; t.sendPre[k] = false; }
        setAutomation (i, false, {}, false);
        setAutomation (i, true, {}, false);
        t.name = "Canal " + juce::String (i + 1);
        t.colour = 0;
        if (i < count)
        {
            t.name = chans[(size_t) i].name;
            t.colour = chans[(size_t) i].colour;
            t.isInstrument = chans[(size_t) i].midi;
        }
    }
    activeTracks = count;
    ++noteVersion;
}

bool Engine::exportMix (const juce::File& file)
{
    stop();
    const juce::int64 total = (juce::int64) (getLongestSeconds() * sampleRate) + (juce::int64) sampleRate;
    if (total <= (juce::int64) sampleRate)
        return false;

    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (new juce::FileOutputStream (file), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr)
        return false;

    for (auto& t : tracks) { t.verb.reset(); t.lastWet = -1.0f; }
    panic = true;

    juce::AudioBuffer<float> block (2, 8192);
    for (juce::int64 p = 0; p < total; p += block.getNumSamples())
    {
        const int n = (int) std::min<juce::int64> (block.getNumSamples(), total - p);
        block.clear();
        mixBlock (block.getWritePointer (0), block.getWritePointer (1), n, p);
        const float* chans[2] = { block.getReadPointer (0), block.getReadPointer (1) };
        writer->writeFromFloatArrays (chans, 2, n);
    }
    writer.reset();

    for (auto& t : tracks) { t.verb.reset(); t.lastWet = -1.0f; }
    return true;
}

//==============================================================================
// Plugins VST3
juce::File Engine::getPluginDataDir() const
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PilloStudio");
    d.createDirectory();
    return d;
}

void Engine::loadKnownPlugins()
{
    if (auto xml = juce::XmlDocument::parse (getPluginDataDir().getChildFile ("plugins.xml")))
        knownPlugins.recreateFromXml (*xml);
}

void Engine::saveKnownPlugins()
{
    if (auto xml = knownPlugins.createXml())
        xml->writeTo (getPluginDataDir().getChildFile ("plugins.xml"));
}

juce::AudioPluginInstance* Engine::getInsert (int track, int slot)
{
    if (track < 0 || track >= maxTracks || slot < 0 || slot >= Track::maxInserts)
        return nullptr;
    return tracks[(size_t) track].inserts[slot].get();
}

int Engine::countInserts (int track) const
{
    int n = 0;
    if (track >= 0 && track < maxTracks)
        for (auto& p : tracks[(size_t) track].inserts)
            if (p != nullptr) ++n;
    return n;
}

juce::String Engine::setInsert (int track, int slot, const juce::PluginDescription& desc, const juce::MemoryBlock* state)
{
    if (track < 0 || track >= maxTracks || slot < 0 || slot >= Track::maxInserts)
        return "Posicion no valida";

    juce::String err;
    auto inst = createPrepared (desc, state, err);
    if (inst == nullptr)
        return err.isEmpty() ? juce::String ("No se pudo cargar el plugin") : err;

    auto& t = tracks[(size_t) track];
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (t.fxLock);
        old = std::move (t.inserts[slot]);
        t.inserts[slot] = std::move (inst);
    }
    {
        const juce::ScopedLock al (t.autoLock);      // la automatizacion del plugin anterior ya no vale
        t.paramLanes.erase (std::remove_if (t.paramLanes.begin(), t.paramLanes.end(), [slot] (const Track::ParamLane& l) { return l.slot == slot; }), t.paramLanes.end());
    }
    return {};
}

void Engine::removeInsert (int track, int slot)
{
    if (track < 0 || track >= maxTracks || slot < 0 || slot >= Track::maxInserts)
        return;
    auto& t = tracks[(size_t) track];
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (t.fxLock);
        old = std::move (t.inserts[slot]);
    }
    t.insertBypass[slot] = false;
    {
        const juce::ScopedLock al (t.autoLock);
        t.paramLanes.erase (std::remove_if (t.paramLanes.begin(), t.paramLanes.end(), [slot] (const Track::ParamLane& l) { return l.slot == slot; }), t.paramLanes.end());
    }
}

void Engine::clearInserts()
{
    for (int i = 0; i < maxTracks; ++i)
        for (int s = 0; s < Track::maxInserts; ++s)
            removeInsert (i, s);
}


juce::String Engine::setupCloneInstrument (int dstTrack, int mode, const juce::AudioBuffer<float>& src, int len, const std::vector<Note>& notes)
{
    if (notes.empty() || len <= 0) return "No hay notas";
    const double sr = sampleRate, secPerBeat = 60.0 / juce::jmax (30.0, bpm.load());

    // la nota mas larga y estable es la mejor muestra del timbre
    const Note* best = &notes[0];
    for (auto& n : notes) if (n.len > best->len) best = &n;
    const int s0 = juce::jlimit (0, len - 1, (int) (best->start * secPerBeat * sr));
    int s1 = juce::jlimit (s0 + 1, len, (int) ((best->start + best->len) * secPerBeat * sr));
    s1 = juce::jmin (s1, s0 + (int) (sr * 2.0));
    const int segLen = s1 - s0;

    juce::PluginDescription d;
    for (auto& bd : builtin::descriptions())
        if (bd.fileOrIdentifier == (mode == 1 ? "pillo:sampler" : "pillo:bass")) d = bd;
    if (d.fileOrIdentifier.isEmpty()) return "Instrumento interno no encontrado";
    const auto err = setInstrument (dstTrack, d);
    if (err.isNotEmpty()) return err;
    auto* inst = dynamic_cast<builtin::Base*> (getInstrument (dstTrack));
    if (inst == nullptr) return "No pude preparar el instrumento";

    if (mode == 1)
    {
        if (segLen < (int) (sr * 0.08)) return "Las notas son demasiado cortas para usarlas como muestra";
        auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output").getChildFile ("clones");
        dir.createDirectory();
        auto wav = dir.getChildFile ("clon_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
        juce::AudioBuffer<float> seg (2, segLen);
        for (int ch = 0; ch < 2; ++ch)
            seg.copyFrom (ch, 0, src, juce::jmin (ch, src.getNumChannels() - 1), s0, segLen);
        const int fade = juce::jmin (segLen / 4, (int) (sr * 0.004));
        seg.applyGainRamp (0, fade, 0.0f, 1.0f);
        seg.applyGainRamp (segLen - fade, fade, 1.0f, 0.0f);
        {
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::FileOutputStream> os (wav.createOutputStream());
            if (os == nullptr) return "No pude guardar la muestra";
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), sr, 2, 24, {}, 0));
            if (w == nullptr) return "No pude guardar la muestra";
            os.release();
            w->writeFromAudioSampleBuffer (seg, 0, segLen);
        }
        if (! inst->loadFile (wav)) return "No pude cargar la muestra";
        inst->setParam ("root", (float) best->pitch);
        inst->setParam ("keytrack", 1.0f);
        inst->setParam ("attack", 0.002f);
        inst->setParam ("release", 0.12f);
        inst->setParam ("sustain", 1.0f);
        inst->setParam ("loop", segLen < (int) (sr * 0.5) ? 1.0f : 0.0f);
    }
    else
    {
        // brillo del audio: energia de la senal derivada frente a la de un tono puro de la misma altura
        double e = 0.0, de = 0.0;
        const float* x = src.getReadPointer (0, 0);
        for (int i = s0 + 1; i < s1; ++i) { e += (double) x[i] * x[i]; const double dd = x[i] - x[i - 1]; de += dd * dd; }
        const double f0 = 440.0 * std::pow (2.0, (best->pitch - 69) / 12.0);
        const double pure = 2.0 * juce::MathConstants<double>::pi * f0 / sr;
        const double ratio = (e > 1.0e-9) ? std::sqrt (de / e) / pure : 1.0;      // 1 = seno puro; mas = mas armonicos
        const float tone = (float) juce::jlimit (0.05, 0.95, std::log2 (juce::jmax (1.0, ratio)) / 4.0);
        std::vector<double> lens;
        for (auto& n : notes) lens.push_back (n.len * secPerBeat);
        std::sort (lens.begin(), lens.end());
        const double med = lens[lens.size() / 2];
        inst->setCurrentProgram (0);
        inst->setParam ("tone", tone);
        inst->setParam ("decay", (float) juce::jlimit (0.4, 3.5, med * 1.6));
    }
    panic = true;
    return {};
}

juce::Array<juce::PluginDescription> Engine::pluginTypes() const
{
    auto out = builtin::descriptions();
    for (auto& d : knownPlugins.getTypes())
        out.add (d);
    return out;
}

std::unique_ptr<juce::AudioPluginInstance> Engine::createPrepared (const juce::PluginDescription& desc, const juce::MemoryBlock* state, juce::String& err)
{
    std::unique_ptr<juce::AudioPluginInstance> inst;
    if (desc.pluginFormatName == builtin::formatName())
    {
        inst = builtin::create (desc.fileOrIdentifier);
        if (inst == nullptr) { err = "Plugin interno desconocido"; return nullptr; }
    }
    else
        inst = pluginFormats.createPluginInstance (desc, sampleRate, scratch.getNumSamples(), err);
    if (inst == nullptr)
        return nullptr;
    auto lay = inst->getBusesLayout();
    if (inst->getBusCount (true) > 0)  lay.getChannelSet (true, 0)  = juce::AudioChannelSet::stereo();
    if (inst->getBusCount (false) > 0) lay.getChannelSet (false, 0) = juce::AudioChannelSet::stereo();
    inst->setBusesLayout (lay);
    inst->setRateAndBufferSizeDetails (sampleRate, scratch.getNumSamples());
    inst->setPlayHead (&head);
    if (state != nullptr && state->getSize() > 0)
        inst->setStateInformation (state->getData(), (int) state->getSize());
    inst->prepareToPlay (sampleRate, scratch.getNumSamples());
    return inst;
}

//==============================================================================
// Instrumentos y notas
juce::String Engine::setInstrument (int track, const juce::PluginDescription& desc, const juce::MemoryBlock* state)
{
    if (track < 0 || track >= maxTracks)
        return "Pista no valida";
    juce::String err;
    auto inst = createPrepared (desc, state, err);
    if (inst == nullptr)
        return err.isEmpty() ? juce::String ("No se pudo cargar el instrumento") : err;

    auto& t = tracks[(size_t) track];
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (t.instLock);
        old = std::move (t.instrument);
        t.instrument = std::move (inst);
    }
    {
        const juce::ScopedLock al (t.autoLock);
        t.paramLanes.erase (std::remove_if (t.paramLanes.begin(), t.paramLanes.end(), [] (const Track::ParamLane& l) { return l.slot < 0; }), t.paramLanes.end());
    }
    t.isInstrument = true;
    panic = true;
    return {};
}

void Engine::removeInstrument (int track)
{
    if (track < 0 || track >= maxTracks)
        return;
    auto& t = tracks[(size_t) track];
    t.isInstrument = false;
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (t.instLock);
        old = std::move (t.instrument);
    }
}

juce::AudioPluginInstance* Engine::getInstrument (int track)
{
    return (track >= 0 && track < maxTracks) ? tracks[(size_t) track].instrument.get() : nullptr;
}

std::vector<Note> Engine::getNotes (int track) const
{
    if (track < 0 || track >= maxTracks)
        return {};
    auto& t = tracks[(size_t) track];
    const juce::ScopedLock sl (t.noteLock);
    return t.notes;
}

void Engine::setNotes (int track, std::vector<Note> n)
{
    if (track < 0 || track >= maxTracks)
        return;
    auto& t = tracks[(size_t) track];
    {
        const juce::ScopedLock sl (t.noteLock);
        t.notes = std::move (n);
    }
    ++noteVersion;
}

void Engine::noteOn (int track, int pitch, int vel)
{
    if (track >= 0 && track < maxTracks)
        tracks[(size_t) track].live.addMessageToQueue (juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, pitch), (juce::uint8) vel));
}

void Engine::noteOff (int track, int pitch)
{
    if (track >= 0 && track < maxTracks)
        tracks[(size_t) track].live.addMessageToQueue (juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, pitch)));
}

void Engine::recordNoteOn (int track, int pitch)
{
    if (track < 0 || track >= maxTracks || pitch < 0 || pitch > 127 || ! recording.load())
        return;
    tracks[(size_t) track].openStart[pitch] = getPositionSeconds() * bpm.load() / 60.0;
}

void Engine::recordNoteOff (int track, int pitch)
{
    if (track < 0 || track >= maxTracks || pitch < 0 || pitch > 127)
        return;
    auto& t = tracks[(size_t) track];
    const double s = t.openStart[pitch];
    if (s < 0.0)
        return;
    t.openStart[pitch] = -1.0;
    const double e = getPositionSeconds() * bpm.load() / 60.0;
    Note n;
    n.start = std::floor (s * 4.0 + 0.5) / 4.0;                       // cuantiza a 1/16
    n.len   = juce::jmax (0.25, std::floor ((e - s) * 4.0 + 0.5) / 4.0);
    n.pitch = pitch;
    {
        const juce::ScopedLock sl (t.noteLock);
        t.notes.push_back (n);
    }
    ++noteVersion;
}

void Engine::closeOpenNotes()
{
    for (int i = 0; i < maxTracks; ++i)
        for (int p = 0; p < 128; ++p)
            if (tracks[(size_t) i].openStart[p] >= 0.0)
                recordNoteOff (i, p);
}
