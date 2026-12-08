#pragma once
// Interfaz de Pillo Magia (se incluye dentro de namespace builtin desde BuiltInUi.h, despues de BuiltInVerbUi.h).
// Izquierda: medidor de entrada y EQ. Centro: la perilla de Cantidad dentro de un aura de ondas que se mueve con la musica.
// Derecha: reduccion de cada banda, limitador y medidor de salida.

class MagiaAura : public juce::Component, private juce::Timer
{
public:
    MagiaAura (PilloMagia& p) : proc (p) { startTimerHz (40); }
    ~MagiaAura() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float rad = r.getHeight() * 0.5f;
        juce::Path shape;
        shape.addRoundedRectangle (r, rad);
        g.setColour (juce::Colour (0xff0a090d));
        g.fillPath (shape);
        g.saveState();
        g.reduceClipRegion (shape);
        const float amt = proc.get ("amount") * 0.01f * (proc.get ("on") > 0.5f ? 1.0f : 0.0f);
        const float cy = r.getCentreY();
        // ondas de colores que fluyen de izquierda a derecha
        static const juce::uint32 cols[5] = { 0xffff5fa2, 0xffb36bff, 0xff5fb8ff, 0xff4fe0c0, 0xffffc35f };
        for (int k = 0; k < 5; ++k)
        {
            juce::Path w;
            const float amp = (r.getHeight() * 0.10f + r.getHeight() * 0.22f * level) * (0.35f + 0.65f * amt) * (1.0f - 0.12f * (float) k);
            const float freq = 1.4f + 0.45f * (float) k, ph = phase * (1.0f + 0.3f * (float) k) + (float) k;
            for (int x = 0; x <= (int) r.getWidth(); x += 3)
            {
                const float t = (float) x / r.getWidth();
                const float env = std::sin (t * juce::MathConstants<float>::pi);
                const float y = cy + std::sin (t * freq * juce::MathConstants<float>::twoPi + ph) * amp * env
                                   + std::sin (t * 7.0f + ph * 1.7f) * amp * 0.15f * env;
                if (x == 0) w.startNewSubPath (r.getX() + (float) x, y); else w.lineTo (r.getX() + (float) x, y);
            }
            g.setColour (juce::Colour (cols[k]).withAlpha (0.25f + 0.5f * amt));
            g.strokePath (w, juce::PathStrokeType (2.0f + 2.5f * amt, juce::PathStrokeType::curved));
        }
        // chispas
        juce::Random rnd (7);
        for (int k = 0; k < 40; ++k)
        {
            const float x = r.getX() + std::fmod (rnd.nextFloat() * r.getWidth() + phase * 30.0f * (0.5f + rnd.nextFloat()), r.getWidth());
            const float y = r.getY() + rnd.nextFloat() * r.getHeight();
            const float s = 1.0f + 2.0f * rnd.nextFloat();
            g.setColour (juce::Colour (cols[k % 5]).withAlpha ((0.2f + 0.6f * rnd.nextFloat()) * (0.3f + 0.7f * amt)));
            g.fillEllipse (x, y, s, s);
        }
        g.restoreState();
        g.setColour (juce::Colour (0x40ffffff));
        g.drawRoundedRectangle (r.reduced (1.0f), rad, 1.5f);
    }
private:
    void timerCallback() override
    {
        phase += 0.03f + 0.05f * level;
        const float t = juce::jlimit (0.0f, 1.0f, proc.outPk.load() * 1.3f);
        level = t > level ? level + (t - level) * 0.5f : level * 0.94f;
        repaint();
    }
    PilloMagia& proc;
    float phase = 0.0f, level = 0.0f;
};

// barras de entrada o salida (dos canales en uno) y de reduccion
class MagiaMeters : public juce::Component, private juce::Timer
{
public:
    MagiaMeters (PilloMagia& p, int kind, juce::Colour a) : proc (p), what (kind), accent (a) { startTimerHz (30); }
    ~MagiaMeters() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (what < 2)
        {
            g.setColour (juce::Colour (0xff121116));
            g.fillRoundedRectangle (r, 5.0f);
            const float pos = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (shown[0], -60.0f) + 60.0f) / 60.0f);
            auto bar = r.reduced (5.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff6a5a), 0.0f, bar.getY(), accent.darker (0.4f), 0.0f, bar.getBottom(), false));
            g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * pos), 3.0f);
            g.setColour (juce::Colour (0xffbfb8c8));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (juce::String (juce::Decibels::gainToDecibels (shown[0], -60.0f), 1), getLocalBounds().removeFromTop (16), juce::Justification::centred);
        }
        else
        {
            static const char* names[4] = { "AGUDOS", "MEDIOS", "GRAVES", "LIMITADOR" };
            const float rowH = r.getHeight() / 4.0f;
            for (int k = 0; k < 4; ++k)
            {
                auto row = juce::Rectangle<float> (r.getX(), r.getY() + rowH * (float) k, r.getWidth(), rowH).reduced (0.0f, 6.0f);
                g.setColour (juce::Colour (0xff8a8496));
                g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
                g.drawText (names[k], row.removeFromTop (14.0f).toNearestInt(), juce::Justification::centredLeft);
                g.setColour (juce::Colour (0xff121116));
                g.fillRoundedRectangle (row, 4.0f);
                const float v = shown[k];
                const float pos = juce::jlimit (0.0f, 1.0f, v / 12.0f);
                g.setColour (accent);
                g.fillRoundedRectangle (row.withLeft (row.getRight() - row.getWidth() * pos), 4.0f);
                g.setColour (juce::Colour (0xffdcd6e4));
                g.drawText ("-" + juce::String (v, 1), row.toNearestInt().reduced (6, 0), juce::Justification::centredLeft);
            }
        }
    }
private:
    void timerCallback() override
    {
        float t[4] = { 0, 0, 0, 0 };
        if (what == 0) t[0] = proc.inPk.load();
        else if (what == 1) t[0] = proc.outPk.load();
        else { t[0] = proc.bandGr[2].load(); t[1] = proc.bandGr[1].load(); t[2] = proc.bandGr[0].load(); t[3] = proc.limGr.load(); }
        for (int k = 0; k < 4; ++k) shown[k] = t[k] > shown[k] ? t[k] : shown[k] * (what < 2 ? 0.9f : 0.93f);
        repaint();
    }
    PilloMagia& proc;
    int what;
    juce::Colour accent;
    float shown[4] {};
};

class MagiaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MagiaEditor (PilloMagia& p)
        : juce::AudioProcessorEditor (p), aura (p), inMeter (p, 0, ac), outMeter (p, 1, ac), grMeter (p, 2, ac),
          amount (p, "amount", "", ac, false, false), inK (p, "in", "Entrada", ac), outK (p, "out", "Salida", ac),
          eqH (p, "eqH", "Agudos", ac), eqM (p, "eqM", "Medios", ac), eqL (p, "eqL", "Graves", ac), ceil (p, "ceil", "Limitador", ac),
          power (p, "on", "Activo", ac), eqOn (p, "eqOn", "EQ", ac), limOn (p, "limOn", "Limitador", ac)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (aura);
        for (auto* c : std::initializer_list<juce::Component*> { &inMeter, &outMeter, &grMeter, &amount, &inK, &outK, &eqH, &eqM, &eqL, &ceil, &power, &eqOn, &limOn })
            addAndMakeVisible (c);
        setSize (1000, 470);
        startTimerHz (15);
    }
    ~MagiaEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff27232d), juce::Colour (0xff121015));
        g.setColour (juce::Colour (0xff403a48));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo: estrella de cuatro puntas
        juce::Path star;
        const float sx = 34.0f, sy = 31.0f;
        star.startNewSubPath (sx, sy - 13.0f); star.quadraticTo (sx + 2.0f, sy - 2.0f, sx + 13.0f, sy);
        star.quadraticTo (sx + 2.0f, sy + 2.0f, sx, sy + 13.0f); star.quadraticTo (sx - 2.0f, sy + 2.0f, sx - 13.0f, sy);
        star.quadraticTo (sx - 2.0f, sy - 2.0f, sx, sy - 13.0f); star.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff5fa2), sx - 13.0f, sy - 13.0f, juce::Colour (0xff5fb8ff), sx + 13.0f, sy + 13.0f, false));
        g.fillPath (star);
        g.setColour (juce::Colour (0xff958ea2));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 56, 14, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xfff1eef5));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("MAGIA", 56, 26, 200, 24, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff958ea2));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText ("TOQUE FINAL PARA BUS Y MASTER", getWidth() - 360, 26, 330, 20, juce::Justification::centredRight);

        // paneles
        auto panel = [&] (juce::Rectangle<int> r)
        {
            g.setColour (juce::Colour (0xff18161c));
            g.fillRoundedRectangle (r.toFloat(), 12.0f);
            g.setColour (juce::Colour (0xff35303c));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12.0f, 1.2f);
        };
        panel ({ 20, 64, 230, 386 });
        panel ({ 750, 64, 230, 386 });
        g.setColour (juce::Colour (0xff958ea2));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("ENTRADA", 30, 70, 60, 14, juce::Justification::centred);
        g.drawText ("SALIDA", 910, 70, 60, 14, juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("REDUCCI\xc3\x93N"), 764, 70, 140, 14, juce::Justification::centredLeft);
        // lectura de cantidad
        g.setColour (juce::Colour (0xfff1eef5));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("CANTIDAD", aura.getX(), aura.getBottom() + 10, aura.getWidth(), 16, juce::Justification::centred);
        g.setColour (ac);
        g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
        if (auto* pr = dynamic_cast<PilloMagia*> (getAudioProcessor())->apvts.getParameter ("amount"))
            g.drawText (pr->getCurrentValueAsText(), aura.getX(), aura.getBottom() + 28, aura.getWidth(), 34, juce::Justification::centred);
    }

    void resized() override
    {
        inMeter.setBounds (34, 88, 40, 250);
        inK.setBounds (24, 346, 80, 96);
        eqOn.setBounds (112, 80, 120, 26);
        eqH.setBounds (120, 112, 100, 108);
        eqM.setBounds (120, 222, 100, 108);
        eqL.setBounds (120, 332, 100, 108);
        aura.setBounds (270, 90, 460, 250);
        amount.setBounds (aura.getX() + aura.getWidth() / 2 - 85, aura.getY() + 40, 170, 170);
        power.setBounds (aura.getX() + 10, aura.getBottom() + 20, 110, 28);
        grMeter.setBounds (764, 86, 130, 250);
        limOn.setBounds (764, 344, 130, 26);
        ceil.setBounds (770, 372, 90, 74);
        outMeter.setBounds (920, 88, 40, 250);
        outK.setBounds (898, 346, 80, 96);
    }

private:
    void timerCallback() override { repaint (aura.getX(), aura.getBottom() + 26, aura.getWidth(), 40); }
    const juce::Colour ac { 0xffff5fa2 };
    FaceLnF look;
    MagiaAura aura;
    MagiaMeters inMeter, outMeter, grMeter;
    FaceKnob amount, inK, outK, eqH, eqM, eqL, ceil;
    FaceToggle power, eqOn, limOn;
};
inline juce::AudioProcessorEditor* PilloMagia::createEditor() { return new MagiaEditor (*this); }
