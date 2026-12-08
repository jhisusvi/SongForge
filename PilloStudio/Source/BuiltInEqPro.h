#pragma once
// Pillo EQ Pro: ecualizador parametrico de 8 bandas con analizador (se incluye dentro de namespace builtin desde BuiltIn.h).
// Cada banda: activa, tipo (Campana, Estante bajo, Estante alto, Corte graves, Corte agudos, Notch, Banda),
// frecuencia, ganancia, ancho (Q) y pendiente para los cortes (12, 24 o 48 dB/oct).

class PilloEqPro : public Base
{
public:
    static constexpr int nb = 8, fftOrder = 12, fftSize = 1 << fftOrder;

    PilloEqPro() : Base ("pillo:eqpro", "Pillo EQ Pro", false,
                         BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                         layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static const char* pid (char base, int b)
    {
        static const char* ids[6][nb] = {
            { "on1", "on2", "on3", "on4", "on5", "on6", "on7", "on8" }, { "ty1", "ty2", "ty3", "ty4", "ty5", "ty6", "ty7", "ty8" },
            { "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fr8" }, { "ga1", "ga2", "ga3", "ga4", "ga5", "ga6", "ga7", "ga8" },
            { "qq1", "qq2", "qq3", "qq4", "qq5", "qq6", "qq7", "qq8" }, { "sl1", "sl2", "sl3", "sl4", "sl5", "sl6", "sl7", "sl8" } };
        const int k = base == 'o' ? 0 : base == 't' ? 1 : base == 'f' ? 2 : base == 'g' ? 3 : base == 'q' ? 4 : 5;
        return ids[k][juce::jlimit (0, nb - 1, b)];
    }
    static juce::StringArray typeNames()
    {
        return { "Campana", "Estante bajo", "Estante alto", "Corte graves", "Corte agudos", "Notch", "Banda" };
    }

    static Layout layout()
    {
        Layout l;
        static const float defF[nb] = { 30, 100, 250, 600, 1500, 3500, 8000, 16000 };
        static const int defT[nb] = { 3, 1, 0, 0, 0, 0, 2, 4 };
        for (int b = 0; b < nb; ++b)
        {
            const auto n = juce::String (b + 1);
            l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { pid ('o', b), 1 }, "Banda " + n + " activa", false));
            l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid ('t', b), 1 }, "Banda " + n + " tipo", typeNames(), defT[b]));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid ('f', b), 1 }, "Banda " + n + " Hz",
                       juce::NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 0.2f), defF[b],
                       juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                       { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid ('g', b), 1 }, "Banda " + n + " dB",
                       juce::NormalisableRange<float> (-24.0f, 24.0f), 0.0f,
                       juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { pid ('q', b), 1 }, "Banda " + n + " Q",
                       juce::NormalisableRange<float> (0.1f, 18.0f, 0.0f, 0.3f), 0.71f,
                       juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "Q " + juce::String (v, 2); })));
            l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pid ('s', b), 1 }, "Banda " + n + " pendiente",
                       juce::StringArray ("12 dB/oct", "24 dB/oct", "48 dB/oct"), 1));
        }
        l.add (fmt ("out", "Salida", -24.0f, 24.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        return l;
    }

    int presetCount() const override { return 4; }
    juce::String presetName (int i) const override
    {
        static const char* n[4] = { "Plano", "Voz limpia", "Bombo y bajo", "Quitar ruido de 50 Hz" };
        return n[juce::jlimit (0, 3, i)];
    }
    void applyPreset (int i) override
    {
        for (int b = 0; b < nb; ++b) setParam (pid ('o', b), 0.0f);
        struct B { int band, type; float f, g, q; int slope; };
        std::vector<B> v;
        if (i == 1) v = { { 0, 3, 90, 0, .71f, 1 }, { 2, 0, 300, -2.5f, 1.2f, 1 }, { 4, 0, 3200, 2, 0.9f, 1 }, { 6, 2, 11000, 2.5f, .71f, 1 } };
        if (i == 2) v = { { 0, 3, 30, 0, .71f, 2 }, { 1, 0, 60, 3, 1.0f, 1 }, { 2, 0, 350, -3, 1.4f, 1 }, { 5, 0, 3500, 2, 1.2f, 1 } };
        if (i == 3) v = { { 2, 5, 50, 0, 8.0f, 1 }, { 3, 5, 100, 0, 8.0f, 1 }, { 4, 5, 150, 0, 8.0f, 1 } };
        for (auto& x : v)
        {
            setParam (pid ('t', x.band), (float) x.type); setParam (pid ('f', x.band), x.f); setParam (pid ('g', x.band), x.g);
            setParam (pid ('q', x.band), x.q); setParam (pid ('s', x.band), (float) x.slope); setParam (pid ('o', x.band), 1.0f);
        }
    }

    // coeficientes de una seccion de la banda (los cortes se hacen con varias en serie)
    static juce::IIRCoefficients coeffs (int type, double f, double g, double q, double sr)
    {
        f = juce::jlimit (10.0, sr * 0.46, f);
        const double G = juce::Decibels::decibelsToGain (g);
        switch (type)
        {
            case 1:  return juce::IIRCoefficients::makeLowShelf (sr, f, juce::jmax (0.1, q), G);
            case 2:  return juce::IIRCoefficients::makeHighShelf (sr, f, juce::jmax (0.1, q), G);
            case 3:  return juce::IIRCoefficients::makeHighPass (sr, f, q);
            case 4:  return juce::IIRCoefficients::makeLowPass (sr, f, q);
            case 5:  return juce::IIRCoefficients::makeNotchFilter (sr, f, q);
            case 6:  return juce::IIRCoefficients::makeBandPass (sr, f, q);
            default: return juce::IIRCoefficients::makePeakFilter (sr, f, q, G);
        }
    }
    static int sections (int type, int slope) { return (type == 3 || type == 4) ? (slope == 0 ? 1 : slope == 1 ? 2 : 4) : 1; }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& b : flt) for (auto& s : b) for (auto& f : s) f.reset();
        for (auto& v : last) v = -999.0f;
        fifo.reset();
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        bool active[nb]; int secs[nb];
        for (int b = 0; b < nb; ++b)
        {
            active[b] = get (pid ('o', b)) > 0.5f;
            const int t = (int) get (pid ('t', b)), s = (int) get (pid ('s', b));
            secs[b] = sections (t, s);
            const float cur[5] = { (float) t, get (pid ('f', b)), get (pid ('g', b)), get (pid ('q', b)), (float) s };
            bool ch = false;
            for (int k = 0; k < 5; ++k) if (cur[k] != last[b * 5 + k]) { ch = true; last[b * 5 + k] = cur[k]; }
            if (ch && active[b])
            {
                // en los cortes de varias secciones se reparte el Q (Butterworth aproximado)
                for (int k = 0; k < secs[b]; ++k)
                {
                    double q = cur[3];
                    if (secs[b] == 2) q = (k == 0 ? 0.54 : 1.31) * cur[3] / 0.71;
                    if (secs[b] == 4) { static const double bq[4] = { 0.51, 0.60, 0.90, 2.56 }; q = bq[k] * cur[3] / 0.71; }
                    const auto c = coeffs (t, cur[1], cur[2], q, sampleRate);
                    for (int c2 = 0; c2 < 2; ++c2) flt[b][k][c2].setCoefficients (c);
                }
            }
            if (ch && ! active[b]) for (int k = 0; k < 5; ++k) last[b * 5 + k] = -999.0f;
        }
        for (int c = 0; c < nch; ++c)
        {
            auto* d = buf.getWritePointer (c);
            for (int b = 0; b < nb; ++b)
                if (active[b])
                    for (int k = 0; k < secs[b]; ++k) flt[b][k][c].processSamples (d, n);
        }
        buf.applyGain (juce::Decibels::decibelsToGain (get ("out")));

        // muestras para el analizador (la interfaz las lee)
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) ring[(size_t) (s1 + i)] = nch > 1 ? 0.5f * (buf.getSample (0, i) + buf.getSample (1, i)) : buf.getSample (0, i);
        for (int i = 0; i < n2; ++i) ring[(size_t) (s2 + i)] = nch > 1 ? 0.5f * (buf.getSample (0, n1 + i) + buf.getSample (1, n1 + i)) : buf.getSample (0, n1 + i);
        fifo.finishedWrite (n1 + n2);
    }

    // la interfaz recoge lo nuevo del analizador
    void readAnalyzer (std::vector<float>& dest)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        dest.insert (dest.end(), ring.begin() + s1, ring.begin() + s1 + n1);
        if (n2 > 0) dest.insert (dest.end(), ring.begin() + s2, ring.begin() + s2 + n2);
        fifo.finishedRead (n1 + n2);
    }
    double getRate() const { return sampleRate; }

private:
    double sampleRate = 44100.0;
    juce::IIRFilter flt[nb][4][2];
    float last[nb * 5];
    static constexpr int ringSize = 32768;
    juce::AbstractFifo fifo { ringSize };
    std::vector<float> ring = std::vector<float> ((size_t) ringSize, 0.0f);
};
