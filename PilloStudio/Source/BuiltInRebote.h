#pragma once
// Pillo Rebote: delay analogico (se incluye dentro de namespace builtin desde BuiltIn.h).
// Tiempo en ms o por notas (sincronizado al tempo, normal / con punto / tresillo), toque de tempo,
// groove (shuffle <-> swing) y feel (adelantado <-> atrasado), 4 modos (Simple, Doble, Ping-Pong, Ritmo)
// y 6 estilos de color en las repeticiones (Cinta de estudio, Analogico, Digital, Lo-Fi, Radio, Cinta vieja).

class PilloRebote : public Base
{
public:
    std::atomic<float> inPk { 0.0f }, wetPk { 0.0f };

    PilloRebote() : Base ("pillo:rebote", "Pillo Rebote", false,
                          BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                          layout()) {}

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 8.0; }

    static Layout layout()
    {
        Layout l;
        l.add (fmt ("mix", "Mezcla", 0.0f, 100.0f, 30.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (cparam ("tmode", "Modo de tiempo", juce::StringArray ("ms", "Nota", "Con punto", "Tresillo"), 1));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "ms", 1 }, "Tiempo ms",
                   juce::NormalisableRange<float> (1.0f, 2000.0f, 0.0f, 0.4f), 375.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 100.0f ? 1 : 0) + " ms"; })));
        l.add (cparam ("note", "Nota", juce::StringArray ("1/32", "1/16", "1/8", "1/4", "1/2", "1 compas"), 3));
        l.add (fmt ("fb", "Repeticiones", 0.0f, 100.0f, 35.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "lc", 1 }, "Corte graves",
                   juce::NormalisableRange<float> (20.0f, 1500.0f, 0.0f, 0.35f), 120.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v <= 21.0f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; })));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "hc", 1 }, "Corte agudos",
                   juce::NormalisableRange<float> (800.0f, 20000.0f, 0.0f, 0.4f), 7000.0f,
                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19900.0f ? juce::String ("Off") : juce::String (v / 1000.0f, 1) + " kHz"; })));
        l.add (fmt ("groove", "Groove", -100.0f, 100.0f, 0.0f, [] (float v) { const int p = juce::roundToInt (v); return p == 0 ? juce::String ("Recto") : (p < 0 ? "Shuffle " : "Swing ") + juce::String (std::abs (p)); }));
        l.add (fmt ("feel", "Feel", -100.0f, 100.0f, 0.0f, [] (float v) { const int p = juce::roundToInt (v); return p == 0 ? juce::String ("Justo") : (p < 0 ? "Adelantado " : "Atrasado ") + juce::String (std::abs (p)); }));
        l.add (cparam ("mode", "Modo", juce::StringArray ("Simple", "Doble", "Ping-Pong", "Ritmo"), 0));
        l.add (fmt ("sat", "Saturacion", 0.0f, 10.0f, 3.0f, [] (float v) { return juce::String (v, 1); }));
        l.add (fmt ("in", "Entrada", -24.0f, 24.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        l.add (fmt ("out", "Salida", -24.0f, 24.0f, 0.0f, [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }));
        l.add (cparam ("style", "Estilo", juce::StringArray ("Cinta de estudio", juce::String::fromUTF8 ("Anal\xc3\xb3gico"), "Digital", "Lo-Fi", "Radio", "Cinta vieja"), 0));
        return l;
    }

    int presetCount() const override { return 6; }
    juce::String presetName (int i) const override
    {
        static const char* n[6] = { "Eco de voz 1/4", "Slapback", "Ping-Pong con punto", "Doble ancho", "Radio vieja", "Ritmo de tresillos" };
        return n[juce::jlimit (0, 5, i)];
    }
    void applyPreset (int i) override
    {
        // mix tmode ms note fb lc hc groove feel mode sat style
        static const float p[6][12] = {
            { 22, 1, 375, 3, 30, 150, 6000, 0, 0, 0, 3, 0 },  { 25, 0, 95, 3, 8, 200, 5000, 0, 0, 0, 4, 1 },
            { 25, 2, 375, 3, 40, 200, 6500, 0, 0, 2, 2, 0 },  { 30, 1, 375, 2, 25, 150, 8000, 30, 0, 1, 2, 2 },
            { 35, 1, 375, 2, 45, 600, 2500, 0, 20, 0, 6, 4 }, { 25, 3, 375, 2, 35, 150, 6000, 0, 0, 3, 3, 1 } };
        const auto& v = p[juce::jlimit (0, 5, i)];
        const char* ids[12] = { "mix", "tmode", "ms", "note", "fb", "lc", "hc", "groove", "feel", "mode", "sat", "style" };
        for (int k = 0; k < 12; ++k) setParam (ids[k], v[k]);
    }

    // tiempo real en ms (lo usa tambien la pantalla)
    float effectiveMs() const
    {
        const int tm = juce::jlimit (0, 3, (int) get ("tmode"));
        float ms = get ("ms");
        if (tm > 0)
        {
            static const float beats[6] = { 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
            const double bpm = juce::jmax (40.0, hostBpm().load());
            ms = beats[juce::jlimit (0, 5, (int) get ("note"))] * (float) (60000.0 / bpm);
            if (tm == 2) ms *= 1.5f;
            if (tm == 3) ms *= 2.0f / 3.0f;
        }
        ms *= 1.0f + get ("feel") * 0.0004f;                 // feel: hasta un 4 % antes o despues
        return juce::jlimit (1.0f, 2600.0f, ms);
    }

    void prepareToPlay (double sr, int) override
    {
        sampleRate = sr;
        size = (int) (sr * 4.2) + 8;
        for (auto& d : line) d.assign ((size_t) size, 0.0f);
        w = 0; tSm = 0.0; lfo = 0.0; flut = 0.0;
        for (auto& v : hpS) v = 0.0f;
        for (auto& f : lp) f.reset();
        for (auto& f : bp) f.reset();
        crushHold[0] = crushHold[1] = 0.0f; crushCnt = 0;
        lastHc = lastStyle = -1.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1 || line[0].empty()) return;

        const int style = juce::jlimit (0, 5, (int) get ("style")), mode = juce::jlimit (0, 3, (int) get ("mode"));
        static const float styleHc[6] = { 12000, 5000, 20000, 4000, 3000, 6000 };
        static const float wowAmt[6] = { 0.0008f, 0.0012f, 0.0f, 0.0015f, 0.0006f, 0.0035f };
        const float hc = juce::jmin (get ("hc"), styleHc[style]);
        if (hc != lastHc || (float) style != lastStyle)
        {
            const double fmax = sampleRate * 0.45;
            for (auto& f : lp) f.setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, juce::jmin ((double) hc, fmax), 0.707));
            for (auto& f : bp) f.setCoefficients (juce::IIRCoefficients::makeBandPass (sampleRate, 1300.0, 0.7));
            lastHc = hc; lastStyle = (float) style;
        }
        const float lcA = 1.0f - std::exp (-2.0f * (float) kPi * get ("lc") / (float) sampleRate);
        const bool useLc = get ("lc") > 21.0f;
        const double target = (double) effectiveMs() * 0.001 * sampleRate;
        if (tSm <= 0.0) tSm = target;
        const float fb = juce::jmin (0.98f, get ("fb") * 0.01f);
        const float groove = get ("groove") * 0.01f;
        const float drive = 1.0f + get ("sat") * 0.6f, norm = 1.0f / std::tanh (drive);
        const float inG = juce::Decibels::decibelsToGain (get ("in")), outG = juce::Decibels::decibelsToGain (get ("out"));
        const float mix = get ("mix") * 0.01f;
        const double wow = wowAmt[style] * sampleRate;

        auto readAt = [this] (int c, double d)
        {
            double rp = (double) w - d;
            while (rp < 0.0) rp += size;
            const int i0 = (int) rp % size, i1 = (i0 + 1) % size;
            const float fr = (float) (rp - std::floor (rp));
            return line[(size_t) c][(size_t) i0] * (1.0f - fr) + line[(size_t) c][(size_t) i1] * fr;
        };
        auto colour = [&] (int c, float x)
        {
            if (useLc) { hpS[c] += lcA * (x - hpS[c]); x -= hpS[c]; }
            x = lp[c].processSingleSampleRaw (x);
            switch (style)
            {
                case 2:  break;                                                     // digital: limpio
                case 3:  x = std::round (std::tanh (x * drive) * norm * 48.0f) / 48.0f; break;   // lo-fi: pocos bits
                case 4:  x = bp[c].processSingleSampleRaw (x) * 2.2f; x = juce::jlimit (-0.7f, 0.7f, x * drive * 0.6f); break;  // radio
                case 1:  x = x * drive / (1.0f + std::abs (x * drive)) * 1.2f; break;   // analogico (BBD)
                default: x = std::tanh (x * drive) * norm; break;                   // cinta
            }
            return x;
        };

        float pkIn = 0.0f, pkWet = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dl = buf.getSample (0, i), dr = nch > 1 ? buf.getSample (1, i) : dl;
            const float il = dl * inG, ir = dr * inG;
            pkIn = juce::jmax (pkIn, std::abs (dl), std::abs (dr));
            tSm += (target - tSm) * 0.0005;
            lfo += 0.55 / sampleRate; if (lfo > 1.0) lfo -= 1.0;
            flut += 6.3 / sampleRate; if (flut > 1.0) flut -= 1.0;
            const double mod = (std::sin (2.0 * kPi * lfo) + 0.3 * std::sin (2.0 * kPi * flut)) * wow;
            const double T = juce::jlimit (2.0, (double) size - 8.0, tSm + mod);

            float wl = 0.0f, wr = 0.0f;
            switch (mode)
            {
                case 1:   // doble: dos tiempos, el derecho mas largo (groove lo mueve)
                {
                    const double TR = juce::jlimit (2.0, (double) size - 8.0, T * (1.5 + 0.25 * groove));
                    wl = colour (0, readAt (0, T)); wr = colour (1, readAt (1, TR));
                    line[0][(size_t) w] = il + fb * wl; line[1][(size_t) w] = ir + fb * wr;
                    break;
                }
                case 2:   // ping-pong: rebota de un lado a otro (groove = swing entre rebotes)
                {
                    const double TR = juce::jlimit (2.0, (double) size - 8.0, T * (1.0 + 0.33 * groove));
                    wl = colour (0, readAt (0, T)); wr = colour (1, readAt (1, TR));
                    line[0][(size_t) w] = 0.5f * (il + ir) + fb * wr; line[1][(size_t) w] = fb * wl;
                    break;
                }
                case 3:   // ritmo: tres golpes (1, 1.5 y 2 tiempos) y se repite desde el ultimo
                {
                    const float a = readAt (0, T), b = readAt (0, T * (1.5 + 0.2 * groove)), c2 = readAt (0, T * 2.0);
                    wl = colour (0, a + 0.5f * c2); wr = colour (1, 0.7f * b + 0.5f * c2);
                    line[0][(size_t) w] = 0.5f * (il + ir) + fb * 0.8f * c2;
                    line[1][(size_t) w] = 0.0f;
                    break;
                }
                default:  // simple
                    wl = colour (0, readAt (0, T)); wr = colour (1, readAt (1, T));
                    line[0][(size_t) w] = il + fb * wl; line[1][(size_t) w] = ir + fb * wr;
                    break;
            }
            w = (w + 1) % size;
            wl *= outG; wr *= outG;
            pkWet = juce::jmax (pkWet, std::abs (wl), std::abs (wr));
            buf.setSample (0, i, dl * (1.0f - mix * 0.5f) + wl * mix);
            if (nch > 1) buf.setSample (1, i, dr * (1.0f - mix * 0.5f) + wr * mix);
        }
        inPk.store (pkIn); wetPk.store (pkWet);
    }

private:
    double sampleRate = 44100.0, tSm = 0.0, lfo = 0.0, flut = 0.0;
    std::vector<float> line[2];
    int size = 0, w = 0, crushCnt = 0;
    float hpS[2] {}, crushHold[2] {}, lastHc = -1.0f, lastStyle = -1.0f;
    juce::IIRFilter lp[2], bp[2];
};
