#pragma once
// Pillo Espacio: coloca la voz en el espacio (se incluye dentro de namespace builtin desde BuiltIn.h).
//   Profundidad: delante (presencia, cercania, mas seca) <-> atras (mas oscura, mas baja, mas reflexiones y cola)
//   Altura:      arriba (mas brillo y menos graves) <-> abajo (mas calida)
//   Espacio:     Cuarto / Estudio / Sala (patron de reflexiones tempranas y tamano de la cola)

class PilloEspacio : public Base
{
public:
    std::atomic<float> level { 0.0f };   // nivel de entrada (para la animacion)

    PilloEspacio() : Base ("pillo:espacio", "Pillo Espacio", false,
                           BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                           layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (fmt ("depth", "Profundidad", -100.0f, 100.0f, 0.0f, [] (float v)
        {
            const int p = juce::roundToInt (std::abs (v));
            return p == 0 ? juce::String ("Centro") : (v > 0.0f ? juce::String::fromUTF8 ("Delante ") : juce::String::fromUTF8 ("Atr\xc3\xa1s ")) + juce::String (p);
        }));
        l.add (fmt ("height", "Altura", -100.0f, 100.0f, 0.0f, [] (float v)
        {
            const int p = juce::roundToInt (std::abs (v));
            return p == 0 ? juce::String ("Centro") : (v > 0.0f ? juce::String ("Arriba ") : juce::String ("Abajo ")) + juce::String (p);
        }));
        l.add (cparam ("dim", "Espacio", juce::StringArray ("Cuarto", "Estudio", "Sala"), 1));
        l.add (fmt ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        return l;
    }

    int presetCount() const override { return 6; }
    juce::String presetName (int i) const override
    {
        static const char* n[6] = { "Centro", "Un poco atras", "Coros atras", "Al frente", "Arriba y brillante", "Lejos en la sala" };
        return n[juce::jlimit (0, 5, i)];
    }
    void applyPreset (int i) override
    {
        static const float p[6][3] = { { 0, 0, 1 }, { -25, 0, 1 }, { -60, 15, 1 }, { 45, -5, 0 }, { 10, 55, 1 }, { -85, 0, 2 } };
        const auto& v = p[juce::jlimit (0, 5, i)];
        setParam ("depth", v[0]); setParam ("height", v[1]); setParam ("dim", v[2]);
    }

    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        dlSize = (int) (sr * 0.25) + 8;
        for (auto& d : dl) d.assign ((size_t) dlSize, 0.0f);
        w = 0;
        for (auto* f : { pres, prox, air, prox + 1, pres + 1, air + 1 }) f->reset();
        erLp[0] = erLp[1] = 0.0f;
        reverb.reset();
        reverb.setSampleRate (sr);
        wet.setSize (2, juce::jmax (16, block), false, false, true);
        for (float& v : last) v = -999.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1 || dl[0].empty()) return;
        level.store (buf.getMagnitude (0, 0, n));
        if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);

        const float d = get ("depth") * 0.01f, h = get ("height") * 0.01f;
        const int dim = juce::jlimit (0, 2, (int) get ("dim"));
        const float mix = get ("mix") * 0.01f;
        const float f = juce::jmax (0.0f, d), b = juce::jmax (0.0f, -d);

        if (d != last[0] || h != last[1] || (float) dim != last[2])
        {
            last[0] = d; last[1] = h; last[2] = (float) dim;
            const double fmax = sampleRate * 0.45;
            const auto pc = juce::IIRCoefficients::makePeakFilter (sampleRate, juce::jmin (3200.0, fmax), 0.8, juce::Decibels::decibelsToGain (3.0f * f - 2.5f * b));
            const auto lc = juce::IIRCoefficients::makeLowShelf (sampleRate, 170.0, 0.7, juce::Decibels::decibelsToGain (2.5f * f - 1.5f * b - 3.0f * h));
            const auto ac = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (7000.0, fmax), 0.7, juce::Decibels::decibelsToGain (-7.0f * b + 5.0f * h + 1.0f * f));
            for (int c = 0; c < 2; ++c) { pres[c].setCoefficients (pc); prox[c].setCoefficients (lc); air[c].setCoefficients (ac); }

            static const float rooms[3] = { 0.32f, 0.58f, 0.84f };
            juce::Reverb::Parameters rp;
            rp.roomSize = rooms[dim];
            rp.damping = 0.35f + 0.45f * b;      // mas lejos = mas oscuro
            rp.wetLevel = 1.0f;
            rp.dryLevel = 0.0f;
            rp.width = 0.9f + 0.1f * juce::jmax (0.0f, h);
            reverb.setParameters (rp);
        }

        static const float erScale[3] = { 0.8f, 1.0f, 1.15f }, tailScale[3] = { 0.55f, 1.0f, 1.4f };
        const float gDirect = juce::Decibels::decibelsToGain (-7.0f * b + 1.0f * f);
        const float erAmt = juce::jmax (0.03f, 0.15f + 0.6f * b - 0.12f * f) * erScale[dim];
        const float tailAmt = juce::jmax (0.02f, 0.08f + 0.5f * b - 0.06f * f) * tailScale[dim];
        const float lpA = 1.0f - std::exp (-2.0f * (float) kPi * (9000.0f - 5000.0f * b) / (float) sampleRate);

        // reflexiones tempranas: 8 tomas que se reparten a izquierda y derecha
        static const float tapsMs[3][8] = { { 7, 11, 13, 17, 19, 23, 29, 31 },
                                            { 11, 17, 23, 31, 37, 43, 53, 61 },
                                            { 19, 29, 41, 53, 67, 79, 97, 113 } };
        static const float tapG[8] = { 0.85f, 0.75f, 0.68f, 0.6f, 0.5f, 0.42f, 0.35f, 0.3f };
        int tap[8];
        for (int k = 0; k < 8; ++k) tap[k] = juce::jlimit (1, dlSize - 2, (int) (tapsMs[dim][k] * (1.0f + 0.25f * b) * 0.001f * (float) sampleRate));

        auto* wl = wet.getWritePointer (0);
        auto* wr = wet.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float inL = buf.getSample (0, i), inR = nch > 1 ? buf.getSample (1, i) : inL;
            float s[2] = { inL, inR };
            for (int c = 0; c < 2; ++c)
            {
                float y = pres[c].processSingleSampleRaw (s[c]);
                y = prox[c].processSingleSampleRaw (y);
                s[c] = air[c].processSingleSampleRaw (y);
            }
            const float mono = 0.5f * (s[0] + s[1]);
            dl[0][(size_t) w] = mono;
            float er[2] = { 0.0f, 0.0f };
            for (int k = 0; k < 8; ++k)
            {
                int rp = w - tap[k]; if (rp < 0) rp += dlSize;
                const float v = dl[0][(size_t) rp] * tapG[k];
                er[k & 1] += v * 0.8f; er[1 - (k & 1)] += v * 0.2f;
            }
            w = (w + 1) % dlSize;
            for (int c = 0; c < 2; ++c) { erLp[c] += lpA * (er[c] - erLp[c]); er[c] = erLp[c] * erAmt * 0.45f; }

            dry[0] = s[0] * gDirect; dry[1] = s[1] * gDirect;
            wl[i] = (s[0] * 0.5f + er[0]);           // lo que entra en la cola
            wr[i] = (s[1] * 0.5f + er[1]);
            buf.setSample (0, i, inL * (1.0f - mix) + (dry[0] + er[0]) * mix);
            if (nch > 1) buf.setSample (1, i, inR * (1.0f - mix) + (dry[1] + er[1]) * mix);
        }
        reverb.processStereo (wl, wr, n);
        for (int i = 0; i < n; ++i)
        {
            buf.addSample (0, i, wl[i] * tailAmt * mix);
            if (nch > 1) buf.addSample (1, i, wr[i] * tailAmt * mix);
        }
    }

    double getTailLengthSeconds() const override { return 3.0; }

private:
    double sampleRate = 44100.0;
    std::vector<float> dl[1];
    int dlSize = 0, w = 0;
    juce::IIRFilter pres[2], prox[2], air[2];
    float erLp[2] {}, dry[2] {};
    float last[3] { -999.0f, -999.0f, -999.0f };
    juce::Reverb reverb;
    juce::AudioBuffer<float> wet;
};
