#pragma once
// Pillo Valvula: compresor de valvula (se incluye dentro de namespace builtin desde BuiltIn.h).
// Entrada > compresor con ratio que crece al apretar (tipo valvula) > saturacion de valvula > ganancia > mezcla.
// La deteccion tiene filtro de graves y "Graves" para que el bajo y el bombo no hagan bombear la voz.

class PilloValvula : public Base
{
public:
    std::atomic<float> grDb { 0.0f };   // reduccion de ganancia actual (dB, positivo)
    std::atomic<float> outPk { 0.0f };

    PilloValvula() : Base ("pillo:valvula", "Pillo Valvula", false,
                           BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                           layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (bparam ("on", "Activo", true));
        l.add (fmt ("in", "Entrada", -24.0f, 24.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        l.add (bparam ("auto", "Auto ganancia", false));
        l.add (fmt ("thr", "Umbral", 0.0f, 40.0f, 10.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("atk", "Ataque", 0.0f, 10.0f, 3.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("rel", "Liberacion", 0.0f, 10.0f, 5.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("body", "Graves", 0.0f, 10.0f, 0.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("hpf", "Filtro", 0.0f, 250.0f, 0.0f, [] (float v) { return v < 20.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; }));
        l.add (fmt ("tube", "Valvula", 0.0f, 10.0f, 3.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("gain", "Ganancia", 0.0f, 24.0f, 0.0f, [] (float v) { return "+" + juce::String (v, 1) + " dB"; }));
        l.add (fmt ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        return l;
    }

    int presetCount() const override { return 5; }
    juce::String presetName (int i) const override
    {
        static const char* names[5] = { "Inicial", "Voz suave", "Voz al frente", "Bus de coros", "Paralelo gordo" };
        return names[juce::jlimit (0, 4, i)];
    }
    void applyPreset (int i) override
    {
        struct P { float in, thr, atk, rel, body, hpf, tube, gain, mix; bool aut; };
        static const P ps[5] = {
            { 0.0f, 10.0f, 3.0f, 5.0f, 0.0f,   0.0f, 3.0f, 0.0f, 100.0f, false },
            { 0.0f, 14.0f, 2.0f, 6.0f, 3.0f,  80.0f, 3.0f, 3.0f, 100.0f, false },
            { 3.0f, 22.0f, 6.0f, 7.0f, 4.0f, 100.0f, 5.0f, 5.0f, 100.0f, false },
            { 0.0f, 16.0f, 4.0f, 4.0f, 6.0f, 120.0f, 4.0f, 3.0f,  85.0f, false },
            { 6.0f, 32.0f, 8.0f, 8.0f, 2.0f,  60.0f, 7.0f, 8.0f,  45.0f, true } };
        const auto& p = ps[juce::jlimit (0, 4, i)];
        setParam ("in", p.in); setParam ("thr", p.thr); setParam ("atk", p.atk); setParam ("rel", p.rel);
        setParam ("body", p.body); setParam ("hpf", p.hpf); setParam ("tube", p.tube); setParam ("gain", p.gain);
        setParam ("mix", p.mix); setParam ("auto", p.aut ? 1.0f : 0.0f);
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        hp.reset(); ls.reset();
        env = 0.0f; gr = 0.0f; dcIn[0] = dcIn[1] = dcOut[0] = dcOut[1] = 0.0f;
        lastHpf = lastBody = -1.0f;
        grDb.store (0.0f);
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        if (get ("on") < 0.5f)
        {
            gr *= 0.5f;
            grDb.store (gr);
            outPk.store (buf.getMagnitude (0, 0, n));
            return;
        }

        const float hpf = get ("hpf"), body = get ("body");
        if (hpf != lastHpf || body != lastBody)
        {
            const double fmax = sampleRate * 0.45;
            hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, juce::jlimit (20.0, fmax, (double) juce::jmax (20.0f, hpf)), 0.707));
            ls.setCoefficients (juce::IIRCoefficients::makeLowShelf (sampleRate, 180.0, 0.6, (double) juce::Decibels::decibelsToGain (-1.5f * body)));
            lastHpf = hpf; lastBody = body;
        }
        const bool useHp = hpf >= 20.0f, useLs = body > 0.01f;

        const float inG  = juce::Decibels::decibelsToGain (get ("in"));
        const float thrDb = -get ("thr");
        const float atkMs = 30.0f * std::pow (0.5f / 30.0f, get ("atk") / 10.0f);     // 30 ms (lento) .. 0.5 ms (rapido)
        const float relMs = 1500.0f * std::pow (50.0f / 1500.0f, get ("rel") / 10.0f); // 1.5 s (lento) .. 50 ms (rapido)
        const float aA = std::exp (-1.0f / (atkMs * 0.001f * (float) sampleRate));
        const float aR = std::exp (-1.0f / (relMs * 0.001f * (float) sampleRate));
        const float aE = std::exp (-1.0f / (0.002f * (float) sampleRate));
        const float tube = get ("tube") / 10.0f;
        const float drive = 1.0f + tube * 3.0f;
        const float norm = 1.0f / std::tanh (drive);
        const bool autoG = get ("auto") > 0.5f;
        float makeDb = get ("gain");
        if (autoG) makeDb += -get ("in") + get ("thr") * 0.3f;
        const float outG = juce::Decibels::decibelsToGain (makeDb);
        const float mix = get ("mix") * 0.01f;
        const float knee = 6.0f;
        const float dcA = 0.9995f;

        float pk = 0.0f, maxGr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dry[2] = { buf.getSample (0, i), nch > 1 ? buf.getSample (1, i) : buf.getSample (0, i) };
            float x[2] = { dry[0] * inG, dry[1] * inG };

            // deteccion
            float sc = 0.5f * (x[0] + x[1]);
            if (useHp) sc = hp.processSingleSampleRaw (sc);
            if (useLs) sc = ls.processSingleSampleRaw (sc);
            const float a = std::abs (sc);
            env = a > env ? a : aE * env + (1.0f - aE) * a;
            const float lvl = juce::Decibels::gainToDecibels (env, -90.0f);

            // ratio que crece con la presion (de 2:1 a 10:1)
            const float over = lvl - thrDb;
            float target = 0.0f;
            if (over > -knee * 0.5f)
            {
                const float o = juce::jmax (0.0f, over);
                const float ratio = juce::jmin (10.0f, 2.0f + o * 0.25f);
                if (over < knee * 0.5f)
                {
                    const float k = over + knee * 0.5f;
                    target = (1.0f - 1.0f / ratio) * k * k / (2.0f * knee);
                }
                else target = (1.0f - 1.0f / ratio) * over;
            }
            gr = target > gr ? aA * gr + (1.0f - aA) * target : aR * gr + (1.0f - aR) * target;
            maxGr = juce::jmax (maxGr, gr);
            const float g = juce::Decibels::decibelsToGain (-gr);

            for (int c = 0; c < 2; ++c)
            {
                float y = x[c] * g;
                if (tube > 0.001f)
                {
                    // valvula: saturacion suave con un poco de asimetria (armonicos pares) y quitar DC
                    const float s = std::tanh ((y + 0.08f * tube * y * y) * drive) * norm;
                    y = y + (s - y) * tube;
                    const float o = y - dcIn[c] + dcA * dcOut[c];
                    dcIn[c] = y; dcOut[c] = o; y = o;
                }
                y *= outG;
                const float out = dry[c] * (1.0f - mix) + y * mix;
                if (c < nch) buf.setSample (c, i, out);
                pk = juce::jmax (pk, std::abs (out));
            }
        }
        grDb.store (maxGr);
        outPk.store (pk);
    }

private:
    double sampleRate = 44100.0;
    juce::IIRFilter hp, ls;
    float env = 0.0f, gr = 0.0f, lastHpf = -1.0f, lastBody = -1.0f;
    float dcIn[2] {}, dcOut[2] {};
};
