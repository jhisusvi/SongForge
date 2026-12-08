#pragma once
// Pillo Color: ecualizador de armonicos (se incluye dentro de namespace builtin desde BuiltIn.h).
// 5 bandas. Al subir una banda no solo sube el volumen de esas frecuencias: las satura (suave, valvula, cinta o brillo)
// y anade armonicos, asi suena mas rica y "cara" que un EQ normal. Al bajar, recorta como un EQ limpio.
// Cada banda puede trabajar en estereo, solo en el centro (medio) o solo en los lados. Todo va a 2x de muestreo.

class PilloColor : public Base
{
public:
    static constexpr int nb = 5;
    std::atomic<float> outPk { 0.0f };

    PilloColor() : Base ("pillo:color", "Pillo Color", false,
                         BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                         layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static const char* pid (const char* base, int band)
    {
        static const char* ids[5][nb] = { { "f1", "f2", "f3", "f4", "f5" }, { "g1", "g2", "g3", "g4", "g5" }, { "q1", "q2", "q3", "q4", "q5" },
                                          { "t1", "t2", "t3", "t4", "t5" }, { "s1", "s2", "s3", "s4", "s5" } };
        const int k = base[0] == 'f' ? 0 : base[0] == 'g' ? 1 : base[0] == 'q' ? 2 : base[0] == 't' ? 3 : 4;
        return ids[k][juce::jlimit (0, nb - 1, band)];
    }

    static Layout layout()
    {
        Layout l;
        static const float defF[nb] = { 45.0f, 180.0f, 650.0f, 2500.0f, 9500.0f };
        static const float minF[nb] = { 20.0f, 60.0f, 200.0f, 800.0f, 3000.0f };
        static const float maxF[nb] = { 250.0f, 800.0f, 3000.0f, 9000.0f, 20000.0f };
        for (int b = 0; b < nb; ++b)
        {
            const auto n = juce::String (b + 1);
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "f" + n, 1 }, "Banda " + n + " Hz",
                       juce::NormalisableRange<float> (minF[b], maxF[b], 0.0f, 0.3f), defF[b],
                       juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                       { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "g" + n, 1 }, "Banda " + n + " dB",
                       juce::NormalisableRange<float> (-12.0f, 12.0f), 0.0f,
                       juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                       { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; })));
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "q" + n, 1 }, "Banda " + n + " ancho",
                       juce::NormalisableRange<float> (0.3f, 4.0f, 0.0f, 0.5f), 0.7f,
                       juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "Q " + juce::String (v, 2); })));
            l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "t" + n, 1 }, "Banda " + n + " color",
                       juce::StringArray ("Suave", juce::String::fromUTF8 ("V\xc3\xa1lvula"), "Cinta", "Brillo"), 0));
            l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "s" + n, 1 }, "Banda " + n + " zona",
                       juce::StringArray (juce::String::fromUTF8 ("Est\xc3\xa9reo"), "Centro", "Lados"), 0));
        }
        l.add (fmt ("in", "Entrada", -12.0f, 12.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        l.add (fmt ("out", "Salida", -12.0f, 12.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        l.add (fmt ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (cparam ("mode", "Intensidad", juce::StringArray ("Sutil", "Normal", "Fuerte"), 0));
        return l;
    }

    int presetCount() const override { return 5; }
    juce::String presetName (int i) const override
    {
        static const char* n[5] = { "Plano", "Voz con aire", "Voz con cuerpo", "Bajo que se oye", "Master brillante" };
        return n[juce::jlimit (0, 4, i)];
    }
    void applyPreset (int i) override
    {
        // { f, g, q, color, zona } x 5 y modo
        struct B { float f, g, q; int t, s; };
        static const B ps[5][nb] = {
            { { 45, 0, .7f, 0, 0 }, { 180, 0, .7f, 0, 0 }, { 650, 0, .7f, 0, 0 }, { 2500, 0, .7f, 0, 0 }, { 9500, 0, .7f, 0, 0 } },
            { { 90, -3, .7f, 0, 0 }, { 250, -1.5f, .9f, 0, 0 }, { 1200, 0, .7f, 1, 0 }, { 3500, 2.5f, .8f, 1, 1 }, { 11000, 4, .7f, 3, 0 } },
            { { 100, 2, .7f, 1, 1 }, { 220, 2.5f, .8f, 1, 1 }, { 600, -1.5f, 1, 0, 0 }, { 3000, 1.5f, .8f, 0, 1 }, { 10000, 1.5f, .7f, 0, 0 } },
            { { 60, 2, .7f, 0, 1 }, { 120, 0, .7f, 0, 0 }, { 800, 4, .7f, 1, 1 }, { 2000, 2, .9f, 2, 1 }, { 9500, 0, .7f, 0, 0 } },
            { { 40, 1, .7f, 2, 1 }, { 200, 0, .7f, 0, 0 }, { 650, 0, .7f, 0, 0 }, { 4000, 1.5f, .7f, 2, 0 }, { 12000, 3, .7f, 3, 2 } } };
        const int k = juce::jlimit (0, 4, i);
        for (int b = 0; b < nb; ++b)
        {
            const auto n = juce::String (b + 1);
            setP ("f" + n, ps[k][b].f); setP ("g" + n, ps[k][b].g); setP ("q" + n, ps[k][b].q);
            setP ("t" + n, (float) ps[k][b].t); setP ("s" + n, (float) ps[k][b].s);
        }
    }

    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
        os->initProcessing ((size_t) juce::jmax (16, block));
        setLatencySamples ((int) std::round (os->getLatencyInSamples()));
        for (auto& bf : flt) for (auto& f : bf) f.reset();
        dc[0] = dc[1] = dcy[0] = dcy[1] = 0.0f;
        for (auto& v : last) v = -999.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1 || os == nullptr) return;

        const double osr = sampleRate * 2.0;
        // coeficientes (solo si cambian)
        float cur[nb * 3];
        for (int b = 0; b < nb; ++b) { cur[b * 3] = get (pid ("f", b)); cur[b * 3 + 1] = get (pid ("q", b)); cur[b * 3 + 2] = 0.0f; }
        bool changed = false;
        for (int k = 0; k < nb * 3; ++k) if (cur[k] != last[k]) { changed = true; last[k] = cur[k]; }
        if (changed)
            for (int b = 0; b < nb; ++b)
            {
                const auto c = bandCoeffs (b, (double) cur[b * 3], (double) cur[b * 3 + 1], osr);
                for (auto& f : flt[b]) f.setCoefficients (c);
            }

        float amt[nb]; int type[nb], zone[nb];
        static const float drives[3] = { 1.6f, 3.0f, 6.0f };
        const float drive = drives[juce::jlimit (0, 2, (int) get ("mode"))];
        for (int b = 0; b < nb; ++b)
        {
            amt[b] = juce::Decibels::decibelsToGain (get (pid ("g", b))) - 1.0f;
            type[b] = (int) get (pid ("t", b));
            zone[b] = (int) get (pid ("s", b));
        }
        const float inG = juce::Decibels::decibelsToGain (get ("in")), outG = juce::Decibels::decibelsToGain (get ("out"));
        const float mix = get ("mix") * 0.01f;

        juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), (size_t) juce::jmax (1, nch), (size_t) n);
        auto up = os->processSamplesUp (block);
        const int un = (int) up.getNumSamples();
        float* L = up.getChannelPointer (0);
        float* R = nch > 1 ? up.getChannelPointer (1) : nullptr;
        const float dcA = 0.9995f;
        for (int i = 0; i < un; ++i)
        {
            const float l0 = L[i], r0 = R != nullptr ? R[i] : L[i];
            float l = l0 * inG, r = r0 * inG;
            float m = 0.5f * (l + r), s = 0.5f * (l - r);
            float addM = 0.0f, addS = 0.0f;
            for (int b = 0; b < nb; ++b)
            {
                if (std::abs (amt[b]) < 1.0e-4f) { flt[b][0].processSingleSampleRaw (m); flt[b][1].processSingleSampleRaw (s); continue; }
                const float bm = flt[b][0].processSingleSampleRaw (m);
                const float bs = flt[b][1].processSingleSampleRaw (s);
                const bool doM = zone[b] != 2, doS = zone[b] != 1;
                if (amt[b] > 0.0f)
                {
                    if (doM) addM += amt[b] * shape (bm * drive, type[b]) / drive;
                    if (doS) addS += amt[b] * shape (bs * drive, type[b]) / drive;
                }
                else
                {
                    if (doM) addM += amt[b] * bm;
                    if (doS) addS += amt[b] * bs;
                }
            }
            m += addM; s += addS;
            float wl = (m + s) * outG, wr = (m - s) * outG;
            // quitar la continua que dejan los colores asimetricos
            const float ol = wl - dc[0] + dcA * dcy[0]; dc[0] = wl; dcy[0] = ol;
            const float orr = wr - dc[1] + dcA * dcy[1]; dc[1] = wr; dcy[1] = orr;
            L[i] = l0 * (1.0f - mix) + ol * mix;
            if (R != nullptr) R[i] = r0 * (1.0f - mix) + orr * mix;
        }
        os->processSamplesDown (block);
        outPk.store (buf.getMagnitude (0, 0, n));
    }

    // filtro que "recoge" la banda: la 1 es de graves (pasa bajos), la 5 de agudos (pasa altos), las demas campanas
    static juce::IIRCoefficients bandCoeffs (int b, double f, double q, double sr)
    {
        f = juce::jlimit (10.0, sr * 0.45, f);
        if (b == 0)      return juce::IIRCoefficients::makeLowPass (sr, f, q);
        if (b == nb - 1) return juce::IIRCoefficients::makeHighPass (sr, f, q);
        return juce::IIRCoefficients::makeBandPass (sr, f, q);
    }

    static float shape (float x, int t)
    {
        switch (t)
        {
            case 1:  return std::tanh (x + 0.25f * x * x);                 // valvula: asimetrica (armonicos pares)
            case 2:  return x / (1.0f + std::abs (x)) * 1.4f;              // cinta: compresion suave
            case 3:  return std::tanh (x) + 0.35f * std::abs (std::tanh (x)); // brillo: muchos armonicos pares arriba
            default: return std::tanh (x);                                 // suave
        }
    }

private:
    void setP (const juce::String& id, float v)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    }
    double sampleRate = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::IIRFilter flt[nb][2];
    float dc[2] {}, dcy[2] {};
    float last[nb * 3];
};
