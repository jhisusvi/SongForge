#pragma once
// Interfaces de Pillo Voz Pro y Pillo Vocal FX (se incluye dentro de namespace builtin desde BuiltInUi.h, al final).

// Boton de encendido redondo unido a un parametro de si/no
class PowerToggle : public juce::Component
{
public:
    PowerToggle (Base& b, const char* id, juce::Colour c) : col (c)
    {
        param = b.apvts.getParameter (id);
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    bool isOn() const { return param != nullptr && param->getValue() > 0.5f; }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        const bool on = isOn();
        const juce::Colour c = on ? col : juce::Colour (0xff5a5d66);
        if (on) { g.setColour (col.withAlpha (0.18f)); g.fillEllipse (r.expanded (2.0f)); }
        juce::Path arc;
        arc.addCentredArc (r.getCentreX(), r.getCentreY() + 1.0f, r.getWidth() * 0.36f, r.getWidth() * 0.36f, 0.0f, 0.65f, juce::MathConstants<float>::twoPi - 0.65f, true);
        g.setColour (c);
        g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (r.getCentreX(), r.getY() + 2.0f, r.getCentreX(), r.getCentreY(), 2.2f);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (pa && contains (e.getPosition())) pa->setValueAsCompleteGesture (isOn() ? 0.0f : 1.0f); }
private:
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    juce::Colour col;
};

// Nombre del estilo con flechas < > (y puntitos de posicion)
class StyleSel : public juce::Component
{
public:
    StyleSel (Base& b, const char* id, juce::Colour c) : col (c)
    {
        param = dynamic_cast<juce::AudioParameterChoice*> (b.apvts.getParameter (id));
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
    }
    bool dots = true, light = false;
    void paint (juce::Graphics& g) override
    {
        if (param == nullptr) return;
        const auto r = getLocalBounds();
        g.setColour (light ? juce::Colour (0xff6b7079) : juce::Colour (0xffa0a4ad));
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText ("<", r.withWidth (28), juce::Justification::centred);
        g.drawText (">", r.withTrimmedLeft (r.getWidth() - 28), juce::Justification::centred);
        g.setColour (light ? juce::Colour (0xff23262c) : juce::Colour (0xffd8dbe2));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (upperEs (param->getCurrentChoiceName()), r.reduced (28, 0).withTrimmedBottom (dots ? 10 : 0), juce::Justification::centred);
        if (dots)
        {
            const int nC = param->choices.size();
            const float x0 = (float) r.getCentreX() - (float) (nC - 1) * 4.0f;
            for (int i = 0; i < nC; ++i)
            {
                g.setColour (i == param->getIndex() ? col : juce::Colour (0xff4a4d56));
                g.fillEllipse (x0 + (float) i * 8.0f - 2.0f, (float) r.getBottom() - 6.0f, 4.0f, 4.0f);
            }
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (param == nullptr) return;
        const int nC = param->choices.size();
        const int d = e.x < getWidth() / 2 ? -1 : 1;
        pa->setValueAsCompleteGesture ((float) ((param->getIndex() + d + nC) % nC));
    }
private:
    juce::AudioParameterChoice* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    juce::Colour col;
};

// Barra de nivel vertical leyendo un atomico
class LevelBar : public juce::Component, private juce::Timer
{
public:
    LevelBar (std::atomic<float>& src, juce::Colour c, bool isReduction = false, float maxDb = 24.0f) : s (src), col (c), red (isReduction), range (maxDb) { startTimerHz (30); }
    ~LevelBar() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0e0f12));
        g.fillRoundedRectangle (r, 3.0f);
        float pos = red ? juce::jlimit (0.0f, 1.0f, shown / range)
                        : juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (shown, -84.0f) + 84.0f) / 84.0f);
        g.setColour (col);
        if (red) g.fillRoundedRectangle (r.withHeight (r.getHeight() * pos), 3.0f);
        else g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * pos), 3.0f);
    }
private:
    void timerCallback() override { const float t = s.load(); shown = t > shown ? t : shown * 0.88f; repaint(); }
    std::atomic<float>& s;
    juce::Colour col;
    bool red;
    float range, shown = 0.0f;
};

// Iconos propios de cada modulo
namespace voxui
{
    const juce::Colour dyn (0xffff4f7b), tone (0xff4fd6e8), space (0xffa27bff), sfx (0xffffc94f);

    inline void icon (juce::Graphics& g, int which, juce::Rectangle<float> r, juce::Colour c, bool on)
    {
        const juce::Colour k = on ? c : juce::Colour (0xff4a4d56);
        g.setColour (k.withAlpha (on ? 0.18f : 0.0f));
        g.fillEllipse (r.expanded (10.0f));
        g.setColour (k);
        const juce::PathStrokeType st (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        const float cx = r.getCentreX(), cy = r.getCentreY(), s = r.getWidth() * 0.5f;
        juce::Path p;
        switch (which)
        {
            case 0:   // dinamica: dos flechas que aprietan una onda
                p.startNewSubPath (cx - s, cy); for (int i = 0; i <= 24; ++i) { const float t = (float) i / 24.0f; p.lineTo (cx - s + 2.0f * s * t, cy + std::sin (t * 12.0f) * s * 0.35f * (1.0f - std::abs (t - 0.5f) * 1.2f)); }
                g.strokePath (p, st);
                g.drawArrow ({ cx, cy - s, cx, cy - s * 0.5f }, 2.4f, 8.0f, 8.0f);
                g.drawArrow ({ cx, cy + s, cx, cy + s * 0.5f }, 2.4f, 8.0f, 8.0f);
                break;
            case 1:   // tono: curva de ecualizador con tres puntos
                p.startNewSubPath (cx - s, cy + s * 0.4f); p.cubicTo (cx - s * 0.4f, cy + s * 0.4f, cx - s * 0.3f, cy - s * 0.5f, cx, cy - s * 0.5f);
                p.cubicTo (cx + s * 0.3f, cy - s * 0.5f, cx + s * 0.4f, cy + s * 0.1f, cx + s, cy - s * 0.2f);
                g.strokePath (p, st);
                for (float x : { -0.55f, 0.0f, 0.62f }) g.fillEllipse (cx + x * s - 4.0f, (x == 0.0f ? cy - s * 0.5f : x < 0 ? cy + s * 0.25f : cy - s * 0.05f) - 4.0f, 8.0f, 8.0f);
                break;
            case 2:   // espacio: ondas que se alejan
                for (int i = 1; i <= 3; ++i) { juce::Path a; a.addCentredArc (cx - s * 0.6f, cy, s * 0.45f * (float) i, s * 0.45f * (float) i, 0.0f, 0.5f, 2.64f, true); g.strokePath (a, st); }
                g.fillEllipse (cx - s * 0.6f - 4.0f, cy - 4.0f, 8.0f, 8.0f);
                break;
            default:  // efectos: estrella de cuatro puntas y una pequena
                p.startNewSubPath (cx - s * 0.2f, cy - s); p.quadraticTo (cx - s * 0.15f, cy - s * 0.15f, cx + s * 0.6f, cy - s * 0.1f);
                p.quadraticTo (cx - s * 0.15f, cy - s * 0.05f, cx - s * 0.2f, cy + s * 0.8f); p.quadraticTo (cx - s * 0.25f, cy - s * 0.05f, cx - s, cy - s * 0.1f);
                p.quadraticTo (cx - s * 0.25f, cy - s * 0.15f, cx - s * 0.2f, cy - s); p.closeSubPath();
                g.strokePath (p, st);
                g.fillEllipse (cx + s * 0.55f, cy + s * 0.4f, 7.0f, 7.0f);
                break;
        }
    }
}

//==============================================================================
class VozProEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VozProEditor (PilloVozPro& p)
        : juce::AudioProcessorEditor (p), proc (p),
          pw { { p, "dynOn", voxui::dyn }, { p, "toneOn", voxui::tone }, { p, "spaceOn", voxui::space }, { p, "sfxOn", voxui::sfx } },
          st { { p, "dynStyle", voxui::dyn }, { p, "toneStyle", voxui::tone }, { p, "spaceStyle", voxui::space }, { p, "sfxStyle", voxui::sfx } },
          trim { { p, "dynTrim", "", voxui::dyn }, { p, "toneTrim", "", voxui::tone }, { p, "spaceTrim", "", voxui::space }, { p, "sfxTrim", "", voxui::sfx } },
          comp (p, "comp", juce::String::fromUTF8 ("Compresi\xc3\xb3n"), voxui::dyn), deess (p, "deess", "De-esser", voxui::dyn),
          color (p, "color", voxui::dyn), focus (p, "dsFocus", voxui::dyn),
          grBar (p.grDb, voxui::dyn, true, 24.0f), dsBar (p.dsDb, voxui::dyn, true, 12.0f), gateBar (p.gateLv, voxui::dyn.withAlpha (0.7f)),
          hp (p, "hp", voxui::tone), lp (p, "lp", voxui::tone),
          reverb (p, "reverb", "Reverb", voxui::space), delay (p, "delay", "Delay", voxui::space),
          time (p, "time", voxui::space), vDuck (p, "vDuck", voxui::space), dDuck (p, "dDuck", voxui::space), rate (p, "rate", voxui::space),
          revBar (p.revPk, voxui::space), dlyBar (p.dlyPk, voxui::space),
          sfxK (p, "sfx", "", voxui::sfx, false, true), route (p, "route", voxui::sfx),
          inK (p, "in", "", voxui::tone), outK (p, "out", "", voxui::tone), inBar (p.inPk, voxui::tone), outBar (p.outPk, voxui::tone)
    {
        setLookAndFeel (&look);
        look.accent = voxui::tone;
        dynLook.accent = voxui::dyn;
        const char* sliderIds[5] = { "gate", "low", "mid", "high", "air" };
        for (int k = 0; k < 5; ++k)
        {
            auto& s = sliders[k];
            s.setSliderStyle (juce::Slider::LinearVertical);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setLookAndFeel (k == 0 ? &dynLook : &look);
            sliderAtt[k] = std::make_unique<APVTS::SliderAttachment> (p.apvts, sliderIds[k], s);
            s.setDoubleClickReturnValue (true, k == 0 ? -80.0 : 0.0);
            addAndMakeVisible (s);
        }
        route.rows = 2;
        for (int k = 0; k < 4; ++k) { addAndMakeVisible (pw[k]); addAndMakeVisible (st[k]); addAndMakeVisible (trim[k]); }
        for (auto* c : std::initializer_list<juce::Component*> { &comp, &deess, &color, &focus, &grBar, &dsBar, &gateBar, &hp, &lp, &reverb, &delay, &time,
                                                                 &vDuck, &dDuck, &rate, &revBar, &dlyBar, &sfxK, &route, &inK, &outK, &inBar, &outBar })
            addAndMakeVisible (c);
        setSize (1120, 780);
        startTimerHz (20);
    }
    ~VozProEditor() override { stopTimer(); for (auto& s : sliders) s.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0d0e11));
        // cabecera
        g.setColour (voxui::tone);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("P I L L O", 24, 16, 120, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffeef1f5));
        g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
        g.drawText ("VOZ PRO", 24, 28, 200, 28, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff7c818c));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("CANAL DE VOZ EN 4 PASOS", getWidth() - 330, 30, 300, 20, juce::Justification::centredRight);

        static const char* names[4] = { "DIN\xc3\x81MICA", "TONO", "ESPACIO", "EFECTOS" };
        const juce::Colour cols[4] = { voxui::dyn, voxui::tone, voxui::space, voxui::sfx };
        for (int k = 0; k < 4; ++k)
        {
            const auto t = tile (k).toFloat();
            g.setColour (juce::Colour (0xff17191e));
            g.fillRoundedRectangle (t, 10.0f);
            g.setColour (juce::Colour (0xff23262d));
            g.drawRoundedRectangle (t.reduced (0.5f), 10.0f, 1.0f);
            const bool on = pw[k].isOn();
            g.setColour (on ? cols[k] : juce::Colour (0xff6a6e78));
            g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
            g.drawText (juce::String::fromUTF8 (names[k]), t.withHeight (52.0f).toNearestInt(), juce::Justification::centred);
            voxui::icon (g, k, juce::Rectangle<float> (t.getCentreX() - 26.0f, t.getY() + 70.0f, 52.0f, 52.0f), cols[k], on);
            // panel de abajo
            const auto pnl = panel (k).toFloat();
            g.setColour (juce::Colour (0xff15171b));
            g.fillRoundedRectangle (pnl, 10.0f);
            g.setColour (juce::Colour (0xff23262d));
            g.drawRoundedRectangle (pnl.reduced (0.5f), 10.0f, 1.0f);
            if (! on) { g.setColour (juce::Colour (0x880d0e11)); g.fillRoundedRectangle (pnl, 10.0f); }
        }
        auto small = [&] (const juce::String& t, juce::Rectangle<int> r, juce::Colour c = juce::Colour (0xff8a8f99))
        {
            g.setColour (c); g.setFont (juce::FontOptions (11.0f, juce::Font::bold)); g.drawText (t, r, juce::Justification::centred);
        };
        // rotulos de dinamica
        small ("PUERTA", sliders[0].getBounds().withY (panel (0).getY() + 10).withHeight (14).expanded (8, 0));
        small ("RED", grBar.getBounds().withY (panel (0).getY() + 10).withHeight (14).expanded (8, 0));
        small ("DS", dsBar.getBounds().withY (panel (0).getY() + 10).withHeight (14).expanded (8, 0));
        small ("COLOR", color.getBounds().translated (0, -16).withHeight (14));
        small ("FOCO", focus.getBounds().translated (0, -16).withHeight (14));
        // tono
        drawEq (g, eqBox());
        const char* tl[4] = { "GRAVES", "MEDIOS", "AGUDOS", "AIRE" };
        for (int k = 1; k <= 4; ++k) small (tl[k - 1], sliders[k].getBounds().withY (sliders[k].getBottom() + 4).withHeight (14).expanded (16, 0));
        small ("CORTE GRAVES", hp.getBounds().translated (0, -16).withHeight (14));
        small ("CORTE AGUDOS", lp.getBounds().translated (0, -16).withHeight (14));
        // espacio
        {
            const auto mb = meterBox();
            g.setColour (juce::Colour (0xff0e0f12));
            g.fillRoundedRectangle (mb.toFloat(), 8.0f);
            small ("REVERB", revBar.getBounds().withY (mb.getY() + 6).withHeight (14).expanded (20, 0), voxui::space);
            small ("DELAY", dlyBar.getBounds().withY (mb.getY() + 6).withHeight (14).expanded (20, 0), voxui::space);
            small ("DUCK REV.", vDuck.getBounds().translated (0, -16).withHeight (14));
            small ("DUCK DEL.", dDuck.getBounds().translated (0, -16).withHeight (14));
            small (juce::String::fromUTF8 ("DURACI\xc3\x93N"), time.getBounds().translated (0, -16).withHeight (14));
            small ("TIEMPO", rate.getBounds().translated (0, -16).withHeight (14));
        }
        // efectos
        small ("EFECTOS", sfxK.getBounds().withY (sfxK.getBottom() + 2).withHeight (16), voxui::sfx);
        small ("RUTA", route.getBounds().translated (0, -16).withHeight (14));
        // pie
        small ("ENTRADA", inK.getBounds().withX (inK.getRight() + 4).withWidth (60));
        small ("SALIDA", outK.getBounds().withX (outK.getX() - 64).withWidth (60));
        for (int k = 0; k < 4; ++k)
        {
            auto* pr = proc.apvts.getParameter (k == 0 ? "dynTrim" : k == 1 ? "toneTrim" : k == 2 ? "spaceTrim" : "sfxTrim");
            small (pr->getCurrentValueAsText(), trim[k].getBounds().withY (trim[k].getBottom()).withHeight (14).expanded (16, 0));
        }
    }

    void resized() override
    {
        for (int k = 0; k < 4; ++k)
        {
            const auto t = tile (k);
            pw[k].setBounds (t.getX() + 10, t.getY() + 12, 30, 30);
            st[k].setBounds (t.getX() + 8, t.getY() + 136, t.getWidth() - 16, 34);
            trim[k].setBounds (t.getRight() - 46, t.getY() + 10, 34, 34);
        }
        // dinamica
        const auto p0 = panel (0);
        sliders[0].setBounds (p0.getX() + 10, p0.getY() + 30, 30, 330);
        gateBar.setBounds (p0.getX() + 42, p0.getY() + 36, 4, 318);
        grBar.setBounds (p0.getX() + 62, p0.getY() + 36, 10, 318);
        dsBar.setBounds (p0.getX() + 92, p0.getY() + 36, 10, 318);
        comp.setBounds (p0.getX() + 120, p0.getY() + 14, 120, 136);
        color.setBounds (p0.getX() + 132, p0.getY() + 172, 96, 24);
        deess.setBounds (p0.getX() + 120, p0.getY() + 206, 120, 136);
        focus.setBounds (p0.getX() + 132, p0.getY() + 364, 96, 24);
        // tono
        const auto p1 = panel (1);
        for (int k = 1; k <= 4; ++k) sliders[k].setBounds (p1.getX() + 16 + (k - 1) * 60, p1.getY() + 168, 40, 170);
        hp.setBounds (p1.getX() + 18, p1.getY() + 380, 100, 24);
        lp.setBounds (p1.getRight() - 118, p1.getY() + 380, 100, 24);
        // espacio
        const auto p2 = panel (2);
        revBar.setBounds (p2.getX() + 50, p2.getY() + 32, 14, 66);
        dlyBar.setBounds (p2.getRight() - 64, p2.getY() + 32, 14, 66);
        vDuck.setBounds (p2.getX() + 22, p2.getY() + 120, 70, 22);
        dDuck.setBounds (p2.getRight() - 92, p2.getY() + 120, 70, 22);
        reverb.setBounds (p2.getX() + 10, p2.getY() + 166, 120, 140);
        delay.setBounds (p2.getRight() - 130, p2.getY() + 166, 120, 140);
        time.setBounds (p2.getX() + 22, p2.getY() + 330, 96, 26);
        rate.setBounds (p2.getRight() - 132, p2.getY() + 326, 124, 34);
        // efectos
        const auto p3 = panel (3);
        sfxK.setBounds (p3.getX() + 30, p3.getY() + 40, p3.getWidth() - 60, p3.getWidth() - 60);
        route.setBounds (p3.getX() + 30, p3.getBottom() - 100, p3.getWidth() - 60, 72);
        // pie
        inK.setBounds (24, getHeight() - 52, 40, 40);
        outK.setBounds (getWidth() - 64, getHeight() - 52, 40, 40);
        inBar.setBounds (150, getHeight() - 36, 300, 8);
        outBar.setBounds (getWidth() - 450, getHeight() - 36, 300, 8);
    }

private:
    juce::Rectangle<int> tile (int k) const { const int w = (getWidth() - 40 - 3 * 12) / 4; return { 20 + k * (w + 12), 70, w, 190 }; }
    juce::Rectangle<int> panel (int k) const { const auto t = tile (k); return { t.getX(), t.getBottom() + 12, t.getWidth(), getHeight() - t.getBottom() - 12 - 70 }; }
    juce::Rectangle<int> eqBox() const { const auto p = panel (1); return { p.getX() + 12, p.getY() + 12, p.getWidth() - 24, 140 }; }
    juce::Rectangle<int> meterBox() const { const auto p = panel (2); return { p.getX() + 12, p.getY() + 12, p.getWidth() - 24, 140 }; }

    void drawEq (juce::Graphics& g, juce::Rectangle<int> b)
    {
        const auto r = b.toFloat();
        g.setColour (juce::Colour (0xff0e1418));
        g.fillRoundedRectangle (r, 8.0f);
        auto fx = [&] (double f) { return r.getX() + (float) (std::log10 (f / 20.0) / 3.0) * r.getWidth(); };
        g.setColour (juce::Colour (0xff1c2a30));
        for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
        static const float base[5][4] = { { 0, 0, 0, 0 }, { -1, -0.5f, 1, 2 }, { 1.5f, 0.5f, -1, -1 }, { -1, 0, 2, 3.5f }, { -1.5f, 1.5f, 2, 1 } };
        const int stl = juce::jlimit (0, 4, (int) proc.get ("toneStyle"));
        const double sr = 48000.0;
        const juce::IIRCoefficients cs[6] = {
            juce::IIRCoefficients::makeHighPass (sr, proc.get ("hp"), 0.71),
            juce::IIRCoefficients::makeLowShelf (sr, 120.0, 0.7, juce::Decibels::decibelsToGain (proc.get ("low") + base[stl][0])),
            juce::IIRCoefficients::makePeakFilter (sr, 1000.0, 0.8, juce::Decibels::decibelsToGain (proc.get ("mid") + base[stl][1])),
            juce::IIRCoefficients::makePeakFilter (sr, 4500.0, 0.8, juce::Decibels::decibelsToGain (proc.get ("high") + base[stl][2])),
            juce::IIRCoefficients::makeHighShelf (sr, 12000.0, 0.7, juce::Decibels::decibelsToGain (proc.get ("air") + base[stl][3])),
            juce::IIRCoefficients::makeLowPass (sr, juce::jmin (20000.0, (double) proc.get ("lp")), 0.71) };
        juce::Path p;
        for (int x = 0; x <= (int) r.getWidth(); x += 2)
        {
            const double f = 20.0 * std::pow (10.0, 3.0 * x / r.getWidth());
            double db = 0.0;
            for (int k = 0; k < 6; ++k)
            {
                if ((k == 0 && proc.get ("hp") <= 21.0f) || (k == 5 && proc.get ("lp") >= 19900.0f)) continue;
                db += 20.0 * std::log10 (std::max (1.0e-6, std::abs (colorui::resp (cs[k], f, sr))));
            }
            const float y = juce::jlimit (r.getY() + 2.0f, r.getBottom() - 2.0f, r.getCentreY() - (float) db / 18.0f * r.getHeight() * 0.5f);
            if (x == 0) p.startNewSubPath (r.getX() + (float) x, y); else p.lineTo (r.getX() + (float) x, y);
        }
        g.setColour (voxui::tone);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

    void timerCallback() override { repaint (eqBox()); for (int k = 0; k < 4; ++k) repaint (tile (k)); }

    PilloVozPro& proc;
    SpaceLnF look, dynLook;
    PowerToggle pw[4];
    StyleSel st[4];
    FaceKnob trim[4];
    juce::Slider sliders[5];
    std::unique_ptr<APVTS::SliderAttachment> sliderAtt[5];
    FaceKnob comp, deess;
    ValueDrag color, focus;
    LevelBar grBar, dsBar, gateBar;
    ValueDrag hp, lp;
    FaceKnob reverb, delay;
    ValueDrag time, vDuck, dDuck;
    LcdChoice rate;
    LevelBar revBar, dlyBar;
    FaceKnob sfxK;
    PillRow route;
    FaceKnob inK, outK;
    LevelBar inBar, outBar;
};
inline juce::AudioProcessorEditor* PilloVozPro::createEditor() { return new VozProEditor (*this); }

//==============================================================================
// Pillo Vocal FX: tres pantallas (Modulacion, Delay, Reverb) con animacion y perillas abajo
class VocalFxScreen : public juce::Component, private juce::Timer
{
public:
    VocalFxScreen (PilloVocalFx& p, int k, juce::Colour c) : proc (p), kind (k), col (c) { startTimerHz (30); }
    ~VocalFxScreen() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0e0f13));
        g.fillRoundedRectangle (r, 10.0f);
        const bool on = proc.get (kind == 0 ? "modOn" : kind == 1 ? "dlyOn" : "revOn") > 0.5f;
        const juce::Colour c = on ? col : juce::Colour (0xff3d4049);
        const float cx = r.getCentreX(), cy = r.getCentreY();
        if (kind == 0)
        {
            // dos ondas que se separan segun el blend
            const float bl = proc.get ("blend") * 0.01f;
            for (int w = 0; w < 3; ++w)
            {
                juce::Path p;
                for (int x = 0; x <= (int) r.getWidth() - 40; x += 3)
                {
                    const float t = (float) x / (r.getWidth() - 40.0f);
                    const float y = cy + std::sin (t * 9.0f + ph * (1.0f + 0.4f * (float) w) + (float) w * bl * 2.0f) * r.getHeight() * 0.22f * (0.5f + 0.5f * glow) * std::sin (t * juce::MathConstants<float>::pi);
                    if (x == 0) p.startNewSubPath (r.getX() + 20.0f + (float) x, y); else p.lineTo (r.getX() + 20.0f + (float) x, y);
                }
                g.setColour (c.withAlpha (w == 0 ? 1.0f : 0.35f + 0.4f * bl));
                g.strokePath (p, juce::PathStrokeType (2.2f));
            }
        }
        else if (kind == 1)
        {
            // carrete de cinta que gira al ritmo
            const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.36f;
            g.setColour (c.withAlpha (0.25f));
            g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);
            g.setColour (c);
            g.drawEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f, 2.0f);
            for (int s = 0; s < 3; ++s)
            {
                const float a = ph * 1.4f + (float) s * juce::MathConstants<float>::twoPi / 3.0f;
                g.fillEllipse (cx + std::cos (a) * R * 0.55f - R * 0.18f, cy + std::sin (a) * R * 0.55f - R * 0.18f, R * 0.36f, R * 0.36f);
            }
            g.setColour (juce::Colour (0xff0e0f13));
            g.fillEllipse (cx - R * 0.12f, cy - R * 0.12f, R * 0.24f, R * 0.24f);
            // repeticiones
            const float fb = proc.get ("fb") * 0.01f;
            for (int k = 0; k < 6; ++k)
            {
                const float a = std::pow (juce::jmax (0.05f, fb), (float) k);
                g.setColour (c.withAlpha (a * 0.8f));
                g.fillRoundedRectangle (cx + R + 12.0f + (float) k * 9.0f, cy - 14.0f * a, 4.0f, 28.0f * a, 2.0f);
            }
        }
        else
        {
            // cuadrados que se abren segun la duracion
            const float d = juce::jlimit (0.0f, 1.0f, proc.get ("decay") / 8.0f);
            for (int k = 3; k >= 0; --k)
            {
                const float s = (28.0f + (float) k * 16.0f * (0.6f + d)) * (1.0f + 0.08f * glow);
                g.setColour (c.withAlpha (0.18f + 0.2f * (float) (3 - k)));
                g.fillRoundedRectangle (cx - s * 0.5f + (float) k * 6.0f, cy - s * 0.4f - (float) k * 5.0f, s, s * 0.8f, 4.0f);
            }
        }
    }
private:
    void timerCallback() override
    {
        ph += 0.04f + 0.08f * glow;
        const float t = juce::jlimit (0.0f, 1.0f, (kind == 0 ? proc.inPk.load() : proc.fxPk.load()) * 3.0f);
        glow = t > glow ? t : glow * 0.92f;
        repaint();
    }
    PilloVocalFx& proc;
    int kind;
    juce::Colour col;
    float ph = 0.0f, glow = 0.0f;
};

// ---- vistas de las secciones 1 y 2 ----
class TunerView : public juce::Component, private juce::Timer
{
public:
    TunerView (PilloVocalFx& p) : proc (p) { startTimerHz (30); }
    ~TunerView() override { stopTimer(); }
    juce::Rectangle<int> keysArea() const { return getLocalBounds().reduced (20, 0).removeFromBottom (70).withTrimmedBottom (8); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = proc.get ("tuneOn") > 0.5f;
        const juce::Colour amber (0xffffc13b);
        const float cx = r.getCentreX(), cy = r.getY() + 150.0f, R = 120.0f;
        // arco de afinacion
        const float midi = proc.detectedMidi();
        const float cents = midi > 0.0f ? (midi - std::round (midi)) * 100.0f : 0.0f;
        for (int k = 0; k <= 60; ++k)
        {
            const float t = (float) k / 60.0f;
            const float a = juce::degreesToRadians (-70.0f + 140.0f * t);
            const float c = (t - 0.5f) * 100.0f;
            const bool lit = on && midi > 0.0f && (c * cents >= 0.0f) && std::abs (c) <= std::abs (cents) + 1.0f;
            g.setColour (lit ? juce::Colours::white : juce::Colour (0xff3a3d45));
            const float sx = std::sin (a), sy = -std::cos (a);
            g.drawLine (cx + sx * (R - 14.0f), cy + sy * (R - 14.0f), cx + sx * R, cy + sy * R, k % 5 == 0 ? 3.0f : 2.0f);
        }
        // nota
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int pc = midi > 0.0f ? ((int) std::round (midi) % 12 + 12) % 12 : -1;
        g.setColour (on && pc >= 0 ? amber : juce::Colour (0xff4a4d55));
        g.setFont (juce::FontOptions (64.0f, juce::Font::bold));
        g.drawText (pc >= 0 ? names[pc] : "-", juce::Rectangle<float> (cx - 80.0f, cy - 80.0f, 160.0f, 80.0f).toNearestInt(), juce::Justification::centred);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.setColour (juce::Colour (0xff8a8f99));
        g.drawText (pc >= 0 ? (cents >= 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " cts" : juce::String ("canta para ver la nota"), (int) cx - 90, (int) cy + 2, 180, 16, juce::Justification::centred);
        // teclado de 2 octavas: notas permitidas (clic para quitar o poner)
        const auto ka = keysArea().toFloat();
        const float ww = ka.getWidth() / 14.0f;
        static const int whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int blacks[5] = { 1, 3, 6, 8, 10 };
        static const float bx[5] = { 0.68f, 1.68f, 3.68f, 4.68f, 5.68f };
        const int tgt = proc.targetPc();
        for (int o = 0; o < 2; ++o)
            for (int k = 0; k < 7; ++k)
            {
                const auto kr = juce::Rectangle<float> (ka.getX() + ((float) (o * 7 + k)) * ww, ka.getY(), ww - 2.0f, ka.getHeight());
                const bool allowed = allowedPc (whites[k]);
                g.setColour (on && tgt == whites[k] ? amber : (allowed ? juce::Colours::white : juce::Colour (0xff8d9099)));
                g.fillRoundedRectangle (kr, 2.0f);
                if (! allowed) { g.setColour (juce::Colour (0x55000000)); for (float y = kr.getY(); y < kr.getBottom(); y += 5.0f) g.drawLine (kr.getX(), y, kr.getRight(), y + 4.0f, 1.0f); }
            }
        for (int o = 0; o < 2; ++o)
            for (int k = 0; k < 5; ++k)
            {
                const auto kr = juce::Rectangle<float> (ka.getX() + ((float) o * 7.0f + bx[k]) * ww, ka.getY(), ww * 0.62f, ka.getHeight() * 0.6f);
                const bool allowed = allowedPc (blacks[k]);
                g.setColour (on && tgt == blacks[k] ? amber : (allowed ? juce::Colour (0xff22252b) : juce::Colour (0xff55585f)));
                g.fillRoundedRectangle (kr, 2.0f);
                g.setColour (juce::Colour (0xff0e0f12));
                g.drawRoundedRectangle (kr, 2.0f, 1.0f);
            }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto ka = keysArea().toFloat();
        if (! ka.contains (e.position)) return;
        const float ww = ka.getWidth() / 14.0f;
        static const int whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int blacks[5] = { 1, 3, 6, 8, 10 };
        static const float bx[5] = { 0.68f, 1.68f, 3.68f, 4.68f, 5.68f };
        int pc = -1;
        for (int o = 0; o < 2 && pc < 0; ++o)
            for (int k = 0; k < 5; ++k)
                if (juce::Rectangle<float> (ka.getX() + ((float) o * 7.0f + bx[k]) * ww, ka.getY(), ww * 0.62f, ka.getHeight() * 0.6f).contains (e.position)) { pc = blacks[k]; break; }
        if (pc < 0) pc = whites[juce::jlimit (0, 13, (int) ((e.position.x - ka.getX()) / ww)) % 7];
        static const char* nids[12] = { "kn0", "kn1", "kn2", "kn3", "kn4", "kn5", "kn6", "kn7", "kn8", "kn9", "kn10", "kn11" };
        proc.setParam (nids[pc], proc.get (nids[pc]) > 0.5f ? 0.0f : 1.0f);
        repaint();
    }
private:
    bool allowedPc (int pc) const
    {
        static const char* nids[12] = { "kn0", "kn1", "kn2", "kn3", "kn4", "kn5", "kn6", "kn7", "kn8", "kn9", "kn10", "kn11" };
        const int sc = (int) proc.get ("scale"), root = (int) proc.get ("key");
        static const int maj[7] = { 0, 2, 4, 5, 7, 9, 11 }, mnr[7] = { 0, 2, 3, 5, 7, 8, 10 };
        bool inScale = sc == 0;
        for (int k = 0; k < 7 && ! inScale; ++k) inScale = ((root + (sc == 1 ? maj[k] : mnr[k])) % 12) == pc;
        return inScale && proc.get (nids[pc]) > 0.5f;
    }
    void timerCallback() override { repaint(); }
    PilloVocalFx& proc;
};

class ShiftView : public juce::Component, private juce::Timer
{
public:
    ShiftView (PilloVocalFx& p) : proc (p) { startTimerHz (30); }
    ~ShiftView() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = proc.get ("shiftOn") > 0.5f;
        const float pitch = proc.get ("pitch") / 12.0f, formant = proc.get ("formant") / 12.0f;
        const juce::Colour c = on ? juce::Colour (0xff3fb8c4) : juce::Colour (0xff3d4049);
        const float cx = r.getCentreX();
        g.setColour (juce::Colour (0xff6b7079));
        g.drawVerticalLine ((int) cx, r.getY(), r.getBottom());
        for (int k = 0; k < 26; ++k)
        {
            const float y = r.getY() + 6.0f + (float) k * (r.getHeight() - 12.0f) / 26.0f;
            const float shape = std::sin ((float) k / 26.0f * juce::MathConstants<float>::pi) * (0.6f + 0.4f * std::sin ((float) k * 1.7f + ph));
            const float wl = (r.getWidth() * 0.32f) * shape * (0.4f + 0.3f * glow) * (1.0f + 0.5f * pitch);
            const float wr = (r.getWidth() * 0.32f) * shape * (0.4f + 0.3f * glow) * (1.0f + 0.5f * formant);
            g.setColour (c);
            g.fillRect (cx - wl - 2.0f, y, wl, (r.getHeight() - 12.0f) / 26.0f - 2.0f);
            g.setColour (c.brighter (0.4f).withAlpha (0.8f));
            g.fillRect (cx + 2.0f, y, wr, (r.getHeight() - 12.0f) / 26.0f - 2.0f);
        }
    }
private:
    void timerCallback() override { ph += 0.08f; const float t = juce::jlimit (0.0f, 1.0f, proc.inPk.load() * 3.0f); glow = t > glow ? t : glow * 0.9f; repaint(); }
    PilloVocalFx& proc;
    float ph = 0.0f, glow = 0.0f;
};

class AnalogView : public juce::Component, private juce::Timer
{
public:
    AnalogView (PilloVocalFx& p) : proc (p) { startTimerHz (30); }
    ~AnalogView() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = proc.get ("anaOn") > 0.5f;
        const int leds = 8;
        const float lv = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (shown, -48.0f) + 48.0f) / 48.0f);
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < leds; ++k)
            {
                const float t = (float) (leds - 1 - k) / (float) (leds - 1);
                const bool lit = on && t <= lv;
                const juce::Colour base = k < 3 ? juce::Colour (0xffff6b5a) : juce::Colour (0xff4fd6c8);
                const float x = r.getCentreX() - 22.0f + (float) ch * 30.0f, y = r.getY() + 10.0f + (float) k * (r.getHeight() - 20.0f) / (float) leds;
                g.setColour (lit ? base : base.withAlpha (0.18f));
                g.fillEllipse (x, y, 16.0f, 16.0f);
            }
    }
private:
    void timerCallback() override { const float t = proc.anaPk.load(); shown = t > shown ? t : shown * 0.9f; repaint(); }
    PilloVocalFx& proc;
    float shown = 0.0f;
};

class DynView : public juce::Component, private juce::Timer
{
public:
    DynView (PilloVocalFx& p) : proc (p) { startTimerHz (20); }
    ~DynView() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0e0f12));
        g.fillRoundedRectangle (r, 6.0f);
        const bool on = proc.get ("dynOn") > 0.5f;
        const int w0 = proc.histW.load();
        const float bw = r.getWidth() / 96.0f;
        for (int k = 0; k < 96; ++k)
        {
            const int idx = (w0 + k) % 96;
            const float lv = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (proc.hist[idx].load(), -60.0f) + 60.0f) / 60.0f);
            const float gr = juce::jlimit (0.0f, 1.0f, proc.histGr[idx].load() / 20.0f);
            const float h = r.getHeight() * 0.95f * lv;
            g.setColour ((on ? juce::Colour (0xffe9e6df) : juce::Colour (0xff4a4d55)).withAlpha (0.85f));
            g.fillRect (r.getX() + (float) k * bw, r.getBottom() - h, juce::jmax (1.0f, bw - 1.0f), h * (1.0f - gr));
            if (on && gr > 0.01f)
            {
                g.setColour (juce::Colour (0xffe8873a));
                g.fillRect (r.getX() + (float) k * bw, r.getBottom() - h, juce::jmax (1.0f, bw - 1.0f), h * gr);
            }
        }
    }
private:
    void timerCallback() override { repaint(); }
    PilloVocalFx& proc;
};

class EqView : public juce::Component, private juce::Timer
{
public:
    EqView (PilloVocalFx& p) : proc (p) { startTimerHz (15); }
    ~EqView() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0e0f12));
        g.fillRoundedRectangle (r, 6.0f);
        auto fx = [&] (double f) { return r.getX() + (float) (std::log10 (f / 20.0) / 3.0) * r.getWidth(); };
        g.setFont (juce::FontOptions (10.0f));
        for (double f : { 100.0, 300.0, 1000.0, 3000.0, 10000.0 })
        {
            g.setColour (juce::Colour (0xff24272e));
            g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
            g.setColour (juce::Colour (0xff6b7079));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) fx (f) - 15, (int) r.getBottom() - 14, 30, 12, juce::Justification::centred);
        }
        static const float base[4][3] = { { 0, 0, 0 }, { -1, 2.5f, 3.5f }, { 1.0f, -1.5f, -1.0f }, { -2, 2.0f, 1.0f } };
        const int type = juce::jlimit (0, 3, (int) proc.get ("eqType"));
        const float sc = proc.get ("eqScale") * 0.01f;
        const double sr = 48000.0;
        const juce::IIRCoefficients cs[4] = {
            juce::IIRCoefficients::makeHighPass (sr, 70.0, 0.71),
            juce::IIRCoefficients::makePeakFilter (sr, 320.0, 1.0, juce::Decibels::decibelsToGain ((base[type][0] + proc.get ("mud") * 0.06f) * sc)),
            juce::IIRCoefficients::makeHighShelf (sr, 4000.0, 0.7, juce::Decibels::decibelsToGain ((base[type][1] + proc.get ("highs") * 0.08f) * sc)),
            juce::IIRCoefficients::makeHighShelf (sr, 12000.0, 0.7, juce::Decibels::decibelsToGain ((base[type][2] + proc.get ("air") * 0.1f) * sc)) };
        juce::Path fill;
        fill.startNewSubPath (r.getX(), r.getBottom());
        juce::Path line;
        for (int x = 0; x <= (int) r.getWidth(); x += 2)
        {
            const double f = 20.0 * std::pow (10.0, 3.0 * x / r.getWidth());
            double db = proc.get ("eqGain");
            for (auto& c : cs) db += 20.0 * std::log10 (std::max (1.0e-6, std::abs (colorui::resp (c, f, sr))));
            const float y = juce::jlimit (r.getY() + 4.0f, r.getBottom() - 4.0f, r.getCentreY() - (float) db / 18.0f * r.getHeight() * 0.5f);
            fill.lineTo (r.getX() + (float) x, y);
            if (x == 0) line.startNewSubPath (r.getX() + (float) x, y); else line.lineTo (r.getX() + (float) x, y);
        }
        fill.lineTo (r.getRight(), r.getBottom());
        fill.closeSubPath();
        const bool on = proc.get ("eqOn") > 0.5f;
        g.setColour ((on ? juce::Colour (0xffbcd6cf) : juce::Colour (0xff3d4049)).withAlpha (0.45f));
        g.fillPath (fill);
        g.setColour (on ? juce::Colour (0xffe8a24f) : juce::Colour (0xff55585f));
        g.strokePath (line, juce::PathStrokeType (2.0f));
    }
private:
    void timerCallback() override { repaint(); }
    PilloVocalFx& proc;
};

// boton-icono de la fila de modulos de arriba
class ModIcon : public juce::Component
{
public:
    ModIcon (PilloVocalFx& p, int which, const char* powerId, juce::Colour c) : proc (p), kind (which), pid (powerId), col (c) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (4.0f);
        const bool on = proc.get (pid) > 0.5f;
        g.setColour (on ? col.withAlpha (0.25f) : juce::Colour (0xff22252b));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (on ? col : juce::Colour (0xff3a3d45));
        g.drawRoundedRectangle (r, 6.0f, 1.5f);
        const juce::Colour k = on ? col.brighter (0.3f) : juce::Colour (0xff6b7079);
        g.setColour (k);
        const float cx = r.getCentreX(), cy = r.getCentreY(), s = r.getWidth() * 0.32f;
        const juce::PathStrokeType st (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        switch (kind)
        {
            case 0: g.setFont (juce::FontOptions (r.getHeight() * 0.62f, juce::Font::bold)); g.drawText ("A", r.toNearestInt(), juce::Justification::centred); break;
            case 1: for (int i = 0; i < 6; ++i) { const float w = s * (0.6f + 0.4f * std::sin ((float) i)); g.fillRect (cx - w, cy - s + (float) i * s / 3.0f, w * 2.0f, s / 6.0f); } break;
            case 2: for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) g.fillEllipse (cx - s * 0.6f + (float) i * s * 0.6f - 3.0f, cy - s + (float) j * s * 0.6f, 6.0f, 6.0f); break;
            case 3: for (int i = 0; i < 6; ++i) { const float h = s * (0.5f + 0.8f * std::abs (std::sin ((float) i * 1.3f))); g.fillRect (cx - s + (float) i * s / 3.0f, cy + s - h, s / 4.0f, h); } break;
            case 4: { juce::Path p; p.startNewSubPath (cx - s, cy + s * 0.6f); p.quadraticTo (cx - s * 0.2f, cy - s * 1.4f, cx + s * 0.2f, cy + s * 0.3f); p.quadraticTo (cx + s * 0.5f, cy - s * 0.6f, cx + s, cy + s * 0.6f); g.strokePath (p, st); break; }
            case 5: { juce::Path p; p.addEllipse (cx - s * 0.5f, cy - s, s, s * 2.0f); g.strokePath (p, st); g.drawEllipse (cx - s * 0.25f, cy - s * 0.5f, s * 0.5f, s, 1.5f); break; }
            case 6: g.drawEllipse (cx - s, cy - s, s * 2.0f, s * 2.0f, 2.0f); g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f); g.drawLine (cx, cy, cx + s * 0.7f, cy - s * 0.7f, 2.0f); break;
            default: g.fillRoundedRectangle (cx - s, cy - s * 0.8f, s * 1.3f, s * 1.1f, 2.0f); g.setColour (k.darker (0.4f)); g.fillRoundedRectangle (cx - s * 0.5f, cy - s * 0.3f, s * 1.4f, s * 1.1f, 2.0f); break;
        }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition()) && onClick) onClick(); }
private:
    PilloVocalFx& proc;
    int kind;
    const char* pid;
    juce::Colour col;
};

class VocalFxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VocalFxEditor (PilloVocalFx& p)
        : juce::AudioProcessorEditor (p), proc (p),
          scr { { p, 0, cMod }, { p, 1, cDly }, { p, 2, cRev } },
          pw { { p, "modOn", cMod }, { p, "dlyOn", cDly }, { p, "revOn", cRev } },
          st { { p, "modType", cMod }, { p, "dlyType", cDly }, { p, "revType", cRev } },
          time (p, "dlyTime", cDly), width (p, "width", cDly), dMod (p, "dlyMod", cDly), pre (p, "pre", cRev), decay (p, "decay", cRev), rMod (p, "revMod", cRev),
          blend (p, "blend", "Blend", cMod.darker (0.25f), true), dMix (p, "dlyMix", "Mezcla delay", cDly, true), fb (p, "fb", "Repeticiones", cDly, true),
          duck (p, "duck", "FX Duck", juce::Colour (0xffff7a3a), true), send (p, "send", juce::String::fromUTF8 ("Env\xc3\xado a reverb"), cDly, true), rMix (p, "revMix", "Mezcla reverb", cRev, true),
          inK (p, "in", "", juce::Colour (0xffd0d4dc)), outK (p, "out", "", juce::Colour (0xffd0d4dc)),
          inBar (p.inPk, juce::Colour (0xff6fd38a)), outBar (p.outPk, juce::Colour (0xff6fd38a)),
          // seccion 1
          tunePw (p, "tuneOn", cTune), shiftPw (p, "shiftOn", cShift), key (p, "key", cTune), scale (p, "scale", cTune), keyFind (p, "keyFind", "Buscar tono", cTune),
          tunerView (p), shiftView (p), pitch (p, "pitch", cShift), formant (p, "formant", cShift), shiftMode (p, "shiftMode", cShift),
          speed (p, "speed", "Velocidad", cTune.darker (0.2f), true), depth (p, "depth", "Profundidad", cTune.darker (0.2f), true), shiftMix (p, "shiftMix", "Mezcla", cShift, true),
          // seccion 2
          anaPw (p, "anaOn", cAna), dynPw (p, "dynOn", cDyn), eqPw (p, "eqOn", cEq), anaSel (p, "anaType", cAna), dynSel (p, "dynType", cDyn), eqSel (p, "eqType", cEq),
          solid (p, "solid", juce::String::fromUTF8 ("ESTADO S\xc3\x93LIDO"), cAna), order (p, "order", cDyn), anaView (p), dynView (p), eqView (p), eqGain (p, "eqGain", cEq), eqScale (p, "eqScale", cEq),
          colorK (p, "acolor", "Color", cAna, true), satK (p, "sat", "Saturar", cAna, true), compK (p, "comp", "Comprimir", cDyn, true),
          mudK (p, "mud", "Barro", cEq, true), highsK (p, "highs", "Agudos", cEq, true), airK (p, "air", "Aire", cEq, true)
    {
        setLookAndFeel (&look);
        for (int k = 0; k < 3; ++k) { addChildComponent (scr[k]); addChildComponent (pw[k]); addChildComponent (st[k]); st[k].dots = false; }
        for (auto* c : std::initializer_list<juce::Component*> { &time, &width, &dMod, &pre, &decay, &rMod, &blend, &dMix, &fb, &duck, &send, &rMix })
            addChildComponent (c);
        for (auto* v : { &dMod, &pre, &decay, &rMod, &pitch, &formant, &eqGain, &eqScale }) v->highlighted = true;
        for (auto* c : std::initializer_list<juce::Component*> { &inK, &outK, &inBar, &outBar }) addAndMakeVisible (c);
        for (auto* c : std::initializer_list<juce::Component*> { &tunePw, &shiftPw, &key, &scale, &keyFind, &tunerView, &shiftView, &pitch, &formant, &shiftMode, &speed, &depth, &shiftMix,
                                                                 &anaPw, &dynPw, &eqPw, &anaSel, &dynSel, &eqSel, &solid, &order, &anaView, &dynView, &eqView, &eqGain, &eqScale,
                                                                 &colorK, &satK, &compK, &mudK, &highsK, &airK })
            addChildComponent (c);
        for (auto* s2 : { &anaSel, &dynSel, &eqSel }) s2->dots = false;
        shiftMode.rows = 1; order.rows = 1;
        // sliders de puerta y de-esser (dinamica)
        const char* ids[2] = { "gate", "deess" };
        for (int k = 0; k < 2; ++k)
        {
            dynSl[k].setSliderStyle (juce::Slider::LinearVertical);
            dynSl[k].setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            dynSl[k].setLookAndFeel (&sl);
            dynAtt[k] = std::make_unique<APVTS::SliderAttachment> (p.apvts, ids[k], dynSl[k]);
            addChildComponent (dynSl[k]);
        }
        sl.accent = cDyn;
        // iconos de los 8 modulos
        const char* pids[8] = { "tuneOn", "shiftOn", "anaOn", "dynOn", "eqOn", "modOn", "dlyOn", "revOn" };
        const juce::Colour cols[8] = { cTune, cShift, cAna, cDyn, cEq, cMod, cDly, cRev };
        for (int k = 0; k < 8; ++k)
        {
            auto* ic = icons.add (new ModIcon (p, k, pids[k], cols[k]));
            const int pg = k < 2 ? 0 : k < 5 ? 1 : 2;
            ic->onClick = [this, pg] { setPage (pg); };
            addAndMakeVisible (ic);
        }
        setSize (1140, 760);
        setPage (2);
        startTimerHz (10);
    }
    ~VocalFxEditor() override { stopTimer(); for (auto& s2 : dynSl) s2.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        // fondo blanco con grano
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbfbfc), 0.0f, 0.0f, juce::Colour (0xffe6e8ec), 0.0f, (float) getHeight(), false));
        g.fillAll();
        juce::Random rnd (3);
        for (int k = 0; k < 3000; ++k) { g.setColour (juce::Colour (0x0a000000)); g.fillRect ((float) rnd.nextInt (getWidth()), (float) rnd.nextInt (getHeight()), 1.0f, 1.0f); }
        g.setColour (juce::Colour (0xff8a8f99));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 24, 14, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff1e2127));
        g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
        g.drawText ("VOCAL FX", 24, 26, 300, 28, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff6b7079));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        const juce::String pageNames[3] = { juce::String::fromUTF8 ("AFINACI\xc3\x93N Y TONO"), juce::String::fromUTF8 ("CANAL: ANAL\xc3\x93GICO, DIN\xc3\x81MICA Y EQ"), "EFECTOS: MODULACI\xc3\x93N, DELAY Y REVERB" };
        g.drawText (page == 2 ? juce::String::fromUTF8 ("EFECTOS: MODULACI\xc3\x93N, DELAY Y REVERB") : pageNames[page], getWidth() - 500, 30, 476, 20, juce::Justification::centredRight);
        // zona oscura: fila de modulos + secciones
        const auto dark = juce::Rectangle<float> (16.0f, 64.0f, (float) getWidth() - 32.0f, (float) mainArea().getBottom() - 64.0f + 10.0f);
        g.setColour (juce::Colour (0xff15171b));
        g.fillRoundedRectangle (dark, 12.0f);
        g.setColour (juce::Colour (0xff2a2d34));
        g.drawHorizontalLine (stripBottom(), dark.getX() + 10.0f, dark.getRight() - 10.0f);
        // marco del grupo de la pagina activa
        const int groups[3][2] = { { 0, 1 }, { 2, 4 }, { 5, 7 } };
        const auto gr = icons[groups[page][0]]->getBounds().getUnion (icons[groups[page][1]]->getBounds()).expanded (6, 6).toFloat();
        g.setColour (juce::Colour (0xff2a2d34));
        g.fillRoundedRectangle (gr, 8.0f);
        g.setColour (juce::Colour (0xff8a8f99));
        g.drawRoundedRectangle (gr, 8.0f, 1.4f);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (juce::Colour (0xffa0a4ad));
        g.drawText ("ENTRADA", inK.getBounds().withY (inK.getBottom()).withHeight (14).expanded (10, 0), juce::Justification::centred);
        g.drawText ("SALIDA", outK.getBounds().withY (outK.getBottom()).withHeight (14).expanded (10, 0), juce::Justification::centred);

        // titulos y separadores de la pagina
        auto title = [&] (juce::Rectangle<int> r, const juce::String& t, juce::Colour c)
        {
            g.setColour (c);
            g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
            g.drawText (t, r.withHeight (40).withTrimmedLeft (42), juce::Justification::centredLeft);
        };
        auto small = [&] (const juce::String& t, juce::Rectangle<int> r, juce::Colour c = juce::Colour (0xff8a8f99))
        {
            g.setColour (c); g.setFont (juce::FontOptions (10.5f, juce::Font::bold)); g.drawText (t, r, juce::Justification::centred);
        };
        const auto m = mainArea();
        g.setColour (juce::Colour (0xff2a2d34));
        if (page == 0)
        {
            const auto a = m.withWidth (m.getWidth() * 2 / 3), b = m.withTrimmedLeft (m.getWidth() * 2 / 3);
            g.drawVerticalLine (b.getX(), (float) m.getY() + 10.0f, (float) m.getBottom() - 10.0f);
            title (a, "AFINADOR", cTune);
            title (b.withTrimmedLeft (12), "CAMBIO DE TONO", cShift);
            small ("NOTA", key.getBounds().translated (0, -15).withHeight (13));
            small ("ESCALA", scale.getBounds().translated (0, -15).withHeight (13));
            small ("TONO", pitch.getBounds().translated (0, -15).withHeight (13));
            small ("FORMANTE", formant.getBounds().translated (0, -15).withHeight (13));
            g.setColour (juce::Colour (0xffd0d4dc)); g.drawVerticalLine (bottomSplit (0.5f), (float) m.getBottom() + 30.0f, (float) getHeight() - 20.0f);
            g.setColour (juce::Colour (0xffc9ccd2)); g.drawVerticalLine (bottomSplit (0.6667f), (float) m.getBottom() + 30.0f, (float) getHeight() - 20.0f);
        }
        else if (page == 1)
        {
            const int w = m.getWidth();
            const auto a = m.withWidth (w / 4), b = m.withX (m.getX() + w / 4).withWidth (w * 3 / 8), c = m.withX (m.getX() + w * 5 / 8).withWidth (w * 3 / 8);
            g.drawVerticalLine (b.getX(), (float) m.getY() + 10.0f, (float) m.getBottom() - 10.0f);
            g.drawVerticalLine (c.getX(), (float) m.getY() + 10.0f, (float) m.getBottom() - 10.0f);
            title (a, juce::String::fromUTF8 ("ANAL\xc3\x93GICO"), cAna);
            title (b.withTrimmedLeft (8), juce::String::fromUTF8 ("DIN\xc3\x81MICA"), cDyn);
            title (c.withTrimmedLeft (8), "EQ", cEq);
            small ("PUERTA", dynSl[0].getBounds().translated (0, -15).withHeight (13).expanded (14, 0));
            small ("DE-S", dynSl[1].getBounds().translated (0, -15).withHeight (13).expanded (14, 0));
            small ("GANANCIA", eqGain.getBounds().translated (0, -15).withHeight (13));
            small ("ESCALA", eqScale.getBounds().translated (0, -15).withHeight (13));
            g.setColour (juce::Colour (0xffc9ccd2));
            g.drawVerticalLine (bottomSplit (0.38f), (float) m.getBottom() + 30.0f, (float) getHeight() - 20.0f);
            g.drawVerticalLine (bottomSplit (0.6f), (float) m.getBottom() + 30.0f, (float) getHeight() - 20.0f);
        }
        else
        {
            static const char* names[3] = { "MODULACI\xc3\x93N", "DELAY", "REVERB" };
            const juce::Colour cols[3] = { cMod, cDly, cRev };
            for (int k = 0; k < 3; ++k)
            {
                const auto c = col (k);
                if (k > 0) { g.setColour (juce::Colour (0xff2a2d34)); g.drawVerticalLine (c.getX() - 7, (float) c.getY() + 10.0f, (float) c.getBottom() - 10.0f); }
                title (c, juce::String::fromUTF8 (names[k]), cols[k]);
            }
            small ("TIEMPO", time.getBounds().translated (0, -15).withHeight (13)); small ("ANCHO", width.getBounds().translated (0, -15).withHeight (13));
            small ("MOD", dMod.getBounds().translated (0, -15).withHeight (13)); small ("PREDELAY", pre.getBounds().translated (0, -15).withHeight (13));
            small (juce::String::fromUTF8 ("DURACI\xc3\x93N"), decay.getBounds().translated (0, -15).withHeight (13)); small ("MOD", rMod.getBounds().translated (0, -15).withHeight (13));
            g.setColour (cDly.withAlpha (0.8f));
            const int y = col (1).getY() + 20;
            g.drawArrow ({ (float) col (1).getRight() - 4.0f, (float) y, (float) col (2).getX() + 6.0f, (float) y }, 2.0f, 8.0f, 8.0f);
            g.setColour (juce::Colour (0xffc9ccd2));
            g.drawVerticalLine (bottomSplit (0.2f), (float) m.getBottom() + 30.0f, (float) getHeight() - 20.0f);
        }
    }

    void resized() override
    {
        // fila de modulos
        inK.setBounds (40, 78, 56, 56);
        inBar.setBounds (104, 80, 8, 64);
        outK.setBounds (getWidth() - 96, 78, 56, 56);
        outBar.setBounds (getWidth() - 120, 80, 8, 64);
        const int iw = 64, gapIn = 8, gapGroup = 26;
        const int total = 8 * iw + 5 * gapIn + 2 * gapGroup;
        int x = (getWidth() - total) / 2;
        for (int k = 0; k < 8; ++k)
        {
            icons[k]->setBounds (x, 80, iw, iw);
            x += iw + ((k == 1 || k == 4) ? gapGroup : gapIn);
        }
        const auto m = mainArea();
        // seccion 1
        {
            const auto a = m.withWidth (m.getWidth() * 2 / 3), b = m.withTrimmedLeft (m.getWidth() * 2 / 3);
            tunePw.setBounds (a.getX() + 10, a.getY() + 6, 28, 28);
            key.setBounds (a.getX() + 30, a.getY() + 62, 80, 30);
            scale.setBounds (a.getX() + 120, a.getY() + 62, 130, 30);
            keyFind.setBounds (a.getRight() - 170, a.getY() + 62, 160, 28);
            tunerView.setBounds (a.getX() + 10, a.getY() + 92, a.getWidth() - 20, m.getHeight() - 100);
            shiftPw.setBounds (b.getX() + 22, b.getY() + 6, 28, 28);
            shiftView.setBounds (b.getX() + 40, b.getY() + 54, b.getWidth() - 80, m.getHeight() - 150);
            pitch.setBounds (b.getX() + 20, m.getBottom() - 80, 90, 24);
            formant.setBounds (b.getRight() - 110, m.getBottom() - 80, 90, 24);
            shiftMode.setBounds (b.getCentreX() - 90, m.getBottom() - 44, 180, 30);
            const int ky = m.getBottom() + 34;
            speed.setBounds (bottomSplit (0.12f) - 60, ky, 120, 150);
            depth.setBounds (bottomSplit (0.34f) - 60, ky, 120, 150);
            shiftMix.setBounds (bottomSplit (0.83f) - 60, ky, 120, 150);
        }
        // seccion 2
        {
            const int w = m.getWidth();
            const auto a = m.withWidth (w / 4), b = m.withX (m.getX() + w / 4).withWidth (w * 3 / 8), c = m.withX (m.getX() + w * 5 / 8).withWidth (w * 3 / 8);
            anaPw.setBounds (a.getX() + 10, a.getY() + 6, 28, 28);
            solid.setBounds (a.getX() + 14, a.getY() + 48, 150, 26);
            anaView.setBounds (a.getX() + 20, a.getY() + 84, a.getWidth() - 40, m.getHeight() - 140);
            anaSel.setBounds (a.getX() + 10, m.getBottom() - 46, a.getWidth() - 20, 34);
            dynPw.setBounds (b.getX() + 18, b.getY() + 6, 28, 28);
            order.setBounds (b.getRight() - 210, b.getY() + 8, 200, 28);
            dynSl[0].setBounds (b.getX() + 14, b.getY() + 66, 30, m.getHeight() - 128);
            dynSl[1].setBounds (b.getRight() - 44, b.getY() + 66, 30, m.getHeight() - 128);
            dynView.setBounds (b.getX() + 52, b.getY() + 60, b.getWidth() - 104, m.getHeight() - 116);
            dynSel.setBounds (b.getX() + 10, m.getBottom() - 46, b.getWidth() - 20, 34);
            eqPw.setBounds (c.getX() + 18, c.getY() + 6, 28, 28);
            eqGain.setBounds (c.getRight() - 190, c.getY() + 22, 80, 22);
            eqScale.setBounds (c.getRight() - 100, c.getY() + 22, 80, 22);
            eqView.setBounds (c.getX() + 14, c.getY() + 60, c.getWidth() - 28, m.getHeight() - 116);
            eqSel.setBounds (c.getX() + 10, m.getBottom() - 46, c.getWidth() - 20, 34);
            const int ky = m.getBottom() + 34;
            colorK.setBounds (bottomSplit (0.09f) - 60, ky, 120, 150);
            satK.setBounds (bottomSplit (0.27f) - 60, ky, 120, 150);
            compK.setBounds (bottomSplit (0.49f) - 60, ky, 120, 150);
            mudK.setBounds (bottomSplit (0.68f) - 60, ky, 120, 150);
            highsK.setBounds (bottomSplit (0.81f) - 60, ky, 120, 150);
            airK.setBounds (bottomSplit (0.94f) - 60, ky, 120, 150);
        }
        // seccion 3
        for (int k = 0; k < 3; ++k)
        {
            const auto c = col (k);
            pw[k].setBounds (c.getX() + 10, c.getY() + 6, 28, 28);
            scr[k].setBounds (c.getX() + 14, c.getY() + 96, c.getWidth() - 28, c.getHeight() - 150);
            st[k].setBounds (c.getX() + 14, c.getBottom() - 46, c.getWidth() - 28, 34);
        }
        {
            const auto c1 = col (1), c2 = col (2);
            time.setBounds (c1.getX() + 14, c1.getY() + 56, 120, 30);
            width.setBounds (c1.getX() + 142, c1.getY() + 56, 130, 30);
            dMod.setBounds (c1.getRight() - 66, c1.getY() + 58, 56, 26);
            pre.setBounds (c2.getX() + 14, c2.getY() + 58, 90, 26);
            decay.setBounds (c2.getCentreX() - 45, c2.getY() + 58, 90, 26);
            rMod.setBounds (c2.getRight() - 74, c2.getY() + 58, 60, 26);
            const int ky = m.getBottom() + 34;
            const juce::Component* ks[6] = { &blend, &dMix, &fb, &duck, &send, &rMix };
            const float xs[6] = { 0.1f, 0.3f, 0.44f, 0.58f, 0.72f, 0.88f };
            for (int k = 0; k < 6; ++k) const_cast<juce::Component*> (ks[k])->setBounds (bottomSplit (xs[k]) - 60, ky, 120, 150);
        }
    }

private:
    int stripBottom() const { return 158; }
    juce::Rectangle<int> mainArea() const { return { 24, stripBottom() + 6, getWidth() - 48, 360 }; }
    juce::Rectangle<int> col (int k) const { const auto m = mainArea(); const int w = (m.getWidth() - 2 * 14) / 3; return { m.getX() + k * (w + 14), m.getY(), w, m.getHeight() }; }
    int bottomSplit (float f) const { return 24 + (int) ((float) (getWidth() - 48) * f); }

    void setPage (int p)
    {
        page = p;
        auto vis = [] (std::initializer_list<juce::Component*> cs, bool v) { for (auto* c : cs) c->setVisible (v); };
        vis ({ &tunePw, &shiftPw, &key, &scale, &keyFind, &tunerView, &shiftView, &pitch, &formant, &shiftMode, &speed, &depth, &shiftMix }, p == 0);
        vis ({ &anaPw, &dynPw, &eqPw, &anaSel, &dynSel, &eqSel, &solid, &order, &anaView, &dynView, &eqView, &eqGain, &eqScale, &dynSl[0], &dynSl[1],
               &colorK, &satK, &compK, &mudK, &highsK, &airK }, p == 1);
        vis ({ &scr[0], &scr[1], &scr[2], &pw[0], &pw[1], &pw[2], &st[0], &st[1], &st[2], &time, &width, &dMod, &pre, &decay, &rMod,
               &blend, &dMix, &fb, &duck, &send, &rMix }, p == 2);
        repaint();
    }
    void timerCallback() override { for (auto* ic : icons) ic->repaint(); }

    PilloVocalFx& proc;
    const juce::Colour cMod { 0xff5fe0c8 }, cDly { 0xffff9f4f }, cRev { 0xffe86b8f },
                       cTune { 0xffffc13b }, cShift { 0xff3fb8c4 }, cAna { 0xffff6b5a }, cDyn { 0xffe8873a }, cEq { 0xffa8c46a };
    FaceLnF look;
    SpaceLnF sl;
    int page = 2;
    juce::OwnedArray<ModIcon> icons;
    VocalFxScreen scr[3];
    PowerToggle pw[3];
    StyleSel st[3];
    LcdChoice time, width;
    ValueDrag dMod, pre, decay, rMod;
    FaceKnob blend, dMix, fb, duck, send, rMix, inK, outK;
    LevelBar inBar, outBar;
    PowerToggle tunePw, shiftPw;
    LcdChoice key, scale;
    FaceToggle keyFind;
    TunerView tunerView;
    ShiftView shiftView;
    ValueDrag pitch, formant;
    PillRow shiftMode;
    FaceKnob speed, depth, shiftMix;
    PowerToggle anaPw, dynPw, eqPw;
    StyleSel anaSel, dynSel, eqSel;
    FaceToggle solid;
    PillRow order;
    AnalogView anaView;
    DynView dynView;
    EqView eqView;
    ValueDrag eqGain, eqScale;
    juce::Slider dynSl[2];
    std::unique_ptr<APVTS::SliderAttachment> dynAtt[2];
    FaceKnob colorK, satK, compK, mudK, highsK, airK;
};
inline juce::AudioProcessorEditor* PilloVocalFx::createEditor() { return new VocalFxEditor (*this); }
