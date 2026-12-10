#pragma once
// Pillo Doble (doblador de voces) y Pillo Hueco (hace sitio a otro canal: sidechain por bandas).
// Se incluye dentro de namespace builtin desde BuiltIn.h.

//==============================================================================
// Sidechain entre canales: el motor deja aqui el audio de cada canal (antes de sus efectos)
// en cada trozo que procesa, y los plugins lo leen por numero de canal.
struct SideChainHub
{
    static constexpr int maxT = 64;
    juce::AudioBuffer<float> buf { 2 * maxT, 16384 };
    std::atomic<int> len { 0 }, numTracks { 0 };
    juce::StringArray names;                 // solo hilo de mensajes
    const float* read (int track, int ch, int n) const
    {
        if (track < 0 || track >= juce::jmin (maxT, numTracks.load()) || n > len.load() || n > buf.getNumSamples()) return nullptr;
        return buf.getReadPointer (2 * track + juce::jlimit (0, 1, ch));
    }
};
inline SideChainHub& sideChain() { static SideChainHub h; return h; }

inline juce::StringArray sideChainChoices()
{
    juce::StringArray s ("Ninguno");
    for (int i = 1; i <= SideChainHub::maxT; ++i) s.add ("Canal " + juce::String (i));
    return s;
}

//==============================================================================
// Una voz del doblador: retardo + afinacion fina (desplazador de 2 granos) + modulacion lenta
struct DobleVoice
{
    std::vector<float> line;
    int w = 0;
    double ph = 0.0, lfo = 0.0;
    float fbState = 0.0f;
    void prepare (double sr) { line.assign ((size_t) (sr * 0.25) + 8, 0.0f); w = 0; ph = 0.0; lfo = 0.0; fbState = 0.0f; }
    float tap (float d) const
    {
        const int sz = (int) line.size();
        float rp = (float) w - d;
        while (rp < 0) rp += (float) sz;
        const int i0 = (int) rp; const float fr = rp - (float) i0;
        const float a = line[(size_t) (i0 % sz)], b = line[(size_t) ((i0 + 1) % sz)];
        return a + (b - a) * fr;
    }
    // delaySmp: retardo base, ratio: 2^(cents/1200), modSmp: profundidad de modulacion en muestras
    float process (float x, double sr, float delaySmp, double ratio, float modSmp, double rateHz, float fb)
    {
        line[(size_t) w] = x + fbState * fb;
        const float grain = (float) (0.035 * sr);
        ph += (1.0 - ratio) / grain;
        if (ph >= 1.0) ph -= 1.0;
        if (ph < 0.0) ph += 1.0;
        lfo += rateHz / sr; if (lfo >= 1.0) lfo -= 1.0;
        const float mod = modSmp * (float) std::sin (lfo * 2.0 * kPi);
        const float p0 = (float) ph, p1 = (float) std::fmod (ph + 0.5, 1.0);
        const float d0 = delaySmp + mod + p0 * grain + 2.0f, d1 = delaySmp + mod + p1 * grain + 2.0f;
        const float g0 = std::sin (p0 * (float) kPi), g1 = std::sin (p1 * (float) kPi);
        const float y = tap (d0) * g0 + tap (d1) * g1;
        fbState = y;
        w = (w + 1) % (int) line.size();
        return y;
    }
};

class PilloDoble : public Base
{
public:
    static constexpr int numVoices = 4;
    std::atomic<float> outPk[2] { 0.0f, 0.0f };

    PilloDoble() : Base ("pillo:doble", "Pillo Doble", false,
                         BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                         layout())
    {
        static const char* names[7] = { "On", "Gain", "Pan", "Delay", "Detune", "Depth", "Rate" };
        for (int v = 0; v < numVoices; ++v)
            for (int k = 0; k < 7; ++k) vptr[v][k] = apvts.getRawParameterValue (vid (v + 1, names[k]));
    }

    juce::AudioProcessorEditor* createEditor() override;

    static juce::String vid (int v, const char* what) { return "v" + juce::String (v) + what; }
    // punteros a los parametros de cada voz (sin buscar texto en el hilo de audio)
    float vget (int v, const char* what) const
    {
        static const char* names[7] = { "On", "Gain", "Pan", "Delay", "Detune", "Depth", "Rate" };
        for (int k = 0; k < 7; ++k) if (std::strcmp (names[k], what) == 0) return vptr[v][k]->load();
        return 0.0f;
    }

    static Layout layout()
    {
        Layout l;
        auto dbTxt = [] (float v) { return v <= -59.5f ? juce::String ("-inf") : juce::String (v, 1); };
        auto panTxt = [] (float v) { const int p = juce::roundToInt (v); return p == 0 ? juce::String ("C") : (p < 0 ? "L" + juce::String (-p) : "R" + juce::String (p)); };
        l.add (bparam ("dOn", "Directa", true));
        l.add (fmt ("dGain", "Directa ganancia", -60.0f, 6.0f, 0.0f, dbTxt));
        l.add (fmt ("dPan", "Directa panorama", -100.0f, 100.0f, 0.0f, panTxt));
        static const float def[4][7] = { { 1, -6, -45, 9.4f, 6, 0, 1.0f }, { 1, -12, 45, 16, 10, 0, 1.0f },
                                          { 1, -6, 45, 23.7f, -6, 0, 1.0f }, { 1, -12, -45, 21, -10, 0, 1.0f } };
        for (int v = 1; v <= numVoices; ++v)
        {
            const auto& d = def[v - 1];
            l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { vid (v, "On"), 1 }, "Voz " + juce::String (v), d[0] > 0.5f));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { vid (v, "Gain"), 1 }, "Voz " + juce::String (v) + " ganancia",
                       juce::NormalisableRange<float> (-60.0f, 6.0f), d[1], juce::AudioParameterFloatAttributes().withStringFromValueFunction ([dbTxt] (float x, int) { return dbTxt (x); })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { vid (v, "Pan"), 1 }, "Voz " + juce::String (v) + " panorama",
                       juce::NormalisableRange<float> (-100.0f, 100.0f), d[2], juce::AudioParameterFloatAttributes().withStringFromValueFunction ([panTxt] (float x, int) { return panTxt (x); })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { vid (v, "Delay"), 1 }, "Voz " + juce::String (v) + " retardo",
                       juce::NormalisableRange<float> (0.0f, 80.0f), d[3], juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return juce::String (x, 1) + " ms"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { vid (v, "Detune"), 1 }, "Voz " + juce::String (v) + " afinacion",
                       juce::NormalisableRange<float> (-50.0f, 50.0f), d[4], juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return juce::String (juce::roundToInt (x)) + " ct"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { vid (v, "Depth"), 1 }, "Voz " + juce::String (v) + " movimiento",
                       juce::NormalisableRange<float> (0.0f, 100.0f), d[5], juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return juce::String (juce::roundToInt (x)) + " %"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { vid (v, "Rate"), 1 }, "Voz " + juce::String (v) + " velocidad",
                       juce::NormalisableRange<float> (0.1f, 6.0f), d[6], juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return juce::String (x, 1) + " Hz"; })));
        }
        l.add (fmt ("fb", "Realimentacion", 0.0f, 80.0f, 0.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (fmt ("loF", "Graves frec", 40.0f, 1000.0f, 120.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " Hz"; }));
        l.add (fmt ("loG", "Graves", -18.0f, 6.0f, -3.0f, [] (float v) { return juce::String (v, 1) + " dB"; }));
        l.add (fmt ("hiF", "Agudos frec", 1000.0f, 16000.0f, 4000.0f, [] (float v) { return juce::String (v / 1000.0f, 1) + " k"; }));
        l.add (fmt ("hiG", "Agudos", -12.0f, 12.0f, 2.0f, [] (float v) { return juce::String (v, 1) + " dB"; }));
        l.add (fmt ("out", "Salida", -24.0f, 12.0f, 0.0f, [] (float v) { return juce::String (v, 1) + " dB"; }));
        return l;
    }

    int presetCount() const override { return 6; }
    juce::String presetName (int i) const override
    {
        static const char* n[6] = { "Doble 4 voces", "Doble natural", "Doble ancho (2 voces)", "Coro grande", "Slap estereo", "Voz fantasma" };
        return n[juce::jlimit (0, 5, i)];
    }
    void applyPreset (int i) override
    {
        // por voz: on, gain, pan, delay, detune, depth, rate
        static const float p[6][4][7] = {
            { { 1, -6, -45, 9.4f, 6, 0, 1 }, { 1, -12, 45, 16, 10, 0, 1 }, { 1, -6, 45, 23.7f, -6, 0, 1 }, { 1, -12, -45, 21, -10, 0, 1 } },
            { { 1, -9, -30, 18, 7, 20, 0.6f }, { 1, -9, 30, 24, -8, 20, 0.5f }, { 0, -12, 0, 30, 0, 0, 1 }, { 0, -12, 0, 30, 0, 0, 1 } },
            { { 1, -4, -100, 14, 9, 15, 0.7f }, { 1, -4, 100, 21, -9, 15, 0.8f }, { 0, -12, 0, 30, 0, 0, 1 }, { 0, -12, 0, 30, 0, 0, 1 } },
            { { 1, -8, -80, 22, 12, 35, 0.4f }, { 1, -8, 80, 29, -12, 35, 0.5f }, { 1, -10, -40, 36, 18, 30, 0.3f }, { 1, -10, 40, 41, -17, 30, 0.35f } },
            { { 1, -8, -70, 60, 0, 0, 1 }, { 1, -8, 70, 75, 0, 0, 1 }, { 0, -12, 0, 30, 0, 0, 1 }, { 0, -12, 0, 30, 0, 0, 1 } },
            { { 1, -10, -60, 35, 25, 60, 0.25f }, { 1, -10, 60, 45, -25, 60, 0.3f }, { 1, -14, 0, 70, 40, 40, 0.2f }, { 0, -12, 0, 30, 0, 0, 1 } } };
        static const float g[6][7] = { { 1, 0, 0, 120, -3, 4000, 2 }, { 1, 0, 0, 150, -4, 5000, 1 }, { 1, 0, 0, 200, -6, 4000, 3 },
                                       { 1, -2, 0, 180, -6, 3500, 2 }, { 1, 0, 15, 250, -8, 3000, -2 }, { 1, -3, 0, 300, -9, 6000, 4 } };
        const int k = juce::jlimit (0, 5, i);
        for (int v = 0; v < numVoices; ++v)
        {
            const auto& d = p[k][v];
            setParam (vid (v + 1, "On").toRawUTF8(), d[0]); setParam (vid (v + 1, "Gain").toRawUTF8(), d[1]); setParam (vid (v + 1, "Pan").toRawUTF8(), d[2]);
            setParam (vid (v + 1, "Delay").toRawUTF8(), d[3]); setParam (vid (v + 1, "Detune").toRawUTF8(), d[4]); setParam (vid (v + 1, "Depth").toRawUTF8(), d[5]); setParam (vid (v + 1, "Rate").toRawUTF8(), d[6]);
        }
        setParam ("dOn", g[k][0]); setParam ("dGain", g[k][1]); setParam ("fb", g[k][2]);
        setParam ("loF", g[k][3]); setParam ("loG", g[k][4]); setParam ("hiF", g[k][5]); setParam ("hiG", g[k][6]);
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& v : voices) v.prepare (sr);
        for (auto& f : shelves) f.reset();
        eqSig = {};
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        updateEq();
        auto panGains = [] (float pan, float& gl, float& gr)
        {
            const float a = (juce::jlimit (-100.0f, 100.0f, pan) / 100.0f + 1.0f) * 0.25f * (float) kPi;
            gl = std::cos (a) * 1.41421356f; gr = std::sin (a) * 1.41421356f;
        };
        float dl = 0, dr = 0;
        panGains (get ("dPan"), dl, dr);
        const float dG = get ("dOn") > 0.5f ? (get ("dGain") <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (get ("dGain"))) : 0.0f;
        struct VP { bool on; float g, gl, gr, delay, mod; double ratio, rate; } vp[numVoices];
        for (int v = 0; v < numVoices; ++v)
        {
            auto& q = vp[v];
            q.on = vget (v, "On") > 0.5f;
            q.g = vget (v, "Gain") <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (vget (v, "Gain"));
            panGains (vget (v, "Pan"), q.gl, q.gr);
            q.delay = vget (v, "Delay") * 0.001f * (float) sampleRate;
            q.ratio = std::pow (2.0, vget (v, "Detune") / 1200.0);
            q.mod = vget (v, "Depth") * 0.01f * 0.0025f * (float) sampleRate;   // hasta 2.5 ms de vaiven
            q.rate = vget (v, "Rate");
        }
        const float fb = get ("fb") * 0.01f;
        const float outG = juce::Decibels::decibelsToGain (get ("out"));
        float pk[2] = { 0, 0 };
        for (int i = 0; i < n; ++i)
        {
            const float xl = buf.getSample (0, i), xr = nch > 1 ? buf.getSample (1, i) : xl;
            const float mono = (xl + xr) * 0.5f;
            float wl = 0, wr = 0;
            for (int v = 0; v < numVoices; ++v)
            {
                const auto& q = vp[v];
                const float y = voices[v].process (mono, sampleRate, q.delay, q.ratio, q.mod, q.rate, q.on ? fb : 0.0f);
                if (! q.on) continue;
                wl += y * q.g * q.gl; wr += y * q.g * q.gr;
            }
            wl = shelves[2].processSingleSampleRaw (shelves[0].processSingleSampleRaw (wl));
            wr = shelves[3].processSingleSampleRaw (shelves[1].processSingleSampleRaw (wr));
            const float ol = (xl * dG * dl + wl) * outG, orr = (xr * dG * dr + wr) * outG;
            buf.setSample (0, i, ol);
            if (nch > 1) buf.setSample (1, i, orr);
            pk[0] = juce::jmax (pk[0], std::abs (ol)); pk[1] = juce::jmax (pk[1], std::abs (orr));
        }
        for (int c = 0; c < 2; ++c) outPk[c].store (juce::jmax (pk[c], outPk[c].load() * 0.85f));
    }

    // respuesta del EQ de las voces (para dibujarla)
    float eqDbAt (double hz) const
    {
        const auto lo = juce::IIRCoefficients::makeLowShelf (sampleRate, get ("loF"), 0.7, juce::Decibels::decibelsToGain (get ("loG")));
        const auto hi = juce::IIRCoefficients::makeHighShelf (sampleRate, get ("hiF"), 0.7, juce::Decibels::decibelsToGain (get ("hiG")));
        auto mag = [&] (const juce::IIRCoefficients& c)
        {
            const std::complex<double> z = std::polar (1.0, 2.0 * kPi * hz / sampleRate);
            const auto z1 = 1.0 / z, z2 = z1 * z1;
            const auto num = (double) c.coefficients[0] + (double) c.coefficients[1] * z1 + (double) c.coefficients[2] * z2;
            const auto den = 1.0 + (double) c.coefficients[3] * z1 + (double) c.coefficients[4] * z2;
            return std::abs (num / den);
        };
        return (float) juce::Decibels::gainToDecibels (mag (lo) * mag (hi), -60.0);
    }

private:
    std::atomic<float>* vptr[numVoices][7] {};
    double sampleRate = 44100.0;
    DobleVoice voices[numVoices];
    juce::IIRFilter shelves[4];
    struct { float lf = -1, lg = 0, hf = -1, hg = 0; } eqSig;
    void updateEq()
    {
        const float lf = get ("loF"), lg = get ("loG"), hf = get ("hiF"), hg = get ("hiG");
        if (lf == eqSig.lf && lg == eqSig.lg && hf == eqSig.hf && hg == eqSig.hg) return;
        eqSig.lf = lf; eqSig.lg = lg; eqSig.hf = hf; eqSig.hg = hg;
        const auto lo = juce::IIRCoefficients::makeLowShelf (sampleRate, lf, 0.7, juce::Decibels::decibelsToGain (lg));
        const auto hi = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin ((double) hf, sampleRate * 0.45), 0.7, juce::Decibels::decibelsToGain (hg));
        shelves[0].setCoefficients (lo); shelves[1].setCoefficients (lo);
        shelves[2].setCoefficients (hi); shelves[3].setCoefficients (hi);
    }
};

//==============================================================================
// Pillo Hueco: baja, banda por banda, las frecuencias del canal donde suena otro canal (el "que manda").
// Analiza el canal que manda en 16 bandas (cruces Linkwitz-Riley) y aplica la reduccion con 16 campanas
// dinamicas sobre el canal (sin latencia y transparente cuando no reduce). Ataque / liberacion, M/S o L/R.
class PilloHueco : public Base
{
public:
    static constexpr int numBands = 16;
    std::atomic<float> bandRed[numBands] {}, bandSc[numBands] {};
    std::atomic<bool> scConnected { false };

    PilloHueco() : Base ("pillo:hueco", "Pillo Hueco", false,
                         BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                         layout())
    {
        for (int b = 0; b < numBands - 1; ++b)
            xover[b] = 40.0 * std::pow (16000.0 / 40.0, (b + 0.5) / (double) (numBands - 1));
    }

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (fmt ("amount", "Cantidad", 0.0f, 100.0f, 50.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "lowcut", 1 }, "Desde", juce::NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 0.25f), 20.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "highcut", 1 }, "Hasta", juce::NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 0.25f), 20000.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })));
        l.add (bparam ("freeze", "Congelar", false));
        l.add (fmt ("pan", "Donde actua", -100.0f, 100.0f, 0.0f, [] (float v)
        {
            const int p = juce::roundToInt (v);
            return p == 0 ? juce::String ("Todo") : (p < 0 ? juce::String (-p) + "% A" : juce::String (p) + "% B");
        }));
        l.add (cparam ("mode", "Modo", juce::StringArray ("L/R", "M/S"), 1));
        l.add (fmt ("atk", "Ataque", 1.0f, 200.0f, 10.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; }));
        l.add (fmt ("rel", "Liberacion", 10.0f, 1500.0f, 150.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; }));
        l.add (cparam ("sc", "Canal que manda", sideChainChoices(), 0));
        return l;
    }

    int presetCount() const override { return 4; }
    juce::String presetName (int i) const override
    {
        static const char* n[4] = { "Hueco para la voz", "Bombo sobre el bajo", "Suave y transparente", "Solo graves" };
        return n[juce::jlimit (0, 3, i)];
    }
    void applyPreset (int i) override
    {
        static const float p[4][7] = { { 55, 150, 8000, 0, 15, 180, 1 }, { 70, 20, 250, 0, 3, 80, 0 },
                                       { 30, 20, 20000, 0, 25, 300, 1 }, { 60, 20, 180, 0, 5, 120, 0 } };
        const auto& v = p[juce::jlimit (0, 3, i)];
        setParam ("amount", v[0]); setParam ("lowcut", v[1]); setParam ("highcut", v[2]); setParam ("pan", v[3]);
        setParam ("atk", v[4]); setParam ("rel", v[5]); setParam ("mode", v[6]);
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (int b = 0; b < numBands - 1; ++b) xo[b].setup (sr, xover[b]);
        for (int c = 0; c < 2; ++c) for (auto& f : bell[c]) { f.reset(); f.setCoefficients (juce::IIRCoefficients::makePeakFilter (sr, 1000.0, 1.0, 1.0f)); }
        for (auto& g : gainDb) g = 0.0f;
        for (int c = 0; c < 2; ++c) for (auto& g : applied[c]) g = 0.0f;
        for (auto& e : env) e = 0.0f;
    }

    double bandCentre (int b) const
    {
        const double lo = b == 0 ? 20.0 : xover[b - 1], hi = b == numBands - 1 ? 20000.0 : xover[b];
        return std::sqrt (lo * hi);
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        const int src = (int) get ("sc") - 1;
        const float* sc0 = sideChain().read (src, 0, n);
        const float* sc1 = sideChain().read (src, 1, n);
        scConnected = sc0 != nullptr;
        const float amount = get ("amount") * 0.01f;
        const bool freeze = get ("freeze") > 0.5f, ms = (int) get ("mode") == 1;
        const float pan = get ("pan") * 0.01f;
        const float wA = pan <= 0.0f ? 1.0f : 1.0f - pan, wB = pan >= 0.0f ? 1.0f : 1.0f + pan;
        const float lc = get ("lowcut"), hc = get ("highcut");
        float zone[numBands];
        for (int b = 0; b < numBands; ++b)
        {
            const double f = bandCentre (b);
            const float in1 = (float) juce::jlimit (0.0, 1.0, std::log2 (f / lc) * 2.0 + 0.5);
            const float in2 = (float) juce::jlimit (0.0, 1.0, std::log2 (hc / f) * 2.0 + 0.5);
            zone[b] = in1 * in2;
        }
        const float aEnv = std::exp (-1.0f / (0.005f * (float) sampleRate));
        const float aAtk = std::exp (-1.0f / (get ("atk") * 0.001f * (float) sampleRate));
        const float aRel = std::exp (-1.0f / (get ("rel") * 0.001f * (float) sampleRate));
        const float maxRed = 30.0f;
        float showRed[numBands] = {}, showSc[numBands];
        for (auto& v : showSc) v = -100.0f;
        float s[numBands];
        for (int i = 0; i < n; ++i)
        {
            const float xl = buf.getSample (0, i), xr = nch > 1 ? buf.getSample (1, i) : xl;
            const float A = ms ? (xl + xr) * 0.5f : xl, B = ms ? (xl - xr) * 0.5f : xr;
            if (sc0 != nullptr && ! freeze)
            {
                const float sx = (sc0[i] + (sc1 != nullptr ? sc1[i] : sc0[i])) * 0.5f;
                split (sx, s);
                for (int b = 0; b < numBands; ++b)
                {
                    const float p = s[b] * s[b];
                    env[b] = aEnv * env[b] + (1.0f - aEnv) * p;
                    const float lvl = 10.0f * std::log10 (env[b] + 1.0e-12f) + 6.0f;   // dB aprox. de la banda
                    const float target = amount * maxRed * zone[b] * juce::jlimit (0.0f, 1.0f, (lvl + 60.0f) / 40.0f);
                    const float c = target > gainDb[b] ? aAtk : aRel;
                    gainDb[b] = c * gainDb[b] + (1.0f - c) * target;
                }
            }
            else if (sc0 == nullptr)
                for (int b = 0; b < numBands; ++b) gainDb[b] *= aRel;
            if ((i & 31) == 0) updateBells (wA, wB);
            float yA = A, yB = B;
            for (int b = 0; b < numBands; ++b)
            {
                if (applied[0][b] > 0.05f) yA = bell[0][b].processSingleSampleRaw (yA);
                if (applied[1][b] > 0.05f) yB = bell[1][b].processSingleSampleRaw (yB);
                showRed[b] = juce::jmax (showRed[b], gainDb[b]);
            }
            if ((i & 63) == 0)
                for (int b = 0; b < numBands; ++b) showSc[b] = juce::jmax (showSc[b], 10.0f * std::log10 (env[b] + 1.0e-12f) + 6.0f);
            const float ol = ms ? yA + yB : yA, orr = ms ? yA - yB : yB;
            buf.setSample (0, i, ol);
            if (nch > 1) buf.setSample (1, i, orr);
        }
        for (int b = 0; b < numBands; ++b)
        {
            bandRed[b].store (showRed[b]);
            bandSc[b].store (sc0 != nullptr ? showSc[b] : -100.0f);
        }
    }

private:
    // cruce Linkwitz-Riley de 4o orden (dos Butterworth en serie para el grave y para el agudo)
    struct LR4
    {
        juce::IIRFilter lp1, lp2, hp1, hp2;
        void setup (double sr, double f)
        {
            const auto l = juce::IIRCoefficients::makeLowPass (sr, f, 0.70710678), h = juce::IIRCoefficients::makeHighPass (sr, f, 0.70710678);
            lp1.setCoefficients (l); lp2.setCoefficients (l); hp1.setCoefficients (h); hp2.setCoefficients (h);
            lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset();
        }
    };
    double sampleRate = 44100.0;
    double xover[numBands - 1] {};
    LR4 xo[numBands - 1];          // analisis del canal que manda
    juce::IIRFilter bell[2][numBands];
    float gainDb[numBands] {}, env[numBands] {}, applied[2][numBands] {};

    // campanas con la reduccion actual (se recalculan cada 32 muestras; si una deja de reducir se salta)
    void updateBells (float wA, float wB)
    {
        for (int c = 0; c < 2; ++c)
            for (int b = 0; b < numBands; ++b)
            {
                const float want = gainDb[b] * (c == 0 ? wA : wB);
                if (std::abs (want - applied[c][b]) < 0.05f) continue;
                if (applied[c][b] <= 0.05f && want > 0.05f) bell[c][b].reset();
                applied[c][b] = want;
                if (want > 0.05f)
                    bell[c][b].setCoefficients (juce::IIRCoefficients::makePeakFilter (sampleRate, juce::jmin (bandCentre (b), sampleRate * 0.45), 2.2,
                                                                                         juce::Decibels::decibelsToGain (-want * 0.8f)));
            }
    }

    void split (float x, float* out)
    {
        float rest = x;
        for (int b = 0; b < numBands - 1; ++b)
        {
            auto& c = xo[b];
            out[b] = c.lp2.processSingleSampleRaw (c.lp1.processSingleSampleRaw (rest));
            rest = c.hp2.processSingleSampleRaw (c.hp1.processSingleSampleRaw (rest));
        }
        out[numBands - 1] = rest;
    }
};
