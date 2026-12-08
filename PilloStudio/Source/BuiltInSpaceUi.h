#pragma once
// Interfaz de Pillo Espacio (se incluye dentro de namespace builtin desde BuiltInUi.h).
// En el centro, un escenario en perspectiva con la voz como una luz: mas atras = mas pequena y cerca del fondo,
// mas arriba = flota sobre el suelo (su sombra se queda abajo). Los anillos que salen son las reflexiones del espacio.
// A los lados, deslizadores de Profundidad (delante / atras) y Altura (arriba / abajo). Abajo, los tres espacios.

struct SpaceLnF : public FaceLnF
{
    juce::Colour accent { 0xff6fd3ff };
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override
    {
        const float cx = (float) x + (float) w * 0.5f;
        const juce::Rectangle<float> groove (cx - 3.0f, (float) y + 4.0f, 6.0f, (float) h - 8.0f);
        g.setColour (juce::Colour (0xff0e0f12));
        g.fillRoundedRectangle (groove, 3.0f);
        g.setColour (juce::Colour (0xff3a3d44));
        g.drawRoundedRectangle (groove, 3.0f, 1.0f);
        // relleno desde el centro hasta el valor
        const float mid = groove.getCentreY();
        g.setColour (accent.withAlpha (0.9f));
        g.fillRoundedRectangle (juce::Rectangle<float> (groove.getX() + 1.0f, juce::jmin (mid, pos), 4.0f, std::abs (pos - mid)), 2.0f);
        g.setColour (juce::Colour (0xff5a5e66));
        g.drawHorizontalLine ((int) mid, cx - 10.0f, cx + 10.0f);
        // tirador
        const juce::Rectangle<float> th (cx - 14.0f, pos - 11.0f, 28.0f, 22.0f);
        g.setColour (juce::Colour (0x66000000));
        g.fillRoundedRectangle (th.translated (0.0f, 2.0f), 6.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff50545c), th.getX(), th.getY(), juce::Colour (0xff23252a), th.getX(), th.getBottom(), false));
        g.fillRoundedRectangle (th, 6.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (th.withSizeKeepingCentre (14.0f, 2.5f), 1.2f);
    }
};

class SpaceStage : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    SpaceStage (PilloEspacio& p, juce::Colour a) : proc (p), accent (a) { startTimerHz (40); setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    ~SpaceStage() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1d24), r.getCentreX(), r.getHeight() * 0.35f,
                                                 juce::Colour (0xff07080a), r.getX(), r.getBottom(), true));
        g.fillRoundedRectangle (r, 12.0f);

        // escenario en perspectiva: horizonte, pared del fondo y lineas del suelo
        const float hz = r.getY() + r.getHeight() * 0.36f;
        const float vx = r.getCentreX();
        const juce::Rectangle<float> wall (r.getWidth() * 0.3f, r.getHeight() * 0.1f, r.getWidth() * 0.4f, hz - r.getHeight() * 0.1f);
        g.setColour (juce::Colour (0x22ffffff));
        g.drawRect (wall, 1.0f);
        const int dim = juce::jlimit (0, 2, (int) proc.get ("dim"));
        g.setColour (accent.withAlpha (0.14f));
        for (int i = 0; i <= 10; ++i)
        {
            const float t = (float) i / 10.0f;
            const float xb = r.getX() + t * r.getWidth();
            const float xt = wall.getX() + t * wall.getWidth();
            g.drawLine (xt, hz, xb, r.getBottom(), 1.0f);
        }
        for (int i = 1; i <= 7; ++i)
        {
            const float t = std::pow ((float) i / 7.0f, 1.8f);
            const float y = hz + t * (r.getBottom() - hz);
            const float half = (wall.getWidth() * 0.5f) + t * (r.getWidth() * 0.5f - wall.getWidth() * 0.5f);
            g.drawLine (vx - half, y, vx + half, y, 1.0f);
        }
        // paredes laterales (mas abiertas cuanto mas grande el espacio)
        g.setColour (juce::Colour (0x18ffffff));
        g.drawLine (wall.getX(), wall.getY(), r.getX(), r.getY() + r.getHeight() * (0.02f - 0.01f * (float) dim), 1.0f);
        g.drawLine (wall.getRight(), wall.getY(), r.getRight(), r.getY() + r.getHeight() * (0.02f - 0.01f * (float) dim), 1.0f);

        // posicion de la voz
        const float d = proc.get ("depth") * 0.01f, h = proc.get ("height") * 0.01f;
        const float near = (d + 1.0f) * 0.5f;                     // 0 = al fondo, 1 = delante
        const float floorY = hz + std::pow (near, 1.5f) * (r.getBottom() - hz - 30.0f) + 8.0f;
        const float scale = 0.35f + 0.9f * near;
        const float lift = (h + 1.0f) * 0.5f * (floorY - r.getY() - 40.0f) * 0.6f * scale + 14.0f * scale;
        const float ox = vx, oy = floorY - lift;
        const float R = 26.0f * scale * (1.0f + 0.35f * glow);

        // sombra en el suelo
        g.setColour (juce::Colour (0x66000000));
        g.fillEllipse (ox - R * 1.3f, floorY - R * 0.22f, R * 2.6f, R * 0.44f);
        g.setColour (accent.withAlpha (0.15f));
        g.drawLine (ox, oy + R, ox, floorY, 1.0f);

        // anillos de reflexiones
        static const float speed[3] = { 1.6f, 1.0f, 0.6f };
        static const int rings[3] = { 3, 4, 5 };
        const float erAmt = juce::jlimit (0.1f, 1.0f, 0.35f + 0.65f * juce::jmax (0.0f, -d));
        for (int k = 0; k < rings[dim]; ++k)
        {
            const float t = std::fmod (phase * speed[dim] + (float) k / (float) rings[dim], 1.0f);
            const float rr = R * (1.2f + t * (2.4f + 1.2f * (float) dim));
            g.setColour (accent.withAlpha ((1.0f - t) * 0.45f * erAmt * (0.4f + glow)));
            g.drawEllipse (ox - rr, oy - rr * 0.82f, rr * 2.0f, rr * 1.64f, 1.4f);
        }

        // halo y nucleo de luz
        juce::ColourGradient halo (accent.withAlpha (0.55f), ox, oy, accent.withAlpha (0.0f), ox + R * 3.2f, oy, true);
        g.setGradientFill (halo);
        g.fillEllipse (ox - R * 3.2f, oy - R * 3.2f, R * 6.4f, R * 6.4f);
        juce::ColourGradient core (juce::Colours::white, ox - R * 0.3f, oy - R * 0.3f, accent, ox + R, oy + R, true);
        g.setGradientFill (core);
        g.fillEllipse (ox - R, oy - R, R * 2.0f, R * 2.0f);

        // texto de la posicion
        g.setColour (juce::Colour (0xffb8c2cc));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        juce::String t;
        if (auto* p = proc.apvts.getParameter ("depth")) t << p->getCurrentValueAsText();
        t << "   |   ";
        if (auto* p = proc.apvts.getParameter ("height")) t << p->getCurrentValueAsText();
        g.drawText (t, getLocalBounds().removeFromBottom (28), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override { startD = proc.get ("depth"); startH = proc.get ("height"); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        // arriba/abajo = mas atras/mas delante; izquierda/derecha = mas abajo/mas arriba
        proc.setParam ("depth", juce::jlimit (-100.0f, 100.0f, startD + (float) e.getDistanceFromDragStartY() * 0.6f));
        proc.setParam ("height", juce::jlimit (-100.0f, 100.0f, startH + (float) e.getDistanceFromDragStartX() * 0.6f));
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { proc.setParam ("depth", 0.0f); proc.setParam ("height", 0.0f); }

private:
    void timerCallback() override
    {
        phase = std::fmod (phase + 0.012f, 1.0f);
        const float l = juce::jlimit (0.0f, 1.0f, proc.level.load() * 2.0f);
        glow = l > glow ? glow + (l - glow) * 0.5f : glow * 0.9f;
        repaint();
    }
    PilloEspacio& proc;
    juce::Colour accent;
    float phase = 0.0f, glow = 0.0f, startD = 0.0f, startH = 0.0f;
};

class EspacioEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EspacioEditor (PilloEspacio& p)
        : juce::AudioProcessorEditor (p), proc (p), stage (p, ac), mix (p, "mix", "Mezcla", ac)
    {
        look.accent = ac;
        setLookAndFeel (&look);
        for (auto* s : { &depth, &height })
        {
            s->setSliderStyle (juce::Slider::LinearVertical);
            s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s->setLookAndFeel (&look);
            addAndMakeVisible (s);
        }
        depthAtt = std::make_unique<APVTS::SliderAttachment> (p.apvts, "depth", depth);
        heightAtt = std::make_unique<APVTS::SliderAttachment> (p.apvts, "height", height);
        depth.setDoubleClickReturnValue (true, 0.0);
        height.setDoubleClickReturnValue (true, 0.0);
        static const char* names[3] = { "Cuarto", "Estudio", "Sala" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = dims.add (new juce::TextButton (juce::String (names[i]).toUpperCase()));
            b->setClickingTogglesState (false);
            b->onClick = [this, i] { proc.setParam ("dim", (float) i); updateDims(); };
            b->setLookAndFeel (&pill);
            addAndMakeVisible (b);
        }
        pill.accent = ac;
        addAndMakeVisible (stage);
        addAndMakeVisible (mix);
        stage.setTooltip (juce::String::fromUTF8 ("Arrastra la luz: arriba/abajo = atr\xc3\xa1s/delante, izquierda/derecha = abajo/arriba. Doble clic = centro."));
        setSize (820, 640);
        updateDims();
        startTimerHz (10);
    }
    ~EspacioEditor() override
    {
        stopTimer();
        for (auto* b : dims) b->setLookAndFeel (nullptr);
        depth.setLookAndFeel (nullptr); height.setLookAndFeel (nullptr);
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff23262c), juce::Colour (0xff121317));
        g.setColour (juce::Colour (0xff3a3e46));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo: tres arcos como ondas que se alejan
        const float lx = 36.0f, ly = 38.0f;
        for (int i = 0; i < 3; ++i)
        {
            juce::Path a;
            a.addCentredArc (lx, ly, 6.0f + 5.0f * (float) i, 6.0f + 5.0f * (float) i, 0.0f, -0.9f, 0.9f, true);
            g.setColour (ac.withAlpha (1.0f - 0.28f * (float) i));
            g.strokePath (a, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (juce::Colour (0xff8a919c));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 60, 22, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffe8ecf1));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("ESPACIO", 60, 34, 220, 26, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8a919c));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText ("PROFUNDIDAD Y ALTURA DE LA VOZ", getWidth() - 340, 34, 310, 20, juce::Justification::centredRight);

        // rotulos de los deslizadores
        auto label = [&] (const juce::String& t, int cx, int y)
        {
            g.setColour (ac);
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (t, cx - 50, y, 100, 16, juce::Justification::centred);
        };
        label ("DELANTE", depth.getBounds().getCentreX(), depth.getY() - 22);
        label (juce::String::fromUTF8 ("ATR\xc3\x81S"), depth.getBounds().getCentreX(), depth.getBottom() + 6);
        label ("ARRIBA", height.getBounds().getCentreX(), height.getY() - 22);
        label ("ABAJO", height.getBounds().getCentreX(), height.getBottom() + 6);
    }

    void resized() override
    {
        stage.setBounds (130, 86, 560, 420);
        depth.setBounds (52, 110, 44, 372);
        height.setBounds (getWidth() - 96, 110, 44, 372);
        const int bw = 150, gap = 18, total = 3 * bw + 2 * gap;
        int x = (getWidth() - total) / 2;
        for (auto* b : dims) { b->setBounds (x, 548, bw, 38); x += bw + gap; }
        mix.setBounds (getWidth() - 110, 522, 84, 100);
    }

private:
    struct PillLnF : public juce::LookAndFeel_V4
    {
        juce::Colour accent;
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
            const bool on = b.getToggleState();
            g.setColour (on ? juce::Colour (0xff1d2a30) : juce::Colour (over ? 0xff2a2d33 : 0xff1c1e23));
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (on ? accent : juce::Colour (0xff3e424a));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, on ? 2.0f : 1.2f);
        }
        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setColour (b.getToggleState() ? accent : juce::Colour (0xff9aa1ab));
            g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
        }
    };

    void updateDims()
    {
        const int d = juce::jlimit (0, 2, (int) proc.get ("dim"));
        for (int i = 0; i < dims.size(); ++i) dims[i]->setToggleState (i == d, juce::dontSendNotification);
    }
    void timerCallback() override { updateDims(); }

    PilloEspacio& proc;
    const juce::Colour ac { 0xff6fd3ff };
    SpaceLnF look;
    PillLnF pill;
    SpaceStage stage;
    juce::Slider depth, height;
    std::unique_ptr<APVTS::SliderAttachment> depthAtt, heightAtt;
    juce::OwnedArray<juce::TextButton> dims;
    FaceKnob mix;
};
inline juce::AudioProcessorEditor* PilloEspacio::createEditor() { return new EspacioEditor (*this); }
