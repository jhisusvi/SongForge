#pragma once
// Interfaz de la segunda cadena de voz (se incluye dentro de namespace builtin desde BuiltInUi.h).
// Placas oscuras con perillas grandes, secciones con etiqueta y pantallitas, con estilo propio de Pillo.

//==========================================================================
// Aspecto de las perillas y los interruptores de estas placas
struct FaceLnF : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto accent = juce::Colour ((juce::uint32) (int) s.getProperties().getWithDefault ("accent", (int) 0xffe8e8e8));
        const bool light = (bool) s.getProperties().getWithDefault ("light", false);
        const float size = (float) juce::jmin (w, h);
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
        const float R = size * 0.5f - 2.0f;
        const float ang = a0 + pos * (a1 - a0);
        const float tr = R - 1.5f;
        juce::Path t;
        t.addCentredArc (cx, cy, tr, tr, 0.0f, a0, a1, true);
        g.setColour (light ? juce::Colour (0xffbcc6cb) : juce::Colour (0xff3b3b40));
        g.strokePath (t, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path v;
        v.addCentredArc (cx, cy, tr, tr, 0.0f, a0, ang, true);
        g.setColour (accent);
        g.strokePath (v, juce::PathStrokeType (3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float br = R - 7.0f;
        g.setColour (juce::Colour (0x55000000));
        g.fillEllipse (cx - br + 1.0f, cy - br + 3.0f, br * 2.0f, br * 2.0f);
        juce::ColourGradient grad = light
            ? juce::ColourGradient (juce::Colour (0xfffbfcfc), cx - br * 0.5f, cy - br, juce::Colour (0xffc3ccd1), cx + br * 0.5f, cy + br, false)
            : juce::ColourGradient (juce::Colour (0xff5a5a60), cx - br * 0.6f, cy - br, juce::Colour (0xff1b1b1e), cx + br * 0.6f, cy + br, false);
        g.setGradientFill (grad);
        g.fillEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f);
        g.setColour (light ? juce::Colour (0x40000000) : juce::Colour (0xff0b0b0c));
        g.drawEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f, 1.4f);
        g.setColour (light ? juce::Colour (0x66ffffff) : juce::Colour (0x22ffffff));
        g.drawEllipse (cx - br + 2.5f, cy - br + 2.5f, br * 2.0f - 5.0f, br * 2.0f - 5.0f, 1.0f);

        if (! (bool) s.getProperties().getWithDefault ("noPointer", false))
        {
            juce::Path p;
            p.addRoundedRectangle (-1.7f, -br + 4.0f, 3.4f, br * 0.40f, 1.6f);
            g.setColour (light ? juce::Colour (0xff3a4448) : accent.brighter (0.35f));
            g.fillPath (p, juce::AffineTransform::rotation (ang).translated (cx, cy));
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        const auto accent = juce::Colour ((juce::uint32) (int) b.getProperties().getWithDefault ("accent", (int) 0xffe8e8e8));
        const auto r = b.getLocalBounds().toFloat();
        const float sw = juce::jmin (38.0f, r.getWidth() * 0.4f), sh = 18.0f;
        const juce::Rectangle<float> pill (r.getX() + 2.0f, r.getCentreY() - sh * 0.5f, sw, sh);
        const bool on = b.getToggleState();
        g.setColour (juce::Colour (0xff111113));
        g.fillRoundedRectangle (pill, sh * 0.5f);
        g.setColour (on ? accent : juce::Colour (0xff4a4a50));
        g.drawRoundedRectangle (pill, sh * 0.5f, 1.4f);
        const float kx = on ? pill.getRight() - sh * 0.5f - 2.0f : pill.getX() + sh * 0.5f + 2.0f;
        g.setColour (on ? accent : juce::Colour (0xff8a8a90));
        g.fillEllipse (kx - 6.0f, pill.getCentreY() - 6.0f, 12.0f, 12.0f);
        g.setColour (juce::Colour (0xffc8c8cc));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (b.getButtonText().toUpperCase(), (int) (pill.getRight() + 8.0f), (int) r.getY(), (int) (r.getRight() - pill.getRight() - 8.0f), (int) r.getHeight(), juce::Justification::centredLeft);
    }
};

// Mayusculas que respetan las tildes y la enie (toUpperCase de JUCE no las cambia)
inline juce::String upperEs (const juce::String& t)
{
    return t.toUpperCase().replace (juce::String::fromUTF8 ("\xc3\xa1"), juce::String::fromUTF8 ("\xc3\x81"))
                          .replace (juce::String::fromUTF8 ("\xc3\xa9"), juce::String::fromUTF8 ("\xc3\x89"))
                          .replace (juce::String::fromUTF8 ("\xc3\xad"), juce::String::fromUTF8 ("\xc3\x8d"))
                          .replace (juce::String::fromUTF8 ("\xc3\xb3"), juce::String::fromUTF8 ("\xc3\x93"))
                          .replace (juce::String::fromUTF8 ("\xc3\xba"), juce::String::fromUTF8 ("\xc3\x9a"))
                          .replace (juce::String::fromUTF8 ("\xc3\xb1"), juce::String::fromUTF8 ("\xc3\x91"));
}

//==========================================================================
// Perilla con nombre y valor
class FaceKnob : public juce::Component
{
public:
    FaceKnob (Base& b, const char* id, const juce::String& label, juce::Colour accent, bool light = false, bool valueInside = false, bool showPointer = true)
        : name (label), isLight (light), inside (valueInside)
    {
        param = b.apvts.getParameter (id);
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        slider.getProperties().set ("accent", (int) accent.getARGB());
        slider.getProperties().set ("light", light);
        slider.getProperties().set ("noPointer", ! showPointer);
        slider.setLookAndFeel (nullptr);
        att = std::make_unique<APVTS::SliderAttachment> (b.apvts, id, slider);
        if (param != nullptr) slider.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
        slider.onValueChange = [this] { repaint(); };
        addAndMakeVisible (slider);
    }
    void resized() override
    {
        const int labelH = name.isEmpty() ? 0 : 30;
        slider.setBounds (getLocalBounds().withTrimmedBottom (labelH));
    }
    juce::String valueText() const
    {
        if (param == nullptr) return {};
        auto t = param->getCurrentValueAsText();
        const auto u = param->getLabel();
        return u.isNotEmpty() ? t + " " + u : t;
    }
    void paint (juce::Graphics& g) override
    {
        const int labelH = name.isEmpty() ? 0 : 30;
        if (inside)
        {
            auto r = slider.getBounds().toFloat();
            g.setColour (isLight ? juce::Colour (0xff3b4448) : juce::Colours::white);
            g.setFont (juce::FontOptions (juce::jmax (14.0f, r.getHeight() * 0.28f), juce::Font::bold));
            auto t = param != nullptr ? param->getCurrentValueAsText() : juce::String();
            g.drawText (t, r.toNearestInt(), juce::Justification::centred);
        }
        if (labelH > 0)
        {
            g.setColour (isLight ? juce::Colour (0xff4a555a) : juce::Colour (0xffd2d2d6));
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (upperEs (name), 0, getHeight() - labelH + 2, getWidth(), 14, juce::Justification::centred);
            if (! inside)
            {
                g.setColour (isLight ? juce::Colour (0xff7d878c) : juce::Colour (0xff8e8e96));
                g.setFont (juce::FontOptions (10.5f));
                g.drawText (valueText(), 0, getHeight() - labelH + 16, getWidth(), 13, juce::Justification::centred);
            }
        }
    }
    juce::Slider slider;
private:
    juce::String name;
    bool isLight, inside;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

// Pantallita que muestra una opcion; clic a la izquierda/derecha o rueda para cambiarla
class LcdChoice : public juce::Component
{
public:
    LcdChoice (Base& b, const char* id, juce::Colour textColour, std::function<juce::String()> extra = {})
        : col (textColour), more (std::move (extra))
    {
        param = dynamic_cast<juce::AudioParameterChoice*> (b.apvts.getParameter (id));
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        if (pa) pa->sendInitialUpdate();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0b0c0d));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colour (0xff3a3a40));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.2f);
        if (param == nullptr) return;
        g.setColour (col);
        const auto txt = param->getCurrentChoiceName();
        const juce::String extraText = more ? more() : juce::String();
        if (extraText.isEmpty())
        {
            g.setFont (juce::FontOptions (juce::jmin (30.0f, r.getHeight() * 0.55f), juce::Font::bold));
            g.drawText (txt, getLocalBounds(), juce::Justification::centred);
        }
        else
        {
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawText (txt, getLocalBounds().withTrimmedBottom (getHeight() / 2).reduced (8, 0), juce::Justification::centredLeft);
            g.setFont (juce::FontOptions (13.0f));
            g.setColour (col.withAlpha (0.8f));
            g.drawText (extraText, getLocalBounds().withTrimmedTop (getHeight() / 2).reduced (8, 0), juce::Justification::topLeft);
        }
        g.setColour (col.withAlpha (0.45f));
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText ("<", 4, 0, 14, getHeight(), juce::Justification::centred);
        g.drawText (">", getWidth() - 18, 0, 14, getHeight(), juce::Justification::centred);
    }
    void step (int d)
    {
        if (param == nullptr) return;
        const int n = param->choices.size();
        const int v = juce::jlimit (0, n - 1, param->getIndex() + d);
        pa->setValueAsCompleteGesture ((float) v);   // el adjunto espera el valor real (indice), no el normalizado
    }
    void mouseDown (const juce::MouseEvent& e) override { step (e.x < getWidth() / 2 ? -1 : 1); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { step (w.deltaY > 0 ? -1 : 1); }
private:
    juce::AudioParameterChoice* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    juce::Colour col;
    std::function<juce::String()> more;
};

// Interruptor con etiqueta
class FaceToggle : public juce::Component
{
public:
    FaceToggle (Base& b, const char* id, const juce::String& text, juce::Colour accent)
    {
        btn.setButtonText (text);
        btn.getProperties().set ("accent", (int) accent.getARGB());
        att = std::make_unique<APVTS::ButtonAttachment> (b.apvts, id, btn);
        addAndMakeVisible (btn);
    }
    void resized() override { btn.setBounds (getLocalBounds()); }
    juce::ToggleButton btn;
private:
    std::unique_ptr<APVTS::ButtonAttachment> att;
};

// Etiqueta de seccion inclinada (como una pestana)
inline void drawSectionTag (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour accent)
{
    juce::Path p;
    const float sl = r.getHeight() * 0.7f;
    p.startNewSubPath (r.getX() + sl, r.getY());
    p.lineTo (r.getRight(), r.getY());
    p.lineTo (r.getRight() - sl, r.getBottom());
    p.lineTo (r.getX(), r.getBottom());
    p.closeSubPath();
    g.setColour (juce::Colour (0xff2b2b30));
    g.fillPath (p);
    g.setColour (juce::Colour (0xff4a4a52));
    g.strokePath (p, juce::PathStrokeType (1.2f));
    g.setColour (accent);
    g.setFont (juce::FontOptions (r.getHeight() * 0.48f, juce::Font::bold));
    g.drawText (text.toUpperCase(), r.toNearestInt(), juce::Justification::centred);
}

inline void fillFaceBackground (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour top, juce::Colour bottom)
{
    g.setGradientFill (juce::ColourGradient (top, 0.0f, (float) r.getY(), bottom, 0.0f, (float) r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colour (0x22000000));
    for (int y = r.getY(); y < r.getBottom(); y += 3) g.drawHorizontalLine (y, (float) r.getX(), (float) r.getRight());
}

//==========================================================================
// PILLO ECO
class EcoEditor : public juce::AudioProcessorEditor
{
public:
    explicit EcoEditor (PilloEco& p)
        : juce::AudioProcessorEditor (p),
          lo (p, "lo", "Corte graves", ac), hi (p, "hi", "Corte agudos", ac),
          tape (p, "tape", "Cinta", ac), swirl (p, "swirl", "Ondulacion", ac), duck (p, "duck", "Ducker", ac),
          time (p, "time", "Tiempo", ac, false, false), fb (p, "fb", "Repeticiones", ac, false, false),
          dry (p, "dry", "Seco", ac), wet (p, "wet", "Eco", ac),
          lcd (p, "time", ac), pp (p, "pp", "Rebote izquierda-derecha", ac)
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &lo, &hi, &tape, &swirl, &duck, &time, &fb, &dry, &wet, &lcd, &pp }) addAndMakeVisible (c);
        setSize (940, 480);
    }
    ~EcoEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff2c2c31), juce::Colour (0xff18181b));
        g.setColour (juce::Colour (0xff3d3d44));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // banner con tres franjas
        const float bx = 250.0f, bw = 440.0f;
        const juce::Colour cs[3] = { juce::Colour (0xffe9795a), juce::Colour (0xffe6a04e), juce::Colour (0xffd9d06a) };
        const float ws[3] = { bw, bw * 0.84f, bw * 0.64f };
        for (int i = 0; i < 3; ++i)
        {
            juce::Rectangle<float> r (bx + (bw - ws[i]) * 0.5f, 30.0f + (float) i * 30.0f, ws[i], 24.0f);
            juce::Path pth; pth.addRoundedRectangle (r, 6.0f);
            g.setGradientFill (juce::ColourGradient (cs[i].brighter (0.15f), r.getX(), r.getY(), cs[i].darker (0.35f), r.getX(), r.getBottom(), false));
            g.fillPath (pth);
        }
        g.setColour (juce::Colour (0xff22140e));
        g.setFont (juce::FontOptions (36.0f, juce::Font::bold));
        g.drawText ("PILLO ECO", (int) bx, 22, (int) bw, 44, juce::Justification::centred);
        g.setColour (juce::Colour (0xffd9d9de));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("ECO CON REBOTE", (int) bx, 112, (int) bw, 16, juce::Justification::centred);
        // franja central tipo "DELAY"
        g.setColour (juce::Colour (0xff3a3a42));
        g.fillRoundedRectangle (390.0f, 138.0f, 160.0f, 30.0f, 4.0f);
        g.setColour (ac);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("ECO", 390, 138, 160, 30, juce::Justification::centred);
        // lineas guia entre secciones
        g.setColour (juce::Colour (0xff3d3d44));
        juce::Path guide;
        guide.startNewSubPath (230.0f, 125.0f); guide.lineTo (250.0f, 150.0f); guide.lineTo (390.0f, 150.0f);
        guide.startNewSubPath (710.0f, 125.0f); guide.lineTo (690.0f, 150.0f); guide.lineTo (550.0f, 150.0f);
        g.strokePath (guide, juce::PathStrokeType (1.5f));
        drawSectionTag (g, { 20.0f, 38.0f, 220.0f, 32.0f }, "Forma", ac);
        drawSectionTag (g, { 700.0f, 38.0f, 220.0f, 32.0f }, "Sabor", ac);
        drawSectionTag (g, { 20.0f, 340.0f, 220.0f, 32.0f }, "Rebote", ac);
        drawSectionTag (g, { 700.0f, 340.0f, 220.0f, 32.0f }, "Salida", ac);
    }
    void resized() override
    {
        lo.setBounds (36, 90, 90, 124);  hi.setBounds (136, 90, 90, 124);
        tape.setBounds (686, 90, 78, 124); swirl.setBounds (770, 90, 78, 124); duck.setBounds (854, 90, 78, 124);
        time.setBounds (200, 190, 180, 215);
        fb.setBounds (560, 190, 180, 215);
        lcd.setBounds (395, 215, 150, 56);
        pp.setBounds (395, 290, 170, 28);
        dry.setBounds (730, 384, 90, 124 - 20); wet.setBounds (830, 384, 90, 124 - 20);
    }
private:
    const juce::Colour ac { 0xffe9a05a };
    FaceLnF look;
    FaceKnob lo, hi, tape, swirl, duck, time, fb, dry, wet;
    LcdChoice lcd;
    FaceToggle pp;
};
inline juce::AudioProcessorEditor* PilloEco::createEditor() { return new EcoEditor (*this); }

//==========================================================================
// PILLO EQ: curva con puntos que se arrastran
class EqCurve : public juce::Component, private juce::Timer
{
public:
    explicit EqCurve (PilloEq& p) : proc (p)
    {
        startTimerHz (30);
        const struct { const char* f; const char* g; const char* q; const char* name; } defs[5] = {
            { "hpf", nullptr, nullptr, "Corte graves" }, { "lsF", "lsG", nullptr, "Graves" }, { "m1F", "m1G", "m1Q", "Medio 1" },
            { "m2F", "m2G", "m2Q", "Medio 2" }, { "hsF", "hsG", nullptr, "Agudos" } };
        for (int i = 0; i < 5; ++i) { nodes[i].fId = defs[i].f; nodes[i].gId = defs[i].g; nodes[i].qId = defs[i].q; nodes[i].name = defs[i].name; }
    }
    ~EqCurve() override { stopTimer(); }

    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (36.0f, 18.0f).withTrimmedBottom (14.0f); }
    float fx (float f) const { const auto r = plot(); return r.getX() + r.getWidth() * (std::log10 (f / 20.0f) / 3.0f); }
    float xf (float x) const { const auto r = plot(); return 20.0f * std::pow (10.0f, 3.0f * juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
    float gy (float db) const { const auto r = plot(); return r.getCentreY() - db / 12.0f * r.getHeight() * 0.5f; }
    float yg (float y) const { const auto r = plot(); return juce::jlimit (-12.0f, 12.0f, (r.getCentreY() - y) / (r.getHeight() * 0.5f) * 12.0f); }

    static double magDb (const juce::IIRCoefficients& c, double f, double sr)
    {
        const double w = 2.0 * 3.14159265358979 * f / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto num = (double) c.coefficients[0] + (double) c.coefficients[1] * z1 + (double) c.coefficients[2] * z2;
        const auto den = 1.0 + (double) c.coefficients[3] * z1 + (double) c.coefficients[4] * z2;
        return 20.0 * std::log10 (std::max (1.0e-6, std::abs (num / den)));
    }
    float val (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void setVal (const char* id, float v)
    {
        if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    }
    float nodeY (int i) const { return nodes[i].gId == nullptr ? gy (0.0f) : gy (val (nodes[i].gId)); }

    void paint (juce::Graphics& g) override
    {
        const auto r = plot();
        g.setColour (juce::Colour (0xff0e1013));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        g.setColour (juce::Colour (0xff1b1f25));
        g.fillRect (r);
        // cuadricula
        g.setFont (juce::FontOptions (10.5f));
        for (float db = -12.0f; db <= 12.0f; db += 6.0f)
        {
            g.setColour (db == 0.0f ? juce::Colour (0xff4a525c) : juce::Colour (0xff272c33));
            g.drawHorizontalLine ((int) gy (db), r.getX(), r.getRight());
            g.setColour (juce::Colour (0xff7d8794));
            g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), 4, (int) gy (db) - 7, 30, 14, juce::Justification::centredRight);
        }
        static const float fs[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        for (float f : fs)
        {
            g.setColour (juce::Colour (0xff272c33));
            g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
            g.setColour (juce::Colour (0xff7d8794));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) fx (f) - 18, (int) r.getBottom() + 1, 36, 13, juce::Justification::centred);
        }
        // curva total
        const double sr = 48000.0;
        const float hpf = val ("hpf");
        const bool steep = val ("hp24") > 0.5f;
        const auto cHp = juce::IIRCoefficients::makeHighPass (sr, (double) hpf, 0.707);
        const auto cLs = juce::IIRCoefficients::makeLowShelf (sr, (double) val ("lsF"), 0.7, (double) juce::Decibels::decibelsToGain (val ("lsG")));
        const auto cM1 = juce::IIRCoefficients::makePeakFilter (sr, (double) val ("m1F"), (double) val ("m1Q"), (double) juce::Decibels::decibelsToGain (val ("m1G")));
        const auto cM2 = juce::IIRCoefficients::makePeakFilter (sr, (double) val ("m2F"), (double) val ("m2Q"), (double) juce::Decibels::decibelsToGain (val ("m2G")));
        const auto cHs = juce::IIRCoefficients::makeHighShelf (sr, (double) val ("hsF"), 0.7, (double) juce::Decibels::decibelsToGain (val ("hsG")));
        juce::Path curve, fill;
        const int steps = (int) r.getWidth();
        for (int i = 0; i <= steps; ++i)
        {
            const float x = r.getX() + (float) i;
            const double f = (double) xf (x);
            double db = magDb (cLs, f, sr) + magDb (cM1, f, sr) + magDb (cM2, f, sr) + magDb (cHs, f, sr);
            if (hpf > 21.0f) db += magDb (cHp, f, sr) * (steep ? 2.0 : 1.0);
            db = juce::jlimit (-24.0, 24.0, db);
            const float y = juce::jlimit (r.getY(), r.getBottom(), gy ((float) db));
            if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, gy (0.0f)); fill.lineTo (x, y); }
            else { curve.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (r.getRight(), gy (0.0f));
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x5547c9a9), 0.0f, r.getY(), juce::Colour (0x0047c9a9), 0.0f, r.getBottom(), false));
        g.fillPath (fill);
        g.setColour (juce::Colour (0xffeef3f6));
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        // puntos
        for (int i = 0; i < 5; ++i)
        {
            const float x = fx (val (nodes[i].fId)), y = nodeY (i);
            g.setColour (i == active ? juce::Colour (0xff47c9a9) : juce::Colours::white);
            g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
            g.setColour (juce::Colour (0xff0e1013));
            g.drawEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f, 1.5f);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText (juce::String (i + 1), (int) x - 7, (int) y - 7, 14, 14, juce::Justification::centred);
        }
        // lectura del punto activo
        if (active >= 0)
        {
            const auto& n = nodes[active];
            juce::String t = n.name + ":  " + juce::String ((int) val (n.fId)) + " Hz";
            if (n.gId) t << "   " << juce::String (val (n.gId), 1) << " dB";
            if (n.qId) t << "   ancho " << juce::String (val (n.qId), 2);
            g.setColour (juce::Colour (0xffcfd6dc));
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (t, getLocalBounds().withTrimmedTop (2).reduced (40, 0), juce::Justification::topRight);
        }
        else
        {
            g.setColour (juce::Colour (0xff7d8794));
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (juce::String::fromUTF8 ("arrastra los puntos \xc2\xb7 rueda sobre un punto = ancho"), getLocalBounds().withTrimmedTop (2).reduced (40, 0), juce::Justification::topRight);
        }
    }
    int hit (juce::Point<float> p) const
    {
        int best = -1; float bd = 14.0f;
        for (int i = 0; i < 5; ++i)
        {
            const float d = p.getDistanceFrom ({ fx (val (nodes[i].fId)), nodeY (i) });
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != active) { active = h; repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = hit (e.position);
        if (drag >= 0) active = drag;
        if (e.getNumberOfClicks() > 1 && drag >= 0 && nodes[drag].gId) setVal (nodes[drag].gId, 0.0f);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        const auto& n = nodes[drag];
        auto* pf = proc.apvts.getParameter (n.fId);
        if (pf == nullptr) return;
        const auto rng = pf->getNormalisableRange();
        setVal (n.fId, juce::jlimit (rng.start, rng.end, xf (e.position.x)));
        if (n.gId) setVal (n.gId, std::round (yg (e.position.y) * 10.0f) / 10.0f);
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }
    void mouseExit (const juce::MouseEvent&) override { if (drag < 0) { active = -1; repaint(); } }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int h = hit (e.position);
        if (h < 0 || nodes[h].qId == nullptr) return;
        auto* p = proc.apvts.getParameter (nodes[h].qId);
        const auto rng = p->getNormalisableRange();
        setVal (nodes[h].qId, juce::jlimit (rng.start, rng.end, val (nodes[h].qId) * (w.deltaY > 0 ? 1.12f : 0.89f)));
    }
private:
    void timerCallback() override { repaint(); }
    struct Node { const char* fId = nullptr; const char* gId = nullptr; const char* qId = nullptr; juce::String name; };
    PilloEq& proc;
    Node nodes[5];
    int active = -1, drag = -1;
};

class EqEditor : public juce::AudioProcessorEditor
{
public:
    explicit EqEditor (PilloEq& p)
        : juce::AudioProcessorEditor (p), curve (p), outK (p, "out", "Salida", ac), steep (p, "hp24", "Corte fuerte", ac)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (curve); addAndMakeVisible (outK); addAndMakeVisible (steep);
        setSize (980, 520);
    }
    ~EqEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff23262b), juce::Colour (0xff121417));
        g.setColour (juce::Colour (0xffeaeef0));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("P I L L O   E Q", 20, 10, 400, 30, juce::Justification::centredLeft);
        g.setColour (ac);
        g.fillRect (20, 40, 60, 3);
        g.setColour (juce::Colour (0xff8e98a2));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String::fromUTF8 ("ecualizador de 5 puntos: corte de graves, 2 shelves y 2 campanas"), 20, 46, 600, 16, juce::Justification::centredLeft);
    }
    void resized() override
    {
        curve.setBounds (16, 74, getWidth() - 32, getHeight() - 190);
        outK.setBounds (getWidth() - 130, getHeight() - 112, 100, 112);
        steep.setBounds (24, getHeight() - 60, 170, 28);
    }
private:
    const juce::Colour ac { 0xff47c9a9 };
    FaceLnF look;
    EqCurve curve;
    FaceKnob outK;
    FaceToggle steep;
};
inline juce::AudioProcessorEditor* PilloEq::createEditor() { return new EqEditor (*this); }

//==========================================================================
// PILLO AIRE: parte de arriba oscura con medidor, parte de abajo clara con dos perillas grandes
class AireEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AireEditor (PilloAire& p)
        : juce::AudioProcessorEditor (p), proc (p),
          mid (p, "mid", "Aire medio", ac, true, true, false), high (p, "high", "Aire alto", ac, true, true, false),
          trim (p, "trim", "Nivel", ac, true), power (p, "on", "Activo", ac)
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &mid, &high, &trim, &power }) addAndMakeVisible (c);
        setSize (700, 640);
        startTimerHz (30);
    }
    ~AireEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        const int split = 300;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0c1216), 0.0f, 0.0f, juce::Colour (0xff1b2e33), 0.0f, (float) split, false));
        g.fillRect (0, 0, getWidth(), split);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe9eff1), 0.0f, (float) split, juce::Colour (0xffc7d3d8), 0.0f, (float) getHeight(), false));
        g.fillRect (0, split, getWidth(), getHeight() - split);
        g.setColour (juce::Colour (0x33ffffff));
        g.drawHorizontalLine (split, 0.0f, (float) getWidth());
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("P I L L O    A I R E", 0, 24, getWidth(), 30, juce::Justification::centred);
        // medidor en arco
        const float cx = (float) getWidth() * 0.5f, cy = 250.0f, R = 150.0f;
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        juce::Path track;
        track.addCentredArc (cx, cy, R, R, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0xff2c444b));
        g.strokePath (track, juce::PathStrokeType (3.0f));
        const float db = juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (level, -48.0f));
        const float pos = (db + 48.0f) / 48.0f;
        juce::Path val;
        val.addCentredArc (cx, cy, R, R, 0.0f, a0, a0 + pos * (a1 - a0), true);
        g.setColour (juce::Colour (0xff6ee0d0));
        g.strokePath (val, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setFont (juce::FontOptions (11.0f));
        for (int k = 0; k <= 4; ++k)
        {
            const float a = a0 + (float) k / 4.0f * (a1 - a0);
            const juce::String t = k == 4 ? "0" : juce::String (-48 + k * 12);
            const float tx = cx + std::sin (a) * (R + 18.0f), ty = cy - std::cos (a) * (R + 18.0f);
            g.setColour (juce::Colour (0xff8fb3b8));
            g.drawText (t, (int) tx - 18, (int) ty - 7, 36, 14, juce::Justification::centred);
        }
        // linea inferior de "aire"
        g.setColour (juce::Colour (0xff5d7479));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("SALIDA", (int) cx - 40, (int) cy - 22, 80, 14, juce::Justification::centred);
    }
    void resized() override
    {
        mid.setBounds (80, 340, 260, 290 - 40);
        high.setBounds (getWidth() - 340, 340, 260, 290 - 40);
        power.setBounds (28, getHeight() - 52, 120, 28);
        trim.setBounds (getWidth() - 92, getHeight() - 112, 70, 100);
    }
private:
    void timerCallback() override
    {
        const float t = proc.outPk.load();
        level = t > level ? t : level * 0.88f + t * 0.12f;
        repaint (0, 0, getWidth(), 300);
    }
    PilloAire& proc;
    const juce::Colour ac { 0xff4fd1c0 };
    FaceLnF look;
    FaceKnob mid, high, trim;
    FaceToggle power;
    float level = 0.0f;
};
inline juce::AudioProcessorEditor* PilloAire::createEditor() { return new AireEditor (*this); }

//==========================================================================
// PILLO SALA
class SalaEditor : public juce::AudioProcessorEditor
{
public:
    explicit SalaEditor (PilloSala& p)
        : juce::AudioProcessorEditor (p), proc (p),
          pre (p, "pre", "Pre-retardo", ac), damp (p, "damp", "Apagar agudos", ac), width (p, "width", "Ancho", ac),
          lo (p, "lo", "Corte graves", ac), hi (p, "hi", "Corte agudos", ac),
          decay (p, "decay", "Duracion", ac), mix (p, "mix", "Mezcla", ac),
          lcd (p, "type", juce::Colour (0xff7fe3c8), [&p] { return juce::String::fromUTF8 ("Duraci\xc3\xb3n ") + juce::String (p.get ("decay"), 2) + "   Pre " + juce::String ((int) p.get ("pre")) + " ms"; })
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &pre, &damp, &width, &lo, &hi, &decay, &mix, &lcd }) addAndMakeVisible (c);
        setSize (940, 500);
    }
    ~SalaEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff35353a), juce::Colour (0xff1c1c20));
        g.setColour (juce::Colour (0xff4a4a52));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo
        g.setColour (juce::Colour (0xff202024));
        g.fillRoundedRectangle (24.0f, 24.0f, 230.0f, 96.0f, 8.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
        g.drawText ("PILLO", 38, 30, 200, 38, juce::Justification::centredLeft);
        g.setColour (ac);
        g.fillRect (38, 70, 200, 3);
        g.setColour (juce::Colour (0xffe5e5ea));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("SALA", 38, 76, 200, 30, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff9a9aa4));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("reverb de placa, sala, cuarto y camara", 38, 100, 210, 16, juce::Justification::centredLeft);
        drawSectionTag (g, { 24.0f, 250.0f, 230.0f, 30.0f }, "Filtros", ac);
        drawSectionTag (g, { 690.0f, 250.0f, 230.0f, 30.0f }, "Salida", ac);
        drawSectionTag (g, { 300.0f, 24.0f, 330.0f, 30.0f }, "Espacio", ac);
        g.setColour (juce::Colour (0xff4a4a52));
        g.drawHorizontalLine (300, 24.0f, 254.0f);
    }
    void resized() override
    {
        pre.setBounds (300, 62, 96, 128); damp.setBounds (410, 62, 96, 128); width.setBounds (520, 62, 96, 128);
        lo.setBounds (30, 290, 100, 138); hi.setBounds (142, 290, 100, 138);
        decay.setBounds (300, 205, 230, 275);
        lcd.setBounds (555, 225, 260 + 0, 120);
        mix.setBounds (730, 300, 150, 185);
        juce::ignoreUnused (proc);
    }
private:
    PilloSala& proc;
    const juce::Colour ac { 0xff7fe3c8 };
    FaceLnF look;
    FaceKnob pre, damp, width, lo, hi, decay, mix;
    LcdChoice lcd;
};
inline juce::AudioProcessorEditor* PilloSala::createEditor() { return new SalaEditor (*this); }

//==========================================================================
// PILLO RACK: cuatro modulos de colores
class RackEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RackEditor (PilloRack& p)
        : juce::AudioProcessorEditor (p), proc (p),
          trim (p, "trim", "Entrada", blue, false),
          drive (p, "drive", "Empuje", juce::Colour (0xffff8a7a), true, false, true),
          hfK (p, "hf", "Agudos", red), hfF (p, "hfF", "Hz", red),
          mfK (p, "mf", "Medios", orange), mfF (p, "mfF", "Hz", orange),
          lfK (p, "lf", "Graves", blueEq), lfF (p, "lfF", "Hz", blueEq),
          deK (p, "deess", "De-esser", yellow), deF (p, "deF", "Frecuencia", yellow),
          peakK (p, "peak", "Reduccion", dark, true), gainK (p, "gain", "Ganancia", dark, true), mixK (p, "mix", "Mezcla", dark, true), outK (p, "out", "Salida", dark, true)
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &trim, &drive, &hfK, &hfF, &mfK, &mfF, &lfK, &lfF, &deK, &deF, &peakK, &gainK, &mixK, &outK }) addAndMakeVisible (c);
        setSize (1020, 560);
        startTimerHz (30);
    }
    ~RackEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    juce::Rectangle<int> module (int i) const { return { 12 + i * 250, 56, 242, getHeight() - 70 }; }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff2d2d32), juce::Colour (0xff17171a));
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("P I L L O    R A C K", 20, 12, 420, 32, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8e8e96));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String::fromUTF8 ("canal de estudio: empuje \xc2\xb7 ecualizador \xc2\xb7 de-esser \xc2\xb7 nivelador"), 440, 20, 560, 18, juce::Justification::centredRight);

        // 1 empuje (azul)
        panel (g, module (0), juce::Colour (0xff2c5f86), juce::Colour (0xff1a3a55));
        title (g, module (0), "VALVULA", juce::Colours::white);
        // 2 ecualizador (grafito)
        panel (g, module (1), juce::Colour (0xff3a3b40), juce::Colour (0xff222327));
        title (g, module (1), "ECUALIZADOR", juce::Colour (0xffe8e8ec));
        // 3 de-esser (negro)
        panel (g, module (2), juce::Colour (0xff202023), juce::Colour (0xff0e0e10));
        title (g, module (2), "DE-ESSER", yellow);
        {
            const auto m = module (2);
            const juce::Rectangle<int> mr (m.getX() + 18, m.getY() + 52, 26, m.getHeight() - 110);
            g.setColour (juce::Colour (0xff0a0a0b));
            g.fillRoundedRectangle (mr.toFloat(), 3.0f);
            const int segs = 20;
            const float segH = ((float) mr.getHeight() - 6.0f) / (float) segs;
            const float red = juce::jlimit (0.0f, 1.0f, -deGr / 12.0f);
            const int lit = (int) std::round (red * (float) segs);
            for (int i = 0; i < segs; ++i)
            {
                g.setColour (i < lit ? (i > 14 ? juce::Colour (0xffe0554e) : yellow) : juce::Colour (0xff2c2c30));
                g.fillRect ((float) mr.getX() + 3.0f, (float) mr.getY() + 3.0f + (float) i * segH, (float) mr.getWidth() - 6.0f, segH - 1.5f);
            }
            g.setColour (juce::Colour (0xff8a8a90));
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText ("REDUCCION dB", m.getX() + 8, mr.getBottom() + 4, 70, 12, juce::Justification::centredLeft);
        }
        // 4 nivelador (claro)
        panel (g, module (3), juce::Colour (0xffeceef0), juce::Colour (0xffc9cdd1));
        title (g, module (3), "NIVELADOR", juce::Colour (0xff2b3135));
        {
            const auto m = module (3);
            const juce::Rectangle<float> vu ((float) m.getX() + 20.0f, (float) m.getY() + 50.0f, (float) m.getWidth() - 40.0f, 96.0f);
            g.setColour (juce::Colour (0xfff2e6b8));
            g.fillRoundedRectangle (vu, 5.0f);
            g.setColour (juce::Colour (0xff2b3135));
            g.drawRoundedRectangle (vu, 5.0f, 2.0f);
            const float cx = vu.getCentreX(), cy = vu.getBottom() - 8.0f, R = 70.0f;
            const float a0 = juce::MathConstants<float>::pi * 1.72f, a1 = juce::MathConstants<float>::pi * 2.28f;
            g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            for (int k = 0; k <= 5; ++k)
            {
                const float a = a0 + (float) k / 5.0f * (a1 - a0);
                g.setColour (k >= 4 ? juce::Colour (0xffb03a30) : juce::Colour (0xff3a3a3a));
                g.drawLine (cx + std::sin (a) * (R - 6.0f), cy - std::cos (a) * (R - 6.0f), cx + std::sin (a) * R, cy - std::cos (a) * R, 1.5f);
                g.drawText (juce::String (k * 4), (int) (cx + std::sin (a) * (R - 16.0f)) - 9, (int) (cy - std::cos (a) * (R - 16.0f)) - 5, 18, 10, juce::Justification::centred);
            }
            const float amt = juce::jlimit (0.0f, 1.0f, -grDb / 20.0f);
            const float a = a0 + amt * (a1 - a0);
            g.setColour (juce::Colour (0xff1c1c1c));
            g.drawLine (cx, cy, cx + std::sin (a) * (R - 4.0f), cy - std::cos (a) * (R - 4.0f), 2.0f);
            g.setColour (juce::Colour (0xff4a4a4a));
            g.drawText ("GR dB", (int) vu.getX() + 6, (int) vu.getY() + 4, 50, 12, juce::Justification::centredLeft);
        }
    }
    void panel (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour top, juce::Colour bottom)
    {
        g.setGradientFill (juce::ColourGradient (top, 0.0f, (float) r.getY(), bottom, 0.0f, (float) r.getBottom(), false));
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (juce::Colour (0x66000000));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.5f);
        for (const auto& p : { juce::Point<float> ((float) r.getX() + 9.0f, (float) r.getY() + 9.0f), juce::Point<float> ((float) r.getRight() - 9.0f, (float) r.getY() + 9.0f),
                               juce::Point<float> ((float) r.getX() + 9.0f, (float) r.getBottom() - 9.0f), juce::Point<float> ((float) r.getRight() - 9.0f, (float) r.getBottom() - 9.0f) })
        {
            g.setColour (juce::Colour (0x66000000));
            g.fillEllipse (p.x - 4.0f, p.y - 4.0f, 8.0f, 8.0f);
            g.setColour (juce::Colour (0x44ffffff));
            g.drawLine (p.x - 2.5f, p.y + 2.5f, p.x + 2.5f, p.y - 2.5f, 1.0f);
        }
    }
    void title (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t, juce::Colour c)
    {
        g.setColour (c);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (t, r.getX(), r.getY() + 16, r.getWidth(), 20, juce::Justification::centred);
    }
    void resized() override
    {
        const auto m0 = module (0), m1 = module (1), m2 = module (2), m3 = module (3);
        drive.setBounds (m0.getX() + 36, m0.getY() + 70, 170, 214);
        trim.setBounds (m0.getX() + 76, m0.getY() + 300, 90, 124);
        // EQ: tres filas, dB a la izquierda y Hz a la derecha
        const int kw = 100, kh = 130;
        FaceKnob* rows[3][2] = { { &hfK, &hfF }, { &mfK, &mfF }, { &lfK, &lfF } };
        for (int r = 0; r < 3; ++r)
        {
            rows[r][0]->setBounds (m1.getX() + 12, m1.getY() + 46 + r * (kh + 4), kw, kh);
            rows[r][1]->setBounds (m1.getX() + 12 + kw + 14, m1.getY() + 46 + r * (kh + 4), kw, kh);
        }
        deK.setBounds (m2.getX() + 70, m2.getY() + 60, 160, 210);
        deF.setBounds (m2.getX() + 96, m2.getY() + 290, 110, 140);
        peakK.setBounds (m3.getX() + 14, m3.getY() + 170, 100, 130); gainK.setBounds (m3.getX() + 128, m3.getY() + 170, 100, 130);
        mixK.setBounds (m3.getX() + 14, m3.getY() + 310, 100, 130); outK.setBounds (m3.getX() + 128, m3.getY() + 310, 100, 130);
    }
private:
    void timerCallback() override
    {
        grDb = proc.grDb.load(); deGr = proc.deGr.load();
        repaint (module (2)); repaint (module (3));
    }
    PilloRack& proc;
    const juce::Colour blue { 0xff9fd0f5 }, red { 0xffff6b5f }, orange { 0xffffa94d }, blueEq { 0xff6aa9ff }, yellow { 0xfff2d24a }, dark { 0xff3a4448 };
    FaceLnF look;
    FaceKnob trim, drive, hfK, hfF, mfK, mfF, lfK, lfF, deK, deF, peakK, gainK, mixK, outK;
    float grDb = 0.0f, deGr = 0.0f;
};
inline juce::AudioProcessorEditor* PilloRack::createEditor() { return new RackEditor (*this); }
