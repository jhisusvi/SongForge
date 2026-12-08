#pragma once
// Interfaz de Pillo Reverb (se incluye dentro de namespace builtin desde BuiltInUi.h).
// Medidores de entrada y salida con su ganancia a los lados, tipos y tamanos arriba,
// en el centro el dibujo de la cola (predelay, primeras reflexiones y como se apaga) y las perillas debajo.

// Fila de botones para un parametro de opciones (uno encendido)
class PillRow : public juce::Component
{
public:
    PillRow (Base& b, const char* id, juce::Colour a) : accent (a)
    {
        param = dynamic_cast<juce::AudioParameterChoice*> (b.apvts.getParameter (id));
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
    }
    int rows = 1;
    void paint (juce::Graphics& g) override
    {
        if (param == nullptr) return;
        const int n = param->choices.size(), per = (n + rows - 1) / rows;
        for (int i = 0; i < n; ++i)
        {
            const auto r = cell (i, n, per).toFloat().reduced (3.0f, 2.0f);
            const bool on = param->getIndex() == i;
            g.setColour (on ? accent.withAlpha (0.18f) : juce::Colour (0xff1b1d22));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (on ? accent : juce::Colour (0xff3a3e46));
            g.drawRoundedRectangle (r, 6.0f, on ? 1.8f : 1.0f);
            g.setColour (on ? accent : juce::Colour (0xff9aa1ab));
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (upperEs (param->choices[i]), r.toNearestInt(), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (param == nullptr) return;
        const int n = param->choices.size(), per = (n + rows - 1) / rows;
        for (int i = 0; i < n; ++i)
            if (cell (i, n, per).contains (e.getPosition()))
                pa->setValueAsCompleteGesture ((float) i);
    }
private:
    juce::Rectangle<int> cell (int i, int, int per) const
    {
        const int row = i / per, col = i % per;
        const int w = getWidth() / per, h = getHeight() / rows;
        return { col * w, row * h, w, h };
    }
    juce::AudioParameterChoice* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    juce::Colour accent;
};

// Medidor vertical con la ganancia encima: arrastra arriba/abajo para cambiarla, doble clic = 0 dB
class GainMeter : public juce::Component, private juce::Timer
{
public:
    GainMeter (Base& b, const char* id, std::atomic<float>& lvl, const juce::String& t, juce::Colour a)
        : level (lvl), title (t), accent (a)
    {
        param = b.apvts.getParameter (id);
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        startTimerHz (30);
    }
    ~GainMeter() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff121318));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colour (0xff33363e));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (juce::Colour (0xff8a919c));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, r.removeFromTop (22.0f).toNearestInt(), juce::Justification::centred);
        // caja de ganancia
        const auto gb = r.removeFromTop (30.0f).reduced (8.0f, 2.0f);
        g.setColour (juce::Colour (0xff0b0c0e));
        g.fillRoundedRectangle (gb, 4.0f);
        g.setColour (accent);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        if (param != nullptr) g.drawText (param->getCurrentValueAsText(), gb.toNearestInt(), juce::Justification::centred);
        // barras
        const auto bars = r.reduced (14.0f, 10.0f);
        const float db = juce::Decibels::gainToDecibels (shown, -60.0f);
        const float pos = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f);
        g.setColour (juce::Colour (0xff1d2026));
        g.fillRoundedRectangle (bars, 3.0f);
        const auto fillR = bars.withTop (bars.getBottom() - bars.getHeight() * pos);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff6a5a), 0.0f, bars.getY(), accent.darker (0.5f), 0.0f, bars.getBottom(), false));
        g.fillRoundedRectangle (fillR, 3.0f);
        // marca de la ganancia en la escala
        if (param != nullptr)
        {
            const float gp = param->getValue();
            const float y = bars.getBottom() - bars.getHeight() * gp;
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.fillRoundedRectangle (bars.getX() - 6.0f, y - 2.0f, bars.getWidth() + 12.0f, 4.0f, 2.0f);
        }
        g.setColour (juce::Colour (0xff5d636c));
        g.setFont (juce::FontOptions (9.5f));
        for (int d : { 0, -12, -24, -36, -48 })
        {
            const float y = bars.getBottom() - bars.getHeight() * ((float) d + 60.0f) / 63.0f;
            g.drawText (juce::String (d), (int) bars.getRight() + 1, (int) y - 6, 14, 12, juce::Justification::centredLeft);
        }
    }
    void mouseDown (const juce::MouseEvent&) override { if (param) { start = param->getValue(); pa->beginGesture(); } }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (param) pa->setValueAsPartOfGesture (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() * 0.003f)));
    }
    void mouseUp (const juce::MouseEvent&) override { if (param) pa->endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (param) pa->setValueAsCompleteGesture (0.0f); }
private:
    void timerCallback() override
    {
        const float t = level.load();
        shown = t > shown ? t : shown * 0.9f;
        repaint();
    }
    std::atomic<float>& level;
    juce::String title;
    juce::Colour accent;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    float shown = 0.0f, start = 0.0f;
};

// Dibujo de la cola de la reverb
class DecayView : public juce::Component, private juce::Timer
{
public:
    DecayView (PilloReverb& p, juce::Colour a) : proc (p), accent (a) { startTimerHz (30); }
    ~DecayView() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff17151d), 0.0f, 0.0f, juce::Colour (0xff0b0a0e), 0.0f, all.getBottom(), false));
        g.fillRoundedRectangle (all, 10.0f);
        const auto r = all.reduced (18.0f, 16.0f).withTrimmedBottom (14.0f);
        const float decay = proc.get ("decay"), pre = proc.get ("pre") * 0.001f, hf = proc.get ("hf");
        const int algo = (int) proc.get ("algo");
        const float span = juce::jmax (1.0f, juce::jmin (20.0f, (pre + decay) * 1.25f));
        auto tx = [&] (float t) { return r.getX() + t / span * r.getWidth(); };
        // rejilla de tiempo
        g.setFont (juce::FontOptions (10.0f));
        const float step = span > 10.0f ? 2.0f : span > 4.0f ? 1.0f : span > 2.0f ? 0.5f : 0.25f;
        for (float t = 0.0f; t <= span + 0.001f; t += step)
        {
            g.setColour (juce::Colour (0xff24222c));
            g.drawVerticalLine ((int) tx (t), r.getY(), r.getBottom());
            g.setColour (juce::Colour (0xff6c6878));
            g.drawText (juce::String (t, step < 1.0f ? 2 : 0) + " s", (int) tx (t) - 20, (int) r.getBottom() + 2, 40, 12, juce::Justification::centred);
        }
        // golpe seco
        g.setColour (juce::Colour (0xffdddae6));
        g.fillRect (tx (0.0f) - 1.0f, r.getY() + 4.0f, 3.0f, r.getHeight() - 4.0f);
        // cola: banda ancha (relleno) y agudos (linea), que se apagan antes si el corte es bajo
        const float hfDecay = decay * juce::jlimit (0.15f, 1.0f, hf / 16000.0f);
        juce::Path body, highs;
        body.startNewSubPath (tx (pre), r.getBottom());
        const int steps = 160;
        for (int k = 0; k <= steps; ++k)
        {
            const float t = (float) k / (float) steps * (span - pre);
            float a = std::pow (10.0f, -3.0f * t / juce::jmax (0.05f, decay) * 0.33f);
            if (algo == 6) a = t < decay ? 0.75f : 0.0f;                    // no lineal: cola plana y cortada
            const float attack = juce::jmin (1.0f, t / 0.03f);
            const float y = r.getBottom() - r.getHeight() * 0.85f * a * attack;
            body.lineTo (tx (pre + t), y);
            float ah = std::pow (10.0f, -3.0f * t / juce::jmax (0.05f, hfDecay) * 0.33f);
            if (algo == 6) ah = t < decay ? 0.55f : 0.0f;
            const float yh = r.getBottom() - r.getHeight() * 0.85f * ah * attack;
            if (k == 0) highs.startNewSubPath (tx (pre + t), yh); else highs.lineTo (tx (pre + t), yh);
        }
        body.lineTo (r.getRight(), r.getBottom());
        body.closeSubPath();
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.25f + 0.4f * glow), 0.0f, r.getY(), accent.withAlpha (0.03f), 0.0f, r.getBottom(), false));
        g.fillPath (body);
        g.setColour (accent);
        g.strokePath (body, juce::PathStrokeType (1.6f));
        g.setColour (juce::Colour (0xffffd28a).withAlpha (0.8f));
        g.strokePath (highs, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved), juce::AffineTransform());
        // primeras reflexiones
        g.setColour (juce::Colour (0xffdddae6).withAlpha (0.6f));
        const float er[6] = { 0.011f, 0.017f, 0.023f, 0.031f, 0.041f, 0.053f };
        for (int k = 0; k < 6; ++k)
        {
            const float t = pre + er[k] * (0.6f + 0.4f * (float) proc.get ("size"));
            g.fillRect (tx (t), r.getBottom() - r.getHeight() * (0.6f - 0.07f * (float) k), 1.6f, r.getHeight() * (0.6f - 0.07f * (float) k));
        }
        // leyenda
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.setColour (accent);
        g.drawText ("COLA", (int) r.getRight() - 140, (int) r.getY(), 60, 12, juce::Justification::centredRight);
        g.setColour (juce::Colour (0xffffd28a));
        g.drawText ("AGUDOS", (int) r.getRight() - 70, (int) r.getY(), 70, 12, juce::Justification::centredRight);
        if (pre > 0.0005f)
        {
            g.setColour (juce::Colour (0xff8a8698));
            g.drawText ("PREDELAY", (int) tx (0.0f) + 6, (int) r.getY() + 2, 80, 12, juce::Justification::centredLeft);
        }
    }
private:
    void timerCallback() override
    {
        const float t = juce::jlimit (0.0f, 1.0f, proc.tailPk.load() * 3.0f);
        glow = t > glow ? t : glow * 0.93f;
        repaint();
    }
    PilloReverb& proc;
    juce::Colour accent;
    float glow = 0.0f;
};

class ReverbEditor : public juce::AudioProcessorEditor
{
public:
    explicit ReverbEditor (PilloReverb& p)
        : juce::AudioProcessorEditor (p), algo (p, "algo", ac), size (p, "size", ac), view (p, ac),
          inM (p, "in", p.inPk, "ENTRADA", ac), outM (p, "out", p.outPk, "SALIDA", ac),
          pre (p, "pre", "Predelay", ac), diff (p, "diff", juce::String::fromUTF8 ("Difusi\xc3\xb3n"), ac),
          decay (p, "decay", juce::String::fromUTF8 ("Duraci\xc3\xb3n"), ac),
          hf (p, "hf", "Agudos cola", ac), lp (p, "lp", "Filtro salida", ac), lc (p, "lc", "Corte graves", ac), mix (p, "mix", "Mezcla", ac)
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &algo, &size, &view, &inM, &outM, &pre, &diff, &decay, &hf, &lp, &lc, &mix })
            addAndMakeVisible (c);
        setSize (940, 660);
    }
    ~ReverbEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff26232d), juce::Colour (0xff121116));
        g.setColour (juce::Colour (0xff3d3946));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo: ondas que se abren
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (ac.withAlpha (1.0f - 0.22f * (float) i));
            g.drawEllipse (142.0f - 4.0f * (float) i, 32.0f - 4.0f * (float) i, 8.0f + 8.0f * (float) i, 8.0f + 8.0f * (float) i, 1.6f);
        }
        g.setColour (juce::Colour (0xff8f8a9c));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 172, 18, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffefedf3));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("REVERB", 172, 30, 200, 24, juce::Justification::centredLeft);
    }

    void resized() override
    {
        inM.setBounds (20, 20, 96, getHeight() - 40);
        outM.setBounds (getWidth() - 116, 20, 96, getHeight() - 40);
        const int x0 = 132, w = getWidth() - 264;
        algo.setBounds (x0 + 150, 22, w - 150, 34);
        size.setBounds (x0 + (w - 360) / 2, 64, 360, 32);
        view.setBounds (x0, 104, w, 210);
        const int ky = 330;
        pre.setBounds  (x0 + 10, ky, 100, 124);
        diff.setBounds (x0 + 120, ky, 100, 124);
        decay.setBounds (x0 + w / 2 - 85, ky - 6, 170, 196);
        hf.setBounds   (x0 + w - 220, ky, 100, 124);
        lp.setBounds   (x0 + w - 110, ky, 100, 124);
        lc.setBounds   (x0 + 60, ky + 150, 100, 124);
        mix.setBounds  (x0 + w - 170, ky + 150, 120, 140);
    }

private:
    const juce::Colour ac { 0xffb48cff };
    FaceLnF look;
    PillRow algo, size;
    DecayView view;
    GainMeter inM, outM;
    FaceKnob pre, diff, decay, hf, lp, lc, mix;
};
inline juce::AudioProcessorEditor* PilloReverb::createEditor() { return new ReverbEditor (*this); }
