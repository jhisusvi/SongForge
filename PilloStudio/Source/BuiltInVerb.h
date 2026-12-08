#pragma once
// Pillo Reverb (se incluye dentro de namespace builtin desde BuiltIn.h).
// Reverb algoritmica de 8 lineas realimentadas (FDN) con difusion de entrada, predelay, amortiguacion de agudos,
// filtro de salida y 7 tipos: Hall, Iglesia, Placa, Cuarto 1, Cuarto 2, Ambiente y No lineal (cola cortada).

class PilloReverb : public Base
{
public:
    std::atomic<float> inPk { 0.0f }, outPk { 0.0f }, tailPk { 0.0f };

    PilloReverb() : Base ("pillo:reverb", "Pillo Reverb", false,
                          BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                          layout()) {}

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 12.0; }

    static Layout layout()
    {
        Layout l;
        l.add (cparam ("algo", "Tipo", juce::StringArray ("Hall", "Iglesia", "Placa", "Cuarto 1", "Cuarto 2", "Ambiente", "No lineal"), 0));
        l.add (cparam ("size", "Tamano", juce::StringArray (juce::String::fromUTF8 ("Peque\xc3\xb1" "o"), "Mediano", "Grande"), 2));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "decay", 1 }, juce::String::fromUTF8 ("Duraci\xc3\xb3n"),
                   juce::NormalisableRange<float> (0.1f, 20.0f, 0.0f, 0.35f), 2.5f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " s"; })));
        l.add (fmt ("pre", "Predelay", 0.0f, 300.0f, 0.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; }));
        l.add (fmt ("diff", "Difusion", 0.0f, 100.0f, 85.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "hf", 1 }, "Corte agudos cola",
                   juce::NormalisableRange<float> (1000.0f, 20000.0f, 0.0f, 0.4f), 12000.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v / 1000.0f, 1) + " kHz"; })));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "lp", 1 }, "Filtro salida",
                   juce::NormalisableRange<float> (1000.0f, 20000.0f, 0.0f, 0.4f), 20000.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19900.0f ? juce::String ("Off") : juce::String (v / 1000.0f, 1) + " kHz"; })));
        l.add (fmt ("lc", "Corte graves", 20.0f, 500.0f, 20.0f, [] (float v) { return v <= 21.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; }));
        l.add (fmt ("mix", "Mezcla", 0.0f, 100.0f, 25.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (fmt ("in", "Entrada", -24.0f, 12.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        l.add (fmt ("out", "Salida", -24.0f, 12.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        return l;
    }

    int presetCount() const override { return 6; }
    juce::String presetName (int i) const override
    {
        static const char* n[6] = { "Hall grande", "Placa para voz", "Cuarto natural", "Iglesia", "Ambiente corto", "Bombo no lineal" };
        return n[juce::jlimit (0, 5, i)];
    }
    void applyPreset (int i) override
    {
        static const float p[6][8] = { // algo size decay pre diff hf lp mix
            { 0, 2, 2.8f, 20, 85, 9000, 20000, 25 }, { 2, 1, 1.6f, 40, 90, 11000, 20000, 20 }, { 3, 1, 0.8f, 5, 70, 8000, 20000, 18 },
            { 1, 2, 6.0f, 30, 90, 6000, 14000, 30 }, { 5, 0, 0.5f, 0, 60, 12000, 20000, 15 }, { 6, 1, 0.4f, 0, 80, 10000, 20000, 30 } };
        const auto& v = p[juce::jlimit (0, 5, i)];
        setParam ("algo", v[0]); setParam ("size", v[1]); setParam ("decay", v[2]); setParam ("pre", v[3]);
        setParam ("diff", v[4]); setParam ("hf", v[5]); setParam ("lp", v[6]); setParam ("mix", v[7]);
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        for (auto& l : lines) { l.assign ((size_t) (sr * 0.36) + 8, 0.0f); }
        for (auto& a : ap) for (auto& x : a) x.assign ((size_t) (sr * 0.02) + 4, 0.0f);
        pre.assign ((size_t) (sr * 0.32) + 8, 0.0f);
        preW = 0; lineW = 0; for (auto& a : apW) for (auto& x : a) x = 0;
        for (auto& d : damp) d = 0.0f;
        for (auto& f : lpOut) f.reset();
        for (auto& f : hpOut) f.reset();
        lfo = 0.0; gate = 0.0f; gateEnv = 0.0f; gateHold = 0;
        lastLp = lastLc = -1.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1 || lines[0].empty()) return;

        const int algo = juce::jlimit (0, 6, (int) get ("algo")), size = juce::jlimit (0, 2, (int) get ("size"));
        const float decay = get ("decay");
        static const float algoScale[7] = { 1.3f, 1.8f, 0.8f, 0.45f, 0.7f, 0.5f, 0.9f };
        static const float sizeScale[3] = { 0.6f, 1.0f, 1.45f };
        static const float base[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
        static const float modAmt[7] = { 0.9f, 1.0f, 0.6f, 0.2f, 0.3f, 0.2f, 0.0f };
        const int maxLen = (int) lines[0].size() - 4;
        float len[8], g[8];
        for (int k = 0; k < 8; ++k)
        {
            len[k] = juce::jlimit (8.0f, (float) maxLen, base[k] * algoScale[algo] * sizeScale[size] * 0.001f * (float) sampleRate);
            const float t60 = algo == 6 ? juce::jmax (decay, 2.0f) : decay;           // no lineal: cola larga que luego se corta
            g[k] = std::pow (10.0f, -3.0f * len[k] / (t60 * 1.32f * (float) sampleRate));   // 1.32: compensa la perdida del filtro de agudos
        }
        const float diff = get ("diff") * 0.01f * 0.72f;
        const float hf = get ("hf");
        const float dampA = 1.0f - std::exp (-2.0f * (float) kPi * hf / (float) sampleRate);
        const float lpF = get ("lp"), lcF = get ("lc");
        if (lpF != lastLp || lcF != lastLc)
        {
            const double fmax = sampleRate * 0.45;
            for (auto& f : lpOut) f.setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, juce::jmin ((double) lpF, fmax), 0.707));
            for (auto& f : hpOut) f.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, (double) juce::jmax (20.0f, lcF), 0.707));
            lastLp = lpF; lastLc = lcF;
        }
        const bool useLp = lpF < 19900.0f, useLc = lcF > 21.0f;
        const int preLen = juce::jlimit (0, (int) pre.size() - 2, (int) (get ("pre") * 0.001f * (float) sampleRate));
        const float inG = juce::Decibels::decibelsToGain (get ("in")), outG = juce::Decibels::decibelsToGain (get ("out"));
        const float mix = get ("mix") * 0.01f;
        static const float apMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        int apLen[2][4];
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k)
            apLen[c][k] = juce::jlimit (2, (int) ap[c][k].size() - 1, (int) ((apMs[k] + (float) c * 0.37f) * 0.001f * (float) sampleRate * (algo == 2 ? 0.7f : 1.0f)));
        const double lfoInc = 0.7 / sampleRate;
        const float modDepth = modAmt[algo] * 0.0007f * (float) sampleRate;
        // ambiente: menos cola, mas reflexiones; no lineal: puerta tras 'decay' segundos
        const float tailGain = algo == 5 ? 0.6f : 1.0f;
        const int gateLen = (int) (decay * (float) sampleRate);
        const float gateRel = std::exp (-1.0f / (0.03f * (float) sampleRate));

        float pkIn = 0.0f, pkOut = 0.0f, pkTail = 0.0f;
        const int L = (int) lines[0].size();
        for (int i = 0; i < n; ++i)
        {
            const float dl = buf.getSample (0, i) * inG, dr = (nch > 1 ? buf.getSample (1, i) : buf.getSample (0, i)) * inG;
            pkIn = juce::jmax (pkIn, std::abs (dl), std::abs (dr));

            // predelay
            pre[(size_t) preW] = 0.5f * (dl + dr);
            int pr = preW - preLen; if (pr < 0) pr += (int) pre.size();
            const float pin = preLen == 0 ? 0.5f * (dl + dr) : pre[(size_t) pr];
            preW = (preW + 1) % (int) pre.size();

            // difusion de entrada (allpass en serie), una cadena por lado
            float in2[2] = { pin + 0.15f * (dl - dr), pin - 0.15f * (dl - dr) };
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 4; ++k)
                {
                    auto& a = ap[c][k];
                    int& w = apW[c][k];
                    int rp = w - apLen[c][k]; if (rp < 0) rp += (int) a.size();
                    const float dlyd = a[(size_t) rp];
                    const float v = in2[c] + diff * dlyd;
                    a[(size_t) w] = v;
                    in2[c] = dlyd - diff * v;
                    w = (w + 1) % (int) a.size();
                }

            // FDN: leer las 8 lineas
            lfo += lfoInc; if (lfo >= 1.0) lfo -= 1.0;
            const float m1 = (float) std::sin (2.0 * kPi * lfo) * modDepth, m2 = (float) std::cos (2.0 * kPi * lfo * 1.31) * modDepth;
            float y[8];
            for (int k = 0; k < 8; ++k)
            {
                const float dly = len[k] + (k == 1 ? m1 : k == 6 ? m2 : 0.0f);
                float rp = (float) lineW - dly; while (rp < 0.0f) rp += (float) L;
                const int i0 = (int) rp % L, i1 = (i0 + 1) % L;
                const float fr = rp - std::floor (rp);
                y[k] = lines[k][(size_t) i0] * (1.0f - fr) + lines[k][(size_t) i1] * fr;
                damp[k] += dampA * (y[k] - damp[k]);         // los agudos se apagan antes
                y[k] = damp[k] * g[k];
            }
            // mezcla de Hadamard (8x8) normalizada
            float h[8];
            for (int k = 0; k < 8; ++k) h[k] = y[k];
            for (int s = 1; s < 8; s <<= 1)
                for (int k = 0; k < 8; k += s * 2)
                    for (int j = k; j < k + s; ++j) { const float a = h[j], b = h[j + s]; h[j] = a + b; h[j + s] = a - b; }
            const float norm = 0.35355339f;
            for (int k = 0; k < 8; ++k) lines[k][(size_t) lineW] = h[k] * norm + ((k & 1) ? in2[1] : in2[0]) * 0.5f;
            lineW = (lineW + 1) % L;

            float wl = (y[0] - y[2] + y[4] - y[6] + y[1] * 0.5f) * 0.55f * tailGain;
            float wr = (y[1] - y[3] + y[5] - y[7] + y[0] * 0.5f) * 0.55f * tailGain;
            if (algo == 5) { wl += in2[0] * 0.35f; wr += in2[1] * 0.35f; }   // ambiente: mas reflexiones tempranas

            if (algo == 6)
            {
                const float lv = std::abs (pin);
                if (lv > 0.05f) gateHold = gateLen;           // golpe nuevo: se abre la puerta
                const float target = gateHold > 0 ? 1.0f : 0.0f;
                if (gateHold > 0) --gateHold;
                gateEnv = target > gateEnv ? target : gateRel * gateEnv;
                wl *= gateEnv; wr *= gateEnv;
            }
            if (useLc) { wl = hpOut[0].processSingleSampleRaw (wl); wr = hpOut[1].processSingleSampleRaw (wr); }
            if (useLp) { wl = lpOut[0].processSingleSampleRaw (wl); wr = lpOut[1].processSingleSampleRaw (wr); }
            pkTail = juce::jmax (pkTail, std::abs (wl), std::abs (wr));

            const float ol = (dl * (1.0f - mix) + wl * mix) * outG;
            const float orr = (dr * (1.0f - mix) + wr * mix) * outG;
            buf.setSample (0, i, ol);
            if (nch > 1) buf.setSample (1, i, orr);
            pkOut = juce::jmax (pkOut, std::abs (ol), std::abs (orr));
        }
        inPk.store (pkIn); outPk.store (pkOut); tailPk.store (pkTail);
    }

private:
    double sampleRate = 44100.0, lfo = 0.0;
    std::vector<float> lines[8], pre;
    std::vector<float> ap[2][4];
    int apW[2][4] {}, preW = 0, lineW = 0, gateHold = 0;
    float damp[8] {}, gate = 0.0f, gateEnv = 0.0f, lastLp = -1.0f, lastLc = -1.0f;
    juce::IIRFilter lpOut[2], hpOut[2];
};
