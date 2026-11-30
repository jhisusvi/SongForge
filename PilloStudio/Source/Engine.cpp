#include "Engine.h"

Engine::Engine()
{
    formats.registerBasicFormats();
    const char* names[4] = { "Voz", "Instrumental", "Coros", "Extra" };
    for (int i = 0; i < maxTracks; ++i)
        tracks[(size_t) i].name = i < 4 ? juce::String (names[i]) : "Pista " + juce::String (i + 1);
}

Engine::~Engine()
{
    dm.removeAudioCallback (this);
    dm.closeAudioDevice();
}

juce::String Engine::init()
{
    auto err = dm.initialiseWithDefaultDevices (1, 2);   // 1 entrada (microfono), 2 salidas
    dm.addAudioCallback (this);
    return err;
}

void Engine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device != nullptr)
        sampleRate = device->getCurrentSampleRate();
    for (auto& t : tracks)
    {
        t.verb.setSampleRate (sampleRate);
        t.verb.reset();
        t.lastWet = -1.0f;
    }
}

double Engine::getLongestSeconds() const
{
    int longest = 0;
    for (auto& t : tracks)
        longest = juce::jmax (longest, t.length.load());
    return (double) longest / sampleRate;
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
        if (! t.armed.load())
            continue;
        const juce::ScopedLock sl (t.lock);
        if (t.clip.getNumChannels() != 2 || t.clip.getNumSamples() < needed)
            t.clip.setSize (2, needed, true, true, false);   // conserva lo que ya habia
    }
    recording = true;
    playing = true;
    return true;
}

bool Engine::importFile (int trackIndex, const juce::File& file)
{
    if (trackIndex < 0 || trackIndex >= maxTracks)
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const int numIn = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> src ((int) juce::jmax (1u, reader->numChannels), numIn);
    reader->read (&src, 0, numIn, 0, true, true);

    const double ratio = reader->sampleRate / sampleRate;
    const int numOut = (int) ((double) numIn / ratio);
    juce::AudioBuffer<float> dst (2, numOut);

    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.process (ratio, src.getReadPointer (juce::jmin (ch, src.getNumChannels() - 1)),
                        dst.getWritePointer (ch), numOut);
    }

    auto& t = tracks[(size_t) trackIndex];
    const juce::ScopedLock sl (t.lock);
    t.clip.makeCopyOf (dst);
    t.length = numOut;
    return true;
}

void Engine::clearTrack (int trackIndex)
{
    auto& t = tracks[(size_t) trackIndex];
    const juce::ScopedLock sl (t.lock);
    t.length = 0;
    t.clip.setSize (2, 0);
    t.undoLen = -1;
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
    }
    bpm = s.bpm;
}

// Suma todas las pistas (con volumen, mute y reverb) en outL/outR (ya puestos a cero).
void Engine::mixBlock (float* outL, float* outR, int n, juce::int64 start)
{
    int done = 0;
    while (done < n)
    {
        const int m = juce::jmin (n - done, scratch.getNumSamples());
        float* l = scratch.getWritePointer (0);
        float* r = scratch.getWritePointer (1);

        bool anySolo = false;
        for (auto& t : tracks)
            anySolo = anySolo || t.solo.load();

        for (auto& t : tracks)
        {
            if (anySolo && ! t.solo.load())
                continue;

            const juce::ScopedTryLock sl (t.lock);
            if (! sl.isLocked())
                continue;

            const int len = t.length.load();
            if (len <= 0 || t.clip.getNumChannels() < 2)
                continue;

            const float gain = t.mute.load() ? 0.0f : juce::Decibels::decibelsToGain (t.gainDb.load());
            const float pn = juce::jlimit (-1.0f, 1.0f, t.pan.load());
            const float gl = pn > 0.0f ? 1.0f - pn : 1.0f;
            const float gr = pn < 0.0f ? 1.0f + pn : 1.0f;
            const float* c0 = t.clip.getReadPointer (0);
            const float* c1 = t.clip.getReadPointer (1);
            const juce::int64 base = start + done;

            for (int i = 0; i < m; ++i)
            {
                const juce::int64 idx = base + i;
                const bool inside = idx >= 0 && idx < len;
                l[i] = inside ? c0[idx] * gain * gl : 0.0f;
                r[i] = inside ? c1[idx] * gain * gr : 0.0f;
            }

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

            for (int i = 0; i < m; ++i)
            {
                outL[done + i] += l[i];
                outR[done + i] += r[i];
            }
        }
        done += m;
    }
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

    if (! playing.load() || numOut < 2 || out[0] == nullptr || out[1] == nullptr)
        return;

    const juce::int64 p = pos.load();

    // Grabacion: el microfono entra en las pistas armadas, alineado con la linea de tiempo
    if (recording.load() && numIn > 0 && in[0] != nullptr)
    {
        for (auto& t : tracks)
        {
            if (! t.armed.load())
                continue;
            const juce::ScopedTryLock sl (t.lock);
            if (! sl.isLocked())
                continue;
            const int size = t.clip.getNumSamples();
            if (size < 1 || t.clip.getNumChannels() < 2)
                continue;
            float* c0 = t.clip.getWritePointer (0);
            float* c1 = t.clip.getWritePointer (1);
            int last = t.length.load();
            for (int i = 0; i < numSamples; ++i)
            {
                const juce::int64 idx = p + i;
                if (idx >= size)
                    break;
                c0[idx] = c1[idx] = juce::jlimit (-1.0f, 1.0f, in[0][i] * inGain);
                last = juce::jmax (last, (int) idx + 1);
            }
            t.length = last;
        }
    }

    mixBlock (out[0], out[1], numSamples, p);
    if (metronome.load())
        addClick (out[0], out[1], numSamples, p);

    pos = p + numSamples;
}

//==============================================================================
// Edicion de audio
void Engine::pushUndo (Track& t)
{
    const int len = t.length.load();
    t.undoClip.setSize (2, juce::jmax (1, len));
    for (int ch = 0; ch < 2 && len > 0; ++ch)
        t.undoClip.copyFrom (ch, 0, t.clip, ch, 0, len);
    t.undoLen = len;
}

bool Engine::deleteRange (int ti, juce::int64 from, juce::int64 to)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    const int len = t.length.load();
    const int a = (int) juce::jlimit<juce::int64> (0, len, from);
    const int b = (int) juce::jlimit<juce::int64> (a, len, to);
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
    const int a = (int) juce::jlimit<juce::int64> (0, len, from);
    const int b = (int) juce::jlimit<juce::int64> (a, len, to);
    if (b <= a || t.clip.getNumChannels() < 2)
        return false;
    pushUndo (t);
    t.clip.clear (a, b - a);
    return true;
}

bool Engine::shiftTrack (int ti, juce::int64 delta)
{
    auto& t = tracks[(size_t) ti];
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
        const int drop = (int) juce::jmin<juce::int64> (-delta, len);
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

bool Engine::undoAudio (int ti)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    if (t.undoLen < 0)
        return false;
    const int len = t.undoLen;
    if (t.clip.getNumChannels() != 2 || t.clip.getNumSamples() < len)
        t.clip.setSize (2, juce::jmax (1, len), true, true, false);
    for (int ch = 0; ch < 2 && len > 0; ++ch)
        t.clip.copyFrom (ch, 0, t.undoClip, ch, 0, len);
    t.length = len;
    t.undoLen = -1;
    return true;
}

//==============================================================================
// Proyectos
bool Engine::saveTrackWav (int ti, const juce::File& file)
{
    auto& t = tracks[(size_t) ti];
    const juce::ScopedLock sl (t.lock);
    const int len = t.length.load();
    if (len <= 0 || t.clip.getNumChannels() < 2)
        return false;
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (
        wav.createWriterFor (new juce::FileOutputStream (file), sampleRate, 2, 24, {}, 0));
    if (w == nullptr)
        return false;
    return w->writeFromAudioSampleBuffer (t.clip, 0, len);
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
        o->setProperty ("colour", (juce::int64) t.colour.load());
        juce::String rel;
        if (t.length.load() > 0)
        {
            rel = folderName + "/track" + juce::String (i + 1) + ".wav";
            if (! saveTrackWav (i, file.getParentDirectory().getChildFile (rel)))
                return false;
        }
        o->setProperty ("audio", rel);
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
                continue;
            }
            const auto& o = arr->getReference (i);
            t.name   = o.getProperty ("name", t.name).toString();
            t.gainDb = (float) (double) o.getProperty ("gainDb", 0.0);
            t.mute   = (bool) o.getProperty ("mute", false);
            t.reverb = (float) (double) o.getProperty ("reverb", 0.0);
            t.pan    = (float) (double) o.getProperty ("pan", 0.0);
            t.colour = (juce::uint32) (juce::int64) o.getProperty ("colour", (juce::int64) 0);
            clearTrack (i);
            const auto rel = o.getProperty ("audio", {}).toString();
            if (rel.isNotEmpty())
                importFile (i, file.getParentDirectory().getChildFile (rel));
        }
        activeTracks = count;
    }
    return true;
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

    juce::AudioBuffer<float> block (2, 8192);
    for (juce::int64 p = 0; p < total; p += block.getNumSamples())
    {
        const int n = (int) juce::jmin<juce::int64> (block.getNumSamples(), total - p);
        block.clear();
        mixBlock (block.getWritePointer (0), block.getWritePointer (1), n, p);
        const float* chans[2] = { block.getReadPointer (0), block.getReadPointer (1) };
        writer->writeFromFloatArrays (chans, 2, n);
    }
    writer.reset();

    for (auto& t : tracks) { t.verb.reset(); t.lastWet = -1.0f; }
    return true;
}
