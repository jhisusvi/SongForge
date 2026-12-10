#pragma once
// Instrumentos y efectos propios de Pillo Studio (originales, sin muestras comerciales):
//   Pillo Bass     - bajo electrico modelado (cuerda fisica)
//   Pillo Sampler  - sampler: arrastras un audio y lo tocas con el teclado
//   Pillo Synth    - sintetizador polifonico con presets, filtro, LFO, delay y reverb
//   Pillo Tape     - efecto de cinta: saturacion, wow/flutter, ruido
// Son AudioPluginInstance, asi que el motor los trata igual que un VST3.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <complex>
#include <cmath>
#include <map>
#include <memory>
#include <vector>
#include "Theme.h"

namespace builtin
{
    constexpr double kPi = 3.14159265358979323846;
    inline const char* formatName() { return "PilloBuiltIn"; }

    using APVTS = juce::AudioProcessorValueTreeState;
    using Layout = APVTS::ParameterLayout;

    inline std::unique_ptr<juce::RangedAudioParameter> fparam (const char* id, const char* name, float lo, float hi, float def,
                                                                float skew = 1.0f, const char* unit = "")
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (skew > 0.0f ? lo + (hi - lo) * skew : (lo + hi) * 0.5f);
        if (skew <= 0.0f || skew == 1.0f) r = juce::NormalisableRange<float> (lo, hi);
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def,
                                                            juce::AudioParameterFloatAttributes()
                                                                .withLabel (unit)
                                                                .withStringFromValueFunction ([lo, hi] (float v, int)
                                                                {
                                                                    const float span = hi - lo;
                                                                    return juce::String (v, span >= 1000.0f ? 0 : (span >= 60.0f ? 1 : 2));
                                                                }));
    }
    inline std::unique_ptr<juce::RangedAudioParameter> cparam (const char* id, const char* name, juce::StringArray items, int def)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def);
    }
    inline std::unique_ptr<juce::RangedAudioParameter> iparam (const char* id, const char* name, int lo, int hi, int def)
    {
        return std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def);
    }
    inline std::unique_ptr<juce::RangedAudioParameter> bparam (const char* id, const char* name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
    }

    inline std::unique_ptr<juce::RangedAudioParameter> fmt (const char* id, const char* name, float lo, float hi, float def,
                                                            std::function<juce::String (float)> f)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi), def,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([f] (float v, int) { return f (v); }));
    }
    inline std::unique_ptr<juce::RangedAudioParameter> lparam (const char* id, const char* name, int lo, int hi, int def, juce::StringArray labels)
    {
        return std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def,
                                                          juce::AudioParameterIntAttributes().withStringFromValueFunction ([labels, lo] (int v, int)
                                                          { return labels[juce::jlimit (0, labels.size() - 1, v - lo)]; }));
    }
    // parametro centrado (0.5 = sin cambio)
    inline std::unique_ptr<juce::RangedAudioParameter> cent (const char* id, const char* name)
    {
        return fmt (id, name, 0.0f, 1.0f, 0.5f, [] (float v) { const int p = juce::roundToInt ((v - 0.5f) * 200.0f); return (p > 0 ? "+" : "") + juce::String (p) + " %"; });
    }
    inline std::atomic<double>& hostBpm() { static std::atomic<double> b { 120.0 }; return b; }

    // Filtro de estado variable (pasa-bajos de 12 dB), sin retardo en el lazo
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float process (float x, float g, float k)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return v2;
        }
        void reset() { ic1 = ic2 = 0.0f; }
    };
    inline float svfG (double fc, double sr) { return (float) std::tan (kPi * juce::jlimit (10.0, sr * 0.45, fc) / sr); }
    inline float svfK (float res) { return 1.0f / (0.7f + juce::jlimit (0.0f, 1.0f, res) * 11.0f); }


    // Filtro de estado variable con todas las salidas
    struct Svf2
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        void process (float x, float g, float k, float& lp, float& bp, float& hp)
        {
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
        void reset() { ic1 = ic2 = 0.0f; }
    };

    // Delay estereo con 4 modos, filtros en la repeticion y modulacion
    struct StereoDelay
    {
        std::vector<float> b[2];
        int w = 0, size = 0;
        float hp[2] {}, lp[2] {};
        double ph = 0.0;
        void prepare (double sr, double maxSec)
        {
            size = (int) (sr * maxSec) + 8;
            b[0].assign ((size_t) size, 0.0f); b[1] = b[0];
            w = 0; hp[0] = hp[1] = lp[0] = lp[1] = 0.0f; ph = 0.0;
        }
        // type: 0 mono, 1 estereo, 2 cruzado, 3 ping-pong
        void tick (float inL, float inR, float time, float fb, int type, float lpA, float hpA, float modDepth, double modInc, float& wl, float& wr)
        {
            ph += modInc; if (ph >= 1.0) ph -= 1.0;
            const float t = juce::jlimit (1.0f, (float) size - 3.0f, time + modDepth * (float) std::sin (2.0 * 3.14159265358979 * ph));
            float rp = (float) w - t;
            if (rp < 0.0f) rp += (float) size;
            const int i0 = (int) rp % size, i1 = (i0 + 1) % size;
            const float fr = rp - std::floor (rp);
            float d[2];
            for (int c = 0; c < 2; ++c)
            {
                float x = b[c][(size_t) i0] * (1.0f - fr) + b[c][(size_t) i1] * fr;
                lp[c] += lpA * (x - lp[c]);
                hp[c] += hpA * (lp[c] - hp[c]);
                d[c] = lp[c] - hp[c];
            }
            const float m = (inL + inR) * 0.5f;
            float wL, wR;
            switch (type)
            {
                case 0:  wL = wR = m + fb * (d[0] + d[1]) * 0.5f; break;
                case 1:  wL = inL + fb * d[0]; wR = inR + fb * d[1]; break;
                case 2:  wL = inL + fb * d[1]; wR = inR + fb * d[0]; break;
                default: wL = m + fb * d[1]; wR = fb * d[0]; break;
            }
            b[0][(size_t) w] = wL; b[1][(size_t) w] = wR;
            w = (w + 1) % size;
            wl = d[0]; wr = d[1];
        }
    };

    //==========================================================================
    class Editor;

    class Base : public juce::AudioPluginInstance
    {
    public:
        Base (const juce::String& ident, const juce::String& displayName, bool instrument, const BusesProperties& buses, Layout layout)
            : juce::AudioPluginInstance (buses), id (ident), title (displayName), isInst (instrument),
              apvts (*this, nullptr, "PILLO", std::move (layout)) {}

        void fillInPluginDescription (juce::PluginDescription& d) const override
        {
            d.name = title;
            d.descriptiveName = title;
            d.pluginFormatName = formatName();
            d.category = isInst ? "Instrumento" : "Efecto";
            d.manufacturerName = "Pillo Studio";
            d.version = "1.0";
            d.fileOrIdentifier = id;
            d.uniqueId = d.deprecatedUid = id.hashCode();
            d.isInstrument = isInst;
            d.numInputChannels = isInst ? 0 : 2;
            d.numOutputChannels = 2;
        }

        const juce::String getName() const override { return title; }
        bool acceptsMidi() const override { return isInst; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return isInst ? 2.0 : 0.0; }
        bool hasEditor() const override { return true; }
        juce::AudioProcessorEditor* createEditor() override;

        // presets
        virtual int presetCount() const { return 0; }
        virtual juce::String presetName (int) const { return {}; }
        virtual void applyPreset (int) {}
        int getNumPrograms() override { return juce::jmax (1, presetCount()); }
        int getCurrentProgram() override { return currentProgram; }
        void setCurrentProgram (int i) override
        {
            if (presetCount() > 0 && i >= 0 && i < presetCount()) { currentProgram = i; applyPreset (i); }
        }
        const juce::String getProgramName (int i) override { return i < presetCount() ? presetName (i) : juce::String ("Default"); }
        void changeProgramName (int, const juce::String&) override {}

        // carga de audio (solo el sampler)
        virtual bool canLoadFile() const { return false; }
        virtual bool loadFile (const juce::File&) { return false; }
        virtual juce::String fileLabel() const { return {}; }
        virtual std::shared_ptr<const juce::AudioBuffer<float>> thumbnail() const { return nullptr; }
        virtual juce::String extraState() const { return {}; }
        virtual void restoreExtra (const juce::String&) {}

        void getStateInformation (juce::MemoryBlock& dest) override
        {
            auto xml = apvts.copyState().createXml();
            if (xml == nullptr) return;
            xml->setAttribute ("pilloExtra", extraState());
            xml->setAttribute ("pilloProgram", currentProgram);
            copyXmlToBinary (*xml, dest);
        }
        void setStateInformation (const void* data, int size) override
        {
            if (auto xml = getXmlFromBinary (data, size))
            {
                currentProgram = xml->getIntAttribute ("pilloProgram", 0);
                apvts.replaceState (juce::ValueTree::fromXml (*xml));
                restoreExtra (xml->getStringAttribute ("pilloExtra"));
            }
        }

        void setParam (const char* pid, float realValue)
        {
            if (auto* p = apvts.getParameter (pid))
                p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        }
        float get (const char* pid) const { return apvts.getRawParameterValue (pid)->load(); }

        void releaseResources() override {}

        juce::String id, title;
        bool isInst;
        int currentProgram = 0;
        // Ajustes globales que puede imponer un contenedor (Pillo Shape)
        struct Macro { float atk = 1.0f, dec = 1.0f, rel = 1.0f, cut = 1.0f; bool noFx = false; } macro;
        APVTS apvts;
    };

    inline float midiToHz (float note) { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }

    //==========================================================================
    // PILLO TAPE (efecto)
    class Tape : public Base
    {
    public:
        Tape() : Base ("pillo:tape", "Pillo Tape", false,
                       BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withOutput ("Out", juce::AudioChannelSet::stereo(), true),
                       layout()) {}

        static Layout layout()
        {
            Layout l;
            l.add (fparam ("drive", "Saturacion", 0.0f, 30.0f, 8.0f, 0.5f, "dB"));
            l.add (cparam ("speed", "Velocidad", juce::StringArray ("7.5 ips", "15 ips", "30 ips"), 1));
            l.add (fparam ("bump", "Graves cinta", 0.0f, 1.0f, 0.5f));
            l.add (fparam ("wow", "Wow", 0.0f, 1.0f, 0.2f));
            l.add (fparam ("flutter", "Flutter", 0.0f, 1.0f, 0.2f));
            l.add (fparam ("hiss", "Ruido", 0.0f, 1.0f, 0.1f));
            l.add (fparam ("mix", "Mezcla", 0.0f, 1.0f, 1.0f));
            l.add (fparam ("out", "Salida", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
            return l;
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            ring.assign (2, std::vector<float> ((size_t) (sr * 0.05) + 8, 0.0f));
            w = 0; lfoW = lfoF = 0.0; lp1[0] = lp1[1] = lp2[0] = lp2[1] = 0.0f; nz[0] = nz[1] = 0.0f;
            cachedSpeed = -1; cachedBump = -1.0f;
        }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
        {
            juce::ScopedNoDenormals nd;
            const int n = buf.getNumSamples(), nch = juce::jmin (2, buf.getNumChannels());
            if (ring.empty()) return;
            const int speed = (int) get ("speed");
            const float bump = get ("bump");
            if (speed != cachedSpeed || std::abs (bump - cachedBump) > 1.0e-4f)
            {
                cachedSpeed = speed; cachedBump = bump;
                static const double bumpHz[3] = { 50.0, 75.0, 110.0 };
                for (int c = 0; c < 2; ++c)
                    bumpF[c].setCoefficients (juce::IIRCoefficients::makePeakFilter (sampleRate, bumpHz[speed], 0.9, 1.0 + 0.6 * bump));
            }
            static const double lpHz[3] = { 11000.0, 15500.0, 19000.0 };
            const float lpA = 1.0f - std::exp (-2.0f * (float) kPi * (float) lpHz[speed] / (float) sampleRate);
            const float gIn = juce::Decibels::decibelsToGain (get ("drive"));
            const float comp = 1.0f / std::sqrt (gIn);
            const float mix = get ("mix"), gOut = juce::Decibels::decibelsToGain (get ("out"));
            const float wow = get ("wow"), flut = get ("flutter");
            const float hiss = get ("hiss") * juce::Decibels::decibelsToGain (-52.0f);
            const int size = (int) ring[0].size();
            const float baseD = (float) (0.012 * sampleRate);
            const double wowInc = 0.55 / sampleRate, fInc = 8.7 / sampleRate;

            for (int i = 0; i < n; ++i)
            {
                lfoW += wowInc; lfoF += fInc;
                if (lfoW >= 1.0) lfoW -= 1.0;
                if (lfoF >= 1.0) lfoF -= 1.0;
                drift += (rnd.nextFloat() - 0.5f) * 0.002f; drift *= 0.9995f;
                const float mod = wow * 0.0016f * (float) std::sin (2.0 * kPi * lfoW) * (float) sampleRate
                                + flut * (0.0003f * (float) std::sin (2.0 * kPi * lfoF) + 0.0008f * drift) * (float) sampleRate;
                for (int c = 0; c < nch; ++c)
                {
                    float* d = buf.getWritePointer (c);
                    auto& rg = ring[(size_t) c];
                    rg[(size_t) w] = d[i];
                    const float dry = rg[(size_t) ((w - (int) baseD + size) % size)];
                    float pos = (float) w - (baseD + mod);
                    while (pos < 0.0f) pos += (float) size;
                    const int i0 = (int) pos % size, i1 = (i0 + 1) % size;
                    const float fr = pos - std::floor (pos);
                    float x = rg[(size_t) i0] * (1.0f - fr) + rg[(size_t) i1] * fr;
                    x = std::tanh (x * gIn + 0.06f) - std::tanh (0.06f);      // saturacion con algo de asimetria
                    x *= comp;
                    lp1[c] += lpA * (x - lp1[c]);
                    lp2[c] += lpA * (lp1[c] - lp2[c]);
                    x = bumpF[c].processSingleSampleRaw (lp2[c]);
                    const float white = rnd.nextFloat() * 2.0f - 1.0f;
                    x += (white - nz[c]) * hiss;                           // ruido de cinta (agudo)
                    nz[c] = white;
                    d[i] = (dry * (1.0f - mix) + x * mix) * gOut;
                }
                w = (w + 1) % size;
            }
            float pk = 0.0f;
            for (int c = 0; c < nch; ++c) pk = juce::jmax (pk, buf.getMagnitude (c, 0, n));
            const float old = level.load();
            level.store (pk > old ? pk : old * 0.92f);
        }

        juce::AudioProcessorEditor* createEditor() override;
        std::atomic<float> level { 0.0f };

    private:
        double sampleRate = 44100.0, lfoW = 0.0, lfoF = 0.0;
        std::vector<std::vector<float>> ring;
        int w = 0, cachedSpeed = -1;
        float cachedBump = -1.0f, drift = 0.0f;
        float lp1[2] {}, lp2[2] {}, nz[2] {};
        juce::IIRFilter bumpF[2];
        juce::Random rnd;
    };

    //==========================================================================
    // PILLO BASS (instrumento: cuerda modelada, Karplus-Strong)
    class Bass : public Base
    {
    public:
        struct Preset { juce::String name; std::map<std::string, float> values; };

        Bass() : Base ("pillo:bass", "Pillo Bass", true,
                       BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true), layout()) {}

        static Layout layout()
        {
            Layout l;
            l.add (cparam ("style", "Toque", juce::StringArray ("Dedo", "Pua", "Slap"), 0));
            l.add (fparam ("tone", "Brillo", 0.0f, 1.0f, 0.5f));
            l.add (fparam ("pluck", "Punto de ataque", 0.05f, 0.5f, 0.2f));
            l.add (fparam ("decay", "Duracion", 0.3f, 5.0f, 1.8f, 0.4f, "s"));
            l.add (fparam ("vel", "Velocidad", 0.0f, 1.0f, 0.7f));
            l.add (fparam ("noise", "Ruido de dedo", 0.0f, 1.0f, 0.25f));
            l.add (bparam ("mono", "Mono", false));
            l.add (fparam ("sub", "Sub octava", 0.0f, 1.0f, 0.3f));
            l.add (fparam ("drive", "Overdrive", 0.0f, 1.0f, 0.2f));
            l.add (fparam ("comp", "Compresor", 0.0f, 1.0f, 0.3f));
            l.add (fparam ("low", "EQ graves", -12.0f, 12.0f, 2.0f, 0.5f, "dB"));
            l.add (fparam ("eqLoMid", "EQ medio bajo", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
            l.add (fparam ("eqHiMid", "EQ medio alto", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
            l.add (fparam ("eqTreble", "EQ agudos", -12.0f, 12.0f, 0.0f, 0.5f, "dB"));
            l.add (fparam ("chorus", "Chorus", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("dlyMix", "Delay", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("rvbMix", "Reverb", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("vol", "Volumen", -24.0f, 6.0f, -6.0f, 0.5f, "dB"));
            return l;
        }

        static constexpr int numPresets = 15;
        int presetCount() const override { return numPresets; }
        static juce::String presetNameStatic (int i) { return presets()[(size_t) juce::jlimit (0, numPresets - 1, i)].name; }
        juce::String presetName (int i) const override { return presetNameStatic (i); }
        void applyPreset (int i) override
        {
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) rp->setValueNotifyingHost (rp->getDefaultValue());
            for (auto& kv : presets()[(size_t) juce::jlimit (0, numPresets - 1, i)].values) setParam (kv.first.c_str(), kv.second);
        }
        juce::AudioProcessorEditor* createEditor() override;
        // Nota de prueba desde la ventana (se toca en el siguiente bloque de audio)
        void previewNote (int note, bool on)
        {
            const juce::ScopedLock sl (previewLock);
            previewQueue.push_back ({ note, on });
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            for (auto& v : voices) { v.buf.assign ((size_t) (sr / 25.0) + 16, 0.0f); v.active = false; }
            cachedEq[0] = cachedEq[1] = cachedEq[2] = cachedEq[3] = -100.0f;
            delay.prepare (sr, 3.0);
            reverb.setSampleRate (sr); reverb.reset();
            chorusBuf[0].assign ((size_t) (sr * 0.05) + 8, 0.0f); chorusBuf[1] = chorusBuf[0];
            chW = 0; chPh = 0.0; compEnv = 0.0f;
        }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            buf.clear();
            const int n = buf.getNumSamples();
            if (n == 0 || voices[0].buf.empty()) return;
            {
                const juce::ScopedLock sl (previewLock);
                for (auto& q : previewQueue)
                    midi.addEvent (q.second ? juce::MidiMessage::noteOn (1, q.first, 0.85f) : juce::MidiMessage::noteOff (1, q.first), 0);
                previewQueue.clear();
            }
            const float drive = get ("drive"), sub = get ("sub");
            auto* out = buf.getWritePointer (0);

            int pos = 0;
            auto render = [&] (int upTo)
            {
                for (int i = pos; i < upTo; ++i)
                {
                    float s = 0.0f;
                    for (auto& v : voices)
                    {
                        if (! v.active) continue;
                        const int size = (int) v.buf.size();
                        float rp = (float) v.w - v.len;
                        while (rp < 0.0f) rp += (float) size;
                        const int i0 = (int) rp % size, i1 = (i0 + 1) % size;
                        const float fr = rp - std::floor (rp);
                        const float y = v.buf[(size_t) i0] * (1.0f - fr) + v.buf[(size_t) i1] * fr;
                        v.lp += v.lpA * (y - v.lp);
                        v.buf[(size_t) v.w] = v.lp * (v.released ? v.gLoop * 0.90f : v.gLoop);
                        v.w = (v.w + 1) % size;
                        v.amp *= v.released ? 0.9992f : v.ampDecay;
                        v.subPh += v.subInc; if (v.subPh >= 1.0f) v.subPh -= 1.0f;
                        v.subAmp *= v.subDecay;
                        float nz = 0.0f;
                        if (v.noiseAmp > 0.0005f)
                        {
                            v.nlp += 0.25f * ((rnd.nextFloat() * 2.0f - 1.0f) - v.nlp);
                            nz = v.nlp * v.noiseAmp;
                            v.noiseAmp *= v.noiseDecay;
                        }
                        s += (y * v.gain + nz + std::sin (2.0f * (float) kPi * v.subPh) * sub * 0.5f * v.subAmp * v.vel) * v.amp;
                        if (v.amp < 0.0008f || ++v.age > (int) (sampleRate * 12.0)) v.active = false;
                    }
                    if (drive > 0.001f) s = std::tanh (s * (1.0f + drive * 6.0f)) / (1.0f + drive * 1.2f);
                    out[i] = s;
                }
                pos = upTo;
            };

            for (const auto meta : midi)
            {
                render (juce::jlimit (0, n, meta.samplePosition));
                const auto m = meta.getMessage();
                if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getFloatVelocity());
                else if (m.isNoteOff()) { for (auto& v : voices) if (v.active && v.note == m.getNoteNumber() && ! v.released) v.released = true; }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.active = false;
            }
            render (n);

            // compresor
            const float cmp = get ("comp");
            if (cmp > 0.01f)
            {
                const float thr = juce::Decibels::decibelsToGain (-8.0f - cmp * 22.0f), ratio = 2.0f + cmp * 5.0f;
                const float aA = std::exp (-1.0f / (0.004f * (float) sampleRate)), rA = std::exp (-1.0f / (0.12f * (float) sampleRate));
                const float makeup = juce::Decibels::decibelsToGain (cmp * 9.0f);
                for (int i = 0; i < n; ++i)
                {
                    const float a = std::abs (out[i]);
                    compEnv = a > compEnv ? aA * compEnv + (1.0f - aA) * a : rA * compEnv + (1.0f - rA) * a;
                    float g = 1.0f;
                    if (compEnv > thr) g = std::pow (compEnv / thr, 1.0f / ratio - 1.0f);
                    out[i] *= g * makeup;
                }
            }
            // ecualizador de 4 bandas
            const float eq[4] = { get ("low"), get ("eqLoMid"), get ("eqHiMid"), get ("eqTreble") };
            for (int b = 0; b < 4; ++b)
                if (std::abs (eq[b] - cachedEq[b]) > 0.01f)
                {
                    cachedEq[b] = eq[b];
                    const double g = juce::Decibels::decibelsToGain (eq[b]);
                    eqF[b].setCoefficients (b == 0 ? juce::IIRCoefficients::makeLowShelf (sampleRate, 100.0, 0.7, g)
                                          : b == 1 ? juce::IIRCoefficients::makePeakFilter (sampleRate, 450.0, 0.8, g)
                                          : b == 2 ? juce::IIRCoefficients::makePeakFilter (sampleRate, 1800.0, 0.8, g)
                                                   : juce::IIRCoefficients::makeHighShelf (sampleRate, 4500.0, 0.7, g));
                }
            for (int b = 0; b < 4; ++b) eqF[b].processSamples (out, n);

            auto* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : nullptr;
            if (R != nullptr) std::copy (out, out + n, R);
            const float vol = juce::Decibels::decibelsToGain (get ("vol"));
            if (R != nullptr && ! macro.noFx)
            {
                const float ch = get ("chorus"), dm = get ("dlyMix"), rm = get ("rvbMix");
                if (ch > 0.01f)
                {
                    const int size = (int) chorusBuf[0].size();
                    for (int i = 0; i < n; ++i)
                    {
                        chorusBuf[0][(size_t) chW] = out[i];
                        chPh += 0.6 / sampleRate; if (chPh >= 1.0) chPh -= 1.0;
                        const float d1 = (float) ((0.012 + 0.004 * std::sin (2.0 * kPi * chPh)) * sampleRate);
                        const float d2 = (float) ((0.016 + 0.004 * std::sin (2.0 * kPi * (chPh + 0.5))) * sampleRate);
                        auto tap = [&] (float d) { float rp = (float) chW - d; while (rp < 0.0f) rp += (float) size; const int a = (int) rp % size, b2 = (a + 1) % size; const float f = rp - std::floor (rp); return chorusBuf[0][(size_t) a] * (1.0f - f) + chorusBuf[0][(size_t) b2] * f; };
                        out[i] += tap (d1) * ch * 0.7f; R[i] += tap (d2) * ch * 0.7f;
                        chW = (chW + 1) % size;
                    }
                }
                if (dm > 0.01f)
                {
                    const double bpm = juce::jlimit (30.0, 300.0, hostBpm().load());
                    const float time = (float) juce::jmin ((double) delay.size - 4.0, 0.5 * 60.0 / bpm * sampleRate);
                    const float lpA = 1.0f - std::exp (-2.0f * (float) kPi * 3500.0f / (float) sampleRate), hpA = 0.002f;
                    for (int i = 0; i < n; ++i)
                    {
                        float wl, wr;
                        delay.tick (out[i], R[i], time, 0.35f, 3, lpA, hpA, 0.0f, 0.0f, wl, wr);
                        out[i] += wl * dm; R[i] += wr * dm;
                    }
                }
                if (rm > 0.01f)
                {
                    if ((int) rvL.size() < n) { rvL.resize ((size_t) n); rvR.resize ((size_t) n); }
                    std::copy (out, out + n, rvL.begin()); std::copy (R, R + n, rvR.begin());
                    juce::Reverb::Parameters rp;
                    rp.roomSize = 0.45f; rp.damping = 0.6f; rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
                    reverb.setParameters (rp);
                    reverb.processStereo (rvL.data(), rvR.data(), n);
                    for (int i = 0; i < n; ++i) { out[i] += rvL[(size_t) i] * rm * 1.4f; R[i] += rvR[(size_t) i] * rm * 1.4f; }
                }
            }
            buf.applyGain (vol);
        }

    private:
        struct Voice
        {
            std::vector<float> buf;
            int w = 0, note = 0, age = 0;
            float len = 100.0f, lp = 0.0f, lpA = 0.6f, gLoop = 0.99f, amp = 0.0f, ampDecay = 1.0f, gain = 1.0f, vel = 1.0f;
            float subPh = 0.0f, subInc = 0.0f, subAmp = 1.0f, subDecay = 1.0f, noiseAmp = 0.0f, noiseDecay = 0.999f, nlp = 0.0f;
            bool active = false, released = false;
        };
        Voice voices[4];
        int nextVoice = 0;
        juce::CriticalSection previewLock;
        std::vector<std::pair<int, bool>> previewQueue;
        double sampleRate = 44100.0, chPh = 0.0;
        juce::IIRFilter eqF[4];
        float cachedEq[4] { -100.0f, -100.0f, -100.0f, -100.0f };
        float compEnv = 0.0f;
        StereoDelay delay;
        juce::Reverb reverb;
        std::vector<float> rvL, rvR, chorusBuf[2];
        int chW = 0;
        juce::Random rnd;

        static const std::vector<Preset>& presets()
        {
            static const std::vector<Preset> list = []
            {
                static const char* data =
"Dedo calido|style=0;tone=0.4;pluck=0.25;decay=2.2;sub=0.3;drive=0.15;low=3;comp=0.35\n"
"Pua brillante|style=1;tone=0.75;pluck=0.12;decay=1.6;sub=0.1;drive=0.3;low=0;eqHiMid=3;comp=0.4;noise=0.1\n"
"Slap seco|style=2;tone=0.9;pluck=0.08;decay=0.9;sub=0.05;drive=0.4;low=-2;eqLoMid=-3;eqTreble=4;comp=0.55;noise=0.45\n"
"Sub profundo|style=0;tone=0.2;pluck=0.3;decay=3;sub=0.8;drive=0.2;low=5;comp=0.4;noise=0.05\n"
"Motown|style=0;tone=0.12;pluck=0.3;decay=1.4;sub=0.2;drive=0.05;low=4;eqHiMid=-3;eqTreble=-4;comp=0.5;noise=0.15\n"
"Rock overdrive|style=1;tone=0.6;pluck=0.15;decay=1.8;sub=0.15;drive=0.6;low=2;eqLoMid=2;eqHiMid=2;comp=0.5;noise=0.2\n"
"Funk comprimido|style=2;tone=0.8;pluck=0.1;decay=1.1;sub=0.1;drive=0.2;low=1;eqTreble=3;comp=0.75;noise=0.4;chorus=0.1\n"
"Dub mono|style=0;tone=0.15;pluck=0.3;decay=3.5;sub=0.9;drive=0.1;low=6;comp=0.3;mono=1;dlyMix=0.2;noise=0\n"
"Fretless suave|style=0;tone=0.3;pluck=0.35;decay=2.6;sub=0.2;drive=0.05;low=2;eqHiMid=2;chorus=0.35;rvbMix=0.1;comp=0.3;noise=0.1\n"
"Reggae redondo|style=0;tone=0.1;pluck=0.3;decay=2.4;sub=0.5;drive=0.05;low=5;eqHiMid=-4;eqTreble=-6;comp=0.45;noise=0.05\n"
"Trap 808 grave|style=0;tone=0.1;pluck=0.4;decay=4;sub=1;drive=0.35;low=6;comp=0.6;mono=1;noise=0\n"
"Pop limpio|style=1;tone=0.55;pluck=0.15;decay=1.7;sub=0.15;drive=0.1;low=1;eqHiMid=1;comp=0.5;noise=0.1\n"
"Jazz calido|style=0;tone=0.28;pluck=0.3;decay=2.8;sub=0.15;drive=0;low=2;eqHiMid=1;eqTreble=-2;comp=0.2;noise=0.12;rvbMix=0.08\n"
"Metal agresivo|style=1;tone=0.85;pluck=0.06;decay=1.2;sub=0.1;drive=0.8;low=0;eqLoMid=3;eqHiMid=4;comp=0.7;noise=0.25\n"
"Synth bass|style=2;tone=0.5;pluck=0.2;decay=1.5;sub=0.7;drive=0.5;low=4;eqTreble=2;comp=0.6;chorus=0.3;mono=1;noise=0\n";
                std::vector<Preset> out;
                for (auto line : juce::StringArray::fromLines (juce::String (data)))
                {
                    auto parts = juce::StringArray::fromTokens (line, "|", "");
                    if (parts.size() < 2) continue;
                    Preset pr; pr.name = parts[0];
                    for (auto kv : juce::StringArray::fromTokens (parts[1], ";", ""))
                    {
                        const int eq = kv.indexOfChar ('=');
                        if (eq > 0) pr.values[kv.substring (0, eq).toStdString()] = kv.substring (eq + 1).getFloatValue();
                    }
                    out.push_back (std::move (pr));
                }
                return out;
            }();
            return list;
        }

        void noteOn (int note, float velocity)
        {
            if (get ("mono") > 0.5f) for (auto& c : voices) if (c.active) c.released = true;
            Voice* v = nullptr;
            for (auto& c : voices) if (! c.active) { v = &c; break; }
            if (v == nullptr) { v = &voices[nextVoice]; nextVoice = (nextVoice + 1) % 4; }
            const float f = midiToHz ((float) note);
            const int style = (int) get ("style");
            const float tone = juce::jlimit (0.0f, 1.0f, get ("tone") + std::log2 (macro.cut) * 0.08f), velS = get ("vel"), decay = get ("decay") * macro.dec;
            const float pluck = get ("pluck");
            const float vv = 1.0f - velS + velS * velocity;                      // 0..1 segun sensibilidad
            v->note = note; v->vel = vv; v->age = 0; v->released = false; v->active = true; v->lp = 0.0f; v->nlp = 0.0f;
            v->noiseAmp = get ("noise") * (0.15f + 0.85f * vv) * (style == 2 ? 1.6f : 1.0f);
            v->noiseDecay = std::exp (-1.0f / ((float) sampleRate * (style == 2 ? 0.02f : 0.03f)));
            const float styleBright = style == 0 ? 0.0f : (style == 1 ? 0.18f : 0.32f);
            const float bright = juce::jlimit (0.05f, 1.0f, 0.12f + tone * 0.55f + styleBright + vv * 0.12f);
            v->lpA = juce::jlimit (0.30f, 0.97f, 0.40f + tone * 0.45f + styleBright * 0.5f);
            const float lpDelay = (1.0f - v->lpA) / v->lpA;
            const float effDecay = decay * (style == 2 ? 0.55f : 1.0f);
            v->len = juce::jmax (4.0f, (float) sampleRate / f - lpDelay - 0.5f);
            v->gLoop = std::pow (10.0f, -3.0f / (effDecay * f));
            v->gLoop = juce::jmin (v->gLoop, 0.9995f);
            const int N = juce::jmin ((int) v->buf.size() - 2, (int) std::ceil (v->len));
            std::vector<float> ex ((size_t) N);
            float y = 0.0f;
            for (int i = 0; i < N; ++i) { y += bright * ((rnd.nextFloat() * 2.0f - 1.0f) - y); ex[(size_t) i] = y; }
            const int pk = juce::jlimit (1, N - 1, (int) (pluck * (float) N));
            std::fill (v->buf.begin(), v->buf.end(), 0.0f);
            float rms = 0.0f;
            for (int i = 0; i < N; ++i)
            {
                const float s = ex[(size_t) i] - (i >= pk ? ex[(size_t) (i - pk)] : 0.0f);
                v->buf[(size_t) i] = s;
                rms += s * s;
            }
            rms = std::sqrt (rms / (float) N) + 1.0e-6f;
            for (int i = 0; i < N; ++i) v->buf[(size_t) i] *= 0.55f / rms * 0.35f;
            v->w = N % (int) v->buf.size();
            v->amp = 1.0f;
            v->ampDecay = 1.0f;
            v->gain = 0.9f * (0.4f + 0.6f * vv);
            v->subInc = f / (float) sampleRate;
            v->subPh = 0.0f;
            v->subAmp = 1.0f;
            v->subDecay = std::exp (-1.0f / ((float) sampleRate * effDecay * 0.7f));
        }
    };

    //==========================================================================
    // PILLO SAMPLER
    class Sampler : public Base
    {
    public:
        struct Sample { juce::AudioBuffer<float> data; double sr = 44100.0; juce::String name, path; };

        Sampler() : Base ("pillo:sampler", "Pillo Sampler", true,
                          BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true), layout()) {}

        static Layout layout()
        {
            Layout l;
            l.add (iparam ("root", "Nota original", 0, 127, 60));
            l.add (fparam ("tune", "Afinar", -24.0f, 24.0f, 0.0f, 0.5f, "st"));
            l.add (fparam ("fine", "Fino", -100.0f, 100.0f, 0.0f, 0.5f, "ct"));
            l.add (bparam ("keytrack", "Seguir teclado", true));
            l.add (fparam ("start", "Inicio", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("end", "Final", 0.0f, 1.0f, 1.0f));
            l.add (bparam ("loop", "Bucle", false));
            l.add (bparam ("reverse", "Al reves", false));
            l.add (fparam ("attack", "Ataque", 0.001f, 5.0f, 0.002f, 0.1f, "s"));
            l.add (fparam ("decay", "Caida", 0.01f, 5.0f, 0.3f, 0.3f, "s"));
            l.add (fparam ("sustain", "Sostenido", 0.0f, 1.0f, 1.0f));
            l.add (fparam ("release", "Liberacion", 0.005f, 5.0f, 0.15f, 0.3f, "s"));
            l.add (cparam ("fType", "Tipo filtro", juce::StringArray ("LP", "HP", "BP"), 0));
            l.add (fparam ("cutoff", "Filtro", 40.0f, 20000.0f, 20000.0f, 0.15f, "Hz"));
            l.add (fparam ("res", "Resonancia", 0.0f, 1.0f, 0.1f));
            l.add (fparam ("drive", "Saturacion", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("lfoRate", "LFO velocidad", 0.1f, 15.0f, 4.0f, 0.3f, "Hz"));
            l.add (fparam ("lfoPitch", "LFO tono", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("lfoCut", "LFO filtro", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("lfoAmp", "LFO volumen", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("width", "Ancho", 0.0f, 2.0f, 1.0f));
            l.add (fparam ("pan", "Pan", -1.0f, 1.0f, 0.0f));
            l.add (fparam ("vel", "Sens. velocidad", 0.0f, 1.0f, 0.6f));
            l.add (fparam ("gain", "Volumen", -24.0f, 12.0f, 0.0f, 0.5f, "dB"));
            return l;
        }

        bool canLoadFile() const override { return true; }
        bool loadFile (const juce::File& f) override
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr || r->lengthInSamples < 16 || r->sampleRate <= 0.0) return false;
            const int n = (int) std::min<long long> ((long long) r->lengthInSamples, (long long) (r->sampleRate * 90.0));
            auto s = std::make_shared<Sample>();
            s->data.setSize (2, n);
            r->read (&s->data, 0, n, 0, true, true);
            if (r->numChannels == 1) s->data.copyFrom (1, 0, s->data, 0, 0, n);
            s->sr = r->sampleRate;
            s->name = f.getFileName();
            s->path = f.getFullPathName();
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                sample = s;
            }
            return true;
        }
        juce::String fileLabel() const override { auto s = current(); return s ? s->name : juce::String(); }
        std::shared_ptr<const juce::AudioBuffer<float>> thumbnail() const override
        {
            auto s = current();
            if (! s) return nullptr;
            return std::shared_ptr<const juce::AudioBuffer<float>> (s, &s->data);
        }
        juce::String extraState() const override { auto s = current(); return s ? s->path : juce::String(); }
        void restoreExtra (const juce::String& p) override { if (p.isNotEmpty() && juce::File (p).existsAsFile()) loadFile (juce::File (p)); }

        juce::AudioProcessorEditor* createEditor() override;
        void prepareToPlay (double sr, int) override { sampleRate = sr; lfoPh = 0.0; for (auto& v : voices) v.active = false; }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            buf.clear();
            const int n = buf.getNumSamples();
            auto s = current();
            if (! s || n == 0) { midi.clear(); return; }
            const int len = s->data.getNumSamples();
            const double st = juce::jlimit (0.0f, 1.0f, get ("start")) * len;
            double en = juce::jlimit (0.0f, 1.0f, get ("end")) * len;
            if (en < st + 32.0) en = juce::jmin ((double) len, st + 32.0);
            const bool loop = get ("loop") > 0.5f, rev = get ("reverse") > 0.5f, kt = get ("keytrack") > 0.5f;
            const float root = get ("root"), tune = get ("tune") + get ("fine") / 100.0f;
            const float velS = get ("vel"), gain = juce::Decibels::decibelsToGain (get ("gain"));
            const float cutBase = get ("cutoff") * macro.cut, kF = svfK (get ("res"));
            const int fType = (int) get ("fType");
            const float drive = get ("drive"), lfoPitch = get ("lfoPitch"), lfoCut = get ("lfoCut"), lfoAmp = get ("lfoAmp"), lfoRate = get ("lfoRate");
            const float width = get ("width"), panV = get ("pan");
            const float pAng = (panV + 1.0f) * (float) kPi * 0.25f, pL = std::cos (pAng) * 1.41421356f, pR = std::sin (pAng) * 1.41421356f;
            juce::ADSR::Parameters ap;
            ap.attack = get ("attack") * macro.atk; ap.decay = get ("decay") * macro.dec; ap.sustain = get ("sustain"); ap.release = get ("release") * macro.rel;
            auto* L = buf.getWritePointer (0);
            auto* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : nullptr;
            const float* sl = s->data.getReadPointer (0);
            const float* sr = s->data.getReadPointer (1);

            int pos = 0;
            auto render = [&] (int upTo)
            {
                for (int i = pos; i < upTo; ++i)
                {
                    lfoPh += lfoRate / sampleRate; if (lfoPh >= 1.0) lfoPh -= 1.0;
                    const float lfo = (float) std::sin (2.0 * kPi * lfoPh);
                    const float gF = lfoCut > 0.001f ? svfG (cutBase * std::pow (2.0f, lfo * lfoCut * 3.0f), sampleRate) : svfG (cutBase, sampleRate);
                    const double pm = lfoPitch > 0.001f ? std::pow (2.0, (double) (lfo * lfoPitch) * 2.0 / 12.0) : 1.0;
                    const float am = 1.0f - lfoAmp * 0.5f * (1.0f + lfo);
                    float l = 0.0f, r = 0.0f;
                    for (auto& v : voices)
                    {
                        if (! v.active) continue;
                        double p = v.pos;
                        if (p >= en) { if (loop) { p = st + std::fmod (p - st, en - st); v.pos = p; } else { v.env.noteOff(); v.pos = en - 1.0; p = v.pos; v.finished = true; } }
                        const double idx = rev ? (en - 1.0 - (p - st)) : p;
                        const int i0 = juce::jlimit (0, len - 1, (int) idx), i1 = juce::jmin (len - 1, i0 + 1);
                        const float fr = (float) (idx - std::floor (idx));
                        float a = sl[i0] + (sl[i1] - sl[i0]) * fr, b = sr[i0] + (sr[i1] - sr[i0]) * fr;
                        const float e = v.env.getNextSample();
                        if (drive > 0.001f)
                        {
                            const float dg = 1.0f + drive * 5.0f;
                            a = std::tanh (a * dg) / (1.0f + drive * 0.8f); b = std::tanh (b * dg) / (1.0f + drive * 0.8f);
                        }
                        if (cutBase < 19000.0f || lfoCut > 0.001f)
                        {
                            float lp, bp, hp;
                            v.f2[0].process (a, gF, kF, lp, bp, hp); a = fType == 0 ? lp : (fType == 1 ? hp : bp * kF);
                            v.f2[1].process (b, gF, kF, lp, bp, hp); b = fType == 0 ? lp : (fType == 1 ? hp : bp * kF);
                        }
                        const float g = e * v.gain * am;
                        l += a * g; r += b * g;
                        v.pos += v.rate * pm;
                        if (! v.env.isActive()) v.active = false;
                    }
                    const float mid = (l + r) * 0.5f, side = (l - r) * 0.5f * width;
                    l = mid + side; r = mid - side;
                    L[i] = l * gain * pL;
                    if (R) R[i] = r * gain * pR;
                }
                pos = upTo;
            };

            for (const auto meta : midi)
            {
                render (juce::jlimit (0, n, meta.samplePosition));
                const auto m = meta.getMessage();
                if (m.isNoteOn())
                {
                    Voice* v = nullptr;
                    for (auto& c : voices) if (! c.active) { v = &c; break; }
                    if (v == nullptr) { v = &voices[nextVoice]; nextVoice = (nextVoice + 1) % 8; }
                    v->active = true; v->finished = false; v->note = m.getNoteNumber();
                    v->pos = st;
                    const double semis = (kt ? (double) (m.getNoteNumber() - root) : 0.0) + tune;
                    v->rate = std::pow (2.0, semis / 12.0) * s->sr / sampleRate;
                    v->gain = 1.0f - velS + velS * m.getFloatVelocity();
                    v->env.setSampleRate (sampleRate);
                    v->env.setParameters (ap);
                    v->env.noteOn();
                    v->f2[0].reset(); v->f2[1].reset();
                }
                else if (m.isNoteOff())
                {
                    for (auto& c : voices) if (c.active && c.note == m.getNoteNumber()) c.env.noteOff();
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& c : voices) c.active = false;
            }
            render (n);
        }

    private:
        struct Voice { bool active = false, finished = false; int note = 0; double pos = 0.0, rate = 1.0; float gain = 1.0f; juce::ADSR env; Svf2 f2[2]; };
        Voice voices[8];
        int nextVoice = 0;
        double sampleRate = 44100.0, lfoPh = 0.0;
        mutable juce::SpinLock lock;
        std::shared_ptr<Sample> sample;
        std::shared_ptr<Sample> current() const { const juce::SpinLock::ScopedLockType sl (lock); return sample; }
    };

    //==========================================================================
    // PILLO SYNTH (manejo estilo "ROMpler": pantalla de sonidos + modificadores + efectos + arpegiador)
    class Synth : public Base
    {
    public:
        struct Preset { juce::String cat, name; std::map<std::string, float> values; };

        Synth() : Base ("pillo:synth", "Pillo Synth", true,
                        BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true), layout()) {}

        static Layout layout()
        {
            const juce::StringArray waves ("Seno", "Triangulo", "Sierra", "Cuadrada");
            Layout l;
            l.add (cparam ("waveA", "Onda A", waves, 2));
            l.add (cparam ("waveB", "Onda B", waves, 2));
            l.add (fparam ("mixB", "Mezcla B", 0.0f, 1.0f, 0.5f));
            l.add (fparam ("detB", "Desafino B", -50.0f, 50.0f, 8.0f, 0.5f, "ct"));
            l.add (iparam ("semiB", "Semitonos B", -24, 24, 0));
            l.add (fparam ("sub", "Sub", 0.0f, 1.0f, 0.0f));
            l.add (iparam ("unison", "Unisono", 1, 5, 1));
            l.add (fparam ("uniDet", "Abrir unisono", 0.0f, 50.0f, 14.0f, 0.4f, "ct"));
            l.add (fparam ("cutoff", "Filtro", 40.0f, 18000.0f, 8000.0f, 0.2f, "Hz"));
            l.add (fparam ("res", "Resonancia", 0.0f, 1.0f, 0.2f));
            l.add (fparam ("envAmt", "Cantidad env", -1.0f, 1.0f, 0.3f));
            l.add (fparam ("fAtk", "Env filtro atk", 0.001f, 4.0f, 0.001f, 0.1f, "s"));
            l.add (fparam ("fDecay", "Env filtro dec", 0.02f, 3.0f, 0.4f, 0.3f, "s"));
            l.add (fparam ("fSus", "Env filtro sus", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("fRel", "Env filtro rel", 0.01f, 5.0f, 0.3f, 0.3f, "s"));
            l.add (fparam ("key", "Seguir teclado", 0.0f, 1.0f, 0.3f));
            l.add (fparam ("attack", "Ataque", 0.001f, 5.0f, 0.005f, 0.1f, "s"));
            l.add (fparam ("decay", "Caida", 0.01f, 5.0f, 0.4f, 0.3f, "s"));
            l.add (fparam ("sustain", "Sostenido", 0.0f, 1.0f, 0.8f));
            l.add (fparam ("release", "Liberacion", 0.005f, 6.0f, 0.3f, 0.3f, "s"));
            l.add (fparam ("lfoRate", "LFO velocidad", 0.1f, 12.0f, 3.0f, 0.3f, "Hz"));
            l.add (fparam ("lfoCut", "LFO filtro", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("lfoPitch", "LFO vibrato", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("drive", "Saturacion", 0.0f, 1.0f, 0.0f));
            // modificadores (0.5 = sin cambio)
            l.add (bparam ("fmOn", "Filter Mod", true));
            l.add (cent ("fmCut", "Mod cutoff"));  l.add (cent ("fmRes", "Mod res"));  l.add (cent ("fmEnv", "Mod env"));
            l.add (cent ("fmAtk", "Mod f-atk"));   l.add (cent ("fmDec", "Mod f-dec")); l.add (cent ("fmSus", "Mod f-sus")); l.add (cent ("fmRel", "Mod f-rel"));
            l.add (bparam ("amOn", "Amp Mod", true));
            l.add (fparam ("amPan", "Pan", -1.0f, 1.0f, 0.0f));
            l.add (fparam ("amSpike", "Spike", 0.0f, 1.0f, 0.0f));
            l.add (cent ("amSpread", "Spread"));
            l.add (cent ("amAtk", "Mod atk"));  l.add (cent ("amDec", "Mod dec")); l.add (cent ("amSus", "Mod sus")); l.add (cent ("amRel", "Mod rel"));
            // filtro maestro
            l.add (bparam ("mfOn", "Master Filter", false));
            l.add (cparam ("mfType", "Tipo", juce::StringArray ("LP", "HP", "BP", "Notch"), 0));
            l.add (cparam ("mfSlope", "Pendiente", juce::StringArray ("6 dB", "12 dB", "24 dB"), 1));
            l.add (fparam ("mfCut", "MF cutoff", 40.0f, 20000.0f, 8000.0f, 0.2f, "Hz"));
            l.add (fparam ("mfRes", "MF res", 0.0f, 1.0f, 0.2f));
            // delay
            l.add (bparam ("dlyOn", "Delay", true));
            l.add (cparam ("dlyType", "Delay tipo", juce::StringArray ("Mono", "Estereo", "Cruzado", "Ping-pong"), 3));
            l.add (fparam ("dlyTime", "Delay tiempo", 40.0f, 900.0f, 320.0f, 0.3f, "ms"));
            l.add (fparam ("dlyFb", "Delay f-back", 0.0f, 0.9f, 0.35f));
            l.add (fparam ("dlyLo", "Delay lo-cut", 20.0f, 2000.0f, 20.0f, 0.1f, "Hz"));
            l.add (fparam ("dlyHi", "Delay hi-cut", 500.0f, 20000.0f, 12000.0f, 0.3f, "Hz"));
            l.add (fparam ("dlyMix", "Delay mezcla", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("dlyMod", "Delay mod", 0.0f, 1.0f, 0.0f));
            // reverb
            l.add (bparam ("rvbOn", "Reverb", true));
            l.add (cparam ("rvbType", "Reverb tipo", juce::StringArray ("Room", "Hall", "Arena"), 1));
            l.add (fparam ("rvbPre", "Pre-delay", 0.0f, 200.0f, 0.0f, 0.3f, "ms"));
            l.add (fparam ("rvbDec", "Reverb decay", 0.0f, 1.0f, 0.5f));
            l.add (fparam ("rvbLo", "Reverb lo-cut", 20.0f, 1000.0f, 20.0f, 0.1f, "Hz"));
            l.add (fparam ("rvbHi", "Reverb hi-cut", 1000.0f, 20000.0f, 12000.0f, 0.3f, "Hz"));
            l.add (fparam ("rvbMix", "Reverb mezcla", 0.0f, 1.0f, 0.15f));
            // arpegiador
            l.add (bparam ("arpOn", "Arp", false));
            l.add (cparam ("arpRate", "Arp velocidad", juce::StringArray ("1/4", "1/8", "1/16", "1/32"), 2));
            l.add (cparam ("arpMode", "Arp modo", juce::StringArray ("Arriba", "Abajo", "Sube-baja", "Azar"), 0));
            l.add (iparam ("arpOct", "Arp octavas", 1, 3, 1));
            l.add (fparam ("arpGate", "Arp gate", 0.1f, 1.0f, 0.6f));
            l.add (fparam ("vol", "Volumen", -24.0f, 6.0f, -6.0f, 0.5f, "dB"));
            return l;
        }

        int presetCount() const override { return (int) presets().size(); }
        juce::String presetName (int i) const override { return presets()[(size_t) i].name; }
        juce::String presetCat (int i) const { return presets()[(size_t) i].cat; }
        void applyPreset (int i) override
        {
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) rp->setValueNotifyingHost (rp->getDefaultValue());
            for (auto& kv : presets()[(size_t) i].values) setParam (kv.first.c_str(), kv.second);
        }
        juce::AudioProcessorEditor* createEditor() override;

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            for (auto& v : voices) v.active = false;
            delay.prepare (sr, 3.0);
            reverb.setSampleRate (sr);
            reverb.reset();
            const int ps = (int) (sr * 0.25) + 8;
            for (int c = 0; c < 2; ++c) { rvPre[c].assign ((size_t) ps, 0.0f); rvHp[c] = 0.0f; }
            rvW = 0;
            for (auto& st : mf) for (auto& s : st) s.reset();
            mfOne[0] = mfOne[1] = 0.0f;
            lfoPh = 0.0;
            held.clear(); sounding = -1; arpCounter = 0.0; arpIdx = 0;
        }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            buf.clear();
            const int n = buf.getNumSamples();
            if (n == 0 || delay.size == 0) { midi.clear(); return; }
            P p = readParams();
            if (p.arpOn) runArp (midi, n, p);
            else
            {
                if (sounding >= 0) { midi.addEvent (juce::MidiMessage::noteOff (1, sounding), 0); sounding = -1; }
                held.clear();
            }
            auto* L = buf.getWritePointer (0);
            auto* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : L;

            int pos = 0;
            auto render = [&] (int upTo)
            {
                int i = pos;
                while (i < upTo)
                {
                    const int chunk = juce::jmin (16, upTo - i);
                    lfoPh += p.lfoRate * chunk / sampleRate; if (lfoPh >= 1.0) lfoPh -= 1.0;
                    const float lfo = (float) std::sin (2.0 * kPi * lfoPh);
                    for (auto& v : voices)
                        if (v.active) renderVoice (v, p, lfo, L + i, R + i, chunk);
                    i += chunk;
                }
                pos = upTo;
            };

            for (const auto meta : midi)
            {
                render (juce::jlimit (0, n, meta.samplePosition));
                const auto m = meta.getMessage();
                if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getFloatVelocity(), p);
                else if (m.isNoteOff()) { for (auto& v : voices) if (v.active && v.note == m.getNoteNumber() && v.gate) { v.amp.noteOff(); v.fenv.noteOff(); v.gate = false; } }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.active = false;
            }
            render (n);
            if (macro.noFx) { applyPanVol (L, R, n, p); return; }

            // filtro maestro
            if (p.mfOn) masterFilter (L, R, n, p);
            // saturacion
            if (p.drive > 0.001f)
                for (int i = 0; i < n; ++i)
                {
                    L[i] = std::tanh (L[i] * (1.0f + p.drive * 4.0f)) / (1.0f + p.drive * 0.9f);
                    R[i] = std::tanh (R[i] * (1.0f + p.drive * 4.0f)) / (1.0f + p.drive * 0.9f);
                }
            // delay
            if (p.dlyOn && p.dlyMix > 0.001f)
            {
                const float lpA = 1.0f - std::exp (-2.0f * (float) kPi * p.dlyHi / (float) sampleRate);
                const float hpA = 1.0f - std::exp (-2.0f * (float) kPi * p.dlyLo / (float) sampleRate);
                const float time = (float) (p.dlyTime * 0.001 * sampleRate);
                const float md = p.dlyMod * 0.004f * (float) sampleRate;
                const double mi = 0.7 / sampleRate;
                for (int i = 0; i < n; ++i)
                {
                    float wl, wr;
                    delay.tick (L[i], R[i], time, p.dlyFb, p.dlyType, lpA, hpA, md, mi, wl, wr);
                    L[i] += wl * p.dlyMix; R[i] += wr * p.dlyMix;
                }
            }
            // reverb
            if (p.rvbOn && p.rvbMix > 0.001f && buf.getNumChannels() > 1)
            {
                if ((int) rvL.size() < n) { rvL.resize ((size_t) n); rvR.resize ((size_t) n); }
                const int ps = (int) rvPre[0].size();
                const int pd = juce::jlimit (0, ps - 2, (int) (p.rvbPre * 0.001 * sampleRate));
                for (int i = 0; i < n; ++i)
                {
                    rvPre[0][(size_t) rvW] = L[i]; rvPre[1][(size_t) rvW] = R[i];
                    const int rd = (rvW - pd + ps) % ps;
                    rvL[(size_t) i] = rvPre[0][(size_t) rd]; rvR[(size_t) i] = rvPre[1][(size_t) rd];
                    rvW = (rvW + 1) % ps;
                }
                static const float base[3] = { 0.40f, 0.68f, 0.88f };
                juce::Reverb::Parameters rp;
                rp.roomSize = juce::jlimit (0.0f, 0.98f, base[p.rvbType] * 0.6f + p.rvbDec * 0.4f);
                rp.damping = juce::jlimit (0.0f, 1.0f, 1.0f - (p.rvbHi - 1000.0f) / 19000.0f);
                rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
                reverb.setParameters (rp);
                reverb.processStereo (rvL.data(), rvR.data(), n);
                const float hpA = 1.0f - std::exp (-2.0f * (float) kPi * p.rvbLo / (float) sampleRate);
                for (int i = 0; i < n; ++i)
                {
                    rvHp[0] += hpA * (rvL[(size_t) i] - rvHp[0]); rvHp[1] += hpA * (rvR[(size_t) i] - rvHp[1]);
                    L[i] += (rvL[(size_t) i] - rvHp[0]) * p.rvbMix * 1.6f;
                    R[i] += (rvR[(size_t) i] - rvHp[1]) * p.rvbMix * 1.6f;
                }
            }
            applyPanVol (L, R, n, p);
        }

    private:
        struct P
        {
            int waveA, waveB, semiB, unison, mfType, mfSlope, dlyType, rvbType, arpRate, arpMode, arpOct;
            bool mfOn, dlyOn, rvbOn, arpOn;
            float mixB, detB, sub, uniDet, cutoff, res, envAmt, fAtk, fDecay, fSus, fRel, key, lfoCut, lfoPitch, drive;
            float spike, spread, pan, mfCut, mfRes, dlyFb, dlyLo, dlyHi, dlyMix, dlyMod, rvbPre, rvbDec, rvbLo, rvbHi, rvbMix, arpGate, vol;
            double lfoRate, dlyTime;
            juce::ADSR::Parameters amp;
        };
        struct Voice
        {
            bool active = false, gate = false;
            int note = 0;
            float vel = 1.0f, freq = 440.0f;
            double phA[5] {}, phB[5] {}, phSub = 0.0;
            long long age = 0;
            juce::ADSR amp, fenv;
            Svf f[2];
        };
        struct Held { int note; float vel; };

        Voice voices[8];
        int nextVoice = 0;
        double sampleRate = 44100.0, lfoPh = 0.0;
        StereoDelay delay;
        juce::Reverb reverb;
        std::vector<float> rvL, rvR, rvPre[2];
        int rvW = 0;
        float rvHp[2] {};
        Svf2 mf[2][2];
        float mfOne[2] {};
        // arpegiador
        std::vector<Held> held;
        int sounding = -1, arpIdx = 0;
        double arpCounter = 0.0, arpGateLeft = 0.0;
        juce::Random rnd;

        static float sc4 (float x) { return std::pow (4.0f, (x - 0.5f) * 2.0f); }

        P readParams() const
        {
            P p;
            p.waveA = (int) get ("waveA"); p.waveB = (int) get ("waveB"); p.semiB = (int) get ("semiB"); p.unison = (int) get ("unison");
            p.mixB = get ("mixB"); p.detB = get ("detB"); p.sub = get ("sub"); p.uniDet = get ("uniDet");
            p.cutoff = get ("cutoff"); p.res = get ("res"); p.envAmt = get ("envAmt");
            p.fAtk = get ("fAtk"); p.fDecay = get ("fDecay"); p.fSus = get ("fSus"); p.fRel = get ("fRel"); p.key = get ("key");
            p.lfoCut = get ("lfoCut"); p.lfoPitch = get ("lfoPitch"); p.drive = get ("drive");
            p.lfoRate = get ("lfoRate");
            p.amp.attack = get ("attack"); p.amp.decay = get ("decay"); p.amp.sustain = get ("sustain"); p.amp.release = get ("release");
            if (get ("fmOn") > 0.5f)
            {
                p.cutoff *= std::pow (2.0f, (get ("fmCut") - 0.5f) * 6.0f);
                p.res = juce::jlimit (0.0f, 1.0f, p.res + (get ("fmRes") - 0.5f));
                p.envAmt = juce::jlimit (-1.0f, 1.0f, p.envAmt + (get ("fmEnv") - 0.5f) * 2.0f);
                p.fAtk *= sc4 (get ("fmAtk")); p.fDecay *= sc4 (get ("fmDec"));
                p.fSus = juce::jlimit (0.0f, 1.0f, p.fSus + (get ("fmSus") - 0.5f)); p.fRel *= sc4 (get ("fmRel"));
            }
            p.spike = 0.0f; p.spread = 1.0f; p.pan = 0.0f;
            if (get ("amOn") > 0.5f)
            {
                p.amp.attack *= sc4 (get ("amAtk")); p.amp.decay *= sc4 (get ("amDec"));
                p.amp.sustain = juce::jlimit (0.0f, 1.0f, p.amp.sustain + (get ("amSus") - 0.5f)); p.amp.release *= sc4 (get ("amRel"));
                p.spike = get ("amSpike"); p.spread = get ("amSpread") * 2.0f; p.pan = get ("amPan");
            }
            p.amp.attack *= macro.atk; p.amp.decay *= macro.dec; p.amp.release *= macro.rel; p.cutoff *= macro.cut;
            p.cutoff = juce::jlimit (30.0f, 19000.0f, p.cutoff);
            p.fAtk = juce::jmax (0.001f, p.fAtk); p.fDecay = juce::jmax (0.01f, p.fDecay); p.fRel = juce::jmax (0.01f, p.fRel);
            p.mfOn = get ("mfOn") > 0.5f; p.mfType = (int) get ("mfType"); p.mfSlope = (int) get ("mfSlope");
            p.mfCut = get ("mfCut"); p.mfRes = get ("mfRes");
            p.dlyOn = get ("dlyOn") > 0.5f; p.dlyType = (int) get ("dlyType"); p.dlyTime = get ("dlyTime"); p.dlyFb = get ("dlyFb");
            p.dlyLo = get ("dlyLo"); p.dlyHi = get ("dlyHi"); p.dlyMix = get ("dlyMix"); p.dlyMod = get ("dlyMod");
            p.rvbOn = get ("rvbOn") > 0.5f; p.rvbType = juce::jlimit (0, 2, (int) get ("rvbType")); p.rvbPre = get ("rvbPre"); p.rvbDec = get ("rvbDec");
            p.rvbLo = get ("rvbLo"); p.rvbHi = get ("rvbHi"); p.rvbMix = get ("rvbMix");
            p.arpOn = get ("arpOn") > 0.5f; p.arpRate = (int) get ("arpRate"); p.arpMode = (int) get ("arpMode"); p.arpOct = (int) get ("arpOct");
            p.arpGate = get ("arpGate");
            p.vol = get ("vol");
            return p;
        }

        void applyPanVol (float* L, float* R, int n, const P& p)
        {
            const float ang = (p.pan + 1.0f) * (float) kPi * 0.25f;
            const float g = juce::Decibels::decibelsToGain (p.vol);
            const float gl = std::cos (ang) * 1.41421356f * g, gr = std::sin (ang) * 1.41421356f * g;
            for (int i = 0; i < n; ++i) { L[i] *= gl; R[i] *= gr; }
        }

        void masterFilter (float* L, float* R, int n, const P& p)
        {
            const float g = svfG (p.mfCut, sampleRate), k = svfK (p.mfRes);
            const float oneA = 1.0f - std::exp (-2.0f * (float) kPi * p.mfCut / (float) sampleRate);
            float* ch[2] = { L, R };
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    float x = ch[c][i];
                    if (p.mfSlope == 0 && p.mfType < 2)
                    {
                        mfOne[c] += oneA * (x - mfOne[c]);
                        ch[c][i] = p.mfType == 0 ? mfOne[c] : x - mfOne[c];
                        continue;
                    }
                    const int stages = p.mfSlope == 2 ? 2 : 1;
                    for (int s = 0; s < stages; ++s)
                    {
                        float lp, bp, hp;
                        mf[c][s].process (x, g, k, lp, bp, hp);
                        x = p.mfType == 0 ? lp : (p.mfType == 1 ? hp : (p.mfType == 2 ? bp * k : lp + hp));
                    }
                    ch[c][i] = x;
                }
        }

        void noteOn (int note, float vel, const P& p)
        {
            Voice* v = nullptr;
            for (auto& c : voices) if (! c.active) { v = &c; break; }
            if (v == nullptr) { v = &voices[nextVoice]; nextVoice = (nextVoice + 1) % 8; }
            v->active = true; v->gate = true; v->note = note; v->vel = 0.35f + 0.65f * vel; v->age = 0;
            v->freq = midiToHz ((float) note);
            for (int u = 0; u < 5; ++u) { v->phA[u] = rnd.nextDouble(); v->phB[u] = rnd.nextDouble(); }
            v->phSub = 0.0;
            v->amp.setSampleRate (sampleRate); v->amp.setParameters (p.amp); v->amp.noteOn();
            v->fenv.setSampleRate (sampleRate);
            v->fenv.setParameters ({ p.fAtk, p.fDecay, p.fSus, p.fRel });
            v->fenv.noteOn();
            v->f[0].reset(); v->f[1].reset();
        }

        static float blep (double t, double dt)
        {
            if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
            return 0.0f;
        }
        static float osc (int wave, double ph, double dt)
        {
            switch (wave)
            {
                case 0: return (float) std::sin (2.0 * kPi * ph);
                case 1: return (float) (1.0 - 4.0 * std::abs (ph - 0.5));
                case 2: return (float) (2.0 * ph - 1.0) - blep (ph, dt);
                default: return (ph < 0.5 ? 1.0f : -1.0f) + blep (ph, dt) - blep (std::fmod (ph + 0.5, 1.0), dt);
            }
        }

        void renderVoice (Voice& v, const P& p, float lfo, float* L, float* R, int count)
        {
            const int nu = juce::jlimit (1, 5, p.unison);
            const float norm = 1.0f / std::sqrt ((float) nu);
            const double vib = std::pow (2.0, (double) (lfo * p.lfoPitch * 0.5f) / 12.0);
            const double fA = v.freq * vib, fB = v.freq * std::pow (2.0, (p.semiB + p.detB / 100.0) / 12.0) * vib;
            float fe = 0.0f;
            for (int k = 0; k < count; ++k) fe = v.fenv.getNextSample();
            double fc = p.cutoff * std::pow (2.0, (double) (p.envAmt * fe * 5.0f + lfo * p.lfoCut * 2.0f)
                                                    + (double) p.key * std::log2 ((double) v.freq / 261.63));
            const float g = svfG (fc, sampleRate), k = svfK (p.res);
            const float spike = 1.0f + p.spike * 2.5f * std::exp (-(float) v.age / (0.03f * (float) sampleRate));
            for (int s = 0; s < count; ++s)
            {
                float l = 0.0f, r = 0.0f;
                for (int u = 0; u < nu; ++u)
                {
                    const float spread = nu > 1 ? ((float) u / (float) (nu - 1)) * 2.0f - 1.0f : 0.0f;
                    const double det = std::pow (2.0, (double) (spread * p.uniDet) / 1200.0);
                    const double dA = fA * det / sampleRate, dB = fB * det / sampleRate;
                    v.phA[u] += dA; if (v.phA[u] >= 1.0) v.phA[u] -= 1.0;
                    v.phB[u] += dB; if (v.phB[u] >= 1.0) v.phB[u] -= 1.0;
                    const float o = osc (p.waveA, v.phA[u], dA) * (1.0f - p.mixB * 0.5f) + osc (p.waveB, v.phB[u], dB) * p.mixB * 0.7f;
                    const float w = 0.35f * p.spread;
                    const float panL = 0.5f - w * spread, panR = 0.5f + w * spread;
                    l += o * panL * 1.4f; r += o * panR * 1.4f;
                }
                v.phSub += fA / sampleRate * 0.5; if (v.phSub >= 1.0) v.phSub -= 1.0;
                const float sb = (float) std::sin (2.0 * kPi * v.phSub) * p.sub;
                l = (l * norm + sb) * 0.5f; r = (r * norm + sb) * 0.5f;
                l = v.f[0].process (l, g, k); r = v.f[1].process (r, g, k);
                const float e = v.amp.getNextSample() * v.vel * spike;
                L[s] += l * e; R[s] += r * e;
            }
            v.age += count;
            if (! v.amp.isActive()) v.active = false;
        }

        void runArp (juce::MidiBuffer& midi, int n, const P& p)
        {
            struct Ev { int pos; juce::MidiMessage m; };
            std::vector<Ev> ev;
            for (const auto meta : midi) ev.push_back ({ meta.samplePosition, meta.getMessage() });
            juce::MidiBuffer out;
            static const double beats[4] = { 1.0, 0.5, 0.25, 0.125 };
            const double bpm = juce::jlimit (30.0, 300.0, hostBpm().load());
            const double stepLen = juce::jmax (64.0, beats[juce::jlimit (0, 3, p.arpRate)] * 60.0 / bpm * sampleRate);
            size_t e = 0;
            for (int i = 0; i < n; ++i)
            {
                while (e < ev.size() && ev[e].pos <= i)
                {
                    const auto& m = ev[e++].m;
                    if (m.isNoteOn()) held.push_back ({ m.getNoteNumber(), m.getFloatVelocity() });
                    else if (m.isNoteOff())
                        held.erase (std::remove_if (held.begin(), held.end(), [&] (const Held& h) { return h.note == m.getNoteNumber(); }), held.end());
                    else if (m.isAllNotesOff() || m.isAllSoundOff()) held.clear();
                }
                if (held.empty())
                {
                    if (sounding >= 0) { out.addEvent (juce::MidiMessage::noteOff (1, sounding), i); sounding = -1; }
                    arpCounter = 0.0; arpIdx = 0;
                    continue;
                }
                if (sounding >= 0 && arpGateLeft <= 0.0) { out.addEvent (juce::MidiMessage::noteOff (1, sounding), i); sounding = -1; }
                if (arpCounter <= 0.0)
                {
                    if (sounding >= 0) { out.addEvent (juce::MidiMessage::noteOff (1, sounding), i); sounding = -1; }
                    std::vector<int> seq;
                    std::vector<int> notes;
                    for (auto& h : held) notes.push_back (h.note);
                    std::sort (notes.begin(), notes.end());
                    for (int o = 0; o < juce::jlimit (1, 3, p.arpOct); ++o)
                        for (int nt : notes) if (nt + 12 * o <= 127) seq.push_back (nt + 12 * o);
                    const int m = (int) seq.size();
                    int idx = 0;
                    if (p.arpMode == 0) idx = arpIdx++ % m;
                    else if (p.arpMode == 1) idx = m - 1 - (arpIdx++ % m);
                    else if (p.arpMode == 2) { const int cyc = juce::jmax (1, 2 * m - 2); const int k = arpIdx++ % cyc; idx = k < m ? k : cyc - k; }
                    else idx = rnd.nextInt (m);
                    sounding = seq[(size_t) juce::jlimit (0, m - 1, idx)];
                    out.addEvent (juce::MidiMessage::noteOn (1, sounding, held.back().vel), i);
                    arpGateLeft = p.arpGate * stepLen;
                    arpCounter += stepLen;
                }
                arpCounter -= 1.0; arpGateLeft -= 1.0;
            }
            midi.swapWith (out);
        }

        static const std::vector<Preset>& presets()
        {
            static const std::vector<Preset> list = []
            {
                static const char* data =
"Bajos|Sub 808|waveA=0;mixB=0;sub=0.5;cutoff=1400;res=0.1;envAmt=0;attack=0.002;decay=1.6;sustain=0.5;release=0.25;drive=0.35;rvbMix=0;vol=-4\n"
"Bajos|Reese|waveA=2;waveB=2;mixB=0.8;detB=22;unison=2;uniDet=14;cutoff=700;res=0.3;envAmt=0.1;lfoCut=0.3;lfoRate=0.5;sub=0.3;drive=0.3;rvbMix=0\n"
"Bajos|Sierra Sucio|waveA=2;waveB=3;mixB=0.4;semiB=-12;cutoff=900;res=0.35;envAmt=0.5;fDecay=0.2;decay=0.4;sustain=0.7;release=0.15;drive=0.45;rvbMix=0\n"
"Bajos|Funk Cuadrado|waveA=3;mixB=0;cutoff=800;res=0.3;envAmt=0.6;fDecay=0.15;decay=0.3;sustain=0.6;release=0.1;sub=0.2;rvbMix=0\n"
"Bajos|Acid|waveA=2;mixB=0;cutoff=450;res=0.75;envAmt=0.85;fDecay=0.25;decay=0.3;sustain=0.4;release=0.08;drive=0.3;rvbMix=0\n"
"Bajos|Seno Pulso|waveA=0;waveB=1;mixB=0.25;sub=0.3;cutoff=2500;envAmt=0;decay=0.5;sustain=0.7;release=0.2;rvbMix=0\n"
"Leads|Sierra|waveA=2;waveB=2;mixB=0.6;detB=12;unison=3;uniDet=16;cutoff=5200;res=0.3;envAmt=0.35;fDecay=0.5;sustain=0.85;release=0.25;dlyMix=0.25;rvbMix=0.2\n"
"Leads|Supersaw|waveA=2;waveB=2;mixB=0.7;detB=18;unison=5;uniDet=26;cutoff=8000;res=0.15;envAmt=0.2;fDecay=0.6;sustain=0.9;release=0.3;dlyMix=0.2;rvbMix=0.25\n"
"Leads|Cuadrada 90s|waveA=3;waveB=3;mixB=0.5;detB=10;semiB=7;cutoff=4200;res=0.25;envAmt=0.4;fDecay=0.3;sustain=0.8;release=0.2;lfoPitch=0.05;dlyMix=0.15\n"
"Leads|Triangulo Dulce|waveA=1;waveB=0;mixB=0.4;semiB=12;cutoff=6000;attack=0.02;sustain=0.9;release=0.4;lfoPitch=0.12;lfoRate=5;rvbMix=0.3\n"
"Leads|Hardstyle|waveA=2;waveB=2;mixB=0.8;detB=25;unison=5;uniDet=30;cutoff=9000;res=0.2;drive=0.55;envAmt=0.1;sustain=0.9;release=0.15;rvbMix=0.15\n"
"Leads|Electro|waveA=3;waveB=2;mixB=0.5;detB=6;cutoff=2200;res=0.5;envAmt=0.65;fDecay=0.25;decay=0.35;sustain=0.5;release=0.2;drive=0.2\n"
"Leads|Vibrato Suave|waveA=2;waveB=1;mixB=0.4;cutoff=3800;attack=0.08;sustain=0.9;release=0.35;lfoPitch=0.25;lfoRate=5.5;rvbMix=0.3;dlyMix=0.2\n"
"Leads|Trance Pluck|waveA=2;waveB=2;mixB=0.6;detB=14;unison=3;cutoff=3000;res=0.35;envAmt=0.7;fDecay=0.18;decay=0.25;sustain=0.15;release=0.2;dlyMix=0.3;dlyTime=375;rvbMix=0.3\n"
"Pads|Calido|waveA=2;waveB=1;mixB=0.5;unison=4;uniDet=18;cutoff=1900;res=0.15;envAmt=0.2;fDecay=1.5;attack=0.9;decay=1;sustain=0.9;release=1.6;lfoCut=0.12;lfoRate=0.4;rvbMix=0.35;rvbDec=0.7\n"
"Pads|Cristal|waveA=0;waveB=1;mixB=0.5;semiB=12;unison=3;uniDet=12;cutoff=6000;attack=0.7;decay=1;sustain=0.9;release=2;lfoPitch=0.05;lfoRate=4;rvbMix=0.45;rvbDec=0.8\n"
"Pads|Oscuro|waveA=2;waveB=2;mixB=0.5;detB=9;unison=3;uniDet=20;cutoff=800;res=0.2;attack=1.2;decay=1;sustain=0.9;release=2.2;lfoCut=0.2;lfoRate=0.2;rvbMix=0.5;rvbDec=0.85\n"
"Pads|Coro Etereo|waveA=0;waveB=1;mixB=0.5;semiB=12;unison=3;uniDet=12;cutoff=5000;attack=1.2;decay=1;sustain=0.9;release=2.5;lfoPitch=0.1;lfoRate=5;rvbMix=0.6;rvbDec=0.85\n"
"Pads|Movimiento|waveA=2;waveB=3;mixB=0.4;unison=2;uniDet=14;cutoff=1500;res=0.3;attack=0.6;sustain=0.9;release=1.4;lfoCut=0.45;lfoRate=0.3;rvbMix=0.4\n"
"Pads|Vidrio|waveA=0;waveB=0;mixB=0.6;semiB=19;detB=6;unison=2;uniDet=8;cutoff=7000;attack=0.4;decay=1.2;sustain=0.8;release=2;rvbMix=0.5;rvbDec=0.8;dlyMix=0.2\n"
"Pads|Aire|waveA=1;waveB=2;mixB=0.3;unison=3;uniDet=16;cutoff=3000;res=0.3;attack=1.5;sustain=0.9;release=3;lfoCut=0.2;lfoRate=0.25;rvbMix=0.5\n"
"Cuerdas|Anchas|waveA=2;waveB=2;mixB=0.5;detB=10;unison=5;uniDet=22;cutoff=3500;attack=0.5;decay=0.8;sustain=0.9;release=1;rvbMix=0.3;rvbDec=0.65\n"
"Cuerdas|Lentas|waveA=2;waveB=1;mixB=0.4;unison=4;uniDet=15;cutoff=2600;attack=1.1;decay=1;sustain=0.9;release=1.8;lfoPitch=0.08;lfoRate=5;rvbMix=0.4\n"
"Cuerdas|Staccato|waveA=2;waveB=2;mixB=0.5;unison=4;uniDet=14;cutoff=3800;res=0.1;attack=0.01;decay=0.25;sustain=0;release=0.2;rvbMix=0.3\n"
"Plucks|Dulce|waveA=3;waveB=0;mixB=0.4;semiB=12;cutoff=1500;res=0.2;envAmt=0.7;fDecay=0.22;attack=0.001;decay=0.5;sustain=0;release=0.3;dlyMix=0.3;rvbMix=0.25\n"
"Plucks|Marimba|waveA=0;waveB=1;mixB=0.3;semiB=12;cutoff=3000;envAmt=0.3;fDecay=0.2;attack=0.001;decay=0.35;sustain=0;release=0.25;rvbMix=0.2\n"
"Plucks|Kalimba|waveA=0;waveB=0;mixB=0.5;semiB=19;cutoff=6000;attack=0.001;decay=0.5;sustain=0;release=0.5;rvbMix=0.3;dlyMix=0.15\n"
"Plucks|Guitarra Sint|waveA=2;waveB=3;mixB=0.3;cutoff=2000;res=0.2;envAmt=0.6;fDecay=0.3;attack=0.001;decay=0.6;sustain=0;release=0.3;rvbMix=0.2\n"
"Plucks|Pizzicato|waveA=2;mixB=0;cutoff=1800;envAmt=0.5;fDecay=0.12;attack=0.001;decay=0.18;sustain=0;release=0.15;rvbMix=0.2\n"
"Plucks|Campana|waveA=0;waveB=0;mixB=0.6;semiB=19;detB=4;cutoff=9000;attack=0.001;decay=1.6;sustain=0;release=1.6;rvbMix=0.4;rvbDec=0.7\n"
"Teclas|Electricas|waveA=0;waveB=1;mixB=0.35;semiB=12;cutoff=4500;envAmt=0.25;fDecay=0.35;decay=1.2;sustain=0.3;release=0.4;lfoPitch=0.05;rvbMix=0.2\n"
"Teclas|Organo|waveA=0;waveB=0;mixB=0.7;semiB=12;sub=0.4;cutoff=9000;attack=0.005;decay=0.05;sustain=1;release=0.08;lfoPitch=0.05;lfoRate=6;rvbMix=0.15\n"
"Teclas|Piano Sint|waveA=1;waveB=0;mixB=0.5;semiB=12;cutoff=3500;envAmt=0.4;fDecay=0.4;attack=0.002;decay=1.4;sustain=0.15;release=0.5;rvbMix=0.25\n"
"Teclas|Clavi|waveA=3;waveB=2;mixB=0.3;cutoff=1800;res=0.3;envAmt=0.7;fDecay=0.12;attack=0.001;decay=0.3;sustain=0.1;release=0.1;rvbMix=0.1\n"
"Teclas|Rhodes|waveA=0;waveB=1;mixB=0.3;semiB=12;detB=4;cutoff=3000;envAmt=0.2;fDecay=0.6;attack=0.003;decay=1.5;sustain=0.4;release=0.6;lfoPitch=0.04;lfoRate=4.5;rvbMix=0.3\n"
"Arps|Cristal|waveA=1;waveB=0;mixB=0.5;semiB=12;cutoff=7000;envAmt=0.4;fDecay=0.2;decay=0.35;sustain=0;release=0.4;dlyMix=0.4;dlyTime=375;dlyFb=0.5;rvbMix=0.35;rvbDec=0.7;arpOn=1;arpRate=2;arpMode=0;arpOct=2\n"
"Arps|Dance|waveA=2;waveB=2;mixB=0.5;detB=10;cutoff=3200;res=0.3;envAmt=0.6;fDecay=0.15;decay=0.2;sustain=0;release=0.15;dlyMix=0.25;rvbMix=0.2;arpOn=1;arpRate=2;arpMode=2;arpOct=2;arpGate=0.5\n"
"Arps|Trance|waveA=2;waveB=3;mixB=0.4;unison=3;cutoff=2800;res=0.4;envAmt=0.7;fDecay=0.12;decay=0.15;sustain=0;release=0.1;dlyMix=0.3;rvbMix=0.25;arpOn=1;arpRate=3;arpMode=0;arpOct=3;arpGate=0.45\n"
"Arps|Retro|waveA=3;waveB=3;mixB=0.4;semiB=12;cutoff=4000;envAmt=0.3;fDecay=0.15;decay=0.2;sustain=0.2;release=0.1;rvbMix=0.15;arpOn=1;arpRate=2;arpMode=1;arpOct=2;arpGate=0.7\n"
"Arps|Azar Suave|waveA=0;waveB=1;mixB=0.5;semiB=12;cutoff=5000;decay=0.4;sustain=0;release=0.5;dlyMix=0.35;rvbMix=0.4;arpOn=1;arpRate=1;arpMode=3;arpOct=2;arpGate=0.6\n"
"FX|Barrido|waveA=2;waveB=2;mixB=0.5;detB=20;unison=3;cutoff=400;res=0.5;envAmt=0.9;fAtk=2.5;fDecay=1;fSus=0.3;attack=1.5;sustain=0.8;release=2;rvbMix=0.5\n"
"FX|Ambiente|waveA=1;waveB=0;mixB=0.6;semiB=7;cutoff=2500;attack=2.5;sustain=0.8;release=4;lfoCut=0.3;lfoRate=0.2;dlyMix=0.4;rvbMix=0.7;rvbDec=0.95\n"
"FX|Impacto|waveA=3;waveB=2;mixB=0.5;semiB=-12;cutoff=2000;envAmt=-0.5;fDecay=0.8;attack=0.001;decay=1.8;sustain=0;release=1.5;drive=0.5;rvbMix=0.5;rvbDec=0.9\n"
"Bajos|Wobble|waveA=2;waveB=2;mixB=0.6;detB=8;cutoff=500;res=0.55;envAmt=0;lfoCut=0.7;lfoRate=2;drive=0.3;sub=0.3;rvbMix=0\n"
"Bajos|Pluck Grave|waveA=2;waveB=3;mixB=0.3;semiB=-12;cutoff=500;res=0.2;envAmt=0.7;fDecay=0.18;decay=0.35;sustain=0.1;release=0.15;sub=0.4;rvbMix=0\n"
"Bajos|Moog Suave|waveA=2;waveB=3;mixB=0.5;semiB=-12;detB=6;cutoff=650;res=0.4;envAmt=0.45;fDecay=0.3;decay=0.4;sustain=0.5;release=0.12;rvbMix=0\n"
"Bajos|Distorsionado|waveA=3;waveB=2;mixB=0.5;cutoff=1100;res=0.3;envAmt=0.3;drive=0.85;sub=0.3;decay=0.5;sustain=0.7;release=0.1;rvbMix=0\n"
"Bajos|808 Largo|waveA=0;mixB=0;sub=0.7;cutoff=1000;envAmt=0;attack=0.003;decay=4;sustain=0.7;release=0.6;drive=0.5;rvbMix=0;vol=-5\n"
"Leads|Hoover|waveA=2;waveB=2;mixB=0.9;detB=35;unison=5;uniDet=40;cutoff=3500;res=0.3;lfoPitch=0.5;lfoRate=4;drive=0.4;sustain=0.9;release=0.3;rvbMix=0.2\n"
"Leads|Pulso Grueso|waveA=3;waveB=3;mixB=0.6;detB=14;unison=2;uniDet=12;cutoff=3000;res=0.3;envAmt=0.3;fDecay=0.4;sustain=0.8;release=0.25;dlyMix=0.2;rvbMix=0.2\n"
"Leads|Flauta Sint|waveA=0;waveB=1;mixB=0.3;cutoff=5500;attack=0.06;sustain=0.9;release=0.3;lfoPitch=0.15;lfoRate=5.5;rvbMix=0.3\n"
"Leads|Portamento Retro|waveA=2;waveB=3;mixB=0.4;cutoff=2800;res=0.45;envAmt=0.5;fDecay=0.35;sustain=0.7;release=0.2;dlyMix=0.25;drive=0.15\n"
"Leads|EDM Brillante|waveA=2;waveB=2;mixB=0.8;detB=20;unison=5;uniDet=34;cutoff=10000;res=0.1;sustain=0.95;release=0.2;dlyMix=0.3;dlyTime=375;rvbMix=0.3;rvbDec=0.6\n"
"Leads|Lead Suave|waveA=1;waveB=2;mixB=0.3;cutoff=4500;attack=0.03;sustain=0.9;release=0.5;lfoPitch=0.1;lfoRate=5;dlyMix=0.2;rvbMix=0.35\n"
"Leads|Cristal Agudo|waveA=0;waveB=0;mixB=0.6;semiB=12;detB=5;cutoff=9000;attack=0.01;decay=0.6;sustain=0.7;release=0.8;dlyMix=0.3;rvbMix=0.4\n"
"Pads|Nube|waveA=1;waveB=0;mixB=0.5;semiB=12;unison=5;uniDet=24;cutoff=3500;attack=2;decay=1;sustain=0.9;release=3;lfoCut=0.2;lfoRate=0.2;rvbMix=0.6;rvbDec=0.9\n"
"Pads|Sierra Ancho|waveA=2;waveB=2;mixB=0.6;detB=15;unison=5;uniDet=28;cutoff=2200;res=0.2;attack=0.8;sustain=0.9;release=1.5;rvbMix=0.35\n"
"Pads|Pulso Suave|waveA=3;waveB=1;mixB=0.5;unison=3;uniDet=14;cutoff=1600;res=0.2;attack=0.9;sustain=0.9;release=1.8;lfoCut=0.25;lfoRate=0.35;rvbMix=0.4\n"
"Pads|Space|waveA=2;waveB=0;mixB=0.4;semiB=7;unison=4;uniDet=20;cutoff=1400;res=0.35;attack=2.5;sustain=0.9;release=4;lfoCut=0.4;lfoRate=0.15;dlyMix=0.4;rvbMix=0.7;rvbDec=0.95\n"
"Pads|Madera|waveA=1;waveB=3;mixB=0.3;unison=2;uniDet=8;cutoff=2000;attack=0.35;decay=0.8;sustain=0.8;release=1.2;rvbMix=0.3\n"
"Pads|Oscuro Lento|waveA=2;waveB=2;mixB=0.5;detB=12;unison=4;uniDet=22;cutoff=600;res=0.3;attack=2.2;sustain=0.9;release=3;lfoCut=0.35;lfoRate=0.12;rvbMix=0.55;rvbDec=0.9\n"
"Plucks|Cuerda Corta|waveA=2;waveB=3;mixB=0.4;cutoff=2500;res=0.25;envAmt=0.6;fDecay=0.2;attack=0.001;decay=0.3;sustain=0;release=0.2;rvbMix=0.2\n"
"Plucks|Harpa|waveA=1;waveB=0;mixB=0.5;semiB=12;cutoff=5500;attack=0.001;decay=0.9;sustain=0;release=1;rvbMix=0.4;rvbDec=0.7\n"
"Plucks|Koto|waveA=2;waveB=0;mixB=0.4;semiB=12;cutoff=3500;envAmt=0.5;fDecay=0.12;attack=0.001;decay=0.6;sustain=0;release=0.5;dlyMix=0.2;rvbMix=0.3\n"
"Plucks|Percusivo|waveA=3;waveB=0;mixB=0.4;cutoff=1200;envAmt=0.8;fDecay=0.08;attack=0.001;decay=0.15;sustain=0;release=0.1;rvbMix=0.15\n"
"Plucks|Banjo Sint|waveA=2;waveB=3;mixB=0.3;detB=4;cutoff=3500;res=0.3;envAmt=0.7;fDecay=0.1;attack=0.001;decay=0.4;sustain=0;release=0.2;rvbMix=0.15\n"
"Plucks|Cristal Corto|waveA=0;waveB=0;mixB=0.6;semiB=24;cutoff=12000;attack=0.001;decay=0.25;sustain=0;release=0.3;dlyMix=0.3;rvbMix=0.35\n"
"Teclas|Piano Brillante|waveA=1;waveB=2;mixB=0.3;semiB=12;cutoff=4500;envAmt=0.5;fDecay=0.5;attack=0.002;decay=1.8;sustain=0.1;release=0.6;rvbMix=0.25\n"
"Teclas|Wurlitzer|waveA=0;waveB=3;mixB=0.25;cutoff=3500;res=0.1;envAmt=0.3;fDecay=0.3;attack=0.002;decay=1.2;sustain=0.35;release=0.4;lfoPitch=0.03;drive=0.2;rvbMix=0.2\n"
"Teclas|Clavicordio|waveA=2;waveB=2;mixB=0.3;detB=4;cutoff=2800;envAmt=0.6;fDecay=0.15;attack=0.001;decay=0.5;sustain=0.1;release=0.2;rvbMix=0.25\n"
"Teclas|Organo Iglesia|waveA=0;waveB=0;mixB=0.8;semiB=12;sub=0.5;unison=2;uniDet=6;cutoff=7000;attack=0.04;decay=0.1;sustain=1;release=0.3;rvbMix=0.55;rvbDec=0.85\n"
"Teclas|Piano Electrico 80s|waveA=0;waveB=1;mixB=0.5;semiB=12;detB=7;cutoff=5000;envAmt=0.35;fDecay=0.4;attack=0.002;decay=1.6;sustain=0.2;release=0.5;lfoPitch=0.06;lfoRate=5;dlyMix=0.15;rvbMix=0.3\n"
"Arps|Sequencer Bajo|waveA=2;waveB=3;mixB=0.3;cutoff=1400;res=0.45;envAmt=0.7;fDecay=0.12;decay=0.15;sustain=0;release=0.1;arpOn=1;arpRate=2;arpMode=0;arpOct=1;arpGate=0.5;rvbMix=0.1\n"
"Arps|Burbuja|waveA=0;waveB=0;mixB=0.5;semiB=12;cutoff=3500;envAmt=0.3;fDecay=0.1;decay=0.18;sustain=0;release=0.2;arpOn=1;arpRate=2;arpMode=2;arpOct=2;arpGate=0.4;dlyMix=0.3;rvbMix=0.2\n"
"Arps|Euro Dance|waveA=2;waveB=2;mixB=0.6;detB=14;unison=3;cutoff=4000;res=0.3;envAmt=0.6;fDecay=0.12;decay=0.2;sustain=0.1;release=0.12;arpOn=1;arpRate=2;arpMode=0;arpOct=3;arpGate=0.55;dlyMix=0.25;rvbMix=0.2\n"
"Arps|Lento Etereo|waveA=1;waveB=0;mixB=0.5;semiB=12;cutoff=6000;attack=0.02;decay=0.8;sustain=0.3;release=1.2;arpOn=1;arpRate=1;arpMode=2;arpOct=2;arpGate=0.8;dlyMix=0.4;rvbMix=0.5;rvbDec=0.8\n"
"Arps|Cascada|waveA=3;waveB=0;mixB=0.4;semiB=12;cutoff=3200;envAmt=0.4;fDecay=0.15;decay=0.25;sustain=0;release=0.2;arpOn=1;arpRate=3;arpMode=1;arpOct=3;arpGate=0.5;dlyMix=0.3;rvbMix=0.3\n"
"Brass|Trompetas|waveA=2;waveB=2;mixB=0.5;detB=7;unison=2;uniDet=8;cutoff=1600;res=0.15;envAmt=0.55;fAtk=0.08;fDecay=0.3;fSus=0.5;attack=0.05;sustain=0.9;release=0.2;rvbMix=0.2\n"
"Brass|Metales Anchos|waveA=2;waveB=2;mixB=0.6;detB=10;unison=4;uniDet=14;cutoff=1900;res=0.15;envAmt=0.5;fAtk=0.1;fDecay=0.35;fSus=0.5;attack=0.06;sustain=0.9;release=0.25;rvbMix=0.25\n"
"Brass|Stab|waveA=2;waveB=3;mixB=0.5;detB=8;unison=3;uniDet=12;cutoff=2200;envAmt=0.6;fDecay=0.15;attack=0.003;decay=0.25;sustain=0.1;release=0.15;rvbMix=0.2\n"
"Brass|Trombon Suave|waveA=2;waveB=1;mixB=0.4;cutoff=1100;envAmt=0.4;fAtk=0.15;fDecay=0.4;fSus=0.5;attack=0.1;sustain=0.9;release=0.3;lfoPitch=0.06;rvbMix=0.25\n"
"Coros|Ooh Sint|waveA=0;waveB=1;mixB=0.5;unison=4;uniDet=14;cutoff=2800;attack=0.5;decay=1;sustain=0.9;release=1.2;lfoPitch=0.05;lfoRate=5;rvbMix=0.4\n"
"Coros|Aah Sint|waveA=2;waveB=1;mixB=0.4;unison=4;uniDet=16;cutoff=2000;res=0.25;attack=0.4;sustain=0.9;release=1;rvbMix=0.4\n"
"Coros|Coro Oscuro|waveA=2;waveB=0;mixB=0.4;semiB=-12;unison=3;uniDet=12;cutoff=900;attack=0.8;sustain=0.9;release=1.8;rvbMix=0.5;rvbDec=0.8\n"
"Coros|Angelical|waveA=0;waveB=0;mixB=0.6;semiB=12;detB=6;unison=3;uniDet=10;cutoff=6500;attack=1;decay=1;sustain=0.9;release=2.5;lfoPitch=0.08;lfoRate=5.5;rvbMix=0.6;rvbDec=0.9\n"
"Percusion|Tom Sint|waveA=0;mixB=0;sub=0.3;cutoff=1500;envAmt=0.3;attack=0.001;decay=0.35;sustain=0;release=0.2;drive=0.2;rvbMix=0.1\n"
"Percusion|Bongo|waveA=1;waveB=0;mixB=0.4;semiB=7;cutoff=3000;attack=0.001;decay=0.15;sustain=0;release=0.1;rvbMix=0.15\n"
"Percusion|Madera Hueca|waveA=3;waveB=0;mixB=0.3;semiB=12;cutoff=2500;envAmt=0.4;fDecay=0.05;attack=0.001;decay=0.1;sustain=0;release=0.08;rvbMix=0.2\n"
"Percusion|Cencerro|waveA=3;waveB=3;mixB=0.8;semiB=7;detB=0;cutoff=5000;res=0.2;attack=0.001;decay=0.35;sustain=0;release=0.25;rvbMix=0.2\n"
"FX|Laser|waveA=2;mixB=0;cutoff=6000;res=0.5;envAmt=-0.9;fDecay=0.25;attack=0.001;decay=0.5;sustain=0;release=0.3;lfoPitch=0.9;lfoRate=8;rvbMix=0.2\n"
"FX|Riser|waveA=2;waveB=2;mixB=0.5;detB=25;unison=5;uniDet=35;cutoff=300;res=0.4;envAmt=0.95;fAtk=4;fDecay=0.5;fSus=1;attack=3;sustain=1;release=0.6;rvbMix=0.4\n"
"FX|Cuerda Rota|waveA=3;waveB=2;mixB=0.5;detB=30;cutoff=1800;res=0.6;lfoCut=0.8;lfoRate=7;drive=0.6;attack=0.2;sustain=0.8;release=0.8;rvbMix=0.4\n"
"FX|Eco Espacial|waveA=1;waveB=0;mixB=0.5;semiB=19;cutoff=4000;attack=0.4;decay=1;sustain=0.5;release=3;dlyMix=0.7;dlyFb=0.7;dlyTime=450;rvbMix=0.7;rvbDec=0.95\n"
"FX|Ruido Grave|waveA=3;waveB=2;mixB=0.8;detB=50;semiB=-24;unison=5;uniDet=50;cutoff=500;res=0.5;lfoCut=0.6;lfoRate=0.4;drive=0.7;attack=1.5;sustain=0.9;release=3;rvbMix=0.5\n";
                std::vector<Preset> out;
                for (auto line : juce::StringArray::fromLines (juce::String (data)))
                {
                    auto parts = juce::StringArray::fromTokens (line, "|", "");
                    if (parts.size() < 3) continue;
                    Preset pr;
                    pr.cat = parts[0]; pr.name = parts[1];
                    for (auto kv : juce::StringArray::fromTokens (parts[2], ";", ""))
                    {
                        const int eq = kv.indexOfChar ('=');
                        if (eq > 0) pr.values[kv.substring (0, eq).toStdString()] = kv.substring (eq + 1).getFloatValue();
                    }
                    out.push_back (std::move (pr));
                }
                return out;
            }();
            return list;
        }
    public:
        static const std::vector<Preset>& allPresets() { return presets(); }
    };

    //==========================================================================
    // PILLO SHAPE: 4 ranuras de sonido en capas, con envios a FX1 (delay) y FX2 (reverb)
    class Shape : public Base, private juce::AudioProcessorValueTreeState::Listener
    {
    public:
        static constexpr int numSlots = 4;
        static int synthCount() { return (int) Synth::allPresets().size(); }
        static int samplerIndex() { return 1 + synthCount() + Bass::numPresets; }
        static juce::StringArray soundNames()
        {
            juce::StringArray s;
            s.add ("(vacio)");
            for (auto& p : Synth::allPresets()) s.add (p.cat + ": " + p.name);
            for (int i = 0; i < Bass::numPresets; ++i) s.add ("Bajo: " + Bass::presetNameStatic (i));
            s.add ("Sampler: tu audio");
            return s;
        }
        static const juce::StringArray& divLabels() { static const juce::StringArray d ("1/16", "1/8T", "1/8", "1/8.", "1/4", "1/2"); return d; }

        Shape() : Base ("pillo:shape", "Pillo Shape", true,
                        BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true), layout())
        {
            for (auto& s : slots) { s.synth.macro.noFx = true; s.bass.macro.noFx = true; s.sampler.macro.noFx = true; }
            for (int i = 1; i <= numSlots; ++i) apvts.addParameterListener ("s" + juce::String (i), this);
            applyAllSlots();
        }
        ~Shape() override { for (int i = 1; i <= numSlots; ++i) apvts.removeParameterListener ("s" + juce::String (i), this); }

        static Layout layout()
        {
            Layout l;
            const auto names = soundNames();
            // por defecto: ranura 1 = pad calido, ranura 2 = bajo sub 808, resto vacias
            const int defs[numSlots] = { 1 + 14, 1, 0, 0 };
            for (int i = 1; i <= numSlots; ++i)
            {
                const juce::String n (i);
                l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "s" + n, 1 }, "Sonido " + n, names, defs[i - 1]));
                l.add (fmt (("lvl" + n).toRawUTF8(), ("Nivel " + n).toRawUTF8(), -60.0f, 6.0f, 0.0f, [] (float v) { return v <= -59.0f ? juce::String ("-inf") : juce::String (v, 1) + " dB"; }));
                l.add (fparam (("fx1_" + n).toRawUTF8(), ("FX1 " + n).toRawUTF8(), 0.0f, 1.0f, 0.0f));
                l.add (fparam (("fx2_" + n).toRawUTF8(), ("FX2 " + n).toRawUTF8(), 0.0f, 1.0f, 0.2f));
                l.add (bparam (("mute" + n).toRawUTF8(), ("Mute " + n).toRawUTF8(), false));
                l.add (bparam (("solo" + n).toRawUTF8(), ("Solo " + n).toRawUTF8(), false));
            }
            l.add (cent ("gAtk", "Attack")); l.add (cent ("gDec", "Decay")); l.add (cent ("gRel", "Release")); l.add (cent ("gCut", "Cutoff"));
            l.add (fmt ("gRoute", "FX1>FX2", 0.0f, 1.0f, 0.0f, [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }));
            l.add (fmt ("master", "Master", -24.0f, 6.0f, 0.0f, [] (float v) { return juce::String (v, 1) + " dB"; }));
            l.add (bparam ("f1On", "FX1", true));
            l.add (cparam ("f1Type", "FX1 tipo", juce::StringArray ("ST Delay BPM", "PingPong BPM", "Mono Delay BPM"), 0));
            l.add (lparam ("f1Div", "Delay time", 0, 5, 2, divLabels()));
            l.add (fmt ("f1Fb", "Feedback", 0.0f, 0.95f, 0.34f, [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }));
            l.add (fmt ("f1Filt", "Filter", -1.0f, 1.0f, -0.2f, [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }));
            l.add (bparam ("f2On", "FX2", true));
            l.add (cparam ("f2Type", "FX2 tipo", juce::StringArray ("Hall", "Room", "Plate", "Arena"), 0));
            l.add (fmt ("f2Size", "Size", 0.2f, 8.0f, 1.8f, [] (float v) { return juce::String (v, 1) + " s"; }));
            l.add (fmt ("f2Dist", "Distance", 0.0f, 1.0f, 0.5f, [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }));
            l.add (fmt ("f2Bright", "Brightness", 0.0f, 1.0f, 0.5f, [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }));
            return l;
        }

        juce::AudioProcessorEditor* createEditor() override;

        bool loadSlotFile (int slot, const juce::File& f)
        {
            if (slot < 0 || slot >= numSlots) return false;
            const bool ok = slots[(size_t) slot].sampler.loadFile (f);
            if (ok)
            {
                setParam (("s" + juce::String (slot + 1)).toRawUTF8(), (float) samplerIndex());
                applySlot (slot);
            }
            return ok;
        }
        juce::String slotFileName (int slot) const { return slots[(size_t) slot].sampler.fileLabel(); }
        int slotKind (int slot) const { return slots[(size_t) slot].kind; }

        juce::String extraState() const override
        {
            juce::StringArray a;
            for (auto& s : slots) a.add (s.sampler.extraState());
            return a.joinIntoString ("|");
        }
        void restoreExtra (const juce::String& t) override
        {
            auto a = juce::StringArray::fromTokens (t, "|", "");
            for (int i = 0; i < numSlots && i < a.size(); ++i)
                if (a[i].isNotEmpty()) slots[(size_t) i].sampler.restoreExtra (a[i]);
            applyAllSlots();
        }
        void setStateInformation (const void* d, int size) override { Base::setStateInformation (d, size); applyAllSlots(); }

        void prepareToPlay (double sr, int bs) override
        {
            sampleRate = sr;
            for (auto& s : slots)
            {
                s.synth.prepareToPlay (sr, bs); s.bass.prepareToPlay (sr, bs); s.sampler.prepareToPlay (sr, bs);
                s.buf.setSize (2, juce::jmax (bs, 16384));
            }
            const int cap = juce::jmax (bs, 16384);
            for (auto* v : { &dryL, &dryR, &f1L, &f1R, &f2L, &f2R }) v->assign ((size_t) cap, 0.0f);
            delay.prepare (sr, 3.0);
            reverb.setSampleRate (sr); reverb.reset();
            const int ps = (int) (sr * 0.25) + 8;
            for (int c = 0; c < 2; ++c) preBuf[c].assign ((size_t) ps, 0.0f);
            preW = 0;
        }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            buf.clear();
            const int n = buf.getNumSamples();
            if (n == 0 || delay.size == 0) return;
            if ((int) dryL.size() < n) { for (auto* v : { &dryL, &dryR, &f1L, &f1R, &f2L, &f2R }) v->assign ((size_t) n, 0.0f); }
            for (auto* v : { &dryL, &dryR, &f1L, &f1R, &f2L, &f2R }) std::fill (v->begin(), v->begin() + n, 0.0f);

            const float mA = std::pow (4.0f, (get ("gAtk") - 0.5f) * 2.0f), mD = std::pow (4.0f, (get ("gDec") - 0.5f) * 2.0f),
                        mR = std::pow (4.0f, (get ("gRel") - 0.5f) * 2.0f), mC = std::pow (2.0f, (get ("gCut") - 0.5f) * 6.0f);
            bool anySolo = false;
            for (int i = 1; i <= numSlots; ++i) if (get (("solo" + juce::String (i)).toRawUTF8()) > 0.5f) anySolo = true;

            for (int i = 0; i < numSlots; ++i)
            {
                auto& s = slots[(size_t) i];
                if (s.kind == 0) continue;
                for (Base* b : { (Base*) &s.synth, (Base*) &s.bass, (Base*) &s.sampler })
                { b->macro.atk = mA; b->macro.dec = mD; b->macro.rel = mR; b->macro.cut = mC; }
                s.buf.setSize (2, n, false, false, true);
                s.buf.clear();
                juce::MidiBuffer m (midi);
                Base* child = s.kind == 1 ? (Base*) &s.synth : (s.kind == 2 ? (Base*) &s.bass : (Base*) &s.sampler);
                child->processBlock (s.buf, m);
                const juce::String id (i + 1);
                const bool muted = get (("mute" + id).toRawUTF8()) > 0.5f;
                const bool solo = get (("solo" + id).toRawUTF8()) > 0.5f;
                if (muted || (anySolo && ! solo)) continue;
                const float lv = get (("lvl" + id).toRawUTF8());
                const float g = lv <= -59.0f ? 0.0f : juce::Decibels::decibelsToGain (lv);
                const float s1 = get (("fx1_" + id).toRawUTF8()) * g, s2 = get (("fx2_" + id).toRawUTF8()) * g;
                const float* a = s.buf.getReadPointer (0);
                const float* b = s.buf.getReadPointer (1);
                for (int k = 0; k < n; ++k)
                {
                    dryL[(size_t) k] += a[k] * g; dryR[(size_t) k] += b[k] * g;
                    f1L[(size_t) k] += a[k] * s1; f1R[(size_t) k] += b[k] * s1;
                    f2L[(size_t) k] += a[k] * s2; f2R[(size_t) k] += b[k] * s2;
                }
            }

            // FX1: delay sincronizado con el tempo
            const float route = get ("gRoute");
            if (get ("f1On") > 0.5f)
            {
                static const double beats[6] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 2.0 };
                const double bpm = juce::jlimit (30.0, 300.0, hostBpm().load());
                const float time = (float) juce::jmin ((double) delay.size - 4.0, beats[juce::jlimit (0, 5, (int) get ("f1Div"))] * 60.0 / bpm * sampleRate);
                const float fl = get ("f1Filt");
                const float hi = fl < 0.0f ? 1000.0f + (1.0f + fl) * 19000.0f : 20000.0f;
                const float lo = fl > 0.0f ? 20.0f + fl * fl * 2000.0f : 20.0f;
                const float lpA = 1.0f - std::exp (-2.0f * (float) kPi * hi / (float) sampleRate);
                const float hpA = 1.0f - std::exp (-2.0f * (float) kPi * lo / (float) sampleRate);
                static const int typeMap[3] = { 1, 3, 0 };
                const int type = typeMap[juce::jlimit (0, 2, (int) get ("f1Type"))];
                const float fb = get ("f1Fb");
                for (int k = 0; k < n; ++k)
                {
                    float wl, wr;
                    delay.tick (f1L[(size_t) k], f1R[(size_t) k], time, fb, type, lpA, hpA, 0.0f, 0.0f, wl, wr);
                    dryL[(size_t) k] += wl; dryR[(size_t) k] += wr;
                    f2L[(size_t) k] += wl * route; f2R[(size_t) k] += wr * route;
                }
            }
            // FX2: reverb
            if (get ("f2On") > 0.5f)
            {
                const float dist = get ("f2Dist");
                const int ps = (int) preBuf[0].size();
                const int pd = juce::jlimit (0, ps - 2, (int) (dist * 0.06 * sampleRate));
                for (int k = 0; k < n; ++k)
                {
                    preBuf[0][(size_t) preW] = f2L[(size_t) k]; preBuf[1][(size_t) preW] = f2R[(size_t) k];
                    const int rd = (preW - pd + ps) % ps;
                    f2L[(size_t) k] = preBuf[0][(size_t) rd]; f2R[(size_t) k] = preBuf[1][(size_t) rd];
                    preW = (preW + 1) % ps;
                }
                static const float base[4] = { 0.7f, 0.4f, 0.55f, 0.88f };
                const int type = juce::jlimit (0, 3, (int) get ("f2Type"));
                juce::Reverb::Parameters rp;
                rp.roomSize = juce::jlimit (0.0f, 0.98f, base[type] * 0.4f + std::sqrt (get ("f2Size") / 8.0f) * 0.6f);
                rp.damping = juce::jlimit (0.0f, 0.95f, (1.0f - get ("f2Bright")) * 0.9f);
                rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
                reverb.setParameters (rp);
                reverb.processStereo (f2L.data(), f2R.data(), n);
                const float ret = 0.4f + 0.9f * dist;
                for (int k = 0; k < n; ++k) { dryL[(size_t) k] += f2L[(size_t) k] * ret; dryR[(size_t) k] += f2R[(size_t) k] * ret; }
            }
            const float mg = juce::Decibels::decibelsToGain (get ("master"));
            auto* L = buf.getWritePointer (0);
            auto* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : L;
            for (int k = 0; k < n; ++k) { L[k] = dryL[(size_t) k] * mg; if (R != L) R[k] = dryR[(size_t) k] * mg; }
        }

    private:
        struct Slot { Synth synth; Bass bass; Sampler sampler; int kind = 0; juce::AudioBuffer<float> buf; };
        Slot slots[numSlots];
        double sampleRate = 44100.0;
        StereoDelay delay;
        juce::Reverb reverb;
        std::vector<float> dryL, dryR, f1L, f1R, f2L, f2R, preBuf[2];
        int preW = 0;

        void parameterChanged (const juce::String& pid, float) override
        {
            if (pid.length() == 2 && pid[0] == 's') applySlot (pid.getTrailingIntValue() - 1);
        }
        void applyAllSlots() { for (int i = 0; i < numSlots; ++i) applySlot (i); }
        void applySlot (int i)
        {
            if (i < 0 || i >= numSlots) return;
            auto& s = slots[(size_t) i];
            const int idx = (int) get (("s" + juce::String (i + 1)).toRawUTF8());
            const int ns = synthCount();
            if (idx <= 0) s.kind = 0;
            else if (idx <= ns) { s.synth.setCurrentProgram (idx - 1); s.kind = 1; }
            else if (idx <= ns + Bass::numPresets) { s.bass.setCurrentProgram (idx - ns - 1); s.kind = 2; }
            else s.kind = 3;
        }
    };

    #include "BuiltInVoice.h"
    #include "BuiltInVoice2.h"
    #include "BuiltInComp.h"
    #include "BuiltInSpace.h"
    #include "BuiltInColor.h"
    #include "BuiltInVerb.h"
    #include "BuiltInRebote.h"
    #include "BuiltInFet.h"
    #include "BuiltInMagia.h"
    #include "BuiltInEqPro.h"
    #include "BuiltInVox.h"
    #include "BuiltInDoble.h"
}

#include "BuiltInUi.h"

namespace builtin
{
    //==========================================================================
    inline std::unique_ptr<juce::AudioPluginInstance> create (const juce::String& ident)
    {
        if (ident == "pillo:tape")    return std::make_unique<Tape>();
        if (ident == "pillo:bass")    return std::make_unique<Bass>();
        if (ident == "pillo:sampler") return std::make_unique<Sampler>();
        if (ident == "pillo:synth")   return std::make_unique<Synth>();
        if (ident == "pillo:shape")   return std::make_unique<Shape>();
        if (ident == "pillo:tune")    return std::make_unique<AutoTune>();
        if (ident == "pillo:key")     return std::make_unique<KeyFinder>();
        if (ident == "pillo:vocal")   return std::make_unique<VocalChain>();
        if (ident == "pillo:gate")    return std::make_unique<NoiseSuppressor>();
        if (ident == "pillo:eco")     return std::make_unique<PilloEco>();
        if (ident == "pillo:eq")      return std::make_unique<PilloEq>();
        if (ident == "pillo:aire")    return std::make_unique<PilloAire>();
        if (ident == "pillo:sala")    return std::make_unique<PilloSala>();
        if (ident == "pillo:rack")    return std::make_unique<PilloRack>();
        if (ident == "pillo:valvula") return std::make_unique<PilloValvula>();
        if (ident == "pillo:espacio") return std::make_unique<PilloEspacio>();
        if (ident == "pillo:color")   return std::make_unique<PilloColor>();
        if (ident == "pillo:reverb")  return std::make_unique<PilloReverb>();
        if (ident == "pillo:rebote")  return std::make_unique<PilloRebote>();
        if (ident == "pillo:fet")     return std::make_unique<PilloFet>();
        if (ident == "pillo:magia")   return std::make_unique<PilloMagia>();
        if (ident == "pillo:eqpro")   return std::make_unique<PilloEqPro>();
        if (ident == "pillo:vozpro")  return std::make_unique<PilloVozPro>();
        if (ident == "pillo:vocalfx") return std::make_unique<PilloVocalFx>();
        if (ident == "pillo:doble")   return std::make_unique<PilloDoble>();
        if (ident == "pillo:hueco")   return std::make_unique<PilloHueco>();
        return nullptr;
    }

    inline juce::Array<juce::PluginDescription> descriptions()
    {
        juce::Array<juce::PluginDescription> out;
        for (const char* id : { "pillo:synth", "pillo:shape", "pillo:bass", "pillo:sampler", "pillo:tape", "pillo:gate", "pillo:tune", "pillo:key", "pillo:vocal", "pillo:vozpro", "pillo:vocalfx", "pillo:doble", "pillo:rack", "pillo:valvula", "pillo:fet", "pillo:eq", "pillo:eqpro", "pillo:color", "pillo:aire", "pillo:eco", "pillo:rebote", "pillo:sala", "pillo:reverb", "pillo:espacio", "pillo:magia", "pillo:hueco" })
            if (auto p = create (id))
            {
                juce::PluginDescription d;
                p->fillInPluginDescription (d);
                out.add (d);
            }
        return out;
    }
}
