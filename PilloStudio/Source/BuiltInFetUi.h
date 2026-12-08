#pragma once
// Interfaz de Pillo FET (se incluye dentro de namespace builtin desde BuiltInUi.h, despues de BuiltInVerbUi.h).

class FetMeter : public juce::Component, private juce::Timer
{
public:
    FetMeter (PilloFet& p, juce::Colour a) : proc (p), accent (a) { startTimerHz (40); }
    ~FetMeter() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0d1114));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (juce::Colour (0xff2b3238));
        g.drawRoundedRectangle (r.reduced (1.0f), 12.0f, 2.0f);
        const auto face = r.reduced (16.0f, 14.0f).withTrimmedBottom (26.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff17323a), face.getCentreX(), face.getBottom(), juce::Colour (0xff0b1418), face.getX(), face.getY(), true));
        g.fillRoundedRectangle (face, 8.0f);
        const int mode = (int) proc.get ("meter");
        const float cx = face.getCentreX(), cy = face.getBottom() + 40.0f, R = face.getHeight() + 14.0f;
        const float half = juce::degreesToRadians (46.0f);
        auto ang = [&] (float p) { return -half + p * 2.0f * half; };
        // escala
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        if (mode == 0)
        {
            const float marks[] = { 20, 10, 7, 5, 3, 2, 1, 0 };
            for (float m : marks)
            {
                const float a = ang (1.0f - std::pow (m / 20.0f, 0.6f)), sx = std::sin (a), sy = -std::cos (a);
                g.setColour (accent.withAlpha (0.8f));
                g.drawLine (cx + sx * (R - 30), cy + sy * (R - 30), cx + sx * (R - 20), cy + sy * (R - 20), 1.6f);
                g.drawText (juce::String ((int) m), (int) (cx + sx * (R - 8)) - 12, (int) (cy + sy * (R - 8)) - 7, 24, 14, juce::Justification::centred);
            }
        }
        else
        {
            const float marks[] = { -20, -10, -7, -5, -3, -1, 0, 1, 2, 3 };
            for (float m : marks)
            {
                const float a = ang (vuPos (m)), sx = std::sin (a), sy = -std::cos (a);
                g.setColour (m > 0 ? juce::Colour (0xffff6b5a) : accent.withAlpha (0.8f));
                g.drawLine (cx + sx * (R - 30), cy + sy * (R - 30), cx + sx * (R - 20), cy + sy * (R - 20), 1.6f);
                g.drawText (juce::String ((int) m), (int) (cx + sx * (R - 8)) - 12, (int) (cy + sy * (R - 8)) - 7, 24, 14, juce::Justification::centred);
            }
        }
        juce::Path arc;
        arc.addCentredArc (cx, cy, R - 30.0f, R - 30.0f, 0.0f, -half, half, true);
        g.setColour (accent.withAlpha (0.35f));
        g.strokePath (arc, juce::PathStrokeType (1.4f));
        g.setColour (accent.withAlpha (0.6f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (mode == 0 ? juce::String::fromUTF8 ("REDUCCI\xc3\x93N dB") : mode == 1 ? juce::String ("ENTRADA VU") : juce::String ("SALIDA VU"),
                    face.withTrimmedTop (face.getHeight() * 0.62f).withHeight (16.0f).toNearestInt(), juce::Justification::centred);
        // aguja con brillo
        const float a = ang (needle), sx = std::sin (a), sy = -std::cos (a);
        g.saveState();
        g.reduceClipRegion (face.toNearestInt());
        g.setColour (accent.withAlpha (0.25f));
        g.drawLine (cx, cy, cx + sx * (R - 18), cy + sy * (R - 18), 6.0f);
        g.setColour (juce::Colour (0xffeafcff));
        g.drawLine (cx, cy, cx + sx * (R - 18), cy + sy * (R - 18), 2.0f);
        g.restoreState();
        // lectura
        g.setColour (accent);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        const juce::String txt = mode == 0 ? "-" + juce::String (proc.grDb.load(), 1) + " dB"
                                           : juce::String (juce::Decibels::gainToDecibels (mode == 1 ? proc.inPk.load() : proc.outPk.load(), -60.0f), 1) + " dBFS";
        g.drawText (txt, getLocalBounds().removeFromBottom (32), juce::Justification::centred);
    }
private:
    static float vuPos (float db) { return juce::jlimit (0.0f, 1.0f, std::pow ((juce::jlimit (-20.0f, 3.0f, db) + 20.0f) / 23.0f, 1.6f)); }
    void timerCallback() override
    {
        const int mode = (int) proc.get ("meter");
        float target;
        if (mode == 0) target = 1.0f - std::pow (juce::jlimit (0.0f, 20.0f, proc.grDb.load()) / 20.0f, 0.6f);
        else target = vuPos (juce::Decibels::gainToDecibels (mode == 1 ? proc.inPk.load() : proc.outPk.load(), -60.0f) + 6.0f);   // VU: 0 = -6 dBFS de pico
        needle += (target - needle) * 0.3f;
        repaint();
    }
    PilloFet& proc;
    juce::Colour accent;
    float needle = 1.0f;
};

class FetEditor : public juce::AudioProcessorEditor
{
public:
    explicit FetEditor (PilloFet& p)
        : juce::AudioProcessorEditor (p), meter (p, ac),
          in (p, "in", "Entrada", ac), out (p, "out", "Salida", ac), atk (p, "atk", "Ataque", ac),
          rel (p, "rel", juce::String::fromUTF8 ("Liberaci\xc3\xb3n"), ac), mix (p, "mix", "Mezcla", ac),
          ratio (p, "ratio", ac), meterMode (p, "meter", ac), ch (p, "char", ac),
          power (p, "on", "Activo", ac), autoG (p, "auto", "Auto ganancia", ac)
    {
        ratio.rows = 5; meterMode.rows = 3;
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &meter, &in, &out, &atk, &rel, &mix, &ratio, &meterMode, &ch, &power, &autoG })
            addAndMakeVisible (c);
        setSize (1000, 520);
    }
    ~FetEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff23292d), juce::Colour (0xff111416));
        g.setColour (juce::Colour (0xff364047));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // placa principal y franja de abajo
        g.setColour (juce::Colour (0xff1a1f23));
        g.fillRoundedRectangle (20.0f, 60.0f, (float) getWidth() - 40.0f, 300.0f, 12.0f);
        g.setColour (juce::Colour (0xff151a1d));
        g.fillRoundedRectangle (20.0f, 372.0f, (float) getWidth() - 40.0f, 128.0f, 12.0f);
        // logotipo: rayo
        juce::Path bolt;
        bolt.startNewSubPath (34.0f, 16.0f); bolt.lineTo (26.0f, 32.0f); bolt.lineTo (33.0f, 32.0f); bolt.lineTo (28.0f, 46.0f);
        bolt.lineTo (42.0f, 27.0f); bolt.lineTo (35.0f, 27.0f); bolt.lineTo (40.0f, 16.0f); bolt.closeSubPath();
        g.setColour (ac);
        g.fillPath (bolt);
        g.setColour (juce::Colour (0xff8e9aa2));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 54, 14, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffedf3f5));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("FET", 54, 26, 200, 24, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8e9aa2));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText ("COMPRESOR CLASE A DE TRANSISTOR", getWidth() - 360, 26, 330, 20, juce::Justification::centredRight);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("RATIO", ratio.getX(), ratio.getY() - 16, ratio.getWidth(), 14, juce::Justification::centred);
        g.drawText ("MEDIDOR", meterMode.getX(), meterMode.getY() - 16, meterMode.getWidth(), 14, juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("CAR\xc3\x81" "CTER"), ch.getX() - 80, ch.getY(), 74, ch.getHeight(), juce::Justification::centredRight);
    }

    void resized() override
    {
        in.setBounds (36, 80, 170, 200);
        out.setBounds (216, 80, 170, 200);
        atk.setBounds (400, 74, 100, 124);
        rel.setBounds (400, 206, 100, 124);
        ratio.setBounds (514, 90, 64, 240);
        meter.setBounds (594, 74, 280, 268);
        meterMode.setBounds (886, 120, 92, 120);
        power.setBounds (886, 262, 100, 28);
        autoG.setBounds (40, 420, 170, 30);
        ch.setBounds (330, 418, 240, 34);
        mix.setBounds (getWidth() - 150, 378, 110, 118);
    }

private:
    const juce::Colour ac { 0xff4fd6e8 };
    FaceLnF look;
    FetMeter meter;
    FaceKnob in, out, atk, rel, mix;
    PillRow ratio, meterMode, ch;
    FaceToggle power, autoG;
};
inline juce::AudioProcessorEditor* PilloFet::createEditor() { return new FetEditor (*this); }
