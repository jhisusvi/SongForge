#pragma once
// Interfaz de los efectos de voz (se incluye dentro de namespace builtin desde BuiltInUi.h)

//==========================================================================
// Deslizador vertical con tapa metalica
struct FaderLnF : public SilverLnF
{
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override
    {
        const float cx = (float) x + (float) w * 0.5f;
        g.setColour (juce::Colour (0xff3a3a3a));
        g.fillRoundedRectangle (cx - 3.0f, (float) y, 6.0f, (float) h, 3.0f);
        const float capW = juce::jmin ((float) w - 4.0f, 46.0f), capH = 28.0f;
        const juce::Rectangle<float> cap (cx - capW * 0.5f, pos - capH * 0.5f, capW, capH);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6f6f6), cap.getX(), cap.getY(), juce::Colour (0xff8a8a8a), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (juce::Colour (0xff2a2a2a));
        g.drawRoundedRectangle (cap, 3.0f, 1.2f);
        for (int i = -2; i <= 2; ++i)
        {
            const float yy = cap.getCentreY() + (float) i * 4.5f;
            g.setColour (i == 0 ? juce::Colour (0xff1c1c1c) : juce::Colour (0xff6a6a6a));
            g.drawLine (cap.getX() + 5.0f, yy, cap.getRight() - 5.0f, yy, i == 0 ? 1.6f : 1.0f);
        }
    }
};

//==========================================================================
// Medidor de nivel con segmentos
class LevelMeter : public juce::Component, private juce::Timer
{
public:
    LevelMeter (std::function<float()> source, float lowDb = -48.0f) : src (std::move (source)), lo (lowDb) { startTimerHz (30); }
    ~LevelMeter() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff262626));
        g.fillRoundedRectangle (r, 3.0f);
        const int segs = 24;
        const float segH = (r.getHeight() - 6.0f) / (float) segs;
        const int lit = (int) std::round (level * (float) segs);
        for (int i = 0; i < segs; ++i)
        {
            const float frac = (float) i / (float) segs;
            juce::Colour c = frac > 0.85f ? juce::Colour (0xffd8d8d8) : (frac > 0.65f ? juce::Colour (0xffb0b0b0) : juce::Colour (0xff8c8c8c));
            g.setColour (i < lit ? c : juce::Colour (0xff3e3e3e));
            g.fillRect (r.getX() + 3.0f, r.getBottom() - 3.0f - (float) (i + 1) * segH + 1.0f, r.getWidth() - 6.0f, segH - 1.5f);
        }
    }
private:
    void timerCallback() override
    {
        const float db = juce::Decibels::gainToDecibels (src(), lo);
        const float target = juce::jlimit (0.0f, 1.0f, (db - lo) / (0.0f - lo));
        level = target > level ? target : level * 0.85f + target * 0.15f;
        repaint();
    }
    std::function<float()> src;
    float lo, level = 0.0f;
};

// Teclado de dos octavas
class PianoStrip : public juce::Component
{
public:
    std::function<int (int)> stateOf;      // 0 normal, 1 de la escala, 2 destacada, 3 desactivada
    std::function<void (int)> onKey;
    void paint (juce::Graphics& g) override
    {
        const float ww = (float) getWidth() / 14.0f;
        static const int whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
        for (int i = 0; i < 14; ++i)
        {
            const int pc = whites[i % 7];
            const int st = stateOf ? stateOf (pc) : 0;
            auto k = juce::Rectangle<float> ((float) i * ww, 0.0f, ww, (float) getHeight()).reduced (0.5f);
            g.setColour (st == 2 ? juce::Colour (0xff3a3a3a) : (st == 1 ? juce::Colour (0xffc4c4c4) : juce::Colours::white));
            g.fillRect (k);
            g.setColour (juce::Colour (0xff6a6a6a));
            g.drawRect (k, 1.0f);
            if (st != 0)
            {
                g.setColour (st == 2 ? juce::Colours::white : (st == 3 ? juce::Colour (0xff999999) : juce::Colour (0xff222222)));
                g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                g.drawText (noteName (pc), k.removeFromBottom (22.0f), juce::Justification::centred);
            }
        }
        static const int blackAfter[5] = { 0, 1, 3, 4, 5 }, blackPc[5] = { 1, 3, 6, 8, 10 };
        for (int o = 0; o < 2; ++o)
            for (int b = 0; b < 5; ++b)
            {
                const auto k = blackRect (o * 7 + blackAfter[b], ww);
                const int st = stateOf ? stateOf (blackPc[b]) : 0;
                g.setColour (st == 2 ? juce::Colour (0xff777777) : (st == 1 ? juce::Colour (0xff555555) : juce::Colour (0xff1e1e1e)));
                g.fillRect (k);
                g.setColour (juce::Colours::black);
                g.drawRect (k, 1.0f);
            }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const float ww = (float) getWidth() / 14.0f;
        static const int blackAfter[5] = { 0, 1, 3, 4, 5 }, blackPc[5] = { 1, 3, 6, 8, 10 }, whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
        const auto p = e.position;
        for (int o = 0; o < 2; ++o)
            for (int b = 0; b < 5; ++b)
                if (blackRect (o * 7 + blackAfter[b], ww).contains (p)) { if (onKey) onKey (blackPc[b]); return; }
        const int i = juce::jlimit (0, 13, (int) (p.x / ww));
        if (onKey) onKey (whites[i % 7]);
    }
private:
    juce::Rectangle<float> blackRect (int whiteIdx, float ww) const
    {
        return { (float) (whiteIdx + 1) * ww - ww * 0.3f, 0.0f, ww * 0.6f, (float) getHeight() * 0.6f };
    }
};

inline void toggleBool (Base& b, const juce::String& id)
{
    if (auto* p = b.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

inline void setChoice (Base& b, const juce::String& id, int idx)
{
    if (auto* p = b.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) idx));
        p->endChangeGesture();
    }
}

inline void setFloat (Base& b, const juce::String& id, float v)
{
    if (auto* p = b.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

//==========================================================================
// PILLO GATE (supresor de ruido): medidor y deslizador grande
class GateEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GateEditor (NoiseSuppressor& p)
        : juce::AudioProcessorEditor (p), proc (p),
          meter ([&p] { return juce::Decibels::decibelsToGain (p.inDb.load(), -60.0f); })
    {
        setLookAndFeel (&look);
        slider.setSliderStyle (juce::Slider::LinearVertical);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        addAndMakeVisible (slider);
        att = std::make_unique<APVTS::SliderAttachment> (p.apvts, "amount", slider);
        slider.setDoubleClickReturnValue (true, 35.0);
        addAndMakeVisible (meter);
        readout.setJustificationType (juce::Justification::centred);
        readout.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        addAndMakeVisible (readout);
        setSize (380, 560);
        startTimerHz (20);
    }
    ~GateEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::strong);
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText ("pillo gate", 20, 12, 220, 34, juce::Justification::centredLeft);
        g.setColour (theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String::fromUTF8 ("supresor de ruido"), 20, 44, 220, 18, juce::Justification::centredLeft);
        // escala del medidor
        g.setFont (juce::FontOptions (11.0f));
        for (int db = 0; db >= -48; db -= 6)
            g.drawText (juce::String (db), 80, 80 + (int) ((float) (-db) / 48.0f * 380.0f) - 7, 30, 14, juce::Justification::centredRight);
        // escala del deslizador
        for (int v = 0; v <= 100; v += 10)
            g.drawText (juce::String (v), 220, 90 + (int) ((float) (100 - v) / 100.0f * 366.0f) - 7, 30, 14, juce::Justification::centredRight);
        g.setColour (theme::line);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (8.0f), 8.0f, 1.0f);
        g.setColour (theme::muted);
        g.drawText ("reduccion", 20, 500, 90, 16, juce::Justification::centred);
        g.drawText ("supresion", 250, 500, 100, 16, juce::Justification::centred);
        g.setColour (theme::strong);
        g.drawText (juce::String (proc.reduceDb.load(), 1) + " dB", 20, 516, 90, 18, juce::Justification::centred);
    }
    void resized() override
    {
        meter.setBounds (24, 80, 40, 380 + 14);
        slider.setBounds (270, 74, 80, 396);
        readout.setBounds (250, 516, 120, 24);
    }
private:
    void timerCallback() override
    {
        readout.setText (juce::String ((int) std::round (slider.getValue())) + " %", juce::dontSendNotification);
        repaint (20, 500, 100, 40);
    }
    NoiseSuppressor& proc;
    FaderLnF look;
    LevelMeter meter;
    juce::Slider slider;
    juce::Label readout;
    std::unique_ptr<APVTS::SliderAttachment> att;
};
inline juce::AudioProcessorEditor* NoiseSuppressor::createEditor() { return new GateEditor (*this); }

//==========================================================================
// PILLO VOCAL: cadena vocal
class VocalEditor : public juce::AudioProcessorEditor
{
public:
    explicit VocalEditor (VocalChain& p)
        : juce::AudioProcessorEditor (p), proc (p),
          inMeter ([&p] { return p.inPk.load(); }, -36.0f), outMeter ([&p] { return p.outPk.load(); }, -36.0f)
    {
        setLookAndFeel (&look);
        struct F { const char* id; const char* label; const char* mode; };
        const F fs[6] = { { "bass", "GRAVES", "bassM" }, { "treble", "AGUDOS", "trebM" }, { "comp", "COMPRESION", "compM" },
                          { "reverb", "REVERB", "revM" }, { "delay", "DELAY", "dlyM" }, { "pitch", "DOBLE", "pitM" } };
        for (int i = 0; i < 6; ++i)
        {
            auto& c = cols[i];
            c.slider.setSliderStyle (juce::Slider::LinearVertical);
            c.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
            c.att = std::make_unique<APVTS::SliderAttachment> (p.apvts, fs[i].id, c.slider);
            if (auto* rp = p.apvts.getParameter (fs[i].id)) c.slider.setDoubleClickReturnValue (true, (double) rp->convertFrom0to1 (rp->getDefaultValue()));
            c.label = fs[i].label;
            c.mode = std::make_unique<ComboCell> (p, fs[i].mode);
            addAndMakeVisible (c.slider);
            addAndMakeVisible (c.mode->box);
        }
        for (auto* s : { &inSlider, &outSlider })
        {
            s->setSliderStyle (juce::Slider::LinearVertical);
            s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
            addAndMakeVisible (s);
        }
        inAtt = std::make_unique<APVTS::SliderAttachment> (p.apvts, "inSens", inSlider);
        outAtt = std::make_unique<APVTS::SliderAttachment> (p.apvts, "out", outSlider);
        inSlider.setDoubleClickReturnValue (true, 0.0);
        outSlider.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (inMeter);
        addAndMakeVisible (outMeter);
        setSize (900, 560);
    }
    ~VocalEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::strong);
        g.fillRoundedRectangle (10.0f, 10.0f, (float) getWidth() - 20.0f, 86.0f, 8.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (34.0f, juce::Font::bold));
        g.drawText ("pillo vocal", 30, 18, 300, 44, juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (juce::Colour (0xffcfcfcf));
        g.drawText (juce::String::fromUTF8 ("cadena vocal en un vistazo"), 32, 62, 320, 20, juce::Justification::centredLeft);
        // panel central
        g.setColour (theme::panel);
        g.fillRoundedRectangle (150.0f, 108.0f, (float) getWidth() - 300.0f, 440.0f, 8.0f);
        g.setColour (theme::line);
        g.drawRoundedRectangle (150.5f, 108.5f, (float) getWidth() - 301.0f, 439.0f, 8.0f, 1.0f);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.setColour (theme::text);
        for (int i = 0; i < 6; ++i)
            g.drawText (cols[i].label, cols[i].slider.getX() - 20, 520, cols[i].slider.getWidth() + 40, 18, juce::Justification::centred);
        g.drawText ("ENTRADA", inSlider.getX() - 20, 520, inSlider.getWidth() + 40, 18, juce::Justification::centred);
        g.drawText ("SALIDA", outSlider.getX() - 20, 520, outSlider.getWidth() + 40, 18, juce::Justification::centred);
        g.setFont (juce::FontOptions (10.0f));
        g.setColour (theme::muted);
        for (int i = 0; i < 6; ++i)
        {
            const auto& sl = cols[i].slider;
            for (int k = -1; k <= 1; ++k)
                g.drawText (k == 0 ? "0" : (k > 0 ? "+" : "-"), sl.getX() - 22, sl.getY() + 12 + (1 - k) * (sl.getHeight() - 52) / 2 - 6, 18, 12, juce::Justification::centredRight);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds();
        const int top = 130, h = 380;
        inSlider.setBounds (22, top + 20, 70, h - 20);
        inMeter.setBounds (96, top + 20, 26, h - 40);
        outSlider.setBounds (getWidth() - 92, top + 20, 70, h - 20);
        outMeter.setBounds (getWidth() - 122, top + 20, 26, h - 40);
        const int x0 = 170, span = getWidth() - 340, cw = span / 6;
        for (int i = 0; i < 6; ++i)
        {
            cols[i].mode->box.setBounds (x0 + i * cw + 6, 116, cw - 12, 24);
            cols[i].slider.setBounds (x0 + i * cw + cw / 2 - 35, top + 24, 70, h - 24);
        }
        juce::ignoreUnused (r);
    }
private:
    struct Col { juce::Slider slider; std::unique_ptr<APVTS::SliderAttachment> att; std::unique_ptr<ComboCell> mode; juce::String label; };
    VocalChain& proc;
    FaderLnF look;
    Col cols[6];
    juce::Slider inSlider, outSlider;
    std::unique_ptr<APVTS::SliderAttachment> inAtt, outAtt;
    LevelMeter inMeter, outMeter;
};
inline juce::AudioProcessorEditor* VocalChain::createEditor() { return new VocalEditor (*this); }

//==========================================================================
// PILLO KEY: detector de tonalidad
class KeyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KeyEditor (KeyFinder& p) : juce::AudioProcessorEditor (p), proc (p), rootBox (p, "root"), scaleBox (p, "scale")
    {
        setLookAndFeel (&look);
        const char* names[3] = { "Escuchar", "Archivo", "Manual" };
        for (int i = 0; i < 3; ++i)
        {
            methodBtn[i].setButtonText (names[i]);
            methodBtn[i].setWantsKeyboardFocus (false);
            methodBtn[i].onClick = [this, i] { setMethod (i); };
            addAndMakeVisible (methodBtn[i]);
        }
        addAndMakeVisible (rootBox.box);
        addAndMakeVisible (scaleBox.box);
        fileBtn.setButtonText (juce::String::fromUTF8 ("Elegir audio..."));
        fileBtn.onClick = [this] { pickFile(); };
        addAndMakeVisible (fileBtn);
        sendBtn.setButtonText (juce::String::fromUTF8 ("Enviar a Pillo Tune"));
        sendBtn.onClick = [this]
        {
            const int n = sendKeyToTunes ((int) proc.get ("root"), (int) proc.get ("scale"));
            status = n > 0 ? juce::String::fromUTF8 ("Tonalidad enviada a ") + juce::String (n) + " Pillo Tune."
                           : juce::String::fromUTF8 ("No hay ning\xc3\xban Pillo Tune cargado. Anade uno en un canal.");
            repaint();
        };
        addAndMakeVisible (sendBtn);
        piano.stateOf = [this] (int pc)
        {
            const int root = (int) proc.get ("root"), minor = (int) proc.get ("scale");
            if (pc == root) return 2;
            return noteInScale (pc, root, minor ? 2 : 1) ? 1 : 0;
        };
        addAndMakeVisible (piano);
        setMethod ((int) proc.get ("method"));
        setSize (620, 520);
        startTimerHz (10);
    }
    ~KeyEditor() override { stopTimer(); proc.listening = false; setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::strong);
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText ("pillo key", 20, 12, 220, 34, juce::Justification::centredLeft);
        g.setColour (theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String::fromUTF8 ("detector de tonalidad"), 20, 44, 240, 18, juce::Justification::centredLeft);
        g.drawText (juce::String::fromUTF8 ("Elige el metodo de deteccion"), 0, 74, getWidth(), 18, juce::Justification::centred);
        // zona central
        const auto area = juce::Rectangle<float> (20.0f, 168.0f, (float) getWidth() - 40.0f, 190.0f);
        g.setColour (theme::waveBg);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (theme::line);
        g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
        const int m = (int) proc.get ("method");
        if (m == 0)
        {
            // barras de croma
            float mx = 1.0e-6f;
            for (int i = 0; i < 12; ++i) mx = juce::jmax (mx, proc.analyzer.chroma[i].load());
            const float bw = (area.getWidth() - 40.0f) / 12.0f;
            for (int i = 0; i < 12; ++i)
            {
                const float v = proc.analyzer.chroma[i].load() / mx;
                g.setColour (theme::strong);
                g.fillRect (area.getX() + 20.0f + (float) i * bw + 4.0f, area.getBottom() - 34.0f - v * 110.0f, bw - 8.0f, v * 110.0f + 1.0f);
                g.setColour (theme::muted);
                g.setFont (juce::FontOptions (11.0f));
                g.drawText (noteName (i), (int) (area.getX() + 20.0f + (float) i * bw), (int) area.getBottom() - 28, (int) bw, 14, juce::Justification::centred);
            }
            g.setColour (theme::text);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (proc.listening.load() ? juce::String::fromUTF8 ("Escuchando... reproduce la voz o la musica") : juce::String::fromUTF8 ("Pulsa Escuchar y dale a Play"),
                        area.toNearestInt().removeFromTop (30), juce::Justification::centred);
        }
        else if (m == 1)
        {
            g.setColour (theme::text);
            g.setFont (juce::FontOptions (15.0f));
            g.drawText (status.isEmpty() ? juce::String::fromUTF8 ("Elige un audio y lo analizo (hasta 60 s)") : status, area.toNearestInt(), juce::Justification::centred);
        }
        else
        {
            g.setColour (theme::text);
            g.setFont (juce::FontOptions (15.0f));
            g.drawText (juce::String::fromUTF8 ("Elige la nota y la escala a mano"), area.toNearestInt().removeFromTop (60), juce::Justification::centred);
        }
        // resultado
        g.setColour (theme::strong);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        const int root = (int) proc.get ("root"), minor = (int) proc.get ("scale");
        g.drawText (juce::String (noteName (root)) + (minor ? " menor" : " mayor"), 20, 366, getWidth() - 40, 30, juce::Justification::centred);
        if (m != 2 && proc.confidence > 0.0f)
        {
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (juce::String::fromUTF8 ("seguridad ") + juce::String (juce::roundToInt (proc.confidence * 100.0f)) + " %", 20, 394, getWidth() - 40, 16, juce::Justification::centred);
        }
        g.setColour (theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        if (m != 1 && status.isNotEmpty()) g.drawText (status, 20, 410, getWidth() - 40, 16, juce::Justification::centred);
    }
    void resized() override
    {
        const int w = getWidth();
        for (int i = 0; i < 3; ++i) methodBtn[i].setBounds (40 + i * ((w - 80) / 3) + 10, 100, (w - 80) / 3 - 20, 32);
        fileBtn.setBounds (w / 2 - 80, 250, 160, 32);
        rootBox.box.setBounds (w / 2 - 130, 250, 120, 30);
        scaleBox.box.setBounds (w / 2 + 10, 250, 120, 30);
        sendBtn.setBounds (w / 2 - 100, 424, 200, 32);
        piano.setBounds (0, 466, w, 54);
    }
private:
    void setMethod (int m)
    {
        setChoice (proc, "method", m);
        for (int i = 0; i < 3; ++i) methodBtn[i].setToggleState (i == m, juce::dontSendNotification);
        proc.listening = (m == 0);
        if (m == 0) { proc.analyzer.reset(); proc.confidence = 0.0f; status.clear(); }
        fileBtn.setVisible (m == 1);
        rootBox.box.setVisible (m == 2);
        scaleBox.box.setVisible (m == 2);
        repaint();
    }
    void pickFile()
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige el audio a analizar"), juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            if (proc.analyseFile (f) && proc.commitResult())
                status = juce::String::fromUTF8 ("Analizado: ") + f.getFileName();
            else
                status = juce::String::fromUTF8 ("No pude analizar ese audio.");
            repaint();
        });
    }
    void timerCallback() override
    {
        if (proc.listening.load() && proc.analyzer.frames > 4) proc.commitResult();
        // cualquier cambio de tonalidad (detectada o a mano) se manda solo a los Pillo Tune
        const int r = (int) proc.get ("root"), mi = (int) proc.get ("scale");
        if (r != lastRoot || mi != lastMinor)
        {
            if (lastRoot >= 0)
            {
                const int n = sendKeyToTunes (r, mi);
                if (n > 0) status = juce::String::fromUTF8 ("Enviado a ") + juce::String (n) + " Pillo Tune.";
            }
            lastRoot = r; lastMinor = mi;
        }
        repaint();
    }
    int lastRoot = -1, lastMinor = -1;
    KeyFinder& proc;
    FaderLnF look;
    ComboCell rootBox, scaleBox;
    juce::TextButton methodBtn[3], fileBtn, sendBtn;
    PianoStrip piano;
    juce::String status;
    std::unique_ptr<juce::FileChooser> chooser;
};
inline juce::AudioProcessorEditor* KeyFinder::createEditor() { return new KeyEditor (*this); }

//==========================================================================
// PILLO TUNE: afinador
class TuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TuneEditor (AutoTune& p)
        : juce::AudioProcessorEditor (p), proc (p),
          retune (p, "retune", juce::String::fromUTF8 ("Velocidad"), true), human (p, "humanize", "Humanizar", true),
          rootBox (p, "root"), scaleBox (p, "scale"), holdLed (p, "hold", "Mantener"), followLed (p, "follow", "Usar Pillo Key")
    {
        setLookAndFeel (&look);
        naturalBtn.setButtonText ("Natural");
        extremeBtn.setButtonText ("Extremo");
        for (auto* b : { &naturalBtn, &extremeBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
        naturalBtn.onClick = [this] { setFloat (proc, "retune", 0.45f); setFloat (proc, "humanize", 0.45f); };
        extremeBtn.onClick = [this] { setFloat (proc, "retune", 1.0f); setFloat (proc, "humanize", 0.0f); };
        for (auto* c : std::initializer_list<juce::Component*> { &retune, &human, &rootBox.box, &scaleBox.box, &holdLed.btn, &followLed.btn, &piano })
            addAndMakeVisible (c);
        piano.stateOf = [this] (int pc)
        {
            int root = (int) proc.get ("root"), sc = (int) proc.get ("scale");
            if (proc.get ("follow") > 0.5f) { root = keyShare().root.load(); sc = keyShare().minor.load() ? 2 : 1; }
            if (! noteInScale (pc, root, sc)) return 0;
            if (proc.targetPc.load() == pc && proc.detMidi.load() > 0.0f) return 2;
            static const char* ids[12] = { "n0", "n1", "n2", "n3", "n4", "n5", "n6", "n7", "n8", "n9", "n10", "n11" };
            return proc.get (ids[pc]) > 0.5f ? 1 : 3;
        };
        piano.onKey = [this] (int pc)
        {
            static const char* ids[12] = { "n0", "n1", "n2", "n3", "n4", "n5", "n6", "n7", "n8", "n9", "n10", "n11" };
            toggleBool (proc, ids[pc]);
            repaint();
        };
        setSize (660, 560);
        startTimerHz (25);
    }
    ~TuneEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::strong);
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText ("pillo tune", 20, 12, 220, 34, juce::Justification::centredLeft);
        g.setColour (theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String::fromUTF8 ("afinador de voz"), 20, 44, 240, 18, juce::Justification::centredLeft);
        // dial central: desviacion en cents
        const float cx = (float) getWidth() * 0.5f, cy = 270.0f, R = 118.0f;
        g.setColour (theme::panel);
        g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);
        g.setColour (theme::line);
        g.drawEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f, 1.5f);
        g.setFont (juce::FontOptions (11.0f));
        for (int c = -100; c <= 100; c += 25)
        {
            const float a = (float) c / 100.0f * 2.3f;
            const float x0 = cx + std::sin (a) * (R - 6.0f), y0 = cy - std::cos (a) * (R - 6.0f);
            const float x1 = cx + std::sin (a) * (R - 18.0f), y1 = cy - std::cos (a) * (R - 18.0f);
            g.setColour (theme::muted);
            g.drawLine (x0, y0, x1, y1, c == 0 ? 2.5f : 1.2f);
            g.drawText (c > 0 ? "+" + juce::String (c) : juce::String (c), (int) (cx + std::sin (a) * (R + 12.0f)) - 18, (int) (cy - std::cos (a) * (R + 12.0f)) - 7, 36, 14, juce::Justification::centred);
        }
        const float det = proc.detMidi.load();
        const float shift = proc.shiftSt.load();
        const float cents = juce::jlimit (-100.0f, 100.0f, -shift * 100.0f);        // lo que se desvio la voz
        const float a = det > 0.0f ? cents / 100.0f * 2.3f : 0.0f;
        g.setColour (det > 0.0f ? theme::strong : theme::line);
        g.drawLine (cx, cy, cx + std::sin (a) * (R - 22.0f), cy - std::cos (a) * (R - 22.0f), 3.0f);
        g.fillEllipse (cx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        if (det > 0.0f)
        {
            const int m = juce::roundToInt (det);
            g.drawText (juce::String (noteName (m)) + juce::String (m / 12 - 1), (int) cx - 60, (int) cy + 28, 120, 26, juce::Justification::centred);
        }
        else
        {
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (juce::String::fromUTF8 ("sin voz"), (int) cx - 60, (int) cy + 28, 120, 22, juce::Justification::centred);
        }
        g.setColour (theme::muted);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (juce::String::fromUTF8 ("Pulsa las teclas para quitar o poner notas"), 20, 482, getWidth() - 40, 14, juce::Justification::centred);
    }
    void resized() override
    {
        const int w = getWidth();
        naturalBtn.setBounds (20, 74, 110, 30);
        extremeBtn.setBounds (140, 74, 110, 30);
        rootBox.box.setBounds (w - 320, 74, 120, 30);
        scaleBox.box.setBounds (w - 190, 74, 170, 30);
        retune.setBounds (36, 150, 150, 170);
        human.setBounds (w - 186, 150, 150, 170);
        holdLed.btn.setBounds (w / 2 - 60, 345, 120, 22);
        followLed.btn.setBounds (w / 2 - 70, 120, 140, 22);
        piano.setBounds (0, 500, w, 60);
    }
private:
    void timerCallback() override { repaint(); }
    AutoTune& proc;
    FaderLnF look;
    Knob retune, human;
    ComboCell rootBox, scaleBox;
    LedCell holdLed, followLed;
    juce::TextButton naturalBtn, extremeBtn;
    PianoStrip piano;
};
inline juce::AudioProcessorEditor* AutoTune::createEditor() { return new TuneEditor (*this); }
