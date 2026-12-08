#pragma once
// Interfaz de Pillo Rebote (se incluye dentro de namespace builtin desde BuiltInUi.h, despues de BuiltInVerbUi.h).
// Arriba, la linea de tiempo con las repeticiones (izquierda arriba, derecha abajo) segun el modo.
// Debajo tres placas: ECO (tiempo y repeticiones), TEMPO (toque, groove, feel y modo) y COLOR (saturacion y estilo).

class EchoTimeline : public juce::Component, private juce::Timer
{
public:
    EchoTimeline (PilloRebote& p, juce::Colour a) : proc (p), accent (a) { startTimerHz (30); }
    ~EchoTimeline() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1514), 0.0f, 0.0f, juce::Colour (0xff0c0a0a), 0.0f, all.getBottom(), false));
        g.fillRoundedRectangle (all, 10.0f);
        const auto r = all.reduced (16.0f, 12.0f).withTrimmedBottom (12.0f);
        const float ms = proc.effectiveMs();
        const float span = juce::jlimit (600.0f, 4000.0f, ms * 7.5f);
        const auto r0 = r;
        auto tx = [&] (float t) { return r0.getX() + 36.0f + t / span * (r0.getWidth() - 36.0f); };
        const float midY = r.getCentreY();
        g.setColour (juce::Colour (0xff2c2422));
        g.drawHorizontalLine ((int) midY, r.getX(), r.getRight());
        g.setColour (juce::Colour (0xff7a6c68));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("IZQ", (int) r.getX(), (int) r.getY(), 30, 12, juce::Justification::centredLeft);
        g.drawText ("DER", (int) r.getX(), (int) r.getBottom() - 12, 30, 12, juce::Justification::centredLeft);
        const float stepMs = span > 2000.0f ? 500.0f : 250.0f;
        for (float t = stepMs; t < span; t += stepMs)
        {
            g.setColour (juce::Colour (0xff221c1b));
            g.drawVerticalLine ((int) tx (t), r.getY(), r.getBottom());
            g.setColour (juce::Colour (0xff6a5d5a));
            g.drawText (juce::String ((int) t) + " ms", (int) tx (t) - 24, (int) r.getBottom() + 1, 48, 12, juce::Justification::centred);
        }
        const float fb = proc.get ("fb") * 0.01f, groove = proc.get ("groove") * 0.01f;
        const int mode = (int) proc.get ("mode");
        const float hc = proc.get ("hc");
        const float dark = juce::jlimit (0.0f, 0.7f, 1.0f - hc / 20000.0f);
        auto hitAt = [&] (float t, float amp, int side)   // side: 0 izq, 1 der, 2 ambos
        {
            if (t > span || amp < 0.02f) return;
            const float h = (r.getHeight() * 0.5f - 6.0f) * juce::jmin (1.0f, 0.15f + 0.85f * amp);
            const juce::Colour c = accent.interpolatedWith (juce::Colour (0xff8a4a3a), dark * (1.0f - amp)).withAlpha (0.35f + 0.65f * amp);
            const float x = tx (t), wdt = 8.0f;
            g.setColour (c.withAlpha (juce::jmin (1.0f, c.getFloatAlpha() * (0.75f + 0.25f * glow))));
            if (side != 1) g.fillRoundedRectangle (x - wdt * 0.5f, midY - h, wdt, h, 2.0f);
            if (side != 0) g.fillRoundedRectangle (x - wdt * 0.5f, midY, wdt, h, 2.0f);
        };
        // golpe original
        g.setColour (juce::Colour (0xffeee6e2));
        g.fillRoundedRectangle (tx (0.0f), r.getY() + 2.0f, 4.0f, r.getHeight() - 4.0f, 2.0f);
        for (int k = 1; k <= 24; ++k)
        {
            const float a = std::pow (juce::jmax (0.001f, fb), (float) (k - 1));
            switch (mode)
            {
                case 1: hitAt (ms * (float) k, a, 0); hitAt (ms * (1.5f + 0.25f * groove) * (float) k, a, 1); break;
                case 2:
                {
                    const float per = ms + ms * (1.0f + 0.33f * groove);
                    hitAt (ms + per * (float) (k - 1), a, 0);
                    hitAt (ms + ms * (1.0f + 0.33f * groove) + per * (float) (k - 1), a * fb, 1);
                    break;
                }
                case 3:
                {
                    const float base = ms * 2.0f * (float) (k - 1), a2 = std::pow (juce::jmax (0.001f, fb * 0.8f), (float) (k - 1));
                    hitAt (base + ms, a2, 0); hitAt (base + ms * (1.5f + 0.2f * groove), a2 * 0.7f, 1); hitAt (base + ms * 2.0f, a2 * 0.5f, 2);
                    break;
                }
                default: hitAt (ms * (float) k, a, 2); break;
            }
        }
    }
private:
    void timerCallback() override
    {
        const float t = juce::jlimit (0.0f, 1.0f, proc.wetPk.load() * 3.0f);
        glow = t > glow ? t : glow * 0.92f;
        repaint();
    }
    PilloRebote& proc;
    juce::Colour accent;
    float glow = 0.0f;
};

// Pantallita con el tiempo real y el tempo
class TempoLcd : public juce::Component, private juce::Timer
{
public:
    TempoLcd (PilloRebote& p, juce::Colour a) : proc (p), col (a) { startTimerHz (10); }
    ~TempoLcd() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0b0909));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colour (0xff3a302e));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.2f);
        g.setColour (col);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText (juce::String (proc.effectiveMs(), 1) + " ms", getLocalBounds().withTrimmedBottom (getHeight() / 2 - 6), juce::Justification::centredBottom);
        g.setColour (col.withAlpha (0.7f));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (juce::String (hostBpm().load(), 1) + " BPM", getLocalBounds().withTrimmedTop (getHeight() / 2 + 4), juce::Justification::centredTop);
    }
private:
    void timerCallback() override { repaint(); }
    PilloRebote& proc;
    juce::Colour col;
};

class ReboteEditor : public juce::AudioProcessorEditor
{
public:
    explicit ReboteEditor (PilloRebote& p)
        : juce::AudioProcessorEditor (p), proc (p), timeline (p, ac),
          mix (p, "mix", "Mezcla", ac), time (p, "ms", "Tiempo (ms)", ac), fb (p, "fb", "Repeticiones", ac),
          lc (p, "lc", "Corte graves", ac), hc (p, "hc", "Corte agudos", ac),
          tmode (p, "tmode", ac), note (p, "note", ac),
          lcd (p, ac), groove (p, "groove", "Groove", ac), feel (p, "feel", "Feel", ac), mode (p, "mode", ac),
          sat (p, "sat", juce::String::fromUTF8 ("Saturaci\xc3\xb3n"), ac), inK (p, "in", "Entrada", ac), outK (p, "out", "Salida", ac),
          style (p, "style", ac)
    {
        setLookAndFeel (&look);
        tmode.rows = 1;
        mode.rows = 2;
        tapBtn.setButtonText ("TAP");
        tapBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2120));
        tapBtn.setColour (juce::TextButton::textColourOffId, ac);
        tapBtn.onClick = [this] { tap(); };
        for (auto* c : std::initializer_list<juce::Component*> { &timeline, &mix, &time, &fb, &lc, &hc, &tmode, &note, &lcd, &groove, &feel, &mode,
                                                                 &sat, &inK, &outK, &style, &tapBtn })
            addAndMakeVisible (c);
        setSize (1000, 640);
    }
    ~ReboteEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff2b2423), juce::Colour (0xff141010));
        g.setColour (juce::Colour (0xff463a38));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo: tres puntos que rebotan
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (ac.withAlpha (1.0f - 0.3f * (float) i));
            const float s = 10.0f - 2.5f * (float) i;
            g.fillEllipse (26.0f + 14.0f * (float) i, 38.0f - s - (i == 1 ? 6.0f : 0.0f), s, s);
        }
        g.setColour (juce::Colour (0xff9a8d8a));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 78, 18, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xfff3eceb));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("REBOTE", 78, 30, 200, 24, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff9a8d8a));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (juce::String::fromUTF8 ("DELAY ANAL\xc3\x93GICO"), getWidth() - 330, 30, 300, 20, juce::Justification::centredRight);

        auto plate = [&] (juce::Rectangle<int> r, const juce::String& t)
        {
            g.setColour (juce::Colour (0xff1c1716));
            g.fillRoundedRectangle (r.toFloat(), 14.0f);
            g.setColour (juce::Colour (0xff3c3230));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 14.0f, 1.4f);
            drawSectionTag (g, juce::Rectangle<int> (r.getCentreX() - 70, r.getY() - 13, 140, 26).toFloat(), t, ac);
        };
        plate (ecoR, "Eco");
        plate (tempoR, "Tempo");
        plate (colorR, "Color");
        g.setColour (juce::Colour (0xff8a7d7a));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("MODO", mode.getX(), mode.getY() - 16, mode.getWidth(), 14, juce::Justification::centred);
        g.drawText ("ESTILO", style.getX(), style.getY() - 16, style.getWidth(), 14, juce::Justification::centred);
        g.drawText ("NOTA", note.getX(), note.getY() - 16, note.getWidth(), 14, juce::Justification::centred);
    }

    void resized() override
    {
        timeline.setBounds (20, 70, getWidth() - 40, 150);
        ecoR   = { 20, 246, 440, 374 };
        tempoR = { 474, 246, 240, 374 };
        colorR = { 728, 246, 252, 374 };
        // ECO
        mix.setBounds (ecoR.getX() + 14, ecoR.getY() + 30, 100, 124);
        time.setBounds (ecoR.getCentreX() - 80, ecoR.getY() + 22, 160, 180);
        fb.setBounds (ecoR.getRight() - 114, ecoR.getY() + 30, 100, 124);
        tmode.setBounds (ecoR.getX() + 20, ecoR.getY() + 212, ecoR.getWidth() - 40, 32);
        note.setBounds (ecoR.getCentreX() - 70, ecoR.getY() + 272, 140, 40);
        lc.setBounds (ecoR.getX() + 24, ecoR.getY() + 244, 100, 124);
        hc.setBounds (ecoR.getRight() - 124, ecoR.getY() + 244, 100, 124);
        // TEMPO
        tapBtn.setBounds (tempoR.getX() + 20, tempoR.getY() + 28, 70, 56);
        lcd.setBounds (tempoR.getX() + 100, tempoR.getY() + 28, tempoR.getWidth() - 120, 56);
        groove.setBounds (tempoR.getX() + 14, tempoR.getY() + 100, 100, 124);
        feel.setBounds (tempoR.getRight() - 114, tempoR.getY() + 100, 100, 124);
        mode.setBounds (tempoR.getX() + 18, tempoR.getY() + 268, tempoR.getWidth() - 36, 72);
        // COLOR
        sat.setBounds (colorR.getCentreX() - 60, colorR.getY() + 22, 120, 140);
        inK.setBounds (colorR.getX() + 16, colorR.getY() + 168, 100, 112);
        outK.setBounds (colorR.getRight() - 116, colorR.getY() + 168, 100, 112);
        style.setBounds (colorR.getX() + 18, colorR.getY() + 306, colorR.getWidth() - 36, 44);
    }

private:
    void tap()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (! taps.empty() && now - taps.back() > 2500.0) taps.clear();
        taps.push_back (now);
        if (taps.size() > 5) taps.erase (taps.begin());
        if (taps.size() >= 2)
        {
            const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
            proc.setParam ("tmode", 0.0f);
            proc.setParam ("ms", (float) juce::jlimit (1.0, 2000.0, avg));
        }
    }

    PilloRebote& proc;
    const juce::Colour ac { 0xfff2665a };
    FaceLnF look;
    EchoTimeline timeline;
    FaceKnob mix, time, fb, lc, hc;
    PillRow tmode;
    LcdChoice note;
    TempoLcd lcd;
    FaceKnob groove, feel;
    PillRow mode;
    FaceKnob sat, inK, outK;
    LcdChoice style;
    juce::TextButton tapBtn;
    std::vector<double> taps;
    juce::Rectangle<int> ecoR, tempoR, colorR;
};
inline juce::AudioProcessorEditor* PilloRebote::createEditor() { return new ReboteEditor (*this); }
