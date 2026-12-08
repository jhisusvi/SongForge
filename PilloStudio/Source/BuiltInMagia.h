#pragma once
// Pillo Magia: procesador de una perilla para el bus o el master (se incluye dentro de namespace builtin desde BuiltIn.h).
// Cantidad mueve a la vez: una curva de tono "cara", compresion en 3 bandas, saturacion suave y algo de volumen.
// Ademas: EQ de graves / medios / agudos, limitador con techo y medidores de entrada, salida y reduccion por banda.

class PilloMagia : public Base
{
public:
    std::atomic<float> inPk { 0.0f }, outPk { 0.0f }, limGr { 0.0f };
    std::atomic<float> bandGr[3] { { 0.0f }, { 0.0f }, { 0.0f } };

    PilloMagia() : Base ("pillo:magia", "Pillo Magia", false,
                         BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                         layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (fmt ("amount", "Cantidad", 0.0f, 100.0f, 50.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (bparam ("on", "Activo", true));
        auto db = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
        l.add (fmt ("in", "Entrada", -12.0f, 12.0f, 0.0f, db));
        l.add (fmt ("out", "Salida", -12.0f, 12.0f, 0.0f, db));
        l.add (bparam ("eqOn", "EQ activo", true));
        l.add (fmt ("eqH", "Agudos", -6.0f, 6.0f, 0.0f, db));
        l.add (fmt ("eqM", "Medios", -6.0f, 6.0f, 0.0f, db));
        l.add (fmt ("eqL", "Graves", -6.0f, 6.0f, 0.0f, db));
        l.add (bparam ("limOn", "Limitador activo", true));
        l.add (fmt ("ceil", "Techo", -6.0f, 0.0f, -0.3f, [] (float v) { return juce::String (v, 1) + " dB"; }));
        return l;
    }

    int presetCount() const override { return 5; }
    juce::String presetName (int i) const override
    {
        static const char* n[5] = { "Inicial", "Bus de voces", "Bus de bateria", "Master suave", "Master fuerte" };
        return n[juce::jlimit (0, 4, i)];
    }
    void applyPreset (int i) override
    {
        static const float p[5][6] = { { 50, 0, 0, 0, 0, -0.3f }, { 45, 1.5f, -0.5f, -1, 0, -1 }, { 70, 1, -1, 1.5f, 1, -0.5f },
                                       { 35, 0.5f, 0, 0.5f, 0, -1 }, { 85, 1, 0, 1, 2, -0.3f } };
        const auto& v = p[juce::jlimit (0, 4, i)];
        setParam ("amount", v[0]); setParam ("eqH", v[1]); setParam ("eqM", v[2]); setParam ("eqL", v[3]); setParam ("in", v[4]); setParam ("ceil", v[5]);
    }

    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (16, block), 2 };
        for (auto* f : { &lpA, &hpA, &lpB, &hpB, &apB }) { f->prepare (spec); f->reset(); }
        lpA.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  hpA.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lpB.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  hpB.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        apB.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        lpA.setCutoffFrequency (200.0f); hpA.setCutoffFrequency (200.0f);
        lpB.setCutoffFrequency (4000.0f); hpB.setCutoffFrequency (4000.0f); apB.setCutoffFrequency (4000.0f);
        for (auto& f : eq) f.reset();
        for (auto& e : envB) e = 0.0f;
        for (auto& g : grB) g = 0.0f;
        look = (int) (sr * 0.0015);
        for (auto& d : la) d.assign ((size_t) look + 4, 0.0f);
        laW = 0; limG = 1.0f;
        for (auto& v : last) v = -999.0f;
        setLatencySamples (look);
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1 || la[0].empty()) return;
        const bool on = get ("on") > 0.5f;
        const float amt = on ? get ("amount") * 0.01f : 0.0f;
        const bool eqOn = get ("eqOn") > 0.5f;
        const float eL = eqOn ? get ("eqL") : 0.0f, eM = eqOn ? get ("eqM") : 0.0f, eH = eqOn ? get ("eqH") : 0.0f;

        // curva de tono: la de la cantidad + la del EQ
        const float cur[4] = { amt, eL, eM, eH };
        bool changed = false;
        for (int k = 0; k < 4; ++k) if (cur[k] != last[k]) { changed = true; last[k] = cur[k]; }
        if (changed)
        {
            const double fmax = sampleRate * 0.45;
            const auto lo = juce::IIRCoefficients::makeLowShelf (sampleRate, 110.0, 0.7, juce::Decibels::decibelsToGain (eL + 1.5f * amt));
            const auto mu = juce::IIRCoefficients::makePeakFilter (sampleRate, 350.0, 0.8, juce::Decibels::decibelsToGain (-1.2f * amt));
            const auto mi = juce::IIRCoefficients::makePeakFilter (sampleRate, 1500.0, 0.7, juce::Decibels::decibelsToGain (eM));
            const auto hi = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (9000.0, fmax), 0.7, juce::Decibels::decibelsToGain (eH + 2.0f * amt));
            for (int c = 0; c < 2; ++c) { eq[c * 4].setCoefficients (lo); eq[c * 4 + 1].setCoefficients (mu); eq[c * 4 + 2].setCoefficients (mi); eq[c * 4 + 3].setCoefficients (hi); }
        }

        const float inG = juce::Decibels::decibelsToGain (get ("in")), outG = juce::Decibels::decibelsToGain (get ("out"));
        // compresion por bandas: umbral mas bajo y ratio mas alto cuanta mas cantidad
        const float thr[3] = { -8.0f - 14.0f * amt, -10.0f - 14.0f * amt, -12.0f - 12.0f * amt };
        const float ratio = 1.5f + 2.0f * amt;
        static const float atkMs[3] = { 30.0f, 12.0f, 4.0f }, relMs[3] = { 220.0f, 140.0f, 90.0f };
        float aA[3], aR[3];
        for (int b = 0; b < 3; ++b)
        {
            aA[b] = std::exp (-1.0f / (atkMs[b] * 0.001f * (float) sampleRate));
            aR[b] = std::exp (-1.0f / (relMs[b] * 0.001f * (float) sampleRate));
        }
        const float makeup = juce::Decibels::decibelsToGain (4.0f * amt);
        const float drive = 1.0f + 1.5f * amt, satNorm = 1.0f / std::tanh (drive);
        const bool limOn = get ("limOn") > 0.5f;
        const float ceil = juce::Decibels::decibelsToGain (get ("ceil"));
        const float limRel = std::exp (-1.0f / (0.08f * (float) sampleRate));

        float pkIn = 0.0f, pkOut = 0.0f, maxLim = 0.0f, maxB[3] = { 0, 0, 0 };
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { buf.getSample (0, i) * inG, (nch > 1 ? buf.getSample (1, i) : buf.getSample (0, i)) * inG };
            pkIn = juce::jmax (pkIn, std::abs (x[0]), std::abs (x[1]));
            float y[2];
            if (amt > 0.0001f || eqOn)
            {
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < 4; ++k) x[c] = eq[c * 4 + k].processSingleSampleRaw (x[c]);
            }
            if (amt > 0.0001f)
            {
                // 3 bandas (Linkwitz-Riley: al sumarlas vuelve la senal original)
                float band[3][2];
                for (int c = 0; c < 2; ++c)
                {
                    float low = lpA.processSample (c, x[c]);
                    float rest = hpA.processSample (c, x[c]);
                    low = apB.processSample (c, low);
                    band[0][c] = low;
                    band[1][c] = lpB.processSample (c, rest);
                    band[2][c] = hpB.processSample (c, rest);
                }
                for (int b = 0; b < 3; ++b)
                {
                    const float lv = juce::jmax (std::abs (band[b][0]), std::abs (band[b][1]));
                    envB[b] = lv > envB[b] ? aA[b] * envB[b] + (1.0f - aA[b]) * lv : aR[b] * envB[b] + (1.0f - aR[b]) * lv;
                    const float over = juce::Decibels::gainToDecibels (envB[b], -100.0f) - thr[b];
                    grB[b] = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
                    maxB[b] = juce::jmax (maxB[b], grB[b]);
                    const float g = juce::Decibels::decibelsToGain (-grB[b]);
                    band[b][0] *= g; band[b][1] *= g;
                }
                for (int c = 0; c < 2; ++c)
                {
                    const float s = (band[0][c] + band[1][c] + band[2][c]) * makeup;
                    const float sat = std::tanh (s * drive) * satNorm;
                    y[c] = s + (sat - s) * (0.35f * amt);
                }
            }
            else { y[0] = x[0]; y[1] = x[1]; }

            y[0] *= outG; y[1] *= outG;
            // limitador con 1.5 ms de anticipacion
            la[0][(size_t) laW] = y[0]; la[1][(size_t) laW] = y[1];
            int rp = laW - look; if (rp < 0) rp += (int) la[0].size();
            laW = (laW + 1) % (int) la[0].size();
            float o[2] = { la[0][(size_t) rp], la[1][(size_t) rp] };
            if (limOn)
            {
                const float pk = juce::jmax (std::abs (y[0]), std::abs (y[1]));
                const float need = pk > ceil ? ceil / pk : 1.0f;
                limG = need < limG ? need : limRel * limG + (1.0f - limRel) * 1.0f;
                limG = juce::jmin (limG, 1.0f);
                for (auto& v : o) v = juce::jlimit (-ceil, ceil, v * limG);
                maxLim = juce::jmax (maxLim, -juce::Decibels::gainToDecibels (limG, -60.0f));
            }
            buf.setSample (0, i, o[0]);
            if (nch > 1) buf.setSample (1, i, o[1]);
            pkOut = juce::jmax (pkOut, std::abs (o[0]), std::abs (o[1]));
        }
        inPk.store (pkIn); outPk.store (pkOut); limGr.store (maxLim);
        for (int b = 0; b < 3; ++b) bandGr[b].store (maxB[b]);
    }

private:
    double sampleRate = 44100.0;
    juce::dsp::LinkwitzRileyFilter<float> lpA, hpA, lpB, hpB, apB;
    juce::IIRFilter eq[8];
    float envB[3] {}, grB[3] {}, last[4] { -999, -999, -999, -999 };
    std::vector<float> la[2];
    int look = 64, laW = 0;
    float limG = 1.0f;
};
