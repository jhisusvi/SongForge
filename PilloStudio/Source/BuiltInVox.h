#pragma once
// Pillo Voz Pro y Pillo Vocal FX (se incluye dentro de namespace builtin desde BuiltIn.h, despues de BuiltInVerb.h).
//   Pillo Voz Pro:  canal de voz en 4 modulos con estilos: DINAMICA (puerta, compresor con color, de-esser),
//                   TONO (graves, medios, agudos, aire, corte de graves y agudos), ESPACIO (reverb y delay con ducking)
//                   y EFECTOS (coro, doble, ensanchar, flanger, radio, lo-fi) antes o despues del espacio.
//   Pillo Vocal FX: modulacion + delay (con envio a la reverb) + reverb, con FX Duck.

namespace vox
{
    // seguidor de nivel
    struct Env
    {
        float v = 0.0f, a = 0.0f, r = 0.0f;
        void set (double sr, float atkMs, float relMs)
        {
            a = std::exp (-1.0f / (atkMs * 0.001f * (float) sr));
            r = std::exp (-1.0f / (relMs * 0.001f * (float) sr));
        }
        float tick (float x) { x = std::abs (x); v = x > v ? a * v + (1.0f - a) * x : r * v + (1.0f - r) * x; return v; }
    };

    // linea de retardo estereo con lectura fraccional
    struct Line
    {
        std::vector<float> b[2];
        int size = 0, w = 0;
        void prepare (double sr, double sec) { size = (int) (sr * sec) + 8; b[0].assign ((size_t) size, 0.0f); b[1] = b[0]; w = 0; }
        void push (float l, float r) { b[0][(size_t) w] = l; b[1][(size_t) w] = r; w = (w + 1) % size; }
        float read (int c, double d) const
        {
            d = juce::jlimit (1.0, (double) size - 3.0, d);
            double rp = (double) w - d;
            while (rp < 0.0) rp += size;
            const int i0 = (int) rp % size, i1 = (i0 + 1) % size;
            const float fr = (float) (rp - std::floor (rp));
            return b[(size_t) c][(size_t) i0] * (1.0f - fr) + b[(size_t) c][(size_t) i1] * fr;
        }
    };

    // Efectos de modulacion para voz
    struct ModFx
    {
        static juce::StringArray names() { return { "Coro", "Doble", "Ensanchar", "Flanger", "Radio", "Lo-Fi" }; }
        Line line;
        double sr = 44100.0, ph = 0.0;
        float fb = 0.0f, hold[2] {}, lpS[2] {};
        int holdCnt = 0;
        juce::IIRFilter bp[2];
        void prepare (double s)
        {
            sr = s; line.prepare (s, 0.12); ph = 0.0; fb = 0.0f; holdCnt = 0;
            for (auto& f : bp) { f.reset(); f.setCoefficients (juce::IIRCoefficients::makeBandPass (s, 1000.0, 0.8)); }
            hold[0] = hold[1] = lpS[0] = lpS[1] = 0.0f;
        }
        // procesa en el sitio; amount 0..1
        void process (float* L, float* R, int n, int type, float amount)
        {
            if (amount <= 0.0001f) { for (int i = 0; i < n; ++i) line.push (L[i], R[i]); return; }
            const double ms = sr * 0.001;
            for (int i = 0; i < n; ++i)
            {
                ph += 1.0 / sr; if (ph > 1000.0) ph -= 1000.0;
                const float xl = L[i], xr = R[i];
                float wl = 0.0f, wr = 0.0f;
                switch (type)
                {
                    case 1:   // doble: dos tomas mas, una a cada lado, con un poco de deriva
                        line.push (xl, xr);
                        wl = line.read (0, (22.0 + 3.0 * std::sin (2.0 * kPi * 0.13 * ph)) * ms);
                        wr = line.read (1, (31.0 + 4.0 * std::sin (2.0 * kPi * 0.17 * ph + 1.0)) * ms);
                        L[i] = xl + amount * wl * 0.8f; R[i] = xr + amount * wr * 0.8f;
                        break;
                    case 2:   // ensanchar: retardos cortos opuestos (efecto Haas)
                        line.push (xl, xr);
                        wl = line.read (1, 9.0 * ms); wr = line.read (0, 13.0 * ms);
                        L[i] = xl + amount * 0.6f * wl - amount * 0.25f * wr;
                        R[i] = xr + amount * 0.6f * wr - amount * 0.25f * wl;
                        break;
                    case 3:   // flanger
                    {
                        const double d = (1.0 + 2.0 * (1.0 + std::sin (2.0 * kPi * 0.25 * ph))) * ms;
                        const double d2 = (1.0 + 2.0 * (1.0 + std::cos (2.0 * kPi * 0.25 * ph))) * ms;
                        line.push (xl + fb * 0.6f, xr + fb * 0.6f);
                        wl = line.read (0, d); wr = line.read (1, d2);
                        fb = 0.5f * (wl + wr);
                        L[i] = xl * (1.0f - amount * 0.5f) + wl * amount * 0.7f; R[i] = xr * (1.0f - amount * 0.5f) + wr * amount * 0.7f;
                        break;
                    }
                    case 4:   // radio: banda estrecha y saturada
                    {
                        line.push (xl, xr);
                        const float yl = std::tanh (bp[0].processSingleSampleRaw (xl) * 4.0f) * 0.5f;
                        const float yr = std::tanh (bp[1].processSingleSampleRaw (xr) * 4.0f) * 0.5f;
                        L[i] = xl + (yl - xl) * amount; R[i] = xr + (yr - xr) * amount;
                        break;
                    }
                    case 5:   // lo-fi: menos bits y menos muestras
                    {
                        line.push (xl, xr);
                        if (--holdCnt <= 0) { holdCnt = juce::jmax (1, (int) (sr / 9000.0)); hold[0] = xl; hold[1] = xr; }
                        for (int c = 0; c < 2; ++c)
                        {
                            const float q = std::round (hold[c] * 24.0f) / 24.0f;
                            lpS[c] += 0.35f * (q - lpS[c]);
                        }
                        L[i] = xl + (lpS[0] - xl) * amount; R[i] = xr + (lpS[1] - xr) * amount;
                        break;
                    }
                    default:  // coro: tres voces moduladas
                    {
                        line.push (xl, xr);
                        for (int v = 0; v < 3; ++v)
                        {
                            const double base = 14.0 + 4.0 * v, rate = 0.6 + 0.2 * v;
                            wl += line.read (0, (base + 3.0 * std::sin (2.0 * kPi * rate * ph + v)) * ms);
                            wr += line.read (1, (base + 3.0 * std::cos (2.0 * kPi * rate * ph + v)) * ms);
                        }
                        L[i] = xl + amount * wl * 0.33f; R[i] = xr + amount * wr * 0.33f;
                        break;
                    }
                }
            }
        }
    };

    // Delay para voz: devuelve solo lo mojado
    struct Echo
    {
        static juce::StringArray names() { return { "Cinta de estudio", juce::String::fromUTF8 ("Anal\xc3\xb3gico"), "Digital", "Slap" }; }
        Line line;
        double sr = 44100.0, ph = 0.0, tSm = 0.0;
        float hp[2] {}, lp[2] {};
        void prepare (double s) { sr = s; line.prepare (s, 3.0); ph = 0.0; tSm = 0.0; hp[0] = hp[1] = lp[0] = lp[1] = 0.0f; }
        // width: 0 mono, 1 estereo, 2 ping-pong
        void process (const float* inL, const float* inR, float* outL, float* outR, int n, double timeSec, float fb, int style, int width, float mod)
        {
            static const float lpHz[4] = { 6500.0f, 3800.0f, 16000.0f, 5000.0f };
            static const float wow[4] = { 0.0012f, 0.0016f, 0.0f, 0.0006f };
            const float lpA = 1.0f - std::exp (-2.0f * (float) kPi * lpHz[style] / (float) sr);
            const float hpA = 1.0f - std::exp (-2.0f * (float) kPi * 150.0f / (float) sr);
            if (style == 3) { timeSec = 0.095; fb = juce::jmin (fb, 0.15f); }
            const double target = timeSec * sr;
            if (tSm <= 0.0) tSm = target;
            const double depth = (wow[style] + 0.003 * mod) * sr;
            for (int i = 0; i < n; ++i)
            {
                tSm += (target - tSm) * 0.0005;
                ph += 0.6 / sr; if (ph > 1.0) ph -= 1.0;
                const double m = std::sin (2.0 * kPi * ph) * depth;
                float d[2] = { line.read (0, tSm + m), line.read (1, tSm - m + (width == 1 ? tSm * 0.5 : 0.0)) };
                for (int c = 0; c < 2; ++c)
                {
                    lp[c] += lpA * (d[c] - lp[c]);
                    hp[c] += hpA * (lp[c] - hp[c]);
                    float y = lp[c] - hp[c];
                    if (style == 0) y = std::tanh (y * 1.6f) / 1.6f * 1.15f;
                    if (style == 1) y = y / (1.0f + std::abs (y)) * 1.3f;
                    d[c] = y;
                }
                const float mono = 0.5f * (inL[i] + inR[i]);
                if (width == 2) line.push (mono + fb * d[1], fb * d[0]);
                else if (width == 0) line.push (mono + fb * 0.5f * (d[0] + d[1]), mono + fb * 0.5f * (d[0] + d[1]));
                else line.push (inL[i] + fb * d[0], inR[i] + fb * d[1]);
                outL[i] = d[0]; outR[i] = d[1];
            }
        }
    };

    inline double noteSeconds (int idx)
    {
        static const float beats[7] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 1.0f / 3.0f };
        return beats[juce::jlimit (0, 6, idx)] * 60.0 / juce::jmax (40.0, hostBpm().load());
    }
    inline juce::StringArray noteNames() { return { "1/16", "1/8", "1/8 punto", "1/4", "1/4 punto", "1/2", "1/8 tresillo" }; }

    // reverb interna (la de Pillo Reverb) usada solo como cola
    struct InnerVerb
    {
        PilloReverb r;
        juce::AudioBuffer<float> buf;
        juce::MidiBuffer midi;
        float last[4] { -1, -1, -1, -1 };
        void prepare (double sr, int block)
        {
            r.setPlayConfigDetails (2, 2, sr, block);
            r.prepareToPlay (sr, block);
            r.setParam ("mix", 100.0f);
            buf.setSize (2, juce::jmax (16, block));
        }
        void set (int algo, float decay, float preMs, float hf)
        {
            const float cur[4] = { (float) algo, decay, preMs, hf };
            if (cur[0] != last[0]) r.setParam ("algo", (float) algo);
            if (cur[1] != last[1]) r.setParam ("decay", decay);
            if (cur[2] != last[2]) r.setParam ("pre", preMs);
            if (cur[3] != last[3]) r.setParam ("hf", hf);
            for (int k = 0; k < 4; ++k) last[k] = cur[k];
        }
        // entra 'in' y sale solo la cola en 'buf'
        void process (const float* inL, const float* inR, int n)
        {
            if (buf.getNumSamples() < n) buf.setSize (2, n, false, false, true);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
            view.copyFrom (0, 0, inL, n);
            view.copyFrom (1, 0, inR, n);
            r.processBlock (view, midi);
        }
    };
}

//==============================================================================
class PilloVozPro : public Base
{
public:
    std::atomic<float> inPk { 0.0f }, outPk { 0.0f }, gateLv { 0.0f }, grDb { 0.0f }, dsDb { 0.0f }, revPk { 0.0f }, dlyPk { 0.0f };

    PilloVozPro() : Base ("pillo:vozpro", "Pillo Voz Pro", false,
                          BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                          layout()) {}

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 8.0; }

    static juce::StringArray dynStyles()   { return { "Limpio", juce::String::fromUTF8 ("V\xc3\xa1lvula"), "FET", juce::String::fromUTF8 ("V\xc3\xa1lvula + FET"), juce::String::fromUTF8 ("\xc3\x93ptico") }; }
    static juce::StringArray toneStyles()  { return { "Natural", "Claro", juce::String::fromUTF8 ("C\xc3\xa1lido"), "Brillante", "Al frente" }; }
    static juce::StringArray spaceStyles() { return { "Sala", "Placa", "Vibrante", "Oscura", "Corta", "Grande", "Iglesia", "Ambiente" }; }

    static Layout layout()
    {
        Layout l;
        auto db = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
        auto pc = [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; };
        l.add (bparam ("dynOn", "Dinamica activa", true));
        l.add (cparam ("dynStyle", "Estilo dinamica", dynStyles(), 3));
        l.add (fmt ("gate", "Puerta", -80.0f, -20.0f, -80.0f, [] (float v) { return v <= -79.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " dB"; }));
        l.add (fmt ("comp", "Compresion", 0.0f, 100.0f, 45.0f, pc));
        l.add (fmt ("color", "Color", 0.0f, 200.0f, 100.0f, pc));
        l.add (fmt ("deess", "De-esser", 0.0f, 100.0f, 35.0f, pc));
        l.add (fmt ("dsFocus", "Foco de-esser", 2000.0f, 12000.0f, 6000.0f, [] (float v) { return juce::String (v / 1000.0f, 1) + " kHz"; }));
        l.add (fmt ("dynTrim", "Nivel dinamica", -12.0f, 12.0f, 0.0f, db));
        l.add (bparam ("toneOn", "Tono activo", true));
        l.add (cparam ("toneStyle", "Estilo tono", toneStyles(), 1));
        l.add (fmt ("low", "Graves", -12.0f, 12.0f, 0.0f, db));
        l.add (fmt ("mid", "Medios", -12.0f, 12.0f, 0.0f, db));
        l.add (fmt ("high", "Agudos", -12.0f, 12.0f, 0.0f, db));
        l.add (fmt ("air", "Aire", -12.0f, 12.0f, 2.0f, db));
        l.add (fmt ("hp", "Corte graves", 20.0f, 500.0f, 90.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " Hz"; }));
        l.add (fmt ("lp", "Corte agudos", 2000.0f, 20000.0f, 20000.0f, [] (float v) { return v >= 19900.0f ? juce::String ("Off") : juce::String (v / 1000.0f, 1) + " kHz"; }));
        l.add (fmt ("toneTrim", "Nivel tono", -12.0f, 12.0f, 0.0f, db));
        l.add (bparam ("spaceOn", "Espacio activo", true));
        l.add (cparam ("spaceStyle", "Estilo espacio", spaceStyles(), 2));
        l.add (fmt ("reverb", "Reverb", 0.0f, 100.0f, 25.0f, pc));
        l.add (fmt ("time", "Duracion", 0.3f, 8.0f, 2.4f, [] (float v) { return juce::String (v, 1) + " s"; }));
        l.add (fmt ("delay", "Delay", 0.0f, 100.0f, 15.0f, pc));
        l.add (cparam ("rate", "Tiempo delay", vox::noteNames(), 1));
        l.add (fmt ("vDuck", "Ducking reverb", 0.0f, 100.0f, 25.0f, pc));
        l.add (fmt ("dDuck", "Ducking delay", 0.0f, 100.0f, 40.0f, pc));
        l.add (fmt ("spaceTrim", "Nivel espacio", -12.0f, 12.0f, 0.0f, db));
        l.add (bparam ("sfxOn", "Efectos activos", false));
        l.add (cparam ("sfxStyle", "Estilo efectos", vox::ModFx::names(), 0));
        l.add (fmt ("sfx", "Efectos", 0.0f, 100.0f, 50.0f, pc));
        l.add (cparam ("route", "Ruta efectos", juce::StringArray ("Antes del espacio", juce::String::fromUTF8 ("Despu\xc3\xa9s del espacio")), 0));
        l.add (fmt ("sfxTrim", "Nivel efectos", -12.0f, 12.0f, 0.0f, db));
        l.add (fmt ("in", "Entrada", -24.0f, 24.0f, 0.0f, db));
        l.add (fmt ("out", "Salida", -24.0f, 24.0f, 0.0f, db));
        return l;
    }

    int presetCount() const override { return 6; }
    juce::String presetName (int i) const override
    {
        static const char* n[6] = { "Voz principal ancha", "Voz al frente seca", "Rap con presencia", "Balada con espacio", "Coros de fondo", "Voz de radio" };
        return n[juce::jlimit (0, 5, i)];
    }
    void applyPreset (int i) override
    {
        struct P { int ds; float comp, color, deess; int ts; float low, mid, high, air; int ss; float rev, time, dly; int rate; bool sfxOn; int sfxS; float sfx; };
        static const P ps[6] = {
            { 3, 50, 116, 40, 1,  0,  0, 1, 3, 2, 22, 3.7f, 18, 1, true, 2, 60 },
            { 2, 60, 120, 45, 4,  1, 1, 2, 2, 4, 8, 0.8f, 5, 1, false, 0, 0 },
            { 2, 70, 140, 50, 4,  1, 1.5f, 1.5f, 2, 4, 6, 0.6f, 10, 1, true, 1, 35 },
            { 1, 40, 90, 35, 2,  1, 0, 0, 2, 0, 35, 4.5f, 20, 3, true, 0, 30 },
            { 4, 55, 100, 50, 1, -3, -1, 0, 3, 5, 40, 3.0f, 15, 4, true, 0, 70 },
            { 2, 70, 160, 30, 0, -6, 3, -4, -6, 4, 5, 0.5f, 0, 1, true, 4, 90 } };
        const auto& p = ps[juce::jlimit (0, 5, i)];
        setParam ("dynStyle", (float) p.ds); setParam ("comp", p.comp); setParam ("color", p.color); setParam ("deess", p.deess);
        setParam ("toneStyle", (float) p.ts); setParam ("low", p.low); setParam ("mid", p.mid); setParam ("high", p.high); setParam ("air", p.air);
        setParam ("spaceStyle", (float) p.ss); setParam ("reverb", p.rev); setParam ("time", p.time); setParam ("delay", p.dly); setParam ("rate", (float) p.rate);
        setParam ("sfxOn", p.sfxOn ? 1.0f : 0.0f); setParam ("sfxStyle", (float) p.sfxS); setParam ("sfx", p.sfx);
    }

    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        verb.prepare (sr, block);
        echo.prepare (sr);
        mod.prepare (sr);
        gateEnv.set (sr, 1.0f, 120.0f); compEnv.set (sr, 5.0f, 150.0f); dsEnv.set (sr, 0.5f, 60.0f); duckEnv.set (sr, 5.0f, 300.0f);
        gateG = 1.0f; gr = 0.0f;
        for (auto& f : flt) f.reset();
        for (auto& f : dsHp) f.reset();
        for (auto& v : last) v = -999.0f;
        tmp.setSize (6, juce::jmax (16, block));
        dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        if (tmp.getNumSamples() < n) tmp.setSize (6, n, false, false, true);
        float* L = buf.getWritePointer (0);
        float* R = nch > 1 ? buf.getWritePointer (1) : tmp.getWritePointer (5);
        if (nch == 1) juce::FloatVectorOperations::copy (R, L, n);

        const float inG = juce::Decibels::decibelsToGain (get ("in"));
        float pkIn = 0.0f, lvGate = 0.0f;
        for (int i = 0; i < n; ++i) { L[i] *= inG; R[i] *= inG; pkIn = juce::jmax (pkIn, std::abs (L[i]), std::abs (R[i])); }

        // ---------- DINAMICA ----------
        float maxGr = 0.0f, maxDs = 0.0f;
        if (get ("dynOn") > 0.5f)
        {
            const int style = juce::jlimit (0, 4, (int) get ("dynStyle"));
            const float gateThr = get ("gate");
            const float comp = get ("comp") * 0.01f, color = get ("color") * 0.01f, deess = get ("deess") * 0.01f;
            const float focus = get ("dsFocus"), trim = juce::Decibels::decibelsToGain (get ("dynTrim"));
            if (focus != last[0]) { for (auto& f : dsHp) f.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, juce::jmin ((double) focus * 0.7, sampleRate * 0.45), 0.7)); last[0] = focus; }
            static const float ratios[5] = { 3.0f, 2.5f, 6.0f, 4.0f, 3.0f }, atkMs[5] = { 5, 12, 0.5f, 3, 15 }, relMs[5] = { 120, 250, 80, 150, 400 };
            compEnv.set (sampleRate, atkMs[style], relMs[style]);
            const float thr = -6.0f - 30.0f * comp, ratio = ratios[style];
            const float makeup = juce::Decibels::decibelsToGain (15.0f * comp * (1.0f - 1.0f / ratio) * 0.55f);
            const float gateRel = std::exp (-1.0f / (0.08f * (float) sampleRate));
            for (int i = 0; i < n; ++i)
            {
                const float lv = juce::jmax (std::abs (L[i]), std::abs (R[i]));
                // puerta
                if (gateThr > -79.5f)
                {
                    const float e = gateEnv.tick (lv);
                    lvGate = juce::jmax (lvGate, e);
                    const float target = juce::Decibels::gainToDecibels (e, -100.0f) > gateThr ? 1.0f : 0.0f;
                    gateG = target > gateG ? juce::jmin (1.0f, gateG + 0.01f) : gateRel * gateG;
                    L[i] *= gateG; R[i] *= gateG;
                }
                // compresor
                const float e = compEnv.tick (lv * gateG);
                const float over = juce::Decibels::gainToDecibels (e, -100.0f) - thr;
                gr = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
                maxGr = juce::jmax (maxGr, gr);
                const float g = juce::Decibels::decibelsToGain (-gr) * makeup;
                for (auto* p : { L, R })
                {
                    float v = p[i] * g;
                    if (color > 0.01f && style > 0)
                    {
                        const float drv = 1.0f + color * (style == 2 ? 2.0f : 1.2f);
                        const float asym = (style == 1 || style == 3) ? 0.15f * color : 0.0f;
                        v = v + (std::tanh ((v + asym * v * v) * drv) / drv * 1.1f - v) * juce::jmin (1.0f, color);
                    }
                    p[i] = v;
                }
                // de-esser: baja solo la parte aguda cuando hay eses
                if (deess > 0.01f)
                {
                    const float hl = dsHp[0].processSingleSampleRaw (L[i]), hr = dsHp[1].processSingleSampleRaw (R[i]);
                    const float de = dsEnv.tick (juce::jmax (std::abs (hl), std::abs (hr)));
                    const float ov = juce::Decibels::gainToDecibels (de, -100.0f) - (-30.0f + 18.0f * (1.0f - deess));
                    const float red = ov > 0.0f ? juce::jmin (12.0f, ov * 0.7f) : 0.0f;
                    maxDs = juce::jmax (maxDs, red);
                    const float k = juce::Decibels::decibelsToGain (-red) - 1.0f;
                    L[i] += hl * k; R[i] += hr * k;
                }
                // quitar la continua que deja el color
                for (int c = 0; c < 2; ++c)
                {
                    float* p = c == 0 ? L : R;
                    const float o = p[i] - dcx[c] + 0.9995f * dcy[c]; dcx[c] = p[i]; dcy[c] = o;
                    p[i] = o * trim;
                }
            }
        }

        // ---------- TONO ----------
        if (get ("toneOn") > 0.5f)
        {
            static const float base[5][4] = { { 0, 0, 0, 0 }, { -1, -0.5f, 1, 2 }, { 1.5f, 0.5f, -1, -1 }, { -1, 0, 2, 3.5f }, { -1.5f, 1.5f, 2, 1 } };
            const int st = juce::jlimit (0, 4, (int) get ("toneStyle"));
            const float cur[7] = { (float) st, get ("low"), get ("mid"), get ("high"), get ("air"), get ("hp"), get ("lp") };
            bool ch = false;
            for (int k = 0; k < 7; ++k) if (cur[k] != last[1 + k]) { ch = true; last[1 + k] = cur[k]; }
            if (ch)
            {
                const double fmax = sampleRate * 0.45;
                const auto c0 = juce::IIRCoefficients::makeHighPass (sampleRate, (double) cur[5], 0.71);
                const auto c1 = juce::IIRCoefficients::makeLowShelf (sampleRate, 120.0, 0.7, juce::Decibels::decibelsToGain (cur[1] + base[st][0]));
                const auto c2 = juce::IIRCoefficients::makePeakFilter (sampleRate, 1000.0, 0.8, juce::Decibels::decibelsToGain (cur[2] + base[st][1]));
                const auto c3 = juce::IIRCoefficients::makePeakFilter (sampleRate, juce::jmin (4500.0, fmax), 0.8, juce::Decibels::decibelsToGain (cur[3] + base[st][2]));
                const auto c4 = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (12000.0, fmax), 0.7, juce::Decibels::decibelsToGain (cur[4] + base[st][3]));
                const auto c5 = juce::IIRCoefficients::makeLowPass (sampleRate, juce::jmin ((double) cur[6], fmax), 0.71);
                const juce::IIRCoefficients cs[6] = { c0, c1, c2, c3, c4, c5 };
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 6; ++k) flt[c * 6 + k].setCoefficients (cs[k]);
            }
            const bool useLp = cur[6] < 19900.0f, useHp = cur[5] > 21.0f;
            const float trim = juce::Decibels::decibelsToGain (get ("toneTrim"));
            for (int c = 0; c < 2; ++c)
            {
                float* p = c == 0 ? L : R;
                if (useHp) flt[c * 6].processSamples (p, n);
                for (int k = 1; k <= 4; ++k) flt[c * 6 + k].processSamples (p, n);
                if (useLp) flt[c * 6 + 5].processSamples (p, n);
                juce::FloatVectorOperations::multiply (p, trim, n);
            }
        }

        const bool sfxOn = get ("sfxOn") > 0.5f;
        const int sfxStyle = juce::jlimit (0, 5, (int) get ("sfxStyle"));
        const float sfxAmt = get ("sfx") * 0.01f, sfxTrim = juce::Decibels::decibelsToGain (get ("sfxTrim"));
        const bool post = (int) get ("route") == 1;
        auto runSfx = [&]
        {
            if (! sfxOn) { mod.process (L, R, n, sfxStyle, 0.0f); return; }
            mod.process (L, R, n, sfxStyle, sfxAmt);
            juce::FloatVectorOperations::multiply (L, sfxTrim, n);
            juce::FloatVectorOperations::multiply (R, sfxTrim, n);
        };
        if (! post) runSfx();

        // ---------- ESPACIO ----------
        float pkRev = 0.0f, pkDly = 0.0f;
        if (get ("spaceOn") > 0.5f)
        {
            const int st = juce::jlimit (0, 7, (int) get ("spaceStyle"));
            static const int algo[8] = { 4, 2, 0, 0, 3, 0, 1, 5 };
            static const float hf[8] = { 9000, 12000, 14000, 4500, 10000, 9000, 6000, 11000 };
            static const float pre[8] = { 10, 25, 30, 20, 5, 40, 30, 0 };
            verb.set (algo[st], get ("time"), pre[st], hf[st]);
            verb.process (L, R, n);
            float* dl = tmp.getWritePointer (0);
            float* dr = tmp.getWritePointer (1);
            echo.process (L, R, dl, dr, n, vox::noteSeconds ((int) get ("rate")), 0.35f, st == 3 ? 1 : 0, 2, 0.2f);
            const float rv = get ("reverb") * 0.01f, dv = get ("delay") * 0.01f;
            const float vd = get ("vDuck") * 0.01f, dd = get ("dDuck") * 0.01f;
            const float trim = juce::Decibels::decibelsToGain (get ("spaceTrim"));
            auto* wl = verb.buf.getReadPointer (0);
            auto* wr = verb.buf.getReadPointer (1);
            for (int i = 0; i < n; ++i)
            {
                const float e = juce::jlimit (0.0f, 1.0f, duckEnv.tick (juce::jmax (std::abs (L[i]), std::abs (R[i]))) * 4.0f);
                const float gv = rv * 1.4f * (1.0f - vd * e), gd = dv * (1.0f - dd * e);
                const float rl = wl[i] * gv, rr = wr[i] * gv, el = dl[i] * gd, er = dr[i] * gd;
                pkRev = juce::jmax (pkRev, std::abs (rl), std::abs (rr));
                pkDly = juce::jmax (pkDly, std::abs (el), std::abs (er));
                L[i] = (L[i] + rl + el) * trim;
                R[i] = (R[i] + rr + er) * trim;
            }
        }
        if (post) runSfx();

        const float outG = juce::Decibels::decibelsToGain (get ("out"));
        float pkOut = 0.0f;
        for (int i = 0; i < n; ++i) { L[i] *= outG; R[i] *= outG; pkOut = juce::jmax (pkOut, std::abs (L[i]), std::abs (R[i])); }
        inPk.store (pkIn); outPk.store (pkOut); gateLv.store (lvGate > 0.0f ? lvGate : pkIn); grDb.store (maxGr); dsDb.store (maxDs);
        revPk.store (pkRev); dlyPk.store (pkDly);
    }

private:
    double sampleRate = 44100.0;
    vox::InnerVerb verb;
    vox::Echo echo;
    vox::ModFx mod;
    vox::Env gateEnv, compEnv, dsEnv, duckEnv;
    float gateG = 1.0f, gr = 0.0f, last[10] {}, dcx[2] {}, dcy[2] {};
    juce::IIRFilter flt[12], dsHp[2];
    juce::AudioBuffer<float> tmp;
};

//==============================================================================
namespace vox
{
    // Cambio de tono por dos lecturas que se cruzan (como un pedal de octava)
    struct Shifter
    {
        Line line;
        double sr = 44100.0, phase = 0.0;
        void prepare (double s) { sr = s; line.prepare (s, 0.25); phase = 0.0; }
        void process (float* L, float* R, int n, float semis, float windowMs)
        {
            const double ratio = std::pow (2.0, (double) semis / 12.0);
            const double win = juce::jmax (8.0, (double) windowMs * 0.001 * sr);
            for (int i = 0; i < n; ++i)
            {
                line.push (L[i], R[i]);
                phase += (1.0 - ratio) / win;
                while (phase < 0.0) phase += 1.0;
                while (phase >= 1.0) phase -= 1.0;
                const double p2 = std::fmod (phase + 0.5, 1.0);
                const float w1 = (float) std::sin (kPi * phase), w2 = (float) std::sin (kPi * p2);
                const double d1 = 2.0 + phase * win, d2 = 2.0 + p2 * win;
                L[i] = line.read (0, d1) * w1 * w1 + line.read (0, d2) * w2 * w2;
                R[i] = line.read (1, d1) * w1 * w1 + line.read (1, d2) * w2 * w2;
            }
        }
    };

    // Afinador: el de Pillo Tune por dentro
    struct InnerTune
    {
        AutoTune t;
        juce::AudioBuffer<float> buf;
        juce::MidiBuffer midi;
        Line dry;
        void prepare (double sr, int block)
        {
            t.setPlayConfigDetails (2, 2, sr, block);
            t.prepareToPlay (sr, block);
            buf.setSize (2, juce::jmax (16, block));
            dry.prepare (sr, 0.25);
        }
    };
}

class PilloVocalFx : public Base
{
public:
    std::atomic<float> inPk { 0.0f }, outPk { 0.0f }, fxPk { 0.0f }, anaPk { 0.0f }, grDb { 0.0f }, dsDb { 0.0f };
    std::atomic<float> hist[96];            // nivel de la voz (para el dibujo de Dinamica)
    std::atomic<float> histGr[96];
    std::atomic<int> histW { 0 };

    PilloVocalFx() : Base ("pillo:vocalfx", "Pillo Vocal FX", false,
                           BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                           layout())
    {
        for (auto& h : hist) h = 0.0f;
        for (auto& h : histGr) h = 0.0f;
    }

    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override { return 8.0; }
    static juce::StringArray revTypes() { return { "Placa", "Sala", "Cuarto", "Hall", "Iglesia" }; }
    static juce::StringArray anaTypes() { return { "Vintage", "Moderno", "Cinta", juce::String::fromUTF8 ("V\xc3\xa1lvula") }; }
    static juce::StringArray dynTypes() { return { "Enfocada", "Suave", "Agresiva", "Nivelada" }; }
    static juce::StringArray eqTypes()  { return { "Rango completo", "Brillante", juce::String::fromUTF8 ("C\xc3\xa1lida"), "Al frente" }; }
    float detectedMidi() const { return tune.t.detMidi.load(); }
    int targetPc() const { return tune.t.targetPc.load(); }
    AutoTune& tuner() { return tune.t; }

    static Layout layout()
    {
        Layout l;
        auto db = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
        auto pc = [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; };
        auto pcs = [] (float v) { return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + " %"; };
        l.add (fmt ("in", "Entrada", -24.0f, 24.0f, 0.0f, db));
        l.add (fmt ("out", "Salida", -24.0f, 24.0f, 0.0f, db));
        // seccion 1: afinador y cambio de tono
        l.add (bparam ("tuneOn", "Afinador activo", false));
        l.add (cparam ("key", "Nota", juce::StringArray ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"), 0));
        l.add (cparam ("scale", "Escala", juce::StringArray ("Cromatica", "Mayor", "Menor"), 1));
        l.add (bparam ("keyFind", "Buscar tono", false));
        l.add (fmt ("speed", "Velocidad", 0.0f, 100.0f, 60.0f, pc));
        l.add (fmt ("depth", "Profundidad", 0.0f, 100.0f, 100.0f, pc));
        static const char* nids[12] = { "kn0", "kn1", "kn2", "kn3", "kn4", "kn5", "kn6", "kn7", "kn8", "kn9", "kn10", "kn11" };
        for (int i = 0; i < 12; ++i) l.add (bparam (nids[i], noteName (i), true));
        l.add (bparam ("shiftOn", "Cambio de tono activo", false));
        l.add (fmt ("pitch", "Tono", -12.0f, 12.0f, 0.0f, [] (float v) { return (v > 0.005f ? "+" : "") + juce::String (v, 2); }));
        l.add (fmt ("formant", "Formante", -12.0f, 12.0f, 0.0f, [] (float v) { return (v > 0.005f ? "+" : "") + juce::String (v, 2); }));
        l.add (cparam ("shiftMode", "Modo", juce::StringArray ("En vivo", "Mezcla"), 1));
        l.add (fmt ("shiftMix", "Mezcla cambio de tono", 0.0f, 100.0f, 100.0f, pc));
        // seccion 2: analogico, dinamica y EQ
        l.add (bparam ("anaOn", "Analogico activo", true));
        l.add (cparam ("anaType", "Tipo analogico", anaTypes(), 0));
        l.add (bparam ("solid", "Estado solido", false));
        l.add (fmt ("acolor", "Color", -100.0f, 100.0f, 0.0f, pcs));
        l.add (fmt ("sat", "Saturar", 0.0f, 100.0f, 20.0f, pc));
        l.add (bparam ("dynOn", "Dinamica activa", true));
        l.add (cparam ("dynType", "Tipo dinamica", dynTypes(), 0));
        l.add (fmt ("gate", "Puerta", -80.0f, -20.0f, -80.0f, [] (float v) { return v <= -79.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " dB"; }));
        l.add (fmt ("deess", "De-esser", 0.0f, 100.0f, 30.0f, pc));
        l.add (fmt ("comp", "Comprimir", 0.0f, 100.0f, 40.0f, pc));
        l.add (cparam ("order", "Orden", juce::StringArray (juce::String::fromUTF8 ("DIN \xe2\x86\x92 EQ"), juce::String::fromUTF8 ("EQ \xe2\x86\x92 DIN")), 0));
        l.add (bparam ("eqOn", "EQ activo", true));
        l.add (cparam ("eqType", "Tipo EQ", eqTypes(), 0));
        l.add (fmt ("eqGain", "Ganancia EQ", -12.0f, 12.0f, 0.0f, db));
        l.add (fmt ("eqScale", "Escala EQ", 0.0f, 200.0f, 100.0f, pc));
        l.add (fmt ("mud", "Barro", -100.0f, 100.0f, 0.0f, pcs));
        l.add (fmt ("highs", "Agudos", -100.0f, 100.0f, 0.0f, pcs));
        l.add (fmt ("air", "Aire", -100.0f, 100.0f, 0.0f, pcs));
        // seccion 3: modulacion, delay y reverb
        l.add (bparam ("modOn", "Modulacion activa", true));
        l.add (cparam ("modType", "Modulacion", vox::ModFx::names(), 1));
        l.add (fmt ("blend", "Blend", 0.0f, 100.0f, 40.0f, pc));
        l.add (bparam ("dlyOn", "Delay activo", true));
        l.add (cparam ("dlyType", "Tipo de delay", vox::Echo::names(), 0));
        l.add (cparam ("dlyTime", "Tiempo", vox::noteNames(), 2));
        l.add (cparam ("width", "Ancho", juce::StringArray ("Mono", juce::String::fromUTF8 ("Est\xc3\xa9reo"), "Ping-Pong"), 1));
        l.add (fmt ("fb", "Repeticiones", 0.0f, 95.0f, 30.0f, pc));
        l.add (fmt ("dlyMod", "Mod delay", 0.0f, 100.0f, 0.0f, pc));
        l.add (fmt ("dlyMix", "Mezcla delay", 0.0f, 100.0f, 20.0f, pc));
        l.add (fmt ("send", "Envio a reverb", 0.0f, 100.0f, 30.0f, pc));
        l.add (fmt ("duck", "FX Duck", 0.0f, 100.0f, 35.0f, pc));
        l.add (bparam ("revOn", "Reverb activa", true));
        l.add (cparam ("revType", "Tipo de reverb", revTypes(), 0));
        l.add (fmt ("pre", "Predelay", 0.0f, 200.0f, 85.0f, [] (float v) { return juce::String (v, 1) + " ms"; }));
        l.add (fmt ("decay", "Duracion", 0.3f, 8.0f, 2.2f, [] (float v) { return juce::String (v, 1) + " s"; }));
        l.add (fmt ("revMod", "Mod reverb", 0.0f, 100.0f, 0.0f, pc));
        l.add (fmt ("revMix", "Mezcla reverb", 0.0f, 100.0f, 22.0f, pc));
        return l;
    }

    int presetCount() const override { return 6; }
    juce::String presetName (int i) const override
    {
        static const char* n[6] = { "Voz topline", "Voz con placa", "Doble y eco", "Ancho de coro", "Balada grande", "Rap seco con slap" };
        return n[juce::jlimit (0, 5, i)];
    }
    void applyPreset (int i) override
    {
        if (i == 0)
        {
            setParam ("tuneOn", 1.0f); setParam ("speed", 55.0f); setParam ("comp", 45.0f); setParam ("sat", 25.0f); setParam ("air", 40.0f);
            setParam ("highs", 20.0f); setParam ("mud", -30.0f);
        }
        static const float p[6][10] = { // modType blend dlyType dlyTime width fb dlyMix revType decay revMix
            { 1, 25, 0, 2, 2, 25, 14, 0, 2.0f, 18 },
            { 1, 20, 0, 2, 1, 25, 12, 0, 2.0f, 22 }, { 1, 45, 0, 3, 2, 35, 22, 0, 1.8f, 15 }, { 0, 55, 1, 2, 1, 30, 18, 1, 2.6f, 25 },
            { 0, 25, 0, 3, 2, 40, 22, 3, 4.5f, 32 }, { 2, 30, 3, 1, 1, 10, 25, 2, 0.6f, 8 } };
        const auto& v = p[juce::jlimit (0, 5, i)];
        const char* ids[10] = { "modType", "blend", "dlyType", "dlyTime", "width", "fb", "dlyMix", "revType", "decay", "revMix" };
        for (int k = 0; k < 10; ++k) setParam (ids[k], v[k]);
    }

    void prepareToPlay (double sr, int block) override
    {
        sampleRate = sr;
        mod.prepare (sr); echo.prepare (sr); verb.prepare (sr, block); shifter.prepare (sr); tune.prepare (sr, block);
        duckEnv.set (sr, 5.0f, 300.0f); compEnv.set (sr, 5.0f, 150.0f); gateEnv.set (sr, 1.0f, 120.0f); dsEnv.set (sr, 0.5f, 60.0f);
        tmp.setSize (6, juce::jmax (16, block));
        for (auto& f : eqF) f.reset();
        for (auto& f : dsHp) f.reset();
        for (auto& f : fmt2) f.reset();
        for (auto& v : last) v = -999.0f;
        gateG = 1.0f; dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0.0f; tapeLp[0] = tapeLp[1] = 0.0f;
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
        if (nch < 1) return;
        if (tmp.getNumSamples() < n) tmp.setSize (6, n, false, false, true);
        float* L = buf.getWritePointer (0);
        float* R = nch > 1 ? buf.getWritePointer (1) : tmp.getWritePointer (4);
        if (nch == 1) juce::FloatVectorOperations::copy (R, L, n);
        const float inG = juce::Decibels::decibelsToGain (get ("in"));
        float pkIn = 0.0f;
        for (int i = 0; i < n; ++i) { L[i] *= inG; R[i] *= inG; pkIn = juce::jmax (pkIn, std::abs (L[i]), std::abs (R[i])); }

        // ---------- 1. AFINADOR ----------
        if (get ("tuneOn") > 0.5f)
        {
            auto& t = tune.t;
            const float cur[4] = { get ("speed"), get ("key"), get ("scale"), get ("keyFind") };
            if (cur[0] != last[20]) t.setParam ("retune", cur[0] * 0.01f);
            if (cur[1] != last[21]) t.setParam ("root", cur[1]);
            if (cur[2] != last[22]) t.setParam ("scale", cur[2]);
            if (cur[3] != last[23]) t.setParam ("follow", cur[3]);
            for (int k = 0; k < 4; ++k) last[20 + k] = cur[k];
            static const char* nids[12] = { "kn0", "kn1", "kn2", "kn3", "kn4", "kn5", "kn6", "kn7", "kn8", "kn9", "kn10", "kn11" };
            static const char* tids[12] = { "n0", "n1", "n2", "n3", "n4", "n5", "n6", "n7", "n8", "n9", "n10", "n11" };
            for (int k = 0; k < 12; ++k) { const float v = get (nids[k]); if (v != last[24 + k]) { t.setParam (tids[k], v); last[24 + k] = v; } }
            if (tune.buf.getNumSamples() < n) tune.buf.setSize (2, n, false, false, true);
            juce::AudioBuffer<float> view (tune.buf.getArrayOfWritePointers(), 2, n);
            view.copyFrom (0, 0, L, n); view.copyFrom (1, 0, R, n);
            t.processBlock (view, tune.midi);
            const float depth = get ("depth") * 0.01f;
            const double lat = (double) t.getLatencySamples();
            for (int i = 0; i < n; ++i)
            {
                tune.dry.push (L[i], R[i]);
                const float dl = tune.dry.read (0, juce::jmax (1.0, lat)), dr = tune.dry.read (1, juce::jmax (1.0, lat));
                L[i] = dl + (view.getSample (0, i) - dl) * depth;
                R[i] = dr + (view.getSample (1, i) - dr) * depth;
            }
        }

        // ---------- 1. CAMBIO DE TONO ----------
        if (get ("shiftOn") > 0.5f)
        {
            float* sl = tmp.getWritePointer (2);
            float* sr2 = tmp.getWritePointer (3);
            juce::FloatVectorOperations::copy (sl, L, n);
            juce::FloatVectorOperations::copy (sr2, R, n);
            const float pitch = get ("pitch"), formant = get ("formant");
            shifter.process (sl, sr2, n, pitch, (int) get ("shiftMode") == 0 ? 25.0f : 60.0f);
            // formante (aproximado): mueve el color de la voz sin cambiar la nota
            const float fcur = formant - pitch * 0.35f;
            if (fcur != last[40])
            {
                last[40] = fcur;
                const double fmax = sampleRate * 0.45;
                const auto c1 = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (2200.0, fmax), 0.6, juce::Decibels::decibelsToGain (fcur * 0.9f));
                const auto c2 = juce::IIRCoefficients::makeLowShelf (sampleRate, 350.0, 0.6, juce::Decibels::decibelsToGain (-fcur * 0.5f));
                fmt2[0].setCoefficients (c1); fmt2[1].setCoefficients (c1); fmt2[2].setCoefficients (c2); fmt2[3].setCoefficients (c2);
            }
            if (std::abs (fcur) > 0.01f)
            {
                fmt2[0].processSamples (sl, n); fmt2[2].processSamples (sl, n);
                fmt2[1].processSamples (sr2, n); fmt2[3].processSamples (sr2, n);
            }
            const float m = get ("shiftMix") * 0.01f;
            for (int i = 0; i < n; ++i) { L[i] += (sl[i] - L[i]) * m; R[i] += (sr2[i] - R[i]) * m; }
        }

        // ---------- 2. ANALOGICO ----------
        float pkAna = 0.0f;
        if (get ("anaOn") > 0.5f)
        {
            const int type = juce::jlimit (0, 3, (int) get ("anaType"));
            const bool solid = get ("solid") > 0.5f;
            const float colorV = get ("acolor") * 0.01f, sat = get ("sat") * 0.01f;
            const float drive = 1.0f + sat * (type == 1 ? 4.0f : 2.5f);
            const float asym = (type == 0 || type == 3) ? 0.12f + (type == 3 ? 0.15f : 0.0f) : 0.0f;
            const float tapeA = type == 2 ? 1.0f - std::exp (-2.0f * (float) kPi * 9000.0f / (float) sampleRate) : 1.0f;
            const float tilt = colorV;   // -1 mas oscuro, +1 mas brillante (inclinacion simple)
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    float* p = c == 0 ? L : R;
                    float x = p[i];
                    // inclinacion de color: mezcla con una version filtrada
                    tapeLp[c] += tapeA * (x - tapeLp[c]);
                    if (type == 2) x = tapeLp[c];
                    lpTilt[c] += 0.08f * (x - lpTilt[c]);
                    x = x + tilt * 0.5f * (tilt > 0.0f ? (x - lpTilt[c]) : -(x - lpTilt[c]));
                    float y;
                    if (solid) y = juce::jlimit (-1.0f, 1.0f, x * drive * 0.9f) / drive * 1.1f + (std::tanh (x * drive) / drive - x) * 0.3f;
                    else y = std::tanh ((x + asym * x * x) * drive) / drive * (1.0f + 0.15f * sat);
                    const float o = y - dcx[c] + 0.9995f * dcy[c]; dcx[c] = y; dcy[c] = o;
                    p[i] = x + (o - x) * juce::jmin (1.0f, 0.3f + sat);
                    pkAna = juce::jmax (pkAna, std::abs (p[i]));
                }
        }

        // ---------- 2. DINAMICA y EQ (en el orden elegido) ----------
        const bool dynFirst = (int) get ("order") == 0;
        float maxGr = 0.0f, maxDs = 0.0f, blockLv = 0.0f;
        auto runDyn = [&]
        {
            if (get ("dynOn") < 0.5f) return;
            const int type = juce::jlimit (0, 3, (int) get ("dynType"));
            static const float ratios[4] = { 3.0f, 2.0f, 6.0f, 4.0f }, atk[4] = { 4, 15, 1, 8 }, rel[4] = { 120, 300, 80, 600 }, focus[4] = { 6500, 7500, 5500, 6500 };
            compEnv.set (sampleRate, atk[type], rel[type]);
            if (focus[type] != last[41]) { for (auto& f : dsHp) f.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, juce::jmin ((double) focus[type] * 0.7, sampleRate * 0.45), 0.7)); last[41] = focus[type]; }
            const float comp = get ("comp") * 0.01f, deess = get ("deess") * 0.01f, gateThr = get ("gate");
            const float thr = -6.0f - 30.0f * comp, ratio = ratios[type];
            const float makeup = juce::Decibels::decibelsToGain (15.0f * comp * (1.0f - 1.0f / ratio) * 0.55f);
            const float gateRel = std::exp (-1.0f / (0.08f * (float) sampleRate));
            for (int i = 0; i < n; ++i)
            {
                const float lv = juce::jmax (std::abs (L[i]), std::abs (R[i]));
                blockLv = juce::jmax (blockLv, lv);
                if (gateThr > -79.5f)
                {
                    const float e = gateEnv.tick (lv);
                    const float target = juce::Decibels::gainToDecibels (e, -100.0f) > gateThr ? 1.0f : 0.0f;
                    gateG = target > gateG ? juce::jmin (1.0f, gateG + 0.01f) : gateRel * gateG;
                    L[i] *= gateG; R[i] *= gateG;
                }
                const float e = compEnv.tick (lv * gateG);
                const float over = juce::Decibels::gainToDecibels (e, -100.0f) - thr;
                const float gr = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;
                maxGr = juce::jmax (maxGr, gr);
                const float g = juce::Decibels::decibelsToGain (-gr) * makeup;
                L[i] *= g; R[i] *= g;
                if (deess > 0.01f)
                {
                    const float hl = dsHp[0].processSingleSampleRaw (L[i]), hr = dsHp[1].processSingleSampleRaw (R[i]);
                    const float de = dsEnv.tick (juce::jmax (std::abs (hl), std::abs (hr)));
                    const float ov = juce::Decibels::gainToDecibels (de, -100.0f) - (-30.0f + 18.0f * (1.0f - deess));
                    const float red = ov > 0.0f ? juce::jmin (12.0f, ov * 0.7f) : 0.0f;
                    maxDs = juce::jmax (maxDs, red);
                    const float k = juce::Decibels::decibelsToGain (-red) - 1.0f;
                    L[i] += hl * k; R[i] += hr * k;
                }
            }
        };
        auto runEq = [&]
        {
            if (get ("eqOn") < 0.5f) return;
            static const float base[4][3] = { { 0, 0, 0 }, { -1, 2.5f, 3.5f }, { 1.0f, -1.5f, -1.0f }, { -2, 2.0f, 1.0f } };
            const int type = juce::jlimit (0, 3, (int) get ("eqType"));
            const float sc = get ("eqScale") * 0.01f;
            const float cur[5] = { (float) type, sc, get ("mud"), get ("highs"), get ("air") };
            bool ch = false;
            for (int k = 0; k < 5; ++k) if (cur[k] != last[k]) { ch = true; last[k] = cur[k]; }
            if (ch)
            {
                const double fmax = sampleRate * 0.45;
                const auto c0 = juce::IIRCoefficients::makePeakFilter (sampleRate, 320.0, 1.0, juce::Decibels::decibelsToGain ((base[type][0] + cur[2] * 0.06f) * sc));
                const auto c1 = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (4000.0, fmax), 0.7, juce::Decibels::decibelsToGain ((base[type][1] + cur[3] * 0.08f) * sc));
                const auto c2 = juce::IIRCoefficients::makeHighShelf (sampleRate, juce::jmin (12000.0, fmax), 0.7, juce::Decibels::decibelsToGain ((base[type][2] + cur[4] * 0.1f) * sc));
                const auto c3 = juce::IIRCoefficients::makeHighPass (sampleRate, 70.0, 0.71);
                const juce::IIRCoefficients cs[4] = { c3, c0, c1, c2 };
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) eqF[c * 4 + k].setCoefficients (cs[k]);
            }
            const float g = juce::Decibels::decibelsToGain (get ("eqGain"));
            for (int c = 0; c < 2; ++c)
            {
                float* p = c == 0 ? L : R;
                for (int k = 0; k < 4; ++k) eqF[c * 4 + k].processSamples (p, n);
                juce::FloatVectorOperations::multiply (p, g, n);
            }
        };
        if (dynFirst) { runDyn(); runEq(); } else { runEq(); runDyn(); }
        {
            const int w = histW.load();
            hist[w].store (blockLv);
            histGr[w].store (maxGr);
            histW.store ((w + 1) % 96);
        }

        // ---------- 3. MODULACION, DELAY y REVERB ----------
        mod.process (L, R, n, juce::jlimit (0, 5, (int) get ("modType")), get ("modOn") > 0.5f ? get ("blend") * 0.01f : 0.0f);
        float* dl = tmp.getWritePointer (0);
        float* dr = tmp.getWritePointer (1);
        const bool dOn = get ("dlyOn") > 0.5f, rOn = get ("revOn") > 0.5f;
        if (dOn) echo.process (L, R, dl, dr, n, vox::noteSeconds ((int) get ("dlyTime")), get ("fb") * 0.01f, (int) get ("dlyType"), (int) get ("width"), get ("dlyMod") * 0.01f);
        else { juce::FloatVectorOperations::clear (dl, n); juce::FloatVectorOperations::clear (dr, n); }
        float* rl = tmp.getWritePointer (2);
        float* rr = tmp.getWritePointer (3);
        const float send = get ("send") * 0.01f, dMix = get ("dlyMix") * 0.01f;
        if (rOn)
        {
            static const int algo[5] = { 2, 4, 3, 0, 1 };
            const float rm = get ("revMod") * 0.01f;
            verb.set (algo[juce::jlimit (0, 4, (int) get ("revType"))], get ("decay"), get ("pre"), 12000.0f - 5000.0f * rm);
            for (int i = 0; i < n; ++i) { rl[i] = L[i] + dl[i] * dMix * send * 2.0f; rr[i] = R[i] + dr[i] * dMix * send * 2.0f; }
            verb.process (rl, rr, n);
        }
        const float rMix = get ("revMix") * 0.01f, duck = get ("duck") * 0.01f;
        float pkFx = 0.0f, pkOut = 0.0f;
        const float outG = juce::Decibels::decibelsToGain (get ("out"));
        for (int i = 0; i < n; ++i)
        {
            const float e = juce::jlimit (0.0f, 1.0f, duckEnv.tick (juce::jmax (std::abs (L[i]), std::abs (R[i]))) * 4.0f);
            const float gd = 1.0f - duck * e;
            float fl = dl[i] * dMix * gd, fr = dr[i] * dMix * gd;
            if (rOn) { fl += verb.buf.getSample (0, i) * rMix * 1.4f * gd; fr += verb.buf.getSample (1, i) * rMix * 1.4f * gd; }
            pkFx = juce::jmax (pkFx, std::abs (fl), std::abs (fr));
            L[i] = (L[i] + fl) * outG; R[i] = (R[i] + fr) * outG;
            pkOut = juce::jmax (pkOut, std::abs (L[i]), std::abs (R[i]));
        }
        inPk.store (pkIn); outPk.store (pkOut); fxPk.store (pkFx); anaPk.store (pkAna); grDb.store (maxGr); dsDb.store (maxDs);
    }

private:
    double sampleRate = 44100.0;
    vox::ModFx mod;
    vox::Echo echo;
    vox::InnerVerb verb;
    vox::Shifter shifter;
    vox::InnerTune tune;
    vox::Env duckEnv, compEnv, gateEnv, dsEnv;
    juce::IIRFilter eqF[8], dsHp[2], fmt2[4];
    float last[48] {}, gateG = 1.0f, dcx[2] {}, dcy[2] {}, tapeLp[2] {}, lpTilt[2] {};
    juce::AudioBuffer<float> tmp;
};
