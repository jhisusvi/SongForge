#include "Engine.h"

Engine::Engine()
{
    formats.registerBasicFormats();
    const char* names[numTracks] = { "Voz", "Instrumental", "Coros", "Extra" };
    for (int i = 0; i < numTracks; ++i)
        tracks[(size_t) i].name = names[i];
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
    if (trackIndex < 0 || trackIndex >= numTracks)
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
}

Engine::Snapshot Engine::takeSnapshot() const
{
    Snapshot s {};
    for (int i = 0; i < numTracks; ++i)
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
    for (int i = 0; i < numTracks; ++i)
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

        for (auto& t : tracks)
        {
            const juce::ScopedTryLock sl (t.lock);
            if (! sl.isLocked())
                continue;

            const int len = t.length.load();
            if (len <= 0 || t.clip.getNumChannels() < 2)
                continue;

            const float gain = t.mute.load() ? 0.0f : juce::Decibels::decibelsToGain (t.gainDb.load());
            const float* c0 = t.clip.getReadPointer (0);
            const float* c1 = t.clip.getReadPointer (1);
            const juce::int64 base = start + done;

            for (int i = 0; i < m; ++i)
            {
                const juce::int64 idx = base + i;
                const bool inside = idx >= 0 && idx < len;
                l[i] = inside ? c0[idx] * gain : 0.0f;
                r[i] = inside ? c1[idx] * gain : 0.0f;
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

void Engine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                               float* const* out, int numOut, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOut; ++ch)
        if (out[ch] != nullptr)
            juce::FloatVectorOperations::clear (out[ch], numSamples);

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
                c0[idx] = c1[idx] = in[0][i];
                last = juce::jmax (last, (int) idx + 1);
            }
            t.length = last;
        }
    }

    if (numOut > 1 && out[1] != nullptr)
        mixBlock (out[0], out[1], numSamples, p);

    pos = p + numSamples;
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
