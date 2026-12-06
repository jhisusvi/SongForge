#pragma once
// Efectos de voz propios de Pillo Studio (se incluye dentro de namespace builtin desde BuiltIn.h):
//   Pillo Tune   - afinador de voz (corrige el tono a una escala)
//   Pillo Key    - detecta la tonalidad de un audio y la envia al afinador
//   Pillo Vocal  - cadena vocal de un solo vistazo (graves, agudos, compresion, reverb, delay, doble)
//   Pillo Gate   - supresor de ruido de un solo mando

//==============================================================================
// Tonalidad compartida entre Pillo Key y Pillo Tune
struct KeyShare
{
    std::atomic<int> root { 0 }, minor { 0 }, serial { 0 };
};
inline KeyShare& keyShare() { static KeyShare k; return k; }

inline bool noteInScale (int pc, int root, int scaleType)      // 0 cromatica, 1 mayor, 2 menor
{
    static const bool maj[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };
    static const bool min[12] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
    const int d = ((pc - root) % 12 + 12) % 12;
    return scaleType == 0 ? true : (scaleType == 1 ? maj[d] : min[d]);
}

inline const char* noteName (int pc)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[((pc % 12) + 12) % 12];
}

//==============================================================================
// Detector de notas por croma (para Pillo Key)
struct ChromaAnalyzer
{
    ChromaAnalyzer() : fft (13), window ((size_t) N), data ((size_t) N * 2), acc ((size_t) N, 0.0f)
    {
        for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) (N - 1));
        for (auto& c : chroma) c.store (0.0f);
    }

    void reset() { fill = 0; for (auto& c : chroma) c.store (0.0f); frames = 0; }

    void push (const float* mono, int n, double sr)
    {
        for (int i = 0; i < n; ++i)
        {
            acc[(size_t) fill++] = mono[i];
            if (fill >= N) { frame (sr); fill = N / 2; std::copy (acc.begin() + N / 2, acc.end(), acc.begin()); }
        }
    }

    // devuelve la tonalidad mas probable; false si todavia no hay datos
    bool best (int& root, int& minor, float& conf) const
    {
        static const float maj[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
        static const float mnr[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
        float c[12], sum = 0.0f;
        for (int i = 0; i < 12; ++i) { c[i] = chroma[i].load(); sum += c[i]; }
        if (sum < 1.0e-3f) return false;
        float bestScore = -2.0f, second = -2.0f;
        for (int k = 0; k < 24; ++k)
        {
            const bool isMin = k >= 12;
            const int r = k % 12;
            float mx = 0, my = 0;
            for (int i = 0; i < 12; ++i) { mx += c[i]; my += (isMin ? mnr : maj)[i]; }
            mx /= 12.0f; my /= 12.0f;
            float num = 0, dx = 0, dy = 0;
            for (int i = 0; i < 12; ++i)
            {
                const float x = c[(r + i) % 12] - mx, y = (isMin ? mnr : maj)[i] - my;
                num += x * y; dx += x * x; dy += y * y;
            }
            const float score = num / (std::sqrt (dx * dy) + 1.0e-9f);
            if (score > bestScore) { second = bestScore; bestScore = score; root = r; minor = isMin ? 1 : 0; }
            else if (score > second) second = score;
        }
        conf = juce::jlimit (0.0f, 1.0f, (bestScore - second) * 4.0f + 0.3f);
        return true;
    }

    std::atomic<float> chroma[12];
    int frames = 0;

private:
    void frame (double sr)
    {
        for (int i = 0; i < N; ++i) { data[(size_t) i * 2] = 0.0f; data[(size_t) i * 2 + 1] = 0.0f; }
        for (int i = 0; i < N; ++i) data[(size_t) i] = acc[(size_t) i] * window[(size_t) i];
        fft.performRealOnlyForwardTransform (data.data(), true);
        float add[12] = {};
        const double binHz = sr / (double) N;
        for (int k = 8; k < N / 2; ++k)
        {
            const double f = binHz * k;
            if (f < 70.0 || f > 2200.0) continue;
            const float re = data[(size_t) k * 2], im = data[(size_t) k * 2 + 1];
            const float mag = std::sqrt (re * re + im * im);
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
            if (std::abs (midi - std::round (midi)) < 0.35) add[pc] += std::sqrt (mag);
        }
        for (int i = 0; i < 12; ++i) chroma[i].store (chroma[i].load() + add[i]);
        ++frames;
    }

    static constexpr int N = 8192;
    juce::dsp::FFT fft;
    std::vector<float> window, data, acc;
    int fill = 0;
};

//==============================================================================
// PILLO GATE: supresor de ruido de un solo mando (reduccion espectral adaptativa)
class NoiseSuppressor : public Base
{
public:
    NoiseSuppressor() : Base ("pillo:gate", "Pillo Gate", false,
                              BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                              layout()), fft (10) {}

    static Layout layout()
    {
        Layout l;
        l.add (fparam ("amount", "Supresion", 0.0f, 100.0f, 35.0f, 0.5f, "%"));
        return l;
    }

    juce::AudioProcessorEditor* createEditor() override;
    std::atomic<float> inDb { -60.0f }, reduceDb { 0.0f };

    void prepareToPlay (double, int) override
    {
        setLatencySamples (N);
        for (auto& c : ch) c.reset();
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) N));
        frameBuf.assign ((size_t) N * 2, 0.0f);
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        float pk = 0.0f;
        for (int c = 0; c < nch; ++c) pk = juce::jmax (pk, buf.getMagnitude (c, 0, n));
        inDb.store (juce::Decibels::gainToDecibels (pk, -60.0f));
        amount = get ("amount") / 100.0f;
        for (int c = 0; c < nch; ++c)
        {
            auto& s = ch[(size_t) c];
            if (s.inBuf.empty()) s.init (N);
            float* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                s.inBuf[(size_t) s.pos] = d[i];
                if (((s.count + 1) % H) == 0) processFrame (s);
                const int rp = (s.pos + 1) % N;
                d[i] = s.outBuf[(size_t) rp];
                s.outBuf[(size_t) rp] = 0.0f;
                s.pos = (s.pos + 1) % N;
                ++s.count;
            }
        }
        reduceDb.store (reduceDb.load() * 0.9f + 0.1f * lastReduce);
    }

private:
    static constexpr int N = 1024, H = 256, BINS = N / 2 + 1;
    struct Chan
    {
        std::vector<float> inBuf, outBuf, noise, smooth, gain;
        int pos = 0, count = 0;
        void init (int n) { inBuf.assign ((size_t) n, 0.0f); outBuf.assign ((size_t) n, 0.0f); noise.assign ((size_t) BINS, 1.0e-6f); smooth.assign ((size_t) BINS, 0.0f); gain.assign ((size_t) BINS, 1.0f); pos = 0; count = 0; }
        void reset() { inBuf.clear(); }
    };

    void processFrame (Chan& s)
    {
        // las ultimas N muestras en orden
        for (int k = 0; k < N; ++k) frameBuf[(size_t) k] = s.inBuf[(size_t) ((s.pos + 1 + k) % N)] * win[(size_t) k];
        for (int k = N; k < N * 2; ++k) frameBuf[(size_t) k] = 0.0f;
        fft.performRealOnlyForwardTransform (frameBuf.data(), true);
        const float alpha = 1.0f + 3.5f * amount;
        const float gMin = std::pow (10.0f, -(8.0f + 32.0f * amount) / 20.0f);
        float red = 0.0f;
        for (int k = 0; k < BINS; ++k)
        {
            const float re = frameBuf[(size_t) k * 2], im = frameBuf[(size_t) k * 2 + 1];
            const float p = re * re + im * im;
            float& ps = s.smooth[(size_t) k];
            ps = 0.6f * ps + 0.4f * p;
            float& nz = s.noise[(size_t) k];
            if (ps < nz) nz = ps + 1.0e-12f; else nz = nz * 1.0025f + 1.0e-12f;
            const float gp = 1.0f - alpha * nz / (ps + 1.0e-12f);
            float g = std::sqrt (juce::jmax (gMin * gMin, gp));
            g = 0.55f * s.gain[(size_t) k] + 0.45f * g;
            s.gain[(size_t) k] = g;
        }
        for (int k = 0; k < BINS; ++k)
        {
            const float g = (s.gain[(size_t) juce::jmax (0, k - 1)] + 2.0f * s.gain[(size_t) k] + s.gain[(size_t) juce::jmin (BINS - 1, k + 1)]) * 0.25f;
            frameBuf[(size_t) k * 2] *= g;
            frameBuf[(size_t) k * 2 + 1] *= g;
            red += g;
        }
        lastReduce = juce::Decibels::gainToDecibels (red / (float) BINS, -48.0f);
        fft.performRealOnlyInverseTransform (frameBuf.data());
        for (int k = 0; k < N; ++k)
        {
            const int idx = (s.pos + 1 + k) % N;
            s.outBuf[(size_t) idx] += frameBuf[(size_t) k] * win[(size_t) k] * 0.5f;
        }
    }

    juce::dsp::FFT fft;
    Chan ch[2];
    std::vector<float> win, frameBuf;
    float amount = 0.35f, lastReduce = 0.0f;
};

//==============================================================================
class AutoTune;
inline void registerTune (AutoTune* t, bool add);
inline int sendKeyToTunes (int root, int minor);     // pone la tonalidad en todos los Pillo Tune abiertos; devuelve cuantos

// PILLO KEY: detector de tonalidad (no cambia el sonido)
class KeyFinder : public Base
{
public:
    KeyFinder() : Base ("pillo:key", "Pillo Key", false,
                        BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                        layout()) {}

    static Layout layout()
    {
        Layout l;
        l.add (cparam ("method", "Metodo", juce::StringArray ("Escuchar", "Archivo", "Manual"), 0));
        l.add (cparam ("root", "Nota", juce::StringArray ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"), 0));
        l.add (cparam ("scale", "Escala", juce::StringArray ("Mayor", "Menor"), 0));
        return l;
    }

    juce::AudioProcessorEditor* createEditor() override;
    void prepareToPlay (double sr, int) override { sampleRate = sr; }
    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        if (! listening.load()) return;
        const int n = buf.getNumSamples();
        mono.assign ((size_t) n, 0.0f);
        const int nch = buf.getNumChannels();
        for (int c = 0; c < nch; ++c)
            for (int i = 0; i < n; ++i) mono[(size_t) i] += buf.getSample (c, i) / (float) nch;
        analyzer.push (mono.data(), n, sampleRate);
    }

    // analiza un archivo de audio (hasta 60 s). Se llama desde la interfaz.
    bool analyseFile (const juce::File& f)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples < 8192) return false;
        const int total = (int) std::min<long long> (r->lengthInSamples, (long long) (r->sampleRate * 60.0));
        listening = false;
        analyzer.reset();
        juce::AudioBuffer<float> b ((int) juce::jmax (1u, r->numChannels), 16384);
        std::vector<float> m (16384);
        for (int pos = 0; pos < total; pos += 16384)
        {
            const int cnt = juce::jmin (16384, total - pos);
            r->read (&b, 0, cnt, pos, true, true);
            for (int i = 0; i < cnt; ++i)
            {
                float s = 0.0f;
                for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i);
                m[(size_t) i] = s / (float) b.getNumChannels();
            }
            analyzer.push (m.data(), cnt, r->sampleRate);
        }
        return true;
    }

    // aplica el resultado a los parametros
    bool commitResult()
    {
        int r = 0, mi = 0;
        float conf = 0.0f;
        if (! analyzer.best (r, mi, conf)) return false;
        setParam ("root", (float) r);
        setParam ("scale", (float) mi);
        confidence = conf;
        sendKeyToTunes (r, mi);
        return true;
    }

    std::atomic<bool> listening { false };
    ChromaAnalyzer analyzer;
    float confidence = 0.0f;

private:
    double sampleRate = 44100.0;
    std::vector<float> mono;
};

//==============================================================================
// PILLO TUNE: afinador de voz
class AutoTune : public Base
{
public:
    AutoTune() : Base ("pillo:tune", "Pillo Tune", false,
                       BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                       layout()) { registerTune (this, true); }
    ~AutoTune() override { registerTune (this, false); }

    static Layout layout()
    {
        Layout l;
        l.add (fparam ("retune", "Velocidad", 0.0f, 1.0f, 0.6f));
        l.add (fparam ("humanize", "Humanizar", 0.0f, 1.0f, 0.3f));
        l.add (cparam ("root", "Nota", juce::StringArray ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"), 0));
        l.add (cparam ("scale", "Escala", juce::StringArray ("Cromatica", "Mayor", "Menor"), 1));
        l.add (bparam ("hold", "Mantener", false));
        l.add (bparam ("follow", "Usar Pillo Key", false));
        static const char* ids[12] = { "n0", "n1", "n2", "n3", "n4", "n5", "n6", "n7", "n8", "n9", "n10", "n11" };
        for (int i = 0; i < 12; ++i) l.add (bparam (ids[i], noteName (i), true));
        return l;
    }

    juce::AudioProcessorEditor* createEditor() override;
    std::atomic<float> detMidi { 0.0f }, shiftSt { 0.0f };
    std::atomic<int> targetPc { -1 };

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        G = juce::jmax (256, (int) (sr * 0.035));
        for (auto& d : dl) d.assign ((size_t) G * 2 + 16, 0.0f);
        wpos = 0; phase = 0.5; curShift = 0.0; ratioSm = 1.0; detCount = 0; bypassMix = 1.0; bypassed = true;
        dbuf.assign (2048, 0.0f); dpos = 0;
        setLatencySamples (G / 2);
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (dl[0].empty() || nch < 1) return;
        const float retune = get ("retune"), human = get ("humanize");
        int root = (int) get ("root"), scale = (int) get ("scale");
        if (get ("follow") > 0.5f) { root = keyShare().root.load(); scale = keyShare().minor.load() ? 2 : 1; }
        const bool hold = get ("hold") > 0.5f;
        bool allowed[12];
        for (int pc = 0; pc < 12; ++pc)
        {
            static const char* ids[12] = { "n0", "n1", "n2", "n3", "n4", "n5", "n6", "n7", "n8", "n9", "n10", "n11" };
            allowed[pc] = noteInScale (pc, root, scale) && get (ids[pc]) > 0.5f;
        }
        const int size = (int) dl[0].size();

        for (int i = 0; i < n; ++i)
        {
            float mono = 0.0f;
            for (int c = 0; c < nch; ++c) mono += buf.getSample (c, i);
            mono /= (float) nch;
            dbuf[(size_t) dpos] = mono;
            dpos = (dpos + 1) % (int) dbuf.size();
            if (++detCount >= 512) { detCount = 0; detect (retune, human, allowed, hold); }

            // suavizado de la razon de cambio de tono
            // Sin correccion el sonido pasa por un camino directo (solo retrasado igual). El desplazador entra y sale
            // con un fundido de 20 ms y se recoloca cuando esta fuera, asi no hay saltos de tono ni cortes.
            if (bypassed && std::abs (curShift) > 0.12) bypassed = false;
            else if (! bypassed && std::abs (curShift) < 0.05) bypassed = true;
            const double fadeStep = 1.0 / (0.02 * sampleRate);
            bypassMix = bypassed ? juce::jmin (1.0, bypassMix + fadeStep) : juce::jmax (0.0, bypassMix - fadeStep);
            const double targetRatio = std::pow (2.0, curShift / 12.0);
            ratioSm += (targetRatio - ratioSm) * 0.004;
            double dph = (1.0 - ratioSm) / (double) G;
            if (bypassed && bypassMix >= 1.0) { phase = 0.5; ratioSm = 1.0; dph = 0.0; }
            phase += dph;
            if (phase >= 1.0) phase -= 1.0;
            if (phase < 0.0) phase += 1.0;
            const double ph2 = phase + 0.5 >= 1.0 ? phase - 0.5 : phase + 0.5;
            const float w1 = (float) std::pow (std::sin (kPi * phase), 2.0), w2 = (float) std::pow (std::sin (kPi * ph2), 2.0);
            const double d1 = 2.0 + phase * (double) G, d2 = 2.0 + ph2 * (double) G;

            for (int c = 0; c < nch; ++c)
            {
                auto& line = dl[(size_t) c];
                line[(size_t) wpos] = buf.getSample (c, i);
                auto tap = [&] (double d)
                {
                    double rp = (double) wpos - d;
                    while (rp < 0.0) rp += (double) size;
                    const int i0 = (int) rp, i1 = (i0 + 1) % size;
                    const float fr = (float) (rp - (double) i0);
                    return line[(size_t) i0] * (1.0f - fr) + line[(size_t) i1] * fr;
                };
                const float dry = tap (2.0 + 0.5 * (double) G);
                const float mix = (float) bypassMix;
                buf.setSample (c, i, mix >= 1.0f ? dry : (tap (d1) * w1 + tap (d2) * w2) * (1.0f - mix) + dry * mix);
            }
            wpos = (wpos + 1) % size;
        }
        shiftSt.store ((float) curShift);
    }

private:
    void detect (float retune, float human, const bool* allowed, bool hold)
    {
        // YIN sobre las ultimas 2048 muestras, reducidas a la mitad
        const int D = 1024, W = 512, tauMax = 400, size = (int) dbuf.size();
        float x[1024];
        float energy = 0.0f;
        for (int k = 0; k < D; ++k)
        {
            const int a = ((dpos - 2 * (D - k)) % size + size) % size, b = (a + 1) % size;
            x[k] = 0.5f * (dbuf[(size_t) a] + dbuf[(size_t) b]);
            energy += x[k] * x[k];
        }
        const bool loud = energy / (float) D > 1.0e-6f;
        double f0 = 0.0;
        if (loud)
        {
            float cm[401];
            cm[0] = 1.0f;
            float run = 0.0f;
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                float s = 0.0f;
                for (int j = 0; j < W; ++j) { const float df = x[D - W - tauMax + j] - x[D - W - tauMax + j + tau]; s += df * df; }
                run += s;
                cm[tau] = run > 1.0e-12f ? s * (float) tau / run : 1.0f;
            }
            int tauBest = -1;
            for (int tau = 22; tau < tauMax; ++tau)
                if (cm[tau] < 0.15f)
                {
                    while (tau + 1 < tauMax && cm[tau + 1] < cm[tau]) ++tau;
                    tauBest = tau; break;
                }
            if (tauBest > 0)
            {
                const float a = cm[tauBest - 1], b = cm[tauBest], c2 = cm[tauBest + 1];
                const float den = a - 2.0f * b + c2;
                const float off = std::abs (den) > 1.0e-9f ? 0.5f * (a - c2) / den : 0.0f;
                f0 = (sampleRate * 0.5) / ((double) tauBest + (double) off);
            }
        }
        if (f0 > 70.0 && f0 < 1100.0)
        {
            const double midi = 69.0 + 12.0 * std::log2 (f0 / 440.0);
            detMidi.store ((float) midi);
            int tgt = lastTarget;
            if (! (hold && lastTarget >= 0))
            {
                int best = -1;
                double bd = 1.0e9;
                const int m0 = (int) std::lround (midi);
                for (int m = m0 - 6; m <= m0 + 6; ++m)
                    if (allowed[((m % 12) + 12) % 12] && std::abs (m - midi) < bd) { bd = std::abs (m - midi); best = m; }
                if (best >= 0 && (lastTarget < 0 || best == lastTarget || std::abs (midi - lastTarget) > 0.62)) tgt = best;
                else if (best < 0) tgt = -1;
            }
            lastTarget = tgt;
            double want = 0.0;
            if (tgt >= 0)
            {
                want = (double) tgt - midi;
                want = juce::jlimit (-2.5, 2.5, want);
                const double dead = (double) human * 0.30;
                want = std::abs (want) < dead ? 0.0 : want * (1.0 - 0.5 * (double) human);
                targetPc.store (((tgt % 12) + 12) % 12);
            }
            const double tau = 0.4 * std::pow (1.0 - (double) retune, 2.0);
            const double a = tau < 0.002 ? 1.0 : 1.0 - std::exp (-0.0116 / tau);
            curShift += (want - curShift) * a;
        }
        else
        {
            detMidi.store (0.0f);
            curShift *= 0.8;
            if (! loud) lastTarget = -1;
        }
    }

    double sampleRate = 44100.0, phase = 0.5, curShift = 0.0, ratioSm = 1.0, bypassMix = 1.0;
    bool bypassed = true;
    int G = 1536, wpos = 0, detCount = 0, dpos = 0, lastTarget = -1;
    std::vector<float> dl[2], dbuf;
};

//==============================================================================
// PILLO VOCAL: cadena vocal con 6 deslizadores
class VocalChain : public Base
{
public:
    VocalChain() : Base ("pillo:vocal", "Pillo Vocal", false,
                         BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                         layout()) {}

    static Layout layout()
    {
        Layout l;
        l.add (fparam ("inSens", "Entrada", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("bass", "Graves", -10.0f, 10.0f, 0.0f, 0.5f));
        l.add (fparam ("treble", "Agudos", -10.0f, 10.0f, 0.0f, 0.5f));
        l.add (fparam ("comp", "Compresion", 0.0f, 10.0f, 3.0f, 0.5f));
        l.add (fparam ("reverb", "Reverb", 0.0f, 10.0f, 2.0f, 0.5f));
        l.add (fparam ("delay", "Delay", 0.0f, 10.0f, 0.0f, 0.5f));
        l.add (fparam ("pitch", "Doble", 0.0f, 10.0f, 0.0f, 0.5f));
        l.add (fparam ("out", "Salida", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (cparam ("bassM", "Graves modo", juce::StringArray ("Alto", "Bajo", "Sub"), 1));
        l.add (cparam ("trebM", "Agudos modo", juce::StringArray ("Aire", "Brillo", "Mordida"), 1));
        l.add (cparam ("compM", "Compresion modo", juce::StringArray ("Muro", "Freno", "Empuje"), 1));
        l.add (cparam ("revM", "Reverb modo", juce::StringArray ("Camara", "Sala", "Corta"), 1));
        l.add (cparam ("dlyM", "Delay modo", juce::StringArray ("Negra", "Corchea", "Eco corto"), 1));
        l.add (cparam ("pitM", "Doble modo", juce::StringArray ("Abierto", "Ancho", "Estereo"), 2));
        return l;
    }

    juce::AudioProcessorEditor* createEditor() override;
    std::atomic<float> inPk { 0.0f }, outPk { 0.0f };

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& f : lowF) f.reset();
        for (auto& f : highF) f.reset();
        rev.setSampleRate (sr);
        rev.reset();
        const int sz = (int) (sr * 2.0) + 8;
        for (auto& d : dly) d.assign ((size_t) sz, 0.0f);
        for (auto& d : dbl) d.assign ((size_t) (sr * 0.1) + 8, 0.0f);
        dw = bw = 0; env = 0.0f; lfo = 0.0;
        lastBass = lastTreb = -99; lastBM = lastTM = -1;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (dly[0].empty() || nch < 1) return;
        const float gIn = juce::Decibels::decibelsToGain (get ("inSens")), gOut = juce::Decibels::decibelsToGain (get ("out"));
        float ip = 0.0f;
        for (int c = 0; c < nch; ++c) { buf.applyGain (c, 0, n, gIn); ip = juce::jmax (ip, buf.getMagnitude (c, 0, n)); }
        inPk.store (ip);

        const float bass = get ("bass"), treb = get ("treble");
        const int bm = (int) get ("bassM"), tm = (int) get ("trebM");
        if (bass != lastBass || treb != lastTreb || bm != lastBM || tm != lastTM)
        {
            static const double bf[3] = { 220.0, 120.0, 70.0 }, tf[3] = { 12000.0, 7500.0, 4200.0 };
            for (int c = 0; c < 2; ++c)
            {
                lowF[c].setCoefficients (juce::IIRCoefficients::makeLowShelf (sampleRate, bf[bm], 0.7, juce::Decibels::decibelsToGain (bass)));
                highF[c].setCoefficients (juce::IIRCoefficients::makeHighShelf (sampleRate, tf[tm], 0.7, juce::Decibels::decibelsToGain (treb)));
            }
            lastBass = bass; lastTreb = treb; lastBM = bm; lastTM = tm;
        }
        for (int c = 0; c < nch; ++c)
        {
            lowF[c].processSamples (buf.getWritePointer (c), n);
            highF[c].processSamples (buf.getWritePointer (c), n);
        }

        // compresion
        const float comp = get ("comp");
        const int cm = (int) get ("compM");
        if (comp > 0.01f)
        {
            static const float ratio[3] = { 8.0f, 4.0f, 3.0f }, atk[3] = { 0.001f, 0.005f, 0.012f }, rel[3] = { 0.08f, 0.15f, 0.2f };
            const float thr = -8.0f - comp * 2.4f;
            const float aA = std::exp (-1.0f / (atk[cm] * (float) sampleRate)), aR = std::exp (-1.0f / (rel[cm] * (float) sampleRate));
            const float makeup = juce::Decibels::decibelsToGain (comp * 0.9f);
            const float wet = cm == 2 ? 0.55f : 1.0f;
            for (int i = 0; i < n; ++i)
            {
                float lv = 0.0f;
                for (int c = 0; c < nch; ++c) lv = juce::jmax (lv, std::abs (buf.getSample (c, i)));
                env = lv > env ? aA * env + (1.0f - aA) * lv : aR * env + (1.0f - aR) * lv;
                const float db = juce::Decibels::gainToDecibels (env, -80.0f);
                const float over = juce::jmax (0.0f, db - thr);
                const float g = juce::Decibels::decibelsToGain (-over * (1.0f - 1.0f / ratio[cm])) * makeup;
                for (int c = 0; c < nch; ++c)
                {
                    const float dry = buf.getSample (c, i);
                    buf.setSample (c, i, dry * (1.0f - wet) + dry * g * wet);
                }
            }
        }

        // doble (efecto de ensanche)
        const float pit = get ("pitch") / 10.0f;
        const int pm = (int) get ("pitM");
        const float del = get ("delay") / 10.0f;
        const int dm = (int) get ("dlyM");
        const float rvb = get ("reverb") / 10.0f;
        const int rm = (int) get ("revM");
        const int dsize = (int) dbl[0].size(), lsize = (int) dly[0].size();
        const double bpm = juce::jmax (40.0, hostBpm().load());
        double dTime = dm == 0 ? 60.0 / bpm : (dm == 1 ? 30.0 / bpm : 0.09);
        dTime = juce::jmin (dTime, 1.9);
        const int dSamp = (int) (dTime * sampleRate);
        {
            static const float roomS[3] = { 0.4f, 0.85f, 0.2f }, damp[3] = { 0.5f, 0.35f, 0.7f };
            juce::Reverb::Parameters rp;
            rp.roomSize = roomS[rm]; rp.damping = damp[rm]; rp.wetLevel = rvb * 0.35f; rp.dryLevel = 1.0f; rp.width = 1.0f;
            rev.setParameters (rp);
        }
        const double lfoInc = 0.6 / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            float in[2] = { buf.getSample (0, i), nch > 1 ? buf.getSample (1, i) : buf.getSample (0, i) };
            float o[2] = { in[0], in[1] };
            if (pit > 0.001f)
            {
                lfo += lfoInc; if (lfo > 1.0) lfo -= 1.0;
                const float s = (float) std::sin (2.0 * kPi * lfo);
                for (int c = 0; c < 2; ++c) dbl[(size_t) c][(size_t) dw] = in[c];
                static const float baseMs[3] = { 16.0f, 22.0f, 11.0f }, depMs[3] = { 3.0f, 5.0f, 0.0f };
                for (int c = 0; c < 2; ++c)
                {
                    const float ms = baseMs[pm] * (c == 0 ? 1.0f : 1.45f) + depMs[pm] * s * (c == 0 ? 1.0f : -1.0f);
                    double rp = (double) dw - (double) ms * 0.001 * sampleRate;
                    while (rp < 0.0) rp += dsize;
                    const int i0 = (int) rp, i1 = (i0 + 1) % dsize;
                    const float fr = (float) (rp - i0);
                    const float v = dbl[(size_t) c][(size_t) i0] * (1.0f - fr) + dbl[(size_t) c][(size_t) i1] * fr;
                    o[c] += v * pit * 0.7f * (c == 0 ? -1.0f : 1.0f) * (pm == 2 ? 0.6f : 1.0f);
                }
                dw = (dw + 1) % dsize;
            }
            if (del > 0.001f)
            {
                const int rpos = ((bw - dSamp) % lsize + lsize) % lsize;
                const float d0 = dly[0][(size_t) rpos], d1 = dly[1][(size_t) rpos];
                dly[0][(size_t) bw] = in[0] + d1 * 0.32f;       // rebote izquierda-derecha
                dly[1][(size_t) bw] = in[1] + d0 * 0.32f;
                o[0] += d0 * del * 0.55f; o[1] += d1 * del * 0.55f;
            }
            else { dly[0][(size_t) bw] = dly[1][(size_t) bw] = 0.0f; }
            bw = (bw + 1) % lsize;
            buf.setSample (0, i, o[0]);
            if (nch > 1) buf.setSample (1, i, o[1]);
        }
        if (rvb > 0.001f)
        {
            if (nch > 1) rev.processStereo (buf.getWritePointer (0), buf.getWritePointer (1), n);
            else rev.processMono (buf.getWritePointer (0), n);
        }
        float op = 0.0f;
        for (int c = 0; c < nch; ++c)
        {
            buf.applyGain (c, 0, n, gOut);
            // limitador suave de seguridad: evita que la voz recorte (pasa de 0.89 a un techo de 0.98)
            auto* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const float a = std::abs (d[i]);
                if (a > 0.89f) d[i] = (d[i] < 0.0f ? -1.0f : 1.0f) * (0.89f + 0.09f * std::tanh ((a - 0.89f) / 0.09f));
            }
            op = juce::jmax (op, buf.getMagnitude (c, 0, n));
        }
        outPk.store (op);
    }

private:
    double sampleRate = 44100.0, lfo = 0.0;
    juce::IIRFilter lowF[2], highF[2];
    juce::Reverb rev;
    std::vector<float> dly[2], dbl[2];
    int dw = 0, bw = 0, lastBM = -1, lastTM = -1;
    float env = 0.0f, lastBass = -99.0f, lastTreb = -99.0f;
};

//==============================================================================
// Lista de afinadores abiertos, para que Pillo Key les mande la tonalidad
inline std::vector<AutoTune*>& tuneList() { static std::vector<AutoTune*> l; return l; }
inline juce::CriticalSection& tuneLock() { static juce::CriticalSection c; return c; }
inline void registerTune (AutoTune* t, bool add)
{
    const juce::ScopedLock sl (tuneLock());
    auto& l = tuneList();
    l.erase (std::remove (l.begin(), l.end(), t), l.end());
    if (add) l.push_back (t);
}
inline int sendKeyToTunes (int root, int minor)
{
    keyShare().root = root;
    keyShare().minor = minor;
    ++keyShare().serial;
    const juce::ScopedLock sl (tuneLock());
    for (auto* t : tuneList())
    {
        t->setParam ("root", (float) root);
        t->setParam ("scale", minor ? 2.0f : 1.0f);
    }
    return (int) tuneList().size();
}
