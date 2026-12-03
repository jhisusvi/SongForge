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
        APVTS apvts;
    };

    // Editor generico: un mando por parametro, preset, y arrastrar audio (sampler)
    class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
    {
    public:
        explicit Editor (Base& b) : juce::AudioProcessorEditor (b), proc (b)
        {
            for (auto* p : proc.getParameters())
            {
                auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
                if (rp == nullptr) continue;
                auto lab = std::make_unique<juce::Label>();
                lab->setText (rp->getName (20), juce::dontSendNotification);
                lab->setJustificationType (juce::Justification::centred);
                lab->setFont (juce::FontOptions (12.0f));
                lab->setColour (juce::Label::textColourId, theme::muted);
                addAndMakeVisible (*lab);
                labels.push_back (std::move (lab));

                if (dynamic_cast<juce::AudioParameterChoice*> (rp) != nullptr)
                {
                    auto c = std::make_unique<juce::ComboBox>();
                    c->addItemList (static_cast<juce::AudioParameterChoice*> (rp)->choices, 1);
                    addAndMakeVisible (*c);
                    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, rp->paramID, *c));
                    cells.push_back (c.get());
                    combos.push_back (std::move (c));
                }
                else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr)
                {
                    auto t = std::make_unique<juce::ToggleButton>();
                    t->setButtonText ("On");
                    addAndMakeVisible (*t);
                    btnAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (proc.apvts, rp->paramID, *t));
                    cells.push_back (t.get());
                    toggles.push_back (std::move (t));
                }
                else
                {
                    auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                    s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 16);
                    s->setColour (juce::Slider::rotarySliderFillColourId, theme::strong);
                    s->setColour (juce::Slider::thumbColourId, theme::strong);
                    s->setColour (juce::Slider::textBoxTextColourId, theme::text);
                    s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                    s->setDoubleClickReturnValue (true, (double) rp->convertFrom0to1 (rp->getDefaultValue()));
                    addAndMakeVisible (*s);
                    sliderAtt.push_back (std::make_unique<APVTS::SliderAttachment> (proc.apvts, rp->paramID, *s));
                    cells.push_back (s.get());
                    sliders.push_back (std::move (s));
                }
            }
            if (proc.presetCount() > 0)
            {
                for (int i = 0; i < proc.presetCount(); ++i)
                    presetBox.addItem (proc.presetName (i), i + 1);
                presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
                presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
                addAndMakeVisible (presetBox);
            }
            if (proc.canLoadFile())
            {
                loadBtn.setButtonText (juce::String::fromUTF8 ("Cargar audio..."));
                loadBtn.onClick = [this]
                {
                    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige un audio"), juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
                    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                          [this] (const juce::FileChooser& fc)
                    {
                        if (fc.getResult() != juce::File()) { proc.loadFile (fc.getResult()); repaint(); }
                    });
                };
                addAndMakeVisible (loadBtn);
            }
            const int cols = 8;
            const int rows = ((int) cells.size() + cols - 1) / cols;
            setSize (cols * cellW + 24, 56 + (proc.canLoadFile() ? 120 : 0) + rows * cellH + 16);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
            g.drawText (proc.title, 14, 8, 220, 30, juce::Justification::centredLeft);
            if (proc.canLoadFile())
            {
                const auto r = juce::Rectangle<int> (12, 56, getWidth() - 24, 108);
                g.setColour (theme::waveBg);
                g.fillRect (r);
                g.setColour (theme::line);
                g.drawRect (r);
                if (auto th = proc.thumbnail())
                {
                    const int n = th->getNumSamples();
                    g.setColour (theme::strong);
                    for (int x = 0; x < r.getWidth() && n > 0; ++x)
                    {
                        const int a = (int) ((juce::int64) x * n / r.getWidth()), b = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * n / r.getWidth()));
                        float lo = 0.0f, hi = 0.0f;
                        const float* d = th->getReadPointer (0);
                        for (int i = a; i < b && i < n; i += juce::jmax (1, (b - a) / 16)) { lo = juce::jmin (lo, d[i]); hi = juce::jmax (hi, d[i]); }
                        const float mid = r.getCentreY();
                        g.drawVerticalLine (r.getX() + x, mid - hi * r.getHeight() * 0.48f, mid - lo * r.getHeight() * 0.48f + 1.0f);
                    }
                    g.setColour (theme::muted);
                    g.setFont (12.0f);
                    g.drawText (proc.fileLabel(), r.reduced (6, 4), juce::Justification::topLeft);
                }
                else
                {
                    g.setColour (theme::muted);
                    g.setFont (15.0f);
                    g.drawText (juce::String::fromUTF8 ("Arrastra aqu\xc3\xad un audio (o pulsa Cargar audio) y t\xc3\xb3" "calo con el teclado"),
                                r, juce::Justification::centred);
                }
            }
        }

        void resized() override
        {
            auto top = juce::Rectangle<int> (12, 10, getWidth() - 24, 28);
            if (proc.presetCount() > 0) presetBox.setBounds (top.removeFromRight (220));
            if (proc.canLoadFile()) { top.removeFromRight (8); loadBtn.setBounds (top.removeFromRight (130)); }
            const int y0 = 52 + (proc.canLoadFile() ? 120 : 0);
            const int cols = juce::jmax (1, (getWidth() - 16) / cellW);
            for (size_t i = 0; i < cells.size(); ++i)
            {
                const int cx = 12 + (int) (i % (size_t) cols) * cellW, cy = y0 + (int) (i / (size_t) cols) * cellH;
                labels[i]->setBounds (cx, cy, cellW - 4, 16);
                auto* c = cells[i];
                if (dynamic_cast<juce::Slider*> (c) != nullptr) c->setBounds (cx + 6, cy + 16, cellW - 16, cellH - 20);
                else c->setBounds (cx + 4, cy + 28, cellW - 12, 26);
            }
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override { return proc.canLoadFile() && files.size() > 0; }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            if (files.size() > 0) { proc.loadFile (juce::File (files[0])); repaint(); }
        }

    private:
        static constexpr int cellW = 96, cellH = 112;
        Base& proc;
        juce::ComboBox presetBox;
        juce::TextButton loadBtn;
        std::unique_ptr<juce::FileChooser> chooser;
        std::vector<std::unique_ptr<juce::Label>> labels;
        std::vector<juce::Component*> cells;
        std::vector<std::unique_ptr<juce::Slider>> sliders;
        std::vector<std::unique_ptr<juce::ComboBox>> combos;
        std::vector<std::unique_ptr<juce::ToggleButton>> toggles;
        std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAtt;
        std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> comboAtt;
        std::vector<std::unique_ptr<APVTS::ButtonAttachment>> btnAtt;
    };

    inline juce::AudioProcessorEditor* Base::createEditor() { return new Editor (*this); }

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
        }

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
        Bass() : Base ("pillo:bass", "Pillo Bass", true,
                       BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true), layout()) {}

        static Layout layout()
        {
            Layout l;
            l.add (cparam ("style", "Toque", juce::StringArray ("Dedo", "Pua", "Slap"), 0));
            l.add (fparam ("tone", "Brillo", 0.0f, 1.0f, 0.5f));
            l.add (fparam ("pluck", "Punto de ataque", 0.05f, 0.5f, 0.2f));
            l.add (fparam ("decay", "Duracion", 0.3f, 5.0f, 1.8f, 0.4f, "s"));
            l.add (fparam ("sub", "Sub", 0.0f, 1.0f, 0.3f));
            l.add (fparam ("drive", "Overdrive", 0.0f, 1.0f, 0.2f));
            l.add (fparam ("low", "Graves", -9.0f, 9.0f, 2.0f, 0.5f, "dB"));
            l.add (fparam ("vel", "Velocidad", 0.0f, 1.0f, 0.7f));
            l.add (fparam ("vol", "Volumen", -24.0f, 6.0f, -6.0f, 0.5f, "dB"));
            return l;
        }

        int presetCount() const override { return 4; }
        juce::String presetName (int i) const override
        {
            static const char* n[] = { "Dedo calido", "Pua brillante", "Slap seco", "Sub profundo" };
            return n[i];
        }
        void applyPreset (int i) override
        {
            struct P { float style, tone, pluck, decay, sub, drive, low; };
            static const P p[] = { { 0, 0.40f, 0.25f, 2.2f, 0.30f, 0.15f, 3 }, { 1, 0.75f, 0.12f, 1.6f, 0.10f, 0.30f, 0 },
                                   { 2, 0.90f, 0.08f, 0.9f, 0.05f, 0.40f, -2 }, { 0, 0.20f, 0.30f, 3.0f, 0.80f, 0.20f, 5 } };
            setParam ("style", p[i].style); setParam ("tone", p[i].tone); setParam ("pluck", p[i].pluck); setParam ("decay", p[i].decay);
            setParam ("sub", p[i].sub); setParam ("drive", p[i].drive); setParam ("low", p[i].low);
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            for (auto& v : voices) { v.buf.assign ((size_t) (sr / 25.0) + 16, 0.0f); v.active = false; }
            cachedLow = -100.0f;
        }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            buf.clear();
            const int n = buf.getNumSamples();
            if (n == 0 || voices[0].buf.empty()) return;
            const float lowDb = get ("low");
            if (std::abs (lowDb - cachedLow) > 0.01f)
            {
                cachedLow = lowDb;
                lowF.setCoefficients (juce::IIRCoefficients::makeLowShelf (sampleRate, 95.0, 0.7, juce::Decibels::decibelsToGain (lowDb)));
            }
            const float vol = juce::Decibels::decibelsToGain (get ("vol"));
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
                        s += (y * v.gain + std::sin (2.0f * (float) kPi * v.subPh) * sub * 0.5f * v.subAmp * v.vel) * v.amp;
                        if (v.amp < 0.0008f || ++v.age > (int) (sampleRate * 12.0)) v.active = false;
                    }
                    if (drive > 0.001f) s = std::tanh (s * (1.0f + drive * 6.0f)) / (1.0f + drive * 1.2f);
                    out[i] = lowF.processSingleSampleRaw (s) * vol;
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
            if (buf.getNumChannels() > 1) buf.copyFrom (1, 0, buf, 0, 0, n);
        }

    private:
        struct Voice
        {
            std::vector<float> buf;
            int w = 0, note = 0, age = 0;
            float len = 100.0f, lp = 0.0f, lpA = 0.6f, gLoop = 0.99f, amp = 0.0f, ampDecay = 1.0f, gain = 1.0f, vel = 1.0f;
            float subPh = 0.0f, subInc = 0.0f, subAmp = 1.0f, subDecay = 1.0f;
            bool active = false, released = false;
        };
        Voice voices[4];
        int nextVoice = 0;
        double sampleRate = 44100.0;
        juce::IIRFilter lowF;
        float cachedLow = -100.0f;
        juce::Random rnd;

        void noteOn (int note, float velocity)
        {
            Voice* v = nullptr;
            for (auto& c : voices) if (! c.active) { v = &c; break; }
            if (v == nullptr) { v = &voices[nextVoice]; nextVoice = (nextVoice + 1) % 4; }
            const float f = midiToHz ((float) note);
            const int style = (int) get ("style");
            const float tone = get ("tone"), velS = get ("vel"), decay = get ("decay");
            const float pluck = get ("pluck");
            const float vv = 1.0f - velS + velS * velocity;                      // 0..1 segun sensibilidad
            v->note = note; v->vel = vv; v->age = 0; v->released = false; v->active = true; v->lp = 0.0f;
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
            l.add (fparam ("cutoff", "Filtro", 40.0f, 20000.0f, 20000.0f, 0.15f, "Hz"));
            l.add (fparam ("res", "Resonancia", 0.0f, 1.0f, 0.1f));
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

        void prepareToPlay (double sr, int) override { sampleRate = sr; for (auto& v : voices) v.active = false; }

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
            const float gF = svfG (get ("cutoff"), sampleRate), kF = svfK (get ("res"));
            juce::ADSR::Parameters ap;
            ap.attack = get ("attack"); ap.decay = get ("decay"); ap.sustain = get ("sustain"); ap.release = get ("release");
            auto* L = buf.getWritePointer (0);
            auto* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : nullptr;
            const float* sl = s->data.getReadPointer (0);
            const float* sr = s->data.getReadPointer (1);

            int pos = 0;
            auto render = [&] (int upTo)
            {
                for (int i = pos; i < upTo; ++i)
                {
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
                        a = v.f[0].process (a, gF, kF);
                        b = v.f[1].process (b, gF, kF);
                        const float g = e * v.gain;
                        l += a * g; r += b * g;
                        v.pos += v.rate;
                        if (! v.env.isActive()) v.active = false;
                    }
                    L[i] = l * gain;
                    if (R) R[i] = r * gain;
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
                    v->f[0].reset(); v->f[1].reset();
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
        struct Voice { bool active = false, finished = false; int note = 0; double pos = 0.0, rate = 1.0; float gain = 1.0f; juce::ADSR env; Svf f[2]; };
        Voice voices[8];
        int nextVoice = 0;
        double sampleRate = 44100.0;
        mutable juce::SpinLock lock;
        std::shared_ptr<Sample> sample;
        std::shared_ptr<Sample> current() const { const juce::SpinLock::ScopedLockType sl (lock); return sample; }
    };

    //==========================================================================
    // PILLO SYNTH
    class Synth : public Base
    {
    public:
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
            l.add (fparam ("fDecay", "Env filtro", 0.02f, 3.0f, 0.4f, 0.3f, "s"));
            l.add (fparam ("key", "Seguir teclado", 0.0f, 1.0f, 0.3f));
            l.add (fparam ("attack", "Ataque", 0.001f, 5.0f, 0.005f, 0.1f, "s"));
            l.add (fparam ("decay", "Caida", 0.01f, 5.0f, 0.4f, 0.3f, "s"));
            l.add (fparam ("sustain", "Sostenido", 0.0f, 1.0f, 0.8f));
            l.add (fparam ("release", "Liberacion", 0.005f, 6.0f, 0.3f, 0.3f, "s"));
            l.add (fparam ("lfoRate", "LFO velocidad", 0.1f, 12.0f, 3.0f, 0.3f, "Hz"));
            l.add (fparam ("lfoCut", "LFO filtro", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("lfoPitch", "LFO vibrato", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("drive", "Saturacion", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("dlyMix", "Delay mezcla", 0.0f, 1.0f, 0.0f));
            l.add (fparam ("dlyTime", "Delay tiempo", 40.0f, 900.0f, 320.0f, 0.3f, "ms"));
            l.add (fparam ("dlyFb", "Delay repeticion", 0.0f, 0.9f, 0.35f));
            l.add (fparam ("rvbMix", "Reverb mezcla", 0.0f, 1.0f, 0.15f));
            l.add (fparam ("rvbSize", "Reverb tamano", 0.0f, 1.0f, 0.5f));
            l.add (fparam ("vol", "Volumen", -24.0f, 6.0f, -6.0f, 0.5f, "dB"));
            return l;
        }

        int presetCount() const override { return (int) presets().size(); }
        juce::String presetName (int i) const override { return presets()[(size_t) i].name; }
        void applyPreset (int i) override
        {
            // primero valores por defecto, luego los del preset
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) rp->setValueNotifyingHost (rp->getDefaultValue());
            for (auto& kv : presets()[(size_t) i].values) setParam (kv.first.c_str(), kv.second);
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            for (auto& v : voices) v.active = false;
            dly[0].assign ((size_t) (sr * 1.0) + 8, 0.0f); dly[1] = dly[0]; dw = 0;
            reverb.setSampleRate (sr);
            reverb.reset();
            lfoPh = 0.0;
        }

        void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override
        {
            juce::ScopedNoDenormals nd;
            buf.clear();
            const int n = buf.getNumSamples();
            if (n == 0 || dly[0].empty()) { midi.clear(); return; }
            P p = readParams();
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
                else if (m.isNoteOff()) { for (auto& v : voices) if (v.active && v.note == m.getNoteNumber()) { v.amp.noteOff(); v.gate = false; } }
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.active = false;
            }
            render (n);

            // efectos: delay y reverb, volumen
            const int dsize = (int) dly[0].size();
            const int dtime = juce::jlimit (1, dsize - 2, (int) (p.dlyTime * 0.001 * sampleRate));
            juce::Reverb::Parameters rp;
            rp.roomSize = 0.3f + 0.65f * p.rvbSize; rp.damping = 0.45f; rp.wetLevel = p.rvbMix * 0.5f; rp.dryLevel = 1.0f - p.rvbMix * 0.3f;
            rp.width = 1.0f;
            reverb.setParameters (rp);
            for (int i = 0; i < n; ++i)
            {
                float l = L[i], r = R[i];
                if (p.drive > 0.001f)
                {
                    l = std::tanh (l * (1.0f + p.drive * 4.0f)) / (1.0f + p.drive * 0.9f);
                    r = std::tanh (r * (1.0f + p.drive * 4.0f)) / (1.0f + p.drive * 0.9f);
                }
                if (p.dlyMix > 0.001f)
                {
                    const int rd = (dw - dtime + dsize) % dsize;
                    const float dl = dly[0][(size_t) rd], dr = dly[1][(size_t) rd];
                    dly[0][(size_t) dw] = l + dr * p.dlyFb;           // repeticion cruzada (ping-pong)
                    dly[1][(size_t) dw] = r + dl * p.dlyFb;
                    l += dl * p.dlyMix; r += dr * p.dlyMix;
                }
                else { dly[0][(size_t) dw] = 0.0f; dly[1][(size_t) dw] = 0.0f; }
                dw = (dw + 1) % dsize;
                L[i] = l; R[i] = r;
            }
            if (p.rvbMix > 0.001f && buf.getNumChannels() > 1) reverb.processStereo (L, R, n);
            const float g = juce::Decibels::decibelsToGain (p.vol);
            buf.applyGain (g);
        }

    private:
        struct P
        {
            int waveA, waveB, semiB, unison;
            float mixB, detB, sub, uniDet, cutoff, res, envAmt, fDecay, key, lfoCut, lfoPitch, drive, dlyMix, dlyFb, rvbMix, rvbSize, vol;
            double lfoRate, dlyTime;
            juce::ADSR::Parameters amp;
        };
        struct Voice
        {
            bool active = false, gate = false;
            int note = 0;
            float vel = 1.0f, freq = 440.0f, fenv = 1.0f, fenvCoef = 0.999f;
            double phA[5] {}, phB[5] {}, phSub = 0.0;
            juce::ADSR amp;
            Svf f[2];
        };
        struct Preset { juce::String name; std::map<std::string, float> values; };

        Voice voices[8];
        int nextVoice = 0;
        double sampleRate = 44100.0, lfoPh = 0.0;
        std::vector<float> dly[2];
        int dw = 0;
        juce::Reverb reverb;

        P readParams() const
        {
            P p;
            p.waveA = (int) get ("waveA"); p.waveB = (int) get ("waveB"); p.semiB = (int) get ("semiB"); p.unison = (int) get ("unison");
            p.mixB = get ("mixB"); p.detB = get ("detB"); p.sub = get ("sub"); p.uniDet = get ("uniDet");
            p.cutoff = get ("cutoff"); p.res = get ("res"); p.envAmt = get ("envAmt"); p.fDecay = get ("fDecay"); p.key = get ("key");
            p.lfoCut = get ("lfoCut"); p.lfoPitch = get ("lfoPitch"); p.drive = get ("drive");
            p.dlyMix = get ("dlyMix"); p.dlyFb = get ("dlyFb"); p.rvbMix = get ("rvbMix"); p.rvbSize = get ("rvbSize");
            p.vol = get ("vol"); p.lfoRate = get ("lfoRate"); p.dlyTime = get ("dlyTime");
            p.amp.attack = get ("attack"); p.amp.decay = get ("decay"); p.amp.sustain = get ("sustain"); p.amp.release = get ("release");
            return p;
        }

        void noteOn (int note, float vel, const P& p)
        {
            Voice* v = nullptr;
            for (auto& c : voices) if (! c.active) { v = &c; break; }
            if (v == nullptr) { v = &voices[nextVoice]; nextVoice = (nextVoice + 1) % 8; }
            v->active = true; v->gate = true; v->note = note; v->vel = 0.35f + 0.65f * vel;
            v->freq = midiToHz ((float) note);
            v->fenv = 1.0f;
            v->fenvCoef = std::exp (-1.0f / (juce::jmax (0.005f, p.fDecay) * (float) sampleRate));
            for (int u = 0; u < 5; ++u) { v->phA[u] = rnd.nextDouble(); v->phB[u] = rnd.nextDouble(); }
            v->phSub = 0.0;
            v->amp.setSampleRate (sampleRate);
            v->amp.setParameters (p.amp);
            v->amp.noteOn();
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
            // filtro (control cada 16 muestras)
            const float fe = v.fenv;
            double fc = p.cutoff * std::pow (2.0, (double) (p.envAmt * fe * 5.0f + lfo * p.lfoCut * 2.0f)
                                                    + (double) p.key * std::log2 ((double) v.freq / 261.63));
            const float g = svfG (fc, sampleRate), k = svfK (p.res);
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
                    const float panL = 0.5f - 0.35f * spread, panR = 0.5f + 0.35f * spread;
                    l += o * panL * 1.4f; r += o * panR * 1.4f;
                }
                v.phSub += fA / sampleRate * 0.5; if (v.phSub >= 1.0) v.phSub -= 1.0;
                const float sb = (float) std::sin (2.0 * kPi * v.phSub) * p.sub;
                l = (l * norm + sb) * 0.5f; r = (r * norm + sb) * 0.5f;
                l = v.f[0].process (l, g, k); r = v.f[1].process (r, g, k);
                const float e = v.amp.getNextSample() * v.vel;
                L[s] += l * e; R[s] += r * e;
                v.fenv *= v.fenvCoef;
            }
            if (! v.amp.isActive()) v.active = false;
        }

        juce::Random rnd;

        static const std::vector<Preset>& presets()
        {
            static const std::vector<Preset> list = []
            {
                std::vector<Preset> p;
                auto add = [&p] (const char* n, std::map<std::string, float> v) { p.push_back ({ juce::String::fromUTF8 (n), std::move (v) }); };
                add ("Init", {});
                add ("Bajo 808 Sub", { { "waveA", 0 }, { "mixB", 0 }, { "sub", 0.5f }, { "cutoff", 1400 }, { "res", 0.1f }, { "envAmt", 0 },
                                       { "attack", 0.002f }, { "decay", 1.6f }, { "sustain", 0.5f }, { "release", 0.25f }, { "drive", 0.35f }, { "rvbMix", 0 }, { "vol", -4 } });
                add ("Lead Sierra", { { "waveA", 2 }, { "waveB", 2 }, { "mixB", 0.6f }, { "detB", 12 }, { "unison", 3 }, { "uniDet", 16 }, { "cutoff", 5200 },
                                      { "res", 0.3f }, { "envAmt", 0.35f }, { "fDecay", 0.5f }, { "sustain", 0.85f }, { "release", 0.25f }, { "dlyMix", 0.25f }, { "rvbMix", 0.2f } });
                add ("Pad Calido", { { "waveA", 2 }, { "waveB", 1 }, { "mixB", 0.5f }, { "unison", 4 }, { "uniDet", 18 }, { "cutoff", 1900 }, { "res", 0.15f },
                                     { "envAmt", 0.2f }, { "fDecay", 1.5f }, { "attack", 0.9f }, { "decay", 1.0f }, { "sustain", 0.9f }, { "release", 1.6f },
                                     { "lfoCut", 0.12f }, { "lfoRate", 0.4f }, { "rvbMix", 0.35f }, { "rvbSize", 0.7f } });
                add ("Pluck Dulce", { { "waveA", 3 }, { "waveB", 0 }, { "mixB", 0.4f }, { "semiB", 12 }, { "cutoff", 1500 }, { "res", 0.2f }, { "envAmt", 0.7f },
                                      { "fDecay", 0.22f }, { "attack", 0.001f }, { "decay", 0.5f }, { "sustain", 0.0f }, { "release", 0.3f }, { "dlyMix", 0.3f }, { "rvbMix", 0.25f } });
                add ("Teclas Electricas", { { "waveA", 0 }, { "waveB", 1 }, { "mixB", 0.35f }, { "semiB", 12 }, { "cutoff", 4500 }, { "envAmt", 0.25f },
                                            { "fDecay", 0.35f }, { "decay", 1.2f }, { "sustain", 0.3f }, { "release", 0.4f }, { "lfoPitch", 0.05f }, { "rvbMix", 0.2f } });
                add ("Cuerdas Anchas", { { "waveA", 2 }, { "waveB", 2 }, { "mixB", 0.5f }, { "detB", 10 }, { "unison", 5 }, { "uniDet", 22 }, { "cutoff", 3500 },
                                         { "attack", 0.5f }, { "decay", 0.8f }, { "sustain", 0.9f }, { "release", 1.0f }, { "rvbMix", 0.3f }, { "rvbSize", 0.65f } });
                add ("Arpegio Cristal", { { "waveA", 1 }, { "waveB", 0 }, { "mixB", 0.5f }, { "semiB", 12 }, { "cutoff", 7000 }, { "envAmt", 0.4f }, { "fDecay", 0.2f },
                                          { "decay", 0.35f }, { "sustain", 0.0f }, { "release", 0.4f }, { "dlyMix", 0.4f }, { "dlyTime", 375 }, { "dlyFb", 0.5f },
                                          { "rvbMix", 0.35f }, { "rvbSize", 0.7f } });
                add ("Bajo Reese", { { "waveA", 2 }, { "waveB", 2 }, { "mixB", 0.8f }, { "detB", 22 }, { "unison", 2 }, { "uniDet", 14 }, { "cutoff", 700 },
                                     { "res", 0.3f }, { "envAmt", 0.1f }, { "lfoCut", 0.3f }, { "lfoRate", 0.5f }, { "sub", 0.3f }, { "drive", 0.3f }, { "rvbMix", 0 } });
                add ("Coro Etereo", { { "waveA", 0 }, { "waveB", 1 }, { "mixB", 0.5f }, { "semiB", 12 }, { "unison", 3 }, { "uniDet", 12 }, { "cutoff", 5000 },
                                      { "attack", 1.2f }, { "decay", 1.0f }, { "sustain", 0.9f }, { "release", 2.5f }, { "lfoPitch", 0.1f }, { "lfoRate", 5 },
                                      { "rvbMix", 0.6f }, { "rvbSize", 0.85f } });
                return p;
            }();
            return list;
        }
    };

    //==========================================================================
    inline std::unique_ptr<juce::AudioPluginInstance> create (const juce::String& ident)
    {
        if (ident == "pillo:tape")    return std::make_unique<Tape>();
        if (ident == "pillo:bass")    return std::make_unique<Bass>();
        if (ident == "pillo:sampler") return std::make_unique<Sampler>();
        if (ident == "pillo:synth")   return std::make_unique<Synth>();
        return nullptr;
    }

    inline juce::Array<juce::PluginDescription> descriptions()
    {
        juce::Array<juce::PluginDescription> out;
        for (const char* id : { "pillo:synth", "pillo:bass", "pillo:sampler", "pillo:tape" })
            if (auto p = create (id))
            {
                juce::PluginDescription d;
                p->fillInPluginDescription (d);
                out.add (d);
            }
        return out;
    }
}
