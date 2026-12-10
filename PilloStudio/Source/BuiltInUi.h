#pragma once
// Interfaz de los instrumentos internos (se incluye desde BuiltIn.h)
// Aspecto: plateado / gris, con mandos, LEDs y pantalla de sonidos.
namespace builtin
{
    //==========================================================================
    struct SilverLnF : public juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override
        {
            const float r = (float) juce::jmin (w, h) * 0.5f - 3.0f;
            if (r < 6.0f) return;
            const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
            const float ang = start + pos * (end - start);
            juce::Path track, val;
            track.addCentredArc (cx, cy, r, r, 0.0f, start, end, true);
            val.addCentredArc (cx, cy, r, r, 0.0f, start, ang, true);
            g.setColour (theme::line);
            g.strokePath (track, juce::PathStrokeType (2.5f));
            g.setColour (theme::strong);
            g.strokePath (val, juce::PathStrokeType (2.5f));
            const float br = r * 0.76f;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f4f4), cx - br * 0.5f, cy - br * 0.7f,
                                                     juce::Colour (0xff8e8e8e), cx + br * 0.5f, cy + br * 0.8f, false));
            g.fillEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f);
            g.setColour (juce::Colour (0xff333333));
            g.drawEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f, 1.2f);
            const float len = br * 0.92f;
            g.setColour (theme::strong);
            g.drawLine (cx + std::sin (ang) * br * 0.25f, cy - std::cos (ang) * br * 0.25f,
                        cx + std::sin (ang) * len, cy - std::cos (ang) * len, 2.2f);
        }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
        {
            auto r = b.getLocalBounds().toFloat();
            const float d = juce::jmin (r.getHeight() - 2.0f, 14.0f);
            const juce::Rectangle<float> led (r.getX() + 2.0f, r.getCentreY() - d * 0.5f, d, d);
            const bool on = b.getToggleState();
            g.setColour (on ? juce::Colour (0xff1c1c1c) : juce::Colour (0xffe6e6e6));
            g.fillEllipse (led);
            g.setColour (juce::Colour (0xff555555));
            g.drawEllipse (led, 1.2f);
            if (on)
            {
                g.setColour (juce::Colours::white);
                g.fillEllipse (led.reduced (d * 0.32f));
            }
            g.setColour (theme::text);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (b.getButtonText(), (int) (led.getRight() + 4.0f), 0, (int) (r.getWidth() - led.getRight() - 4.0f), (int) r.getHeight(),
                        juce::Justification::centredLeft);
        }
    };

    //==========================================================================
    class Knob : public juce::Component
    {
    public:
        Knob (Base& b, const juce::String& paramId, const juce::String& label, bool showValue)
            : showVal (showValue)
        {
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            addAndMakeVisible (slider);
            for (auto* l : { &name, &value })
            {
                l->setJustificationType (juce::Justification::centred);
                l->setInterceptsMouseClicks (false, false);
                addAndMakeVisible (*l);
            }
            name.setText (label, juce::dontSendNotification);
            name.setFont (juce::FontOptions (11.0f));
            name.setColour (juce::Label::textColourId, theme::muted);
            value.setFont (juce::FontOptions (11.0f));
            value.setColour (juce::Label::textColourId, theme::text);
            value.setVisible (showVal);
            if (auto* p = b.apvts.getParameter (paramId))
            {
                att = std::make_unique<APVTS::SliderAttachment> (b.apvts, paramId, slider);
                slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
            }
            slider.onValueChange = [this]
            {
                refresh();
                if (onReadout) onReadout (name.getText() + ": " + slider.getTextFromValue (slider.getValue()));
            };
            refresh();
        }
        void refresh() { value.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); }
        void resized() override
        {
            auto b = getLocalBounds();
            name.setBounds (b.removeFromBottom (13));
            if (showVal) value.setBounds (b.removeFromBottom (13));
            slider.setBounds (b);
        }
        std::function<void (const juce::String&)> onReadout;
    private:
        bool showVal;
        juce::Slider slider;
        juce::Label name, value;
        std::unique_ptr<APVTS::SliderAttachment> att;
    };

    struct ComboCell
    {
        juce::ComboBox box;
        std::unique_ptr<APVTS::ComboBoxAttachment> att;
        ComboCell (Base& b, const juce::String& id)
        {
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (b.apvts.getParameter (id)))
            {
                box.addItemList (c->choices, 1);
                att = std::make_unique<APVTS::ComboBoxAttachment> (b.apvts, id, box);
            }
        }
    };

    struct LedCell
    {
        juce::ToggleButton btn;
        std::unique_ptr<APVTS::ButtonAttachment> att;
        LedCell (Base& b, const juce::String& id, const juce::String& text)
        {
            btn.setButtonText (text);
            if (b.apvts.getParameter (id) != nullptr) att = std::make_unique<APVTS::ButtonAttachment> (b.apvts, id, btn);
        }
    };

    //==========================================================================
    // Rejilla generica de parametros (para Bass, Sampler, Tape y el editor "Sonido" del Synth)
    class ParamGrid : public juce::Component
    {
    public:
        static constexpr int cellW = 92, cellH = 100;

        explicit ParamGrid (Base& b, std::vector<juce::String> ids = {})
        {
            std::vector<juce::RangedAudioParameter*> ps;
            if (ids.empty())
            {
                for (auto* p : b.getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) ps.push_back (rp);
            }
            else
                for (auto& id : ids)
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (b.apvts.getParameter (id))) ps.push_back (rp);

            for (auto* rp : ps)
            {
                Cell c;
                if (dynamic_cast<juce::AudioParameterChoice*> (rp) != nullptr)
                {
                    c.combo = std::make_unique<ComboCell> (b, rp->paramID);
                    addAndMakeVisible (c.combo->box);
                    c.label = std::make_unique<juce::Label>();
                    c.label->setText (rp->getName (20), juce::dontSendNotification);
                }
                else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr)
                {
                    c.led = std::make_unique<LedCell> (b, rp->paramID, rp->getName (14));
                    addAndMakeVisible (c.led->btn);
                }
                else
                {
                    c.knob = std::make_unique<Knob> (b, rp->paramID, rp->getName (16), true);
                    addAndMakeVisible (*c.knob);
                }
                if (c.label != nullptr)
                {
                    c.label->setJustificationType (juce::Justification::centred);
                    c.label->setFont (juce::FontOptions (11.0f));
                    c.label->setColour (juce::Label::textColourId, theme::muted);
                    addAndMakeVisible (*c.label);
                }
                cells.push_back (std::move (c));
            }
        }

        int heightForWidth (int w) const
        {
            const int cols = juce::jmax (1, w / cellW);
            return ((int) cells.size() + cols - 1) / cols * cellH;
        }

        void resized() override
        {
            const int cols = juce::jmax (1, getWidth() / cellW);
            for (size_t i = 0; i < cells.size(); ++i)
            {
                const int cx = (int) (i % (size_t) cols) * cellW, cy = (int) (i / (size_t) cols) * cellH;
                auto& c = cells[i];
                if (c.knob) c.knob->setBounds (cx + 4, cy + 2, cellW - 8, cellH - 6);
                if (c.combo) { c.combo->box.setBounds (cx + 4, cy + 30, cellW - 8, 24); c.label->setBounds (cx, cy + 56, cellW, 14); }
                if (c.led) c.led->btn.setBounds (cx + 6, cy + 34, cellW - 12, 22);
            }
        }

    private:
        struct Cell
        {
            std::unique_ptr<Knob> knob;
            std::unique_ptr<ComboCell> combo;
            std::unique_ptr<LedCell> led;
            std::unique_ptr<juce::Label> label;
        };
        std::vector<Cell> cells;
    };

    // Ventana generica: rejilla + preset + cargar audio (sampler)
    class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
    {
    public:
        explicit Editor (Base& b) : juce::AudioProcessorEditor (b), proc (b), grid (b)
        {
            setLookAndFeel (&look);
            addAndMakeVisible (grid);
            if (proc.presetCount() > 0)
            {
                for (int i = 0; i < proc.presetCount(); ++i) presetBox.addItem (proc.presetName (i), i + 1);
                presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
                presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
                addAndMakeVisible (presetBox);
            }
            if (proc.canLoadFile())
            {
                loadBtn.setButtonText ("Cargar audio...");
                loadBtn.onClick = [this]
                {
                    chooser = std::make_unique<juce::FileChooser> ("Elige un audio", juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
                    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                          [this] (const juce::FileChooser& fc)
                    {
                        if (fc.getResult() != juce::File()) { proc.loadFile (fc.getResult()); repaint(); }
                    });
                };
                addAndMakeVisible (loadBtn);
            }
            const int w = 8 * ParamGrid::cellW + 24;
            top = 48 + (proc.canLoadFile() ? 120 : 0);
            setSize (w, top + grid.heightForWidth (w - 24) + 12);
        }
        ~Editor() override { setLookAndFeel (nullptr); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
            g.drawText (proc.title, 14, 8, 220, 30, juce::Justification::centredLeft);
            if (proc.canLoadFile())
            {
                const auto r = juce::Rectangle<int> (12, 48, getWidth() - 24, 108);
                g.setColour (theme::waveBg);
                g.fillRect (r);
                g.setColour (theme::line);
                g.drawRect (r);
                if (auto th = proc.thumbnail())
                {
                    const int n = th->getNumSamples();
                    g.setColour (theme::strong);
                    const float* d = th->getReadPointer (0);
                    for (int x = 0; x < r.getWidth() && n > 0; ++x)
                    {
                        const int a = (int) ((juce::int64) x * n / r.getWidth()), b = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * n / r.getWidth()));
                        float lo = 0.0f, hi = 0.0f;
                        for (int i = a; i < b && i < n; i += juce::jmax (1, (b - a) / 16)) { lo = juce::jmin (lo, d[i]); hi = juce::jmax (hi, d[i]); }
                        const float mid = (float) r.getCentreY();
                        g.drawVerticalLine (r.getX() + x, mid - hi * (float) r.getHeight() * 0.48f, mid - lo * (float) r.getHeight() * 0.48f + 1.0f);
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
            auto t = juce::Rectangle<int> (12, 10, getWidth() - 24, 28);
            if (proc.presetCount() > 0) presetBox.setBounds (t.removeFromRight (220));
            if (proc.canLoadFile()) { t.removeFromRight (8); loadBtn.setBounds (t.removeFromRight (130)); }
            grid.setBounds (12, top, getWidth() - 24, getHeight() - top - 8);
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override { return proc.canLoadFile() && files.size() > 0; }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            if (files.size() > 0) { proc.loadFile (juce::File (files[0])); repaint(); }
        }

    private:
        Base& proc;
        SilverLnF look;
        ParamGrid grid;
        int top = 48;
        juce::ComboBox presetBox;
        juce::TextButton loadBtn;
        std::unique_ptr<juce::FileChooser> chooser;
    };

    inline juce::AudioProcessorEditor* Base::createEditor() { return new Editor (*this); }


    //==========================================================================
    // Panel con titulo y rejilla de mandos (para Bass y Sampler)
    class PanelBox : public juce::Component
    {
    public:
        PanelBox (Base& b, const juce::String& t, std::vector<juce::String> ids, std::vector<juce::String> labels, juce::Component* host)
            : title (t)
        {
            for (size_t i = 0; i < ids.size(); ++i)
            {
                auto* rp = b.apvts.getParameter (ids[i]);
                if (rp == nullptr) continue;
                if (dynamic_cast<juce::AudioParameterChoice*> (rp) != nullptr)
                {
                    auto c = std::make_unique<ComboCell> (b, ids[i]);
                    addAndMakeVisible (c->box); combos.push_back (std::move (c)); order.push_back ({ &combos.back()->box, 1 });
                }
                else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr)
                {
                    auto l = std::make_unique<LedCell> (b, ids[i], labels[i]);
                    addAndMakeVisible (l->btn); leds.push_back (std::move (l)); order.push_back ({ &leds.back()->btn, 2 });
                }
                else
                {
                    auto k = std::make_unique<Knob> (b, ids[i], labels[i], false);
                    k->onReadout = [host] (const juce::String& t2) { if (auto* e = dynamic_cast<ReadoutHost*> (host)) e->setReadout (t2); };
                    addAndMakeVisible (*k); knobs.push_back (std::move (k)); order.push_back ({ knobs.back().get(), 0 });
                }
            }
        }
        struct ReadoutHost { virtual ~ReadoutHost() = default; virtual void setReadout (const juce::String&) = 0; };

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
            g.setColour (theme::strong);
            g.fillRoundedRectangle (6.0f, 5.0f, (float) juce::jmin (getWidth() - 12, 130), 17.0f, 3.0f);
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (title, 12, 5, 124, 17, juce::Justification::centredLeft);
        }
        void resized() override
        {
            // los mandos se reparten en una fila; combos y LEDs ocupan una celda mas baja
            const int n = (int) order.size();
            if (n == 0) return;
            const int cw = (getWidth() - 12) / n;
            for (int i = 0; i < n; ++i)
            {
                const int x = 6 + i * cw;
                auto* c = order[(size_t) i].first;
                if (order[(size_t) i].second == 0) c->setBounds (x, 28, cw, getHeight() - 32);
                else if (order[(size_t) i].second == 1) c->setBounds (x + 2, 38, cw - 4, 26);
                else c->setBounds (x + 2, 40, cw - 4, 22);
            }
        }
    private:
        juce::String title;
        std::vector<std::unique_ptr<Knob>> knobs;
        std::vector<std::unique_ptr<ComboCell>> combos;
        std::vector<std::unique_ptr<LedCell>> leds;
        std::vector<std::pair<juce::Component*, int>> order;
    };

    // Ventana del Bass: toque + sonidos arriba, mandos de sonido, ecualizador, niveles/efectos
    class BassEditor : public juce::AudioProcessorEditor, public PanelBox::ReadoutHost
    {
    public:
        explicit BassEditor (Bass& b)
            : juce::AudioProcessorEditor (b), bass (b),
              sound (b, "Sonido de la cuerda", { "style", "tone", "pluck", "decay", "vel", "noise", "mono", "sub" },
                     { "", "brillo", "punto", "duracion", "velocidad", "ruido dedo", "mono", "sub" }, this),
              eq (b, "Equalizer", { "low", "eqLoMid", "eqHiMid", "eqTreble" }, { "bass", "lo mid", "hi mid", "treble" }, this),
              fx (b, "Efectos", { "drive", "comp", "chorus", "dlyMix", "rvbMix" }, { "overdrive", "comp", "chorus", "delay", "reverb" }, this),
              out (b, "Output", { "vol" }, { "vol" }, this)
        {
            setLookAndFeel (&look);
            for (int i = 0; i < bass.presetCount(); ++i) presetBox.addItem (bass.presetName (i), i + 1);
            presetBox.setSelectedId (bass.getCurrentProgram() + 1, juce::dontSendNotification);
            presetBox.onChange = [this] { bass.setCurrentProgram (presetBox.getSelectedId() - 1); };
            addAndMakeVisible (presetBox);
            for (auto* c : { (juce::Component*) &sound, (juce::Component*) &eq, (juce::Component*) &fx, (juce::Component*) &out }) addAndMakeVisible (c);
            for (int i = 0; i < 24; ++i) keys.add (i);
            readout.setColour (juce::Label::textColourId, theme::muted);
            readout.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (readout);
            setSize (900, 400);
        }
        ~BassEditor() override { setLookAndFeel (nullptr); }

        void setReadout (const juce::String& t) override { readout.setText (t, juce::dontSendNotification); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
            g.drawText ("pillo bass", 14, 8, 200, 32, juce::Justification::centredLeft);
            // diapason decorativo: 4 cuerdas, ilumina las notas que suenan por las teclas pulsadas con el raton
            const auto fb = juce::Rectangle<float> (14.0f, 190.0f, (float) getWidth() - 28.0f, 92.0f);
            g.setColour (juce::Colour (0xffd8d8d8));
            g.fillRoundedRectangle (fb, 5.0f);
            g.setColour (juce::Colour (0xff8a8a8a));
            const int frets = 16;
            for (int f = 0; f <= frets; ++f)
                g.drawVerticalLine ((int) (fb.getX() + fb.getWidth() * (float) f / (float) frets), fb.getY(), fb.getBottom());
            g.setColour (theme::strong);
            for (int s = 0; s < 4; ++s)
                g.drawHorizontalLine ((int) (fb.getY() + 12.0f + (float) s * 22.0f), fb.getX(), fb.getRight());
            g.setColour (juce::Colour (0xff555555));
            for (int f : { 3, 5, 7, 9, 12, 15 })
                g.fillEllipse (fb.getX() + fb.getWidth() * ((float) f - 0.5f) / (float) frets - 4.0f, fb.getCentreY() - 4.0f, 8.0f, 8.0f);
            if (pressedString >= 0)
            {
                g.setColour (juce::Colour (0xff1c1c1c));
                g.fillEllipse (fb.getX() + fb.getWidth() * ((float) pressedFret + 0.5f) / (float) frets - 9.0f,
                               fb.getY() + 12.0f + (float) pressedString * 22.0f - 9.0f, 18.0f, 18.0f);
            }
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText ("Pulsa en el diapason para tocar (cuerdas E A D G, trastes 0-15)", (int) fb.getX(), (int) fb.getBottom() + 4, 500, 16, juce::Justification::centredLeft);
        }

        void resized() override
        {
            presetBox.setBounds (getWidth() - 250, 12, 236, 26);
            readout.setBounds (230, 12, getWidth() - 500, 26);
            sound.setBounds (10, 50, 520, 130);
            eq.setBounds (536, 50, 250, 130);
            out.setBounds (792, 50, 98, 130);
            fx.setBounds (10, 304, 520, 90);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto fb = juce::Rectangle<int> (14, 190, getWidth() - 28, 92);
            if (! fb.contains (e.getPosition())) return;
            const int s = juce::jlimit (0, 3, (e.y - fb.getY()) / 23);
            const int f = juce::jlimit (0, 15, (e.x - fb.getX()) * 16 / fb.getWidth());
            static const int open[4] = { 43, 38, 33, 28 };          // G D A E (de arriba abajo, grave abajo)
            pressedString = s; pressedFret = f; pressedNote = open[s] + f;
            juce::MidiBuffer m;
            m.addEvent (juce::MidiMessage::noteOn (1, pressedNote, 0.85f), 0);
            pending = m;
            sendNote (true);
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (pressedNote >= 0) sendNote (false);
            pressedString = -1; pressedNote = -1; repaint();
        }

    private:
        // El editor no tiene acceso al motor: las notas de prueba se encolan en el propio instrumento
        void sendNote (bool on)
        {
            bass.previewNote (pressedNote, on);
        }
        Bass& bass;
        SilverLnF look;
        PanelBox sound, eq, fx, out;
        juce::ComboBox presetBox;
        juce::Label readout;
        juce::Array<int> keys;
        juce::MidiBuffer pending;
        int pressedString = -1, pressedFret = 0, pressedNote = -1;
    };

    inline juce::AudioProcessorEditor* Bass::createEditor() { return new BassEditor (*this); }

    // Ventana del Sampler: onda con inicio/final arrastrables + paneles
    class SamplerEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, public PanelBox::ReadoutHost
    {
    public:
        explicit SamplerEditor (Sampler& s)
            : juce::AudioProcessorEditor (s), sampler (s),
              pitch (s, "Pitch", { "root", "tune", "fine", "keytrack" }, { "nota orig.", "tune", "fine", "teclado" }, this),
              play (s, "Play", { "loop", "reverse", "start", "end" }, { "loop", "reverse", "inicio", "final" }, this),
              filter (s, "Filter", { "fType", "cutoff", "res", "drive" }, { "", "cutoff", "res", "drive" }, this),
              env (s, "ADSR", { "attack", "decay", "sustain", "release" }, { "attack", "decay", "sustain", "release" }, this),
              lfo (s, "LFO", { "lfoRate", "lfoPitch", "lfoCut", "lfoAmp" }, { "rate", "pitch", "filter", "vol" }, this),
              outp (s, "Output", { "width", "pan", "vel", "gain" }, { "width", "pan", "vel", "vol" }, this)
        {
            setLookAndFeel (&look);
            for (auto* c : { (juce::Component*) &pitch, (juce::Component*) &play, (juce::Component*) &filter,
                             (juce::Component*) &env, (juce::Component*) &lfo, (juce::Component*) &outp }) addAndMakeVisible (c);
            loadBtn.setButtonText ("Cargar audio...");
            loadBtn.onClick = [this]
            {
                chooser = std::make_unique<juce::FileChooser> ("Elige un audio", juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [this] (const juce::FileChooser& fc)
                { if (fc.getResult() != juce::File()) { sampler.loadFile (fc.getResult()); repaint(); } });
            };
            addAndMakeVisible (loadBtn);
            readout.setColour (juce::Label::textColourId, theme::muted);
            readout.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (readout);
            setSize (960, 560);
        }
        ~SamplerEditor() override { setLookAndFeel (nullptr); }
        void setReadout (const juce::String& t) override { readout.setText (t, juce::dontSendNotification); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
            g.drawText ("pillo sampler", 14, 8, 240, 32, juce::Justification::centredLeft);
            const auto r = waveR();
            g.setColour (juce::Colour (0xff2a2c2e));
            g.fillRoundedRectangle (r.toFloat(), 6.0f);
            auto th = sampler.thumbnail();
            const float st = sampler.apvts.getRawParameterValue ("start")->load(), en = sampler.apvts.getRawParameterValue ("end")->load();
            if (th)
            {
                const int n = th->getNumSamples();
                const float* d = th->getReadPointer (0);
                const int x0 = r.getX() + (int) (st * (float) r.getWidth()), x1 = r.getX() + (int) (en * (float) r.getWidth());
                g.setColour (juce::Colour (0xff484b4e));
                g.fillRect (x0, r.getY(), juce::jmax (1, x1 - x0), r.getHeight());
                for (int x = 0; x < r.getWidth() && n > 0; ++x)
                {
                    const int a = (int) ((juce::int64) x * n / r.getWidth()), b = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * n / r.getWidth()));
                    float lo = 0.0f, hi = 0.0f;
                    for (int i = a; i < b && i < n; i += juce::jmax (1, (b - a) / 16)) { lo = juce::jmin (lo, d[i]); hi = juce::jmax (hi, d[i]); }
                    const bool inside = r.getX() + x >= x0 && r.getX() + x <= x1;
                    g.setColour (inside ? juce::Colour (0xfff0f0f0) : juce::Colour (0xff8a8d90));
                    const float mid = (float) r.getCentreY();
                    g.drawVerticalLine (r.getX() + x, mid - hi * (float) r.getHeight() * 0.48f, mid - lo * (float) r.getHeight() * 0.48f + 1.0f);
                }
                g.setColour (juce::Colours::white);
                g.fillRect (x0 - 1, r.getY(), 3, r.getHeight());
                g.fillRect (x1 - 1, r.getY(), 3, r.getHeight());
                g.setFont (12.0f);
                g.setColour (juce::Colour (0xffb0b3b6));
                g.drawText (sampler.fileLabel(), r.reduced (8, 4), juce::Justification::topLeft);
            }
            else
            {
                g.setColour (juce::Colour (0xffb0b3b6));
                g.setFont (16.0f);
                g.drawText (juce::String::fromUTF8 ("Arrastra aqu\xc3\xad un audio (o pulsa Cargar audio) y t\xc3\xb3" "calo con el teclado"), r, juce::Justification::centred);
            }
        }

        void resized() override
        {
            loadBtn.setBounds (getWidth() - 150, 12, 136, 26);
            readout.setBounds (270, 12, getWidth() - 440, 26);
            const int y = 280, h = 130, w = getWidth() - 20;
            pitch.setBounds (10, y, w * 28 / 100 - 4, h);
            play.setBounds (10 + w * 28 / 100, y, w * 28 / 100 - 4, h);
            filter.setBounds (10 + w * 56 / 100, y, w * 44 / 100, h);
            env.setBounds (10, y + h + 8, w * 40 / 100 - 4, h);
            lfo.setBounds (10 + w * 40 / 100, y + h + 8, w * 30 / 100 - 4, h);
            outp.setBounds (10 + w * 70 / 100, y + h + 8, w * 30 / 100, h);
        }

        void mouseDown (const juce::MouseEvent& e) override { dragging = pick (e); mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging < 0) return;
            const auto r = waveR();
            const float v = juce::jlimit (0.0f, 1.0f, (float) (e.x - r.getX()) / (float) r.getWidth());
            auto* st = sampler.apvts.getParameter ("start");
            auto* en = sampler.apvts.getParameter ("end");
            if (dragging == 0) st->setValueNotifyingHost (juce::jmin (v, en->getValue() - 0.01f));
            else en->setValueNotifyingHost (juce::jmax (v, st->getValue() + 0.01f));
            repaint (waveR());
        }
        void mouseUp (const juce::MouseEvent&) override { dragging = -1; }

        bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() > 0; }
        void filesDropped (const juce::StringArray& f, int, int) override { if (f.size() > 0) { sampler.loadFile (juce::File (f[0])); repaint(); } }

    private:
        juce::Rectangle<int> waveR() const { return { 10, 48, getWidth() - 20, 220 }; }
        int pick (const juce::MouseEvent& e) const
        {
            const auto r = waveR();
            if (! r.contains (e.getPosition())) return -1;
            const float st = sampler.apvts.getRawParameterValue ("start")->load(), en = sampler.apvts.getRawParameterValue ("end")->load();
            const float x = (float) (e.x - r.getX()) / (float) r.getWidth();
            return std::abs (x - st) <= std::abs (x - en) ? 0 : 1;
        }
        Sampler& sampler;
        SilverLnF look;
        PanelBox pitch, play, filter, env, lfo, outp;
        juce::TextButton loadBtn;
        juce::Label readout;
        std::unique_ptr<juce::FileChooser> chooser;
        int dragging = -1;
    };

    inline juce::AudioProcessorEditor* Sampler::createEditor() { return new SamplerEditor (*this); }

    //==========================================================================
    // Pantalla de sonidos del Synth: categorias a la izquierda, sonidos a la derecha
    class PresetScreen : public juce::Component
    {
    public:
        explicit PresetScreen (Synth& s) : synth (s)
        {
            for (int i = 0; i < synth.presetCount(); ++i)
                if (! cats.contains (synth.presetCat (i))) cats.add (synth.presetCat (i));
            refresh();
        }
        void refresh()
        {
            const int cur = synth.getCurrentProgram();
            if (cur >= 0 && cur < synth.presetCount()) selCat = cats.indexOf (synth.presetCat (cur));
            repaint();
        }
        std::function<void()> onPick;

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            g.setColour (juce::Colour (0xff2a2c2e));
            g.fillRoundedRectangle (b, 6.0f);
            g.setColour (juce::Colour (0xff6a6d70));
            g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.5f);
            const int split = getWidth() * 36 / 100;
            g.setColour (juce::Colour (0xff4c4f52));
            g.drawVerticalLine (split, 8.0f, (float) getHeight() - 8.0f);
            g.setFont (juce::FontOptions (11.0f));
            g.setColour (juce::Colour (0xff9a9da0));
            g.drawText ("CATEGORIAS", 12, 6, split - 16, 16, juce::Justification::centredLeft);
            g.drawText ("SONIDOS", split + 12, 6, 120, 16, juce::Justification::centredLeft);
            g.setFont (juce::FontOptions (14.0f));
            for (int i = 0; i < cats.size(); ++i)
            {
                const auto row = juce::Rectangle<int> (6, 26 + i * rowH, split - 12, rowH);
                if (i == selCat) { g.setColour (juce::Colour (0xffe8e8e8)); g.fillRoundedRectangle (row.toFloat(), 3.0f); }
                g.setColour (i == selCat ? juce::Colour (0xff111111) : juce::Colour (0xffd8d8d8));
                g.drawText (cats[i], row.reduced (8, 0), juce::Justification::centredLeft);
            }
            const auto list = presetsOfCat();
            const int cur = synth.getCurrentProgram();
            for (int k = 0; k < (int) list.size(); ++k)
            {
                const int y = 26 + k * rowH - scroll;
                if (y < 22 || y > getHeight() - rowH) continue;
                const auto row = juce::Rectangle<int> (split + 6, y, getWidth() - split - 12, rowH);
                if (list[(size_t) k] == cur) { g.setColour (juce::Colour (0xffe8e8e8)); g.fillRoundedRectangle (row.toFloat(), 3.0f); }
                g.setColour (list[(size_t) k] == cur ? juce::Colour (0xff111111) : juce::Colour (0xffd8d8d8));
                g.drawText (synth.presetName (list[(size_t) k]), row.reduced (8, 0), juce::Justification::centredLeft);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int split = getWidth() * 36 / 100;
            if (e.x < split)
            {
                const int i = (e.y - 26) / rowH;
                if (i >= 0 && i < cats.size()) { selCat = i; scroll = 0; repaint(); }
            }
            else
            {
                const int k = (e.y - 26 + scroll) / rowH;
                const auto list = presetsOfCat();
                if (e.y >= 26 && k >= 0 && k < (int) list.size())
                {
                    synth.setCurrentProgram (list[(size_t) k]);
                    repaint();
                    if (onPick) onPick();
                }
            }
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            const int total = (int) presetsOfCat().size() * rowH;
            scroll = juce::jlimit (0, juce::jmax (0, total - (getHeight() - 36)), scroll - (int) (w.deltaY * 120.0f));
            repaint();
        }

    private:
        static constexpr int rowH = 22;
        Synth& synth;
        juce::StringArray cats;
        int selCat = 0, scroll = 0;
        std::vector<int> presetsOfCat() const
        {
            std::vector<int> v;
            for (int i = 0; i < synth.presetCount(); ++i)
                if (selCat >= 0 && selCat < cats.size() && synth.presetCat (i) == cats[selCat]) v.push_back (i);
            return v;
        }
    };

    //==========================================================================
    // Editor del Synth: filtro/amp modificadores, filtro maestro, delay, reverb, arpegiador
    class NexusEditor : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit NexusEditor (Synth& s) : juce::AudioProcessorEditor (s), synth (s), screen (s), editGrid (s, editIds())
        {
            setLookAndFeel (&look);
            for (auto* id : { "fmOn", "amOn", "mfOn", "dlyOn", "rvbOn", "arpOn" }) addLed (id, "on");
            for (auto* id : { "mfType", "mfSlope", "dlyType", "rvbType", "arpRate", "arpMode" }) addCombo (id);
            addKnob ("fmEnv", "env"); addKnob ("fmCut", "cutoff"); addKnob ("fmRes", "res"); addKnob ("fmAtk", "atk");
            addKnob ("fmDec", "dec"); addKnob ("fmSus", "sus"); addKnob ("fmRel", "rel");
            addKnob ("amPan", "pan"); addKnob ("amSpike", "spike"); addKnob ("amSpread", "spread"); addKnob ("amAtk", "atk");
            addKnob ("amDec", "dec"); addKnob ("amSus", "sus"); addKnob ("amRel", "rel");
            addKnob ("mfCut", "cutoff"); addKnob ("mfRes", "res");
            addKnob ("dlyTime", "time"); addKnob ("dlyFb", "f-back"); addKnob ("dlyMix", "mix");
            addKnob ("dlyLo", "lo-cut"); addKnob ("dlyHi", "hi-cut"); addKnob ("dlyMod", "mod");
            addKnob ("rvbPre", "pre-dly"); addKnob ("rvbDec", "decay"); addKnob ("rvbMix", "mix");
            addKnob ("rvbLo", "lo-cut"); addKnob ("rvbHi", "hi-cut");
            addKnob ("vol", "vol"); addKnob ("arpOct", "oct"); addKnob ("arpGate", "gate");

            addAndMakeVisible (screen);
            screen.onPick = [this] { repaint(); };
            prevBtn.setButtonText ("<"); nextBtn.setButtonText (">"); editBtn.setButtonText ("Editar sonido");
            prevBtn.onClick = [this] { step (-1); };
            nextBtn.onClick = [this] { step (1); };
            editBtn.setClickingTogglesState (true);
            editBtn.onClick = [this] { editGrid.setVisible (editBtn.getToggleState()); updateSize(); };
            addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn); addAndMakeVisible (editBtn);
            addChildComponent (editGrid);
            readout.setColour (juce::Label::textColourId, theme::muted);
            readout.setFont (juce::FontOptions (12.0f));
            readout.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (readout);
            updateSize();
            startTimerHz (5);
        }
        ~NexusEditor() override { stopTimer(); setLookAndFeel (nullptr); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
            g.drawText ("pillo synth", 14, 8, 160, 30, juce::Justification::centredLeft);
            g.setFont (juce::FontOptions (15.0f));
            g.setColour (theme::text);
            g.drawText (synth.presetCat (synth.getCurrentProgram()) + "  /  " + synth.presetName (synth.getCurrentProgram()),
                        200, 10, 400, 26, juce::Justification::centredLeft);
            panel (g, filterR, "Filter Modifier");
            panel (g, ampR, "Amp Modifier");
            panel (g, mfR, "Master Filter");
            panel (g, delayR, "Delay");
            panel (g, rvbR, "Reverb");
            panel (g, outR, "Output");
            panel (g, arpR, "Arp");
        }

        void resized() override
        {
            prevBtn.setBounds (580, 10, 30, 26); nextBtn.setBounds (614, 10, 30, 26);
            editBtn.setBounds (656, 10, 120, 26);
            readout.setBounds (780, 10, getWidth() - 790, 26);
            screen.setBounds (screenR);
            // filtro
            grid2 (filterR, { "fmOn", "fmEnv", "fmCut", "fmRes", "fmAtk", "fmDec", "fmSus", "fmRel" });
            grid2 (ampR, { "amOn", "amPan", "amSpike", "amSpread", "amAtk", "amDec", "amSus", "amRel" });
            // filtro maestro
            put ("mfOn", mfR.getX() + 10, mfR.getY() + 28, 50, 22);
            put ("mfType", mfR.getX() + 64, mfR.getY() + 28, 76, 24);
            put ("mfSlope", mfR.getX() + 146, mfR.getY() + 28, 80, 24);
            put ("mfCut", mfR.getX() + 20, mfR.getY() + 66, 90, 112);
            put ("mfRes", mfR.getX() + 124, mfR.getY() + 66, 90, 112);
            // delay
            put ("dlyOn", delayR.getX() + 10, delayR.getY() + 28, 50, 22);
            put ("dlyType", delayR.getX() + 66, delayR.getY() + 28, 110, 24);
            row3 (delayR, 0, { "dlyTime", "dlyFb", "dlyMix" });
            row3 (delayR, 1, { "dlyLo", "dlyHi", "dlyMod" });
            // reverb
            put ("rvbOn", rvbR.getX() + 10, rvbR.getY() + 28, 50, 22);
            put ("rvbType", rvbR.getX() + 66, rvbR.getY() + 28, 100, 24);
            row3 (rvbR, 0, { "rvbPre", "rvbDec", "rvbMix" });
            row3 (rvbR, 1, { "rvbLo", "rvbHi" });
            put ("vol", outR.getX() + 8, outR.getY() + 40, outR.getWidth() - 16, 120);
            // arpegiador
            put ("arpOn", arpR.getX() + 12, arpR.getY() + 36, 56, 24);
            put ("arpRate", arpR.getX() + 80, arpR.getY() + 34, 90, 26);
            put ("arpMode", arpR.getX() + 180, arpR.getY() + 34, 110, 26);
            put ("arpOct", arpR.getX() + 320, arpR.getY() + 22, 70, 58);
            put ("arpGate", arpR.getX() + 400, arpR.getY() + 22, 70, 58);
            editGrid.setBounds (12, baseH, getWidth() - 24, editGrid.heightForWidth (getWidth() - 24));
        }

    private:
        static constexpr int baseH = 684;
        static std::vector<juce::String> editIds()
        {
            return { "waveA", "waveB", "mixB", "detB", "semiB", "sub", "unison", "uniDet", "cutoff", "res", "envAmt", "fAtk", "fDecay", "fSus",
                     "fRel", "key", "attack", "decay", "sustain", "release", "lfoRate", "lfoCut", "lfoPitch", "drive" };
        }
        Synth& synth;
        SilverLnF look;
        PresetScreen screen;
        ParamGrid editGrid;
        juce::TextButton prevBtn, nextBtn, editBtn;
        juce::Label readout;
        std::map<juce::String, juce::Component*> comp;
        std::vector<std::unique_ptr<Knob>> knobs;
        std::vector<std::unique_ptr<ComboCell>> combos;
        std::vector<std::unique_ptr<LedCell>> leds;
        int lastProgram = -1;

        const juce::Rectangle<int> filterR { 10, 56, 250, 330 }, screenR { 270, 56, 460, 330 }, ampR { 740, 56, 250, 330 },
                                   mfR { 10, 394, 240, 186 }, delayR { 256, 394, 344, 186 }, rvbR { 606, 394, 286, 186 },
                                   outR { 898, 394, 92, 186 }, arpR { 10, 588, 980, 88 };

        void timerCallback() override
        {
            if (synth.getCurrentProgram() != lastProgram)
            {
                lastProgram = synth.getCurrentProgram();
                screen.refresh();
                repaint();
            }
        }
        void updateSize() { setSize (1000, baseH + (editBtn.getToggleState() ? editGrid.heightForWidth (976) + 12 : 0)); }
        void step (int d)
        {
            const int n = synth.presetCount();
            synth.setCurrentProgram ((synth.getCurrentProgram() + d + n) % n);
            screen.refresh(); repaint();
        }
        void panel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
        {
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r.toFloat(), 6.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
            g.setColour (theme::strong);
            g.fillRoundedRectangle ((float) r.getX() + 6.0f, (float) r.getY() + 5.0f, (float) juce::jmin (r.getWidth() - 12, 120), 17.0f, 3.0f);
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (title, r.getX() + 12, r.getY() + 5, 110, 17, juce::Justification::centredLeft);
        }
        void addKnob (const char* id, const char* label)
        {
            auto k = std::make_unique<Knob> (synth, id, label, false);
            k->onReadout = [this] (const juce::String& t) { readout.setText (t, juce::dontSendNotification); };
            addAndMakeVisible (*k);
            comp[id] = k.get();
            knobs.push_back (std::move (k));
        }
        void addCombo (const char* id)
        {
            auto c = std::make_unique<ComboCell> (synth, id);
            addAndMakeVisible (c->box);
            comp[id] = &c->box;
            combos.push_back (std::move (c));
        }
        void addLed (const char* id, const char* text)
        {
            auto l = std::make_unique<LedCell> (synth, id, text);
            addAndMakeVisible (l->btn);
            comp[id] = &l->btn;
            leds.push_back (std::move (l));
        }
        void put (const char* id, int x, int y, int w, int h)
        {
            auto it = comp.find (id);
            if (it != comp.end()) it->second->setBounds (x, y, w, h);
        }
        void grid2 (juce::Rectangle<int> r, std::vector<const char*> ids)
        {
            const int cw = (r.getWidth() - 20) / 2, ch = (r.getHeight() - 36) / 4;
            for (size_t i = 0; i < ids.size(); ++i)
            {
                const int x = r.getX() + 10 + (int) (i % 2) * cw, y = r.getY() + 30 + (int) (i / 2) * ch;
                if (i == 0) put (ids[i], x + 10, y + 10, 60, 24);
                else put (ids[i], x + 12, y, cw - 24, ch - 2);
            }
        }
        void row3 (juce::Rectangle<int> r, int row, std::vector<const char*> ids)
        {
            const int cw = (r.getWidth() - 20) / 3, ch = 62;
            for (size_t i = 0; i < ids.size(); ++i)
                put (ids[i], r.getX() + 10 + (int) i * cw + 6, r.getY() + 58 + row * (ch + 2), cw - 12, ch);
        }
    };

    inline juce::AudioProcessorEditor* Synth::createEditor() { return new NexusEditor (*this); }

    //==========================================================================
    // Editor de Pillo Shape: 4 ranuras, mandos globales, FX1 y FX2
    class ShapeEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        explicit ShapeEditor (Shape& s) : juce::AudioProcessorEditor (s), shape (s)
        {
            setLookAndFeel (&look);
            addKnob ("gAtk", "attack", false); addKnob ("gDec", "decay", false); addKnob ("gRel", "release", false);
            addKnob ("gCut", "cutoff", false); addKnob ("gRoute", "fx1>fx2", false); addKnob ("master", "master", false);
            for (int i = 1; i <= Shape::numSlots; ++i)
            {
                const juce::String n (i);
                addCombo ("s" + n);
                addKnob ("lvl" + n, "level", true); addKnob ("fx1_" + n, "fx 1", false); addKnob ("fx2_" + n, "fx 2", false);
                addLed ("mute" + n, "mute"); addLed ("solo" + n, "solo");
                auto b = std::make_unique<juce::TextButton> ("Cargar audio...");
                b->onClick = [this, i] { pickFile (i - 1); };
                addChildComponent (*b);
                loadBtns.push_back (std::move (b));
            }
            addLed ("f1On", "on"); addCombo ("f1Type"); addKnob ("f1Div", "delay time", true); addKnob ("f1Fb", "feedback", true); addKnob ("f1Filt", "filter", true);
            addLed ("f2On", "on"); addCombo ("f2Type"); addKnob ("f2Size", "size", true); addKnob ("f2Dist", "distance", true); addKnob ("f2Bright", "brightness", true);
            setSize (1000, 660);
            startTimerHz (6);
        }
        ~ShapeEditor() override { stopTimer(); setLookAndFeel (nullptr); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            // barra superior
            g.setColour (theme::panel);
            g.fillRect (0, 0, getWidth(), 100);
            g.setColour (theme::line);
            g.drawHorizontalLine (100, 0.0f, (float) getWidth());
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
            g.drawText ("pillo shape", 18, 24, 240, 40, juce::Justification::centredLeft);
            g.setFont (juce::FontOptions (11.0f));
            g.setColour (theme::muted);
            g.drawText ("4 sonidos en capas + 2 efectos", 20, 64, 240, 16, juce::Justification::centredLeft);
            g.setColour (theme::muted);
            g.drawFittedText (readoutText, 780, 78, 210, 16, juce::Justification::centredRight, 1);
            for (int i = 0; i < Shape::numSlots; ++i)
            {
                const auto r = slotR (i);
                g.setColour (theme::panel);
                g.fillRoundedRectangle (r.toFloat(), 6.0f);
                g.setColour (theme::line);
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
                // pantalla
                const auto d = r.reduced (10).withTrimmedTop (34).withHeight (100);
                g.setColour (juce::Colour (0xff2a2c2e));
                g.fillRoundedRectangle (d.toFloat(), 5.0f);
                const int kind = shape.slotKind (i);
                g.setColour (juce::Colour (0xffe8e8e8));
                g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
                const auto names = Shape::soundNames();
                const int idx = juce::jlimit (0, names.size() - 1, (int) shape.apvts.getRawParameterValue ("s" + juce::String (i + 1))->load());
                g.drawFittedText (kind == 0 ? juce::String ("(vacio)") : names[idx].fromLastOccurrenceOf (": ", false, false),
                                  d.reduced (10, 8).withHeight (40), juce::Justification::topLeft, 2);
                g.setFont (juce::FontOptions (11.0f));
                g.setColour (juce::Colour (0xff9a9da0));
                if (kind == 3)
                {
                    const auto fn = shape.slotFileName (i);
                    g.drawFittedText (fn.isEmpty() ? juce::String ("Arrastra un audio aqui") : fn, d.reduced (10, 8).withTrimmedTop (44).withHeight (16), juce::Justification::topLeft, 1);
                }
                else if (kind > 0)
                    g.drawText (names[idx].upToFirstOccurrenceOf (": ", false, false), d.reduced (10, 8).withTrimmedTop (44).withHeight (16), juce::Justification::topLeft);
                g.setColour (theme::muted);
                g.setFont (juce::FontOptions (34.0f));
                g.drawText (juce::String (i + 1), r.getX() + 14, r.getY() + 150, 40, 60, juce::Justification::centredLeft);
            }
            fxPanel (g, { 5, 446, 492, 208 }, "FX 1");
            fxPanel (g, { 503, 446, 492, 208 }, "FX 2");
        }

        void resized() override
        {
            const int mw = 100;
            const char* ids[6] = { "gAtk", "gDec", "gRel", "gCut", "gRoute", "master" };
            for (int i = 0; i < 6; ++i) put (ids[i], 290 + i * (mw + 6), 8, mw - 10, 88);
            for (int i = 0; i < Shape::numSlots; ++i)
            {
                const auto r = slotR (i);
                const juce::String n (i + 1);
                put ("s" + n, r.getX() + 10, r.getY() + 6, r.getWidth() - 20, 26);
                loadBtns[(size_t) i]->setBounds (r.getX() + 20, r.getY() + 94, r.getWidth() - 40, 24);
                put ("fx1_" + n, r.getX() + 90, r.getY() + 146, 70, 76);
                put ("fx2_" + n, r.getX() + 164, r.getY() + 146, 70, 76);
                put ("lvl" + n, r.getX() + 12, r.getY() + 226, 98, 108);
                put ("mute" + n, r.getX() + 120, r.getY() + 250, 56, 22);
                put ("solo" + n, r.getX() + 180, r.getY() + 250, 56, 22);
            }
            put ("f1On", 130, 482, 50, 22); put ("f1Type", 190, 478, 170, 28);
            put ("f1Div", 120, 540, 110, 110); put ("f1Fb", 240, 540, 110, 110); put ("f1Filt", 360, 540, 110, 110);
            put ("f2On", 628, 482, 50, 22); put ("f2Type", 688, 478, 170, 28);
            put ("f2Size", 618, 540, 110, 110); put ("f2Dist", 738, 540, 110, 110); put ("f2Bright", 858, 540, 110, 110);
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() > 0; }
        void filesDropped (const juce::StringArray& files, int x, int) override
        {
            if (files.size() == 0) return;
            const int slot = juce::jlimit (0, Shape::numSlots - 1, (x - 5) / 248);
            shape.loadSlotFile (slot, juce::File (files[0]));
            repaint();
        }

    private:
        Shape& shape;
        SilverLnF look;
        juce::String readoutText;
        std::map<juce::String, juce::Component*> comp;
        std::vector<std::unique_ptr<Knob>> knobs;
        std::vector<std::unique_ptr<ComboCell>> combos;
        std::vector<std::unique_ptr<LedCell>> leds;
        std::vector<std::unique_ptr<juce::TextButton>> loadBtns;
        std::unique_ptr<juce::FileChooser> chooser;

        static juce::Rectangle<int> slotR (int i) { return { 5 + i * 248, 108, 243, 330 }; }

        void timerCallback() override
        {
            for (int i = 0; i < Shape::numSlots; ++i) loadBtns[(size_t) i]->setVisible (shape.slotKind (i) == 3);
            repaint (0, 100, getWidth(), 340);
        }
        void pickFile (int slot)
        {
            chooser = std::make_unique<juce::FileChooser> ("Elige un audio", juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this, slot] (const juce::FileChooser& fc)
            {
                if (fc.getResult() != juce::File()) { shape.loadSlotFile (slot, fc.getResult()); repaint(); }
            });
        }
        void fxPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
        {
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r.toFloat(), 6.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (30.0f));
            g.drawText (title, r.getX() + 14, r.getY() + 22, 110, 40, juce::Justification::centredLeft);
        }
        void addKnob (const juce::String& id, const juce::String& label, bool showValue)
        {
            auto k = std::make_unique<Knob> (shape, id, label, showValue);
            k->onReadout = [this] (const juce::String& t) { readoutText = t; repaint (780, 78, 210, 16); };
            addAndMakeVisible (*k);
            comp[id] = k.get();
            knobs.push_back (std::move (k));
        }
        void addCombo (const juce::String& id)
        {
            auto c = std::make_unique<ComboCell> (shape, id);
            addAndMakeVisible (c->box);
            comp[id] = &c->box;
            combos.push_back (std::move (c));
        }
        void addLed (const juce::String& id, const juce::String& text)
        {
            auto l = std::make_unique<LedCell> (shape, id, text);
            addAndMakeVisible (l->btn);
            comp[id] = &l->btn;
            leds.push_back (std::move (l));
        }
        void put (const juce::String& id, int x, int y, int w, int h)
        {
            auto it = comp.find (id);
            if (it != comp.end()) it->second->setBounds (x, y, w, h);
        }
    };

    inline juce::AudioProcessorEditor* Shape::createEditor() { return new ShapeEditor (*this); }

    //==========================================================================
    // Ventana del Tape: carretes que giran, medidor VU de aguja y mandos
    class TapeEditor : public juce::AudioProcessorEditor, public PanelBox::ReadoutHost, private juce::Timer
    {
    public:
        explicit TapeEditor (Tape& t)
            : juce::AudioProcessorEditor (t), tape (t),
              tone (t, "Cinta", { "drive", "bump", "mix", "out" }, { "saturacion", "graves", "mezcla", "salida" }, this),
              move (t, "Movimiento y ruido", { "wow", "flutter", "hiss" }, { "wow", "flutter", "ruido" }, this)
        {
            setLookAndFeel (&look);
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (t.apvts.getParameter ("speed")))
            {
                speedBox.addItemList (c->choices, 1);
                speedAtt = std::make_unique<APVTS::ComboBoxAttachment> (t.apvts, "speed", speedBox);
            }
            addAndMakeVisible (speedBox);
            addAndMakeVisible (tone); addAndMakeVisible (move);
            readout.setColour (juce::Label::textColourId, theme::muted);
            readout.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (readout);
            setSize (760, 400);
            startTimerHz (30);
        }
        ~TapeEditor() override { stopTimer(); setLookAndFeel (nullptr); }

        void setReadout (const juce::String& t) override { readout.setText (t, juce::dontSendNotification); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (theme::bg);
            g.setColour (theme::strong);
            g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
            g.drawText ("pillo tape", 14, 8, 200, 32, juce::Justification::centredLeft);
            // cuerpo de la maquina
            const auto body = juce::Rectangle<float> (14.0f, 48.0f, (float) getWidth() - 28.0f, 168.0f);
            g.setColour (theme::panel);
            g.fillRoundedRectangle (body, 8.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (body.reduced (0.5f), 8.0f, 1.0f);
            // carretes
            drawReel (g, { 120.0f, 132.0f }, 62.0f, angleL);
            drawReel (g, { 330.0f, 132.0f }, 62.0f, angleR);
            // cinta entre carretes
            g.setColour (theme::muted);
            g.drawLine (120.0f, 194.0f, 150.0f, 206.0f, 2.0f);
            g.drawLine (150.0f, 206.0f, 300.0f, 206.0f, 2.0f);
            g.drawLine (300.0f, 206.0f, 330.0f, 194.0f, 2.0f);
            // VU de aguja
            const auto vu = juce::Rectangle<float> (450.0f, 62.0f, (float) getWidth() - 480.0f, 140.0f);
            g.setColour (juce::Colours::white);
            g.fillRoundedRectangle (vu, 6.0f);
            g.setColour (theme::line);
            g.drawRoundedRectangle (vu.reduced (0.5f), 6.0f, 1.0f);
            const float cx = vu.getCentreX(), cy = vu.getBottom() - 16.0f, rad = vu.getHeight() - 40.0f;
            for (int i = 0; i <= 10; ++i)
            {
                const float a = juce::jmap ((float) i / 10.0f, -0.9f, 0.9f);
                const float x0 = cx + std::sin (a) * rad, y0 = cy - std::cos (a) * rad;
                const float x1 = cx + std::sin (a) * (rad - 8.0f), y1 = cy - std::cos (a) * (rad - 8.0f);
                g.setColour (i >= 8 ? juce::Colour (0xff3a3a3a) : theme::muted);
                g.drawLine (x0, y0, x1, y1, i >= 8 ? 2.5f : 1.2f);
            }
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText ("VU", (int) vu.getX() + 8, (int) vu.getY() + 6, 40, 14, juce::Justification::centredLeft);
            const float a = juce::jmap (needle, -0.9f, 0.9f);
            g.setColour (theme::strong);
            g.drawLine (cx, cy, cx + std::sin (a) * (rad + 2.0f), cy - std::cos (a) * (rad + 2.0f), 2.0f);
            g.fillEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
            g.setColour (theme::muted);
            g.drawText ("velocidad", 14, 222, 70, 18, juce::Justification::centredLeft);
        }

        void resized() override
        {
            speedBox.setBounds (88, 222, 110, 22);
            readout.setBounds (getWidth() - 300, 8, 286, 24);
            tone.setBounds (14, 254, 420, 132);
            move.setBounds (446, 254, getWidth() - 460, 132);
        }

    private:
        void drawReel (juce::Graphics& g, juce::Point<float> c, float r, float ang)
        {
            g.setColour (juce::Colour (0xff9a9a9a));
            g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);          // cinta enrollada
            g.setColour (juce::Colour (0xffe6e6e6));
            g.fillEllipse (c.x - r * 0.62f, c.y - r * 0.62f, r * 1.24f, r * 1.24f);
            g.setColour (theme::strong);
            for (int i = 0; i < 3; ++i)
            {
                const float a = ang + (float) i * juce::MathConstants<float>::twoPi / 3.0f;
                juce::Path sp;
                sp.addEllipse (-r * 0.12f, -r * 0.55f, r * 0.24f, r * 0.34f);
                g.fillPath (sp, juce::AffineTransform::rotation (a).translated (c.x, c.y));
            }
            g.setColour (theme::strong);
            g.fillEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
        }

        void timerCallback() override
        {
            const float lv = tape.level.load();
            const float speedMul = 0.04f + 0.03f * (float) speedBox.getSelectedItemIndex();
            const bool active = lv > 0.0005f;
            spin = active ? juce::jmin (1.0f, spin + 0.08f) : juce::jmax (0.0f, spin - 0.03f);
            angleL += speedMul * spin * 3.0f;
            angleR += speedMul * spin * 2.2f;
            const float target = juce::jlimit (0.0f, 1.0f, lv * 1.15f);
            needle += (target - needle) * 0.35f;
            repaint (14, 48, getWidth() - 28, 168);
        }

        Tape& tape;
        SilverLnF look;
        PanelBox tone, move;
        juce::ComboBox speedBox;
        std::unique_ptr<APVTS::ComboBoxAttachment> speedAtt;
        juce::Label readout;
        float angleL = 0.0f, angleR = 1.0f, spin = 0.0f, needle = 0.0f;
    };

    inline juce::AudioProcessorEditor* Tape::createEditor() { return new TapeEditor (*this); }

    #include "BuiltInVoiceUi.h"
    #include "BuiltInVoice2Ui.h"
    #include "BuiltInCompUi.h"
    #include "BuiltInSpaceUi.h"
    #include "BuiltInColorUi.h"
    #include "BuiltInVerbUi.h"
    #include "BuiltInReboteUi.h"
    #include "BuiltInFetUi.h"
    #include "BuiltInMagiaUi.h"
    #include "BuiltInEqProUi.h"
    #include "BuiltInVoxUi.h"
    #include "BuiltInDobleUi.h"
}
