#pragma once
// Pillo FET: compresor rapido estilo FET (se incluye dentro de namespace builtin desde BuiltIn.h).
// Umbral fijo: Entrada empuja la senal contra el compresor y Salida recupera el volumen (24 = sin cambio).
// Ataque y Liberacion de 1 (lento) a 7 (rapido), ratios 4, 8, 12, 20 y TODOS (el famoso "todos los botones"),
// medidor de aguja (reduccion, entrada o salida), mezcla en paralelo y caracter Limpio / Clasico.

class PilloFet : public Base
{
public:
    std::atomic<float> grDb { 0.0f }, inPk { 0.0f }, outPk { 0.0f };

    PilloFet() : Base ("pillo:fet", "Pillo FET", false,
                       BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                       layout()) {}

    juce::AudioProcessorEditor* createEditor() override;

    static Layout layout()
    {
        Layout l;
        l.add (fmt ("in", "Entrada", 0.0f, 48.0f, 24.0f, [] (float v) { return juce::String (juce::roundToInt (v)); }));
        l.add (fmt ("out", "Salida", 0.0f, 48.0f, 24.0f, [] (float v) { return juce::String (juce::roundToInt (v)); }));
        l.add (fmt ("atk", "Ataque", 1.0f, 7.0f, 3.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("rel", "Liberacion", 1.0f, 7.0f, 7.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (cparam ("ratio", "Ratio", juce::StringArray ("4", "8", "12", "20", "TODOS"), 0));
        l.add (cparam ("meter", "Medidor", juce::StringArray (juce::String::fromUTF8 ("Reducci\xc3\xb3n"), "Entrada", "Salida"), 0));
        l.add (bparam ("on", "Comp activo", true));
        l.add (bparam ("auto", "Auto ganancia", false));
        l.add (cparam ("char", "Caracter", juce::StringArray ("Limpio", juce::String::fromUTF8 ("Cl\xc3\xa1sico")), 1));
        l.add (fmt ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        return l;
    }

    int presetCount() const override { return 5; }
    juce::String presetName (int i) const override
    {
        static const char* n[5] = { "Inicial", "Voz al frente", "Bateria aplastada", "Bajo firme", "Paralelo TODOS" };
        return n[juce::jlimit (0, 4, i)];
    }
    void applyPreset (int i) override
    {
        static const float p[5][7] = { { 24, 24, 3, 7, 0, 100, 1 }, { 32, 20, 3, 5, 0, 100, 1 }, { 40, 16, 5, 7, 4, 60, 1 },
                                       { 30, 22, 2, 4, 1, 100, 0 }, { 44, 14, 6, 7, 4, 35, 1 } };
        const auto& v = p[juce::jlimit (0, 4, i)];
        setParam ("in", v[0]); setParam ("out", v[1]); setParam ("atk", v[2]); setParam ("rel", v[3]);
        setParam ("ratio", v[4]); setParam ("mix", v[5]); setParam ("char", v[6]);
    }

    void prepareToPlay (double sr, int) override { sampleRate = sr; env = 0.0f; gr = 0.0f; dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0.0f; }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        const bool on = get ("on") > 0.5f;
        const float inDb = get ("in") - 24.0f, outDb = get ("out") - 24.0f;
        const float inG = juce::Decibels::decibelsToGain (inDb);
        float makeDb = outDb;
        const int ratioIdx = juce::jlimit (0, 4, (int) get ("ratio"));
        if (get ("auto") > 0.5f) makeDb += -inDb * 0.7f;
        const float outG = juce::Decibels::decibelsToGain (makeDb);
        static const float ratios[5] = { 4.0f, 8.0f, 12.0f, 20.0f, 30.0f };
        const float ratio = ratios[ratioIdx];
        const bool all = ratioIdx == 4;
        const float thr = all ? -20.0f : -16.0f, knee = ratioIdx == 0 ? 8.0f : 4.0f;
        // ataque: 1 = 0.8 ms ... 7 = 0.02 ms ; liberacion: 1 = 1.1 s ... 7 = 50 ms
        const float atkMs = 0.8f * std::pow (0.02f / 0.8f, (get ("atk") - 1.0f) / 6.0f);
        const float relMs = 1100.0f * std::pow (50.0f / 1100.0f, (get ("rel") - 1.0f) / 6.0f);
        const float aA = std::exp (-1.0f / (atkMs * 0.001f * (float) sampleRate));
        const float aR = std::exp (-1.0f / (relMs * 0.001f * (float) sampleRate));
        const float aRfast = std::exp (-1.0f / (relMs * 0.25f * 0.001f * (float) sampleRate));
        const bool classic = (int) get ("char") == 1;
        const float mix = get ("mix") * 0.01f;
        const float dcA = 0.9995f;

        float pkIn = 0.0f, pkOut = 0.0f, maxGr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dl = buf.getSample (0, i), dr = nch > 1 ? buf.getSample (1, i) : dl;
            float x[2] = { dl * inG, dr * inG };
            pkIn = juce::jmax (pkIn, std::abs (x[0]), std::abs (x[1]));
            float y[2] = { x[0], x[1] };
            if (on)
            {
                const float lv = juce::jmax (std::abs (x[0]), std::abs (x[1]));
                env = lv > env ? aA * env + (1.0f - aA) * lv : lv;           // pico con ataque; la liberacion va en la reduccion
                const float ldb = juce::Decibels::gainToDecibels (env, -100.0f);
                const float over = ldb - thr;
                float target = 0.0f;
                if (over > knee * 0.5f) target = over * (1.0f - 1.0f / ratio);
                else if (over > -knee * 0.5f) { const float k = over + knee * 0.5f; target = (1.0f - 1.0f / ratio) * k * k / (2.0f * knee); }
                if (all) target *= 1.0f + 0.15f * juce::jmin (1.0f, target / 12.0f);   // TODOS: aun mas bruto
                // liberacion en dos tiempos (rapida al principio y luego lenta), como los FET
                if (target > gr) gr = target;
                else gr = (gr - target > 3.0f ? aRfast : aR) * (gr - target) + target;
                maxGr = juce::jmax (maxGr, gr);
                const float g = juce::Decibels::decibelsToGain (-gr);
                for (int c = 0; c < 2; ++c)
                {
                    float v = x[c] * g;
                    if (classic)
                    {
                        // el FET mete armonicos cuando aprieta: mas cuanto mas reduce
                        const float d = 0.6f + 0.06f * gr + (all ? 0.8f : 0.0f);
                        v = std::tanh (v * (1.0f + d) + 0.05f * d * v * v) / (1.0f + d) * (1.0f + 0.3f * d);
                        const float o = v - dcx[c] + dcA * dcy[c]; dcx[c] = v; dcy[c] = o; v = o;
                    }
                    y[c] = v;
                }
            }
            else gr *= 0.9f;
            const float ol = (dl * (1.0f - mix) + y[0] * outG * mix);
            const float orr = (dr * (1.0f - mix) + y[1] * outG * mix);
            buf.setSample (0, i, ol);
            if (nch > 1) buf.setSample (1, i, orr);
            pkOut = juce::jmax (pkOut, std::abs (ol), std::abs (orr));
        }
        grDb.store (maxGr); inPk.store (pkIn); outPk.store (pkOut);
    }

private:
    double sampleRate = 44100.0;
    float env = 0.0f, gr = 0.0f, dcx[2] {}, dcy[2] {};
};
