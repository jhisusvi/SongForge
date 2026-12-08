#pragma once
// Interfaz de Pillo Valvula (se incluye dentro de namespace builtin desde BuiltInUi.h, despues de BuiltInVoice2Ui.h).
// Arriba: chasis con valvulas encendidas y el medidor de reduccion de ganancia con aguja.
// Abajo: placa con las perillas, con el mismo estilo de las placas de la cadena de voz 2.

class ValvulaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ValvulaEditor (PilloValvula& p)
        : juce::AudioProcessorEditor (p), proc (p),
          atk (p, "atk", "Ataque", ac), rel (p, "rel", "Liberacion", ac), body (p, "body", "Graves", ac),
          hpf (p, "hpf", "Filtro", ac), tube (p, "tube", "Valvula", ac),
          in (p, "in", "Entrada", ac), thr (p, "thr", "Umbral", ac), gain (p, "gain", "Ganancia", ac), mix (p, "mix", "Mezcla", ac),
          autoG (p, "auto", "Auto ganancia", ac), power (p, "on", "Activo", ac)
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &atk, &rel, &body, &hpf, &tube, &in, &thr, &gain, &mix, &autoG, &power })
            addAndMakeVisible (c);
        setSize (980, 650);
        startTimerHz (40);
    }
    ~ValvulaEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff302b27), juce::Colour (0xff191715));
        g.setColour (juce::Colour (0xff47403a));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);

        // chasis de arriba
        const juce::Rectangle<float> bay (24.0f, 22.0f, (float) getWidth() - 48.0f, 290.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0d0c0b), 0.0f, bay.getY(), juce::Colour (0xff221e1b), 0.0f, bay.getBottom(), false));
        g.fillRoundedRectangle (bay, 10.0f);
        g.setColour (juce::Colour (0xff050505));
        g.drawRoundedRectangle (bay, 10.0f, 2.0f);

        const float glow = 0.35f + 0.65f * proc.get ("tube") / 10.0f * (proc.get ("on") > 0.5f ? 1.0f : 0.0f);
        drawTube (g, { 70.0f, 70.0f, 70.0f, 200.0f }, glow);
        drawTube (g, { 170.0f, 96.0f, 56.0f, 174.0f }, glow * 0.85f);
        drawTube (g, { (float) getWidth() - 140.0f, 70.0f, 70.0f, 200.0f }, glow);
        drawTube (g, { (float) getWidth() - 226.0f, 96.0f, 56.0f, 174.0f }, glow * 0.85f);

        drawMeter (g, { 290.0f, 38.0f, 400.0f, 258.0f });

        // borde entre chasis y placa
        g.setColour (juce::Colour (0xff5a524b));
        g.fillRect (24.0f, 322.0f, (float) getWidth() - 48.0f, 3.0f);

        // titulo en el centro de la placa
        const juce::Rectangle<int> t (390, 470, 200, 140);
        g.setColour (juce::Colour (0xffcfc6bc));
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText ("P I L L O", t.withHeight (24), juce::Justification::centred);
        g.setColour (ac);
        g.setFont (juce::FontOptions (40.0f, juce::Font::bold));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("V\xc3\x81LVULA")), t.withY (494).withHeight (48), juce::Justification::centred);
        g.setColour (juce::Colour (0xff9a9188));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("COMPRESOR DE V\xc3\x81LVULA")), t.withY (544).withHeight (16), juce::Justification::centred);

        // marcas lento / rapido en ataque y liberacion
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.setColour (juce::Colour (0xff8e857c));
        for (auto* k : { &atk, &rel })
        {
            const auto b = k->getBounds();
            g.drawText ("LENTO", b.getX() - 44, b.getY() + 72, 44, 12, juce::Justification::centredRight);
            g.drawText (juce::String (juce::CharPointer_UTF8 ("R\xc3\x81PIDO")), b.getRight(), b.getY() + 72, 50, 12, juce::Justification::centredLeft);
        }

        drawSectionTag (g, { 40.0f, 340.0f, 150.0f, 26.0f }, "Tiempos", ac);
        drawSectionTag (g, { 40.0f, 448.0f, 150.0f, 26.0f }, "Nivel", ac);
    }

    void resized() override
    {
        atk.setBounds  (220, 340, 90, 118);
        rel.setBounds  (390, 340, 90, 118);
        body.setBounds (530, 340, 90, 118);
        hpf.setBounds  (630, 340, 90, 118);
        tube.setBounds (730, 340, 90, 118);
        power.setBounds (845, 382, 120, 28);

        in.setBounds   (40, 480, 130, 128);
        autoG.setBounds (44, 610, 150, 26);
        thr.setBounds  (200, 470, 150, 170);
        gain.setBounds (620, 470, 150, 170);
        mix.setBounds  (800, 480, 140, 160);
    }

private:
    void timerCallback() override
    {
        // aguja con algo de inercia, como un medidor de verdad
        const float target = proc.grDb.load();
        const float k = target > needle ? 0.45f : 0.18f;
        needle += (target - needle) * k;
        repaint (24, 22, getWidth() - 48, 292);
    }

    // posicion 0..1 en la escala (0 = izquierda, 20 dB; 1 = derecha, 0 dB)
    static float scalePos (float db)
    {
        return 1.0f - std::pow (juce::jlimit (0.0f, 20.0f, db) / 20.0f, 0.62f);
    }

    void drawMeter (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        // marco
        g.setColour (juce::Colour (0xff2a2724));
        g.fillRoundedRectangle (r, 16.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4540), r.getX(), r.getY(), juce::Colour (0xff141210), r.getX(), r.getBottom(), false));
        g.drawRoundedRectangle (r.reduced (1.0f), 16.0f, 3.0f);

        // cara iluminada
        const auto face = r.reduced (22.0f, 20.0f).withTrimmedBottom (46.0f);
        const bool on = proc.get ("on") > 0.5f;
        g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xfff6dcaa) : juce::Colour (0xffb8ab98), face.getCentreX(), face.getY() + face.getHeight() * 0.35f,
                                                 on ? juce::Colour (0xffc98a3e) : juce::Colour (0xff7d7062), face.getX(), face.getBottom(), true));
        g.fillRoundedRectangle (face, 10.0f);

        const float cx = face.getCentreX(), cy = face.getBottom() + 70.0f;
        const float R = face.getHeight() + 40.0f;
        const float half = juce::degreesToRadians (44.0f);
        auto angleOf = [half] (float p) { return -half + p * 2.0f * half; };

        // arco de escala y zona de mucha compresion
        juce::Path arc;
        arc.addCentredArc (cx, cy, R - 26.0f, R - 26.0f, 0.0f, -half, half, true);
        g.setColour (juce::Colour (0xff3a2a1c));
        g.strokePath (arc, juce::PathStrokeType (2.0f));
        juce::Path hot;
        hot.addCentredArc (cx, cy, R - 22.0f, R - 22.0f, 0.0f, -half, angleOf (scalePos (10.0f)), true);
        g.setColour (juce::Colour (0xffb0462a));
        g.strokePath (hot, juce::PathStrokeType (5.0f));

        const float marks[] = { 20.0f, 15.0f, 10.0f, 7.0f, 5.0f, 3.0f, 2.0f, 1.0f, 0.0f };
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        for (float m : marks)
        {
            const float a = angleOf (scalePos (m));
            const float sx = std::sin (a), sy = -std::cos (a);
            g.setColour (juce::Colour (0xff2a1d12));
            g.drawLine (cx + sx * (R - 30.0f), cy + sy * (R - 30.0f), cx + sx * (R - 18.0f), cy + sy * (R - 18.0f), 2.0f);
            g.drawText (juce::String ((int) m), (int) (cx + sx * (R - 4.0f)) - 14, (int) (cy + sy * (R - 4.0f)) - 8, 28, 16, juce::Justification::centred);
        }
        g.setColour (juce::Colour (0xff3a2a1c));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("REDUCCI\xc3\x93N  dB")), face.withTrimmedTop (face.getHeight() * 0.64f).withHeight (18.0f).toNearestInt(), juce::Justification::centred);

        // aguja
        const float a = angleOf (scalePos (needle));
        const float sx = std::sin (a), sy = -std::cos (a);
        g.saveState();
        g.reduceClipRegion (face.toNearestInt());
        g.setColour (juce::Colour (0x33000000));
        g.drawLine (cx + 3.0f, cy + 3.0f, cx + sx * (R - 20.0f) + 3.0f, cy + sy * (R - 20.0f) + 3.0f, 2.4f);
        g.setColour (juce::Colour (0xff1a1410));
        g.drawLine (cx, cy, cx + sx * (R - 20.0f), cy + sy * (R - 20.0f), 2.2f);
        g.restoreState();

        // brillo del cristal
        juce::Path shine;
        shine.addRoundedRectangle (face.getX() + 8.0f, face.getY() + 6.0f, face.getWidth() - 16.0f, face.getHeight() * 0.32f, 8.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x40ffffff), 0.0f, face.getY(), juce::Colour (0x00ffffff), 0.0f, face.getY() + face.getHeight() * 0.34f, false));
        g.fillPath (shine);

        // tapa de abajo con la lectura
        const auto lip = juce::Rectangle<float> (r.getX() + 22.0f, face.getBottom() + 6.0f, r.getWidth() - 44.0f, 34.0f);
        g.setColour (juce::Colour (0xff121110));
        g.fillRoundedRectangle (lip, 6.0f);
        g.setColour (ac);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText ("-" + juce::String (needle, 1) + " dB", lip.toNearestInt(), juce::Justification::centred);
    }

    static void drawTube (juce::Graphics& g, juce::Rectangle<float> r, float glow)
    {
        // zocalo
        const auto base = r.removeFromBottom (r.getHeight() * 0.18f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3632), base.getX(), base.getY(), juce::Colour (0xff0e0d0c), base.getX(), base.getBottom(), false));
        g.fillRoundedRectangle (base, 4.0f);

        // brillo del filamento
        const float fx = r.getCentreX(), fy = r.getY() + r.getHeight() * 0.62f;
        juce::ColourGradient hal (juce::Colour::fromFloatRGBA (1.0f, 0.55f, 0.15f, 0.55f * glow), fx, fy,
                                  juce::Colour::fromFloatRGBA (1.0f, 0.45f, 0.1f, 0.0f), fx + r.getWidth() * 1.1f, fy, true);
        g.setGradientFill (hal);
        g.fillEllipse (fx - r.getWidth() * 1.1f, fy - r.getWidth() * 1.1f, r.getWidth() * 2.2f, r.getWidth() * 2.2f);

        // cristal
        juce::Path glass;
        glass.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), r.getWidth() * 0.5f, r.getWidth() * 0.5f, true, true, false, false);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x30d8d0c4), r.getX(), r.getY(), juce::Colour (0x18806a50), r.getRight(), r.getY(), false));
        g.fillPath (glass);

        // placa interior
        const auto plate = juce::Rectangle<float> (r.getX() + r.getWidth() * 0.28f, r.getY() + r.getHeight() * 0.3f, r.getWidth() * 0.44f, r.getHeight() * 0.55f);
        g.setColour (juce::Colour (0xff3b3733));
        g.fillRect (plate);
        g.setColour (juce::Colour::fromFloatRGBA (1.0f, 0.6f, 0.2f, 0.9f * glow));
        g.fillRect (plate.withSizeKeepingCentre (2.5f, plate.getHeight() * 0.7f));

        // reflejos del cristal
        g.setColour (juce::Colour (0x45ffffff));
        g.fillRoundedRectangle (r.getX() + r.getWidth() * 0.16f, r.getY() + r.getWidth() * 0.4f, 3.0f, r.getHeight() * 0.55f, 1.5f);
        g.setColour (juce::Colour (0x40ffffff));
        g.strokePath (glass, juce::PathStrokeType (1.2f));
    }

    PilloValvula& proc;
    const juce::Colour ac { 0xfff0a548 };
    FaceLnF look;
    FaceKnob atk, rel, body, hpf, tube, in, thr, gain, mix;
    FaceToggle autoG, power;
    float needle = 0.0f;
};
inline juce::AudioProcessorEditor* PilloValvula::createEditor() { return new ValvulaEditor (*this); }
