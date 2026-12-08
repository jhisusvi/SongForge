#pragma once
// Segunda cadena de voz de Pillo Studio (efectos propios, se incluye dentro de namespace builtin desde BuiltIn.h):
//   Pillo Rack  - canal de estudio: empuje de valvula, ecualizador de 3 bandas, de-esser y nivelador
//   Pillo EQ    - ecualizador: corte de graves, 2 shelves y 2 campanas
//   Pillo Aire  - brillo y aire para voces
//   Pillo Eco   - eco con rebote izquierda-derecha, filtros, cinta, ondulacion y ducker
//   Pillo Sala  - reverb de placa / sala / cuarto / camara
// La interfaz es la rejilla de perillas de siempre (Base::createEditor).

//==============================================================================
namespace v2
{
    inline void setFilters (juce::IIRFilter* f, int n, const juce::IIRCoefficients& c)
    {
        for (int i = 0; i < n; ++i) f[i].setCoefficients (c);
    }
    inline float softSat (float x) { return std::tanh (x); }
}

//==============================================================================
// PILLO ECO
class PilloEco : public Base
{
public:
    PilloEco() : Base ("pillo:eco", "Pillo Eco", false,
                       BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                       layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (cparam ("time", "Tiempo", juce::StringArray ("1/16", "1/8", "1/8 con punto", "1/4", "1/4 con punto", "1/2", "1 compas"), 3));
        l.add (fparam ("fb", "Repeticiones", 0.0f, 95.0f, 35.0f, 0.5f, "%"));
        l.add (bparam ("pp", "Rebote", true));
        l.add (fparam ("lo", "Corte graves", 20.0f, 1000.0f, 120.0f, 0.2f, "Hz"));
        l.add (fparam ("hi", "Corte agudos", 1000.0f, 20000.0f, 6000.0f, 0.4f, "Hz"));
        l.add (fparam ("tape", "Cinta", 0.0f, 1.0f, 0.2f));
        l.add (fparam ("swirl", "Ondulacion", 0.0f, 1.0f, 0.15f));
        l.add (fparam ("duck", "Ducker", 0.0f, 1.0f, 0.4f));
        l.add (fparam ("dry", "Seco", 0.0f, 1.0f, 1.0f));
        l.add (fparam ("wet", "Eco", 0.0f, 1.0f, 0.25f));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        size = (int) (sr * 6.2) + 8;
        for (auto& d : line) d.assign ((size_t) size, 0.0f);
        w = 0; timeSm = 0.0; lfo = 0.0; env = 0.0f;
        for (auto& f : hp) f.reset();
        for (auto& f : lp) f.reset();
        lastLo = lastHi = -1.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (line[0].empty() || nch < 1) return;
        const float loF = get ("lo"), hiF = get ("hi");
        if (loF != lastLo || hiF != lastHi)
        {
            v2::setFilters (hp, 2, juce::IIRCoefficients::makeHighPass (sampleRate, (double) loF, 0.707));
            v2::setFilters (lp, 2, juce::IIRCoefficients::makeLowPass (sampleRate, (double) juce::jmin (hiF, (float) (sampleRate * 0.45)), 0.707));
            lastLo = loF; lastHi = hiF;
        }
        static const float beats[7] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f };
        const double bpm = juce::jmax (40.0, hostBpm().load());
        const double target = juce::jmin (6.0, (double) beats[juce::jlimit (0, 6, (int) get ("time"))] * 60.0 / bpm) * sampleRate;
        const float fb = get ("fb") * 0.01f;
        const bool pp = get ("pp") > 0.5f;
        const float tape = get ("tape"), swirl = get ("swirl"), duck = get ("duck");
        const float dry = get ("dry"), wet = get ("wet");
        const float drive = 1.0f + tape * 3.0f;
        const float norm = 1.0f / std::tanh (drive);
        if (timeSm <= 0.0) timeSm = target;
        const double lfoInc = 1.1 / sampleRate;
        const float aA = std::exp (-1.0f / (0.004f * (float) sampleRate)), aR = std::exp (-1.0f / (0.25f * (float) sampleRate));

        for (int i = 0; i < n; ++i)
        {
            float in[2] = { buf.getSample (0, i), nch > 1 ? buf.getSample (1, i) : buf.getSample (0, i) };
            timeSm += (target - timeSm) * 0.0004;
            lfo += lfoInc; if (lfo > 1.0) lfo -= 1.0;
            const double mod = std::sin (2.0 * kPi * lfo) * swirl * 0.003 * sampleRate;
            float tap[2];
            for (int c = 0; c < 2; ++c)
            {
                double rp = (double) w - (timeSm + (c == 0 ? mod : -mod));
                while (rp < 0.0) rp += size;
                const int i0 = (int) rp % size, i1 = (i0 + 1) % size;
                const float fr = (float) (rp - std::floor (rp));
                tap[c] = line[(size_t) c][(size_t) i0] * (1.0f - fr) + line[(size_t) c][(size_t) i1] * fr;
            }
            float fbs[2];
            for (int c = 0; c < 2; ++c)
            {
                float s = hp[c].processSingleSampleRaw (tap[c]);
                s = lp[c].processSingleSampleRaw (s);
                if (tape > 0.001f) s = std::tanh (s * drive) * norm;
                fbs[c] = s * fb;
            }
            const float mono = 0.5f * (in[0] + in[1]);
            if (pp) { line[0][(size_t) w] = mono + fbs[1]; line[1][(size_t) w] = fbs[0]; }
            else    { line[0][(size_t) w] = in[0] + fbs[0]; line[1][(size_t) w] = in[1] + fbs[1]; }
            w = (w + 1) % size;

            const float lv = juce::jmax (std::abs (in[0]), std::abs (in[1]));
            env = lv > env ? aA * env + (1.0f - aA) * lv : aR * env + (1.0f - aR) * lv;
            const float wg = wet * (1.0f - duck * juce::jlimit (0.0f, 1.0f, env * 3.0f));
            buf.setSample (0, i, in[0] * dry + tap[0] * wg);
            if (nch > 1) buf.setSample (1, i, in[1] * dry + tap[1] * wg);
        }
    }

private:
    double sampleRate = 44100.0, timeSm = 0.0, lfo = 0.0;
    std::vector<float> line[2];
    int size = 0, w = 0;
    float env = 0.0f, lastLo = -1.0f, lastHi = -1.0f;
    juce::IIRFilter hp[2], lp[2];
};

//==============================================================================
// PILLO EQ
class PilloEq : public Base
{
public:
    PilloEq() : Base ("pillo:eq", "Pillo EQ", false,
                      BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                      layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (fparam ("hpf", "Corte graves", 20.0f, 400.0f, 20.0f, 0.2f, "Hz"));
        l.add (bparam ("hp24", "Corte fuerte", false));
        l.add (fparam ("lsF", "Graves Hz", 40.0f, 400.0f, 100.0f, 0.3f, "Hz"));
        l.add (fparam ("lsG", "Graves dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("m1F", "Medio 1 Hz", 100.0f, 1500.0f, 400.0f, 0.3f, "Hz"));
        l.add (fparam ("m1G", "Medio 1 dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("m1Q", "Medio 1 ancho", 0.3f, 6.0f, 1.0f, 0.3f));
        l.add (fparam ("m2F", "Medio 2 Hz", 500.0f, 8000.0f, 2500.0f, 0.3f, "Hz"));
        l.add (fparam ("m2G", "Medio 2 dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("m2Q", "Medio 2 ancho", 0.3f, 6.0f, 1.0f, 0.3f));
        l.add (fparam ("hsF", "Agudos Hz", 3000.0f, 16000.0f, 10000.0f, 0.5f, "Hz"));
        l.add (fparam ("hsG", "Agudos dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("out", "Salida", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& f : hpA) f.reset();
        for (auto& f : hpB) f.reset();
        for (auto& f : ls) f.reset();
        for (auto& f : m1) f.reset();
        for (auto& f : m2) f.reset();
        for (auto& f : hs) f.reset();
        for (float& v : last) v = -999.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        const float cur[13] = { get ("hpf"), get ("hp24"), get ("lsF"), get ("lsG"), get ("m1F"), get ("m1G"), get ("m1Q"),
                                get ("m2F"), get ("m2G"), get ("m2Q"), get ("hsF"), get ("hsG"), get ("out") };
        bool changed = false;
        for (int i = 0; i < 13; ++i) if (cur[i] != last[i]) { changed = true; last[i] = cur[i]; }
        if (changed)
        {
            const auto hpc = juce::IIRCoefficients::makeHighPass (sampleRate, (double) cur[0], 0.707);
            v2::setFilters (hpA, 2, hpc);
            v2::setFilters (hpB, 2, hpc);
            v2::setFilters (ls, 2, juce::IIRCoefficients::makeLowShelf (sampleRate, (double) cur[2], 0.7, (double) juce::Decibels::decibelsToGain (cur[3])));
            v2::setFilters (m1, 2, juce::IIRCoefficients::makePeakFilter (sampleRate, (double) cur[4], (double) cur[6], (double) juce::Decibels::decibelsToGain (cur[5])));
            v2::setFilters (m2, 2, juce::IIRCoefficients::makePeakFilter (sampleRate, (double) cur[7], (double) cur[9], (double) juce::Decibels::decibelsToGain (cur[8])));
            v2::setFilters (hs, 2, juce::IIRCoefficients::makeHighShelf (sampleRate, (double) cur[10], 0.7, (double) juce::Decibels::decibelsToGain (cur[11])));
        }
        const bool useHp = cur[0] > 21.0f, steep = cur[1] > 0.5f;
        const float g = juce::Decibels::decibelsToGain (cur[12]);
        for (int c = 0; c < nch; ++c)
        {
            auto* d = buf.getWritePointer (c);
            if (useHp)
            {
                hpA[c].processSamples (d, n);
                if (steep) hpB[c].processSamples (d, n);
            }
            if (cur[3] != 0.0f) ls[c].processSamples (d, n);
            if (cur[5] != 0.0f) m1[c].processSamples (d, n);
            if (cur[8] != 0.0f) m2[c].processSamples (d, n);
            if (cur[11] != 0.0f) hs[c].processSamples (d, n);
            if (g != 1.0f) buf.applyGain (c, 0, n, g);
        }
    }

private:
    double sampleRate = 44100.0;
    float last[13];
    juce::IIRFilter hpA[2], hpB[2], ls[2], m1[2], m2[2], hs[2];
};

//==============================================================================
// PILLO AIRE
class PilloAire : public Base
{
public:
    std::atomic<float> outPk { 0.0f };
    PilloAire() : Base ("pillo:aire", "Pillo Aire", false,
                        BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                        layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (bparam ("on", "Activo", true));
        l.add (fparam ("mid", "Aire medio", 0.0f, 100.0f, 40.0f, 0.5f));
        l.add (fparam ("high", "Aire alto", 0.0f, 100.0f, 20.0f, 0.5f));
        l.add (fparam ("trim", "Nivel", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& f : exA) f.reset();
        for (auto& f : exB) f.reset();
        for (auto& f : sMid) f.reset();
        for (auto& f : sHigh) f.reset();
        const double fmax = sr * 0.45;
        v2::setFilters (exA, 2, juce::IIRCoefficients::makeHighPass (sr, juce::jmin (3000.0, fmax), 0.707));
        v2::setFilters (exB, 2, juce::IIRCoefficients::makeHighPass (sr, juce::jmin (7000.0, fmax), 0.707));
        lastMid = lastHigh = -1.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        if (get ("on") < 0.5f) { outPk.store (buf.getMagnitude (0, 0, n)); return; }
        const float mid = get ("mid"), high = get ("high");
        if (mid != lastMid || high != lastHigh)
        {
            const double fmax = sampleRate * 0.45;
            v2::setFilters (sMid, 2, juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (4000.0, fmax), 0.6, (double) juce::Decibels::decibelsToGain (mid * 0.05f)));
            v2::setFilters (sHigh, 2, juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (12000.0, fmax), 0.6, (double) juce::Decibels::decibelsToGain (high * 0.08f)));
            lastMid = mid; lastHigh = high;
        }
        const float harm = (mid * 0.6f + high * 0.4f) * 0.01f * 1.2f;
        const float g = juce::Decibels::decibelsToGain (get ("trim"));
        for (int c = 0; c < nch; ++c)
        {
            auto* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const float x = d[i];
                float h = exA[c].processSingleSampleRaw (x);
                h = std::tanh (h * 4.0f) * 0.25f;
                h = exB[c].processSingleSampleRaw (h);
                d[i] = (x + h * harm) * g;
            }
            if (mid > 0.01f) sMid[c].processSamples (d, n);
            if (high > 0.01f) sHigh[c].processSamples (d, n);
        }
        outPk.store (juce::jmax (buf.getMagnitude (0, 0, n), nch > 1 ? buf.getMagnitude (1, 0, n) : 0.0f));
    }

private:
    double sampleRate = 44100.0;
    float lastMid = -1.0f, lastHigh = -1.0f;
    juce::IIRFilter exA[2], exB[2], sMid[2], sHigh[2];
};

//==============================================================================
// PILLO SALA
class PilloSala : public Base
{
public:
    PilloSala() : Base ("pillo:sala", "Pillo Sala", false,
                        BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                        layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (cparam ("type", "Tipo", juce::StringArray ("Placa", "Sala", "Cuarto", "Camara"), 0));
        l.add (fparam ("decay", "Duracion", 0.0f, 1.0f, 0.5f));
        l.add (fparam ("pre", "Pre-retardo", 0.0f, 150.0f, 20.0f, 0.4f, "ms"));
        l.add (fparam ("damp", "Apagar agudos", 0.0f, 1.0f, 0.4f));
        l.add (fparam ("lo", "Corte graves", 20.0f, 600.0f, 150.0f, 0.2f, "Hz"));
        l.add (fparam ("hi", "Corte agudos", 2000.0f, 16000.0f, 9000.0f, 0.4f, "Hz"));
        l.add (fparam ("width", "Ancho", 0.0f, 1.0f, 1.0f));
        l.add (fparam ("mix", "Mezcla", 0.0f, 1.0f, 0.2f));
        return l;
    }

    void prepareToPlay (double sr, int blockSize) override
    {
        sampleRate = sr;
        rev.setSampleRate (sr);
        rev.reset();
        preSize = (int) (sr * 0.2) + 8;
        for (auto& d : pre) d.assign ((size_t) preSize, 0.0f);
        pw = 0;
        for (auto& f : hp) f.reset();
        for (auto& f : lp) f.reset();
        wetBuf.setSize (2, juce::jmax (1, blockSize));
        lastLo = lastHi = -1.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1 || pre[0].empty()) return;
        const float mix = get ("mix");
        if (mix < 0.001f) return;
        if (wetBuf.getNumSamples() < n) wetBuf.setSize (2, n, false, false, true);
        const float loF = get ("lo"), hiF = get ("hi");
        if (loF != lastLo || hiF != lastHi)
        {
            v2::setFilters (hp, 2, juce::IIRCoefficients::makeHighPass (sampleRate, (double) loF, 0.707));
            v2::setFilters (lp, 2, juce::IIRCoefficients::makeLowPass (sampleRate, (double) juce::jmin (hiF, (float) (sampleRate * 0.45)), 0.707));
            lastLo = loF; lastHi = hiF;
        }
        static const float baseRoom[4] = { 0.45f, 0.62f, 0.25f, 0.55f }, spanRoom[4] = { 0.45f, 0.35f, 0.35f, 0.4f };
        static const float baseDamp[4] = { 0.25f, 0.5f, 0.6f, 0.4f };
        const int ty = juce::jlimit (0, 3, (int) get ("type"));
        juce::Reverb::Parameters rp;
        rp.roomSize = juce::jlimit (0.0f, 1.0f, baseRoom[ty] + (get ("decay") - 0.5f) * spanRoom[ty] * 2.0f);
        rp.damping = juce::jlimit (0.0f, 1.0f, baseDamp[ty] * 0.5f + get ("damp") * 0.6f);
        rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = get ("width");
        rp.freezeMode = 0.0f;
        rev.setParameters (rp);

        // pre-retardo: el audio entra al reverb con retraso
        const int preSamp = juce::jlimit (0, preSize - 2, (int) (get ("pre") * 0.001 * sampleRate));
        for (int c = 0; c < 2; ++c)
        {
            const float* src = buf.getReadPointer (juce::jmin (c, nch - 1));
            float* dst = wetBuf.getWritePointer (c);
            int wp = pw;
            for (int i = 0; i < n; ++i)
            {
                pre[(size_t) c][(size_t) wp] = src[i];
                dst[i] = pre[(size_t) c][(size_t) (((wp - preSamp) % preSize + preSize) % preSize)];
                wp = (wp + 1) % preSize;
            }
        }
        pw = (pw + n) % preSize;
        rev.processStereo (wetBuf.getWritePointer (0), wetBuf.getWritePointer (1), n);
        for (int c = 0; c < 2; ++c)
        {
            auto* d = wetBuf.getWritePointer (c);
            hp[c].processSamples (d, n);
            lp[c].processSamples (d, n);
        }
        for (int c = 0; c < nch; ++c)
            buf.addFrom (c, 0, wetBuf, c, 0, n, mix * 1.5f);
    }

private:
    double sampleRate = 44100.0;
    juce::Reverb rev;
    std::vector<float> pre[2];
    juce::AudioBuffer<float> wetBuf;
    int preSize = 0, pw = 0;
    float lastLo = -1.0f, lastHi = -1.0f;
    juce::IIRFilter hp[2], lp[2];
};

//==============================================================================
// PILLO RACK
class PilloRack : public Base
{
public:
    std::atomic<float> grDb { 0.0f }, deGr { 0.0f }, outPk { 0.0f };
    PilloRack() : Base ("pillo:rack", "Pillo Rack", false,
                        BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                        layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (fparam ("trim", "Entrada", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("drive", "Empuje", 0.0f, 10.0f, 2.0f, 0.5f));
        l.add (fparam ("lfF", "Graves Hz", 40.0f, 300.0f, 100.0f, 0.3f, "Hz"));
        l.add (fparam ("lf", "Graves dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("mfF", "Medios Hz", 300.0f, 6000.0f, 1500.0f, 0.3f, "Hz"));
        l.add (fparam ("mf", "Medios dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("hfF", "Agudos Hz", 3000.0f, 16000.0f, 10000.0f, 0.5f, "Hz"));
        l.add (fparam ("hf", "Agudos dB", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        l.add (fparam ("deess", "De-esser", 0.0f, 10.0f, 3.0f, 0.5f));
        l.add (fparam ("deF", "De-esser Hz", 3000.0f, 10000.0f, 6500.0f, 0.5f, "Hz"));
        l.add (fparam ("peak", "Reduccion", 0.0f, 10.0f, 3.0f, 0.5f));
        l.add (fparam ("gain", "Ganancia", 0.0f, 12.0f, 3.0f, 0.5f, "dB"));
        l.add (fparam ("mix", "Mezcla", 0.0f, 1.0f, 1.0f));
        l.add (fparam ("out", "Salida", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
        return l;
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& f : ls) f.reset();
        for (auto& f : pk) f.reset();
        for (auto& f : hs) f.reset();
        for (auto& f : deHp) f.reset();
        env = 0.0f; deEnv = 0.0f;
        for (float& v : last) v = -999.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        const float cur[7] = { get ("lfF"), get ("lf"), get ("mfF"), get ("mf"), get ("hfF"), get ("hf"), get ("deF") };
        bool changed = false;
        for (int i = 0; i < 7; ++i) if (cur[i] != last[i]) { changed = true; last[i] = cur[i]; }
        if (changed)
        {
            const double fmax = sampleRate * 0.45;
            v2::setFilters (ls, 2, juce::IIRCoefficients::makeLowShelf (sampleRate, (double) cur[0], 0.7, (double) juce::Decibels::decibelsToGain (cur[1])));
            v2::setFilters (pk, 2, juce::IIRCoefficients::makePeakFilter (sampleRate, (double) cur[2], 0.9, (double) juce::Decibels::decibelsToGain (cur[3])));
            v2::setFilters (hs, 2, juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin ((double) cur[4], fmax), 0.7, (double) juce::Decibels::decibelsToGain (cur[5])));
            v2::setFilters (deHp, 2, juce::IIRCoefficients::makeHighPass (sampleRate, juce::jmin ((double) cur[6], fmax), 0.707));
        }
        const float gIn = juce::Decibels::decibelsToGain (get ("trim")), gOut = juce::Decibels::decibelsToGain (get ("out"));
        const float drive = get ("drive"), deess = get ("deess"), peak = get ("peak"), mix = get ("mix");
        const float makeup = juce::Decibels::decibelsToGain (get ("gain"));
        const float gd = 1.0f + drive * 0.7f, bias = 0.05f * drive / 10.0f;
        const float biasOff = std::tanh (bias), dnorm = 1.0f / (0.6f + 0.4f * gd);

        float grNow = 1.0f, pkOut = 0.0f, deMin = 1.0f;
        const float aA = std::exp (-1.0f / (0.01f * (float) sampleRate));
        const float thr = -10.0f - peak * 2.4f;
        const float deA = std::exp (-1.0f / (0.001f * (float) sampleRate)), deR = std::exp (-1.0f / (0.04f * (float) sampleRate));

        for (int i = 0; i < n; ++i)
        {
            float x[2], hi[2] = { 0.0f, 0.0f };
            for (int c = 0; c < nch; ++c)
            {
                float s = buf.getSample (c, i) * gIn;
                if (drive > 0.01f) s = (std::tanh (s * gd + bias) - biasOff) * dnorm;
                if (cur[1] != 0.0f) s = ls[c].processSingleSampleRaw (s);
                if (cur[3] != 0.0f) s = pk[c].processSingleSampleRaw (s);
                if (cur[5] != 0.0f) s = hs[c].processSingleSampleRaw (s);
                x[c] = s;
            }
            if (nch < 2) x[1] = x[0];
            // de-esser: baja solo las frecuencias altas cuando suena una "s"
            if (deess > 0.01f)
            {
                float lv = 0.0f;
                for (int c = 0; c < nch; ++c) { hi[c] = deHp[c].processSingleSampleRaw (x[c]); lv = juce::jmax (lv, std::abs (hi[c])); }
                deEnv = lv > deEnv ? deA * deEnv + (1.0f - deA) * lv : deR * deEnv + (1.0f - deR) * lv;
                const float over = juce::jmax (0.0f, juce::Decibels::gainToDecibels (deEnv, -80.0f) + 24.0f);
                const float gr = juce::Decibels::decibelsToGain (-juce::jmin (12.0f, over * deess * 0.15f));
                deMin = juce::jmin (deMin, gr);
                for (int c = 0; c < nch; ++c) x[c] = x[c] - hi[c] * (1.0f - gr);
            }
            // nivelador: la liberacion depende del nivel (mas rapida con picos fuertes)
            float lv = 0.0f;
            for (int c = 0; c < nch; ++c) lv = juce::jmax (lv, std::abs (x[c]));
            const float relT = 0.5f - 0.38f * juce::jlimit (0.0f, 1.0f, lv * 2.0f);
            const float aR = std::exp (-1.0f / (relT * (float) sampleRate));
            env = lv > env ? aA * env + (1.0f - aA) * lv : aR * env + (1.0f - aR) * lv;
            const float over = juce::jmax (0.0f, juce::Decibels::gainToDecibels (env, -80.0f) - thr);
            const float cg = peak > 0.01f ? juce::Decibels::decibelsToGain (-over * 0.75f) : 1.0f;
            grNow = juce::jmin (grNow, cg);
            for (int c = 0; c < nch; ++c)
            {
                const float dryS = x[c];
                const float comp = dryS * cg * (peak > 0.01f ? makeup : 1.0f);
                float o = (dryS * (1.0f - mix) + comp * mix) * gOut;
                const float a = std::abs (o);
                if (a > 0.89f) o = (o < 0.0f ? -1.0f : 1.0f) * (0.89f + 0.09f * std::tanh ((a - 0.89f) / 0.09f));
                buf.setSample (c, i, o);
                pkOut = juce::jmax (pkOut, std::abs (o));
            }
        }
        const float g0 = juce::Decibels::gainToDecibels (grNow, -40.0f), g1 = juce::Decibels::gainToDecibels (deMin, -40.0f);
        grDb.store (grDb.load() * 0.6f + g0 * 0.4f);
        deGr.store (deGr.load() * 0.6f + g1 * 0.4f);
        outPk.store (pkOut);
    }

private:
    double sampleRate = 44100.0;
    float last[7];
    float env = 0.0f, deEnv = 0.0f;
    juce::IIRFilter ls[2], pk[2], hs[2], deHp[2];
};
