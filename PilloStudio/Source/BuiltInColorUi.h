#pragma once
// Interfaz de Pillo Color (se incluye dentro de namespace builtin desde BuiltInUi.h).
// Curva con 5 puntos de colores (arrastrar = frecuencia y dB, rueda = ancho, doble clic = 0 dB),
// tabla con los valores de cada banda (arrastra los numeros arriba/abajo) y su color y zona.

namespace colorui
{
    inline juce::Colour band (int b)
    {
        static const juce::uint32 c[5] = { 0xffe9795a, 0xffe6a04e, 0xffd9d06a, 0xff6ed3a0, 0xff6fc8ff };
        return juce::Colour (c[juce::jlimit (0, 4, b)]);
    }

    inline std::complex<double> resp (const juce::IIRCoefficients& c, double f, double sr)
    {
        const double w = 2.0 * 3.14159265358979 * f / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto num = (double) c.coefficients[0] + (double) c.coefficients[1] * z1 + (double) c.coefficients[2] * z2;
        const auto den = 1.0 + (double) c.coefficients[3] * z1 + (double) c.coefficients[4] * z2;
        return num / den;
    }

    // icono de la forma de la banda (estante bajo, campana, estante alto)
    inline void drawShape (juce::Graphics& g, juce::Rectangle<float> r, int b, juce::Colour c)
    {
        juce::Path p;
        const float y0 = r.getBottom() - 3.0f, y1 = r.getY() + 3.0f;
        if (b == 0)      { p.startNewSubPath (r.getX(), y1); p.lineTo (r.getCentreX() - 3.0f, y1); p.quadraticTo (r.getCentreX() + 3.0f, y0, r.getRight(), y0); }
        else if (b == 4) { p.startNewSubPath (r.getX(), y0); p.quadraticTo (r.getCentreX() - 3.0f, y0, r.getCentreX() + 3.0f, y1); p.lineTo (r.getRight(), y1); }
        else             { p.startNewSubPath (r.getX(), y0); p.cubicTo (r.getCentreX() - 4.0f, y0, r.getCentreX() - 4.0f, y1, r.getCentreX(), y1);
                           p.cubicTo (r.getCentreX() + 4.0f, y1, r.getCentreX() + 4.0f, y0, r.getRight(), y0); }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

// Numero que se cambia arrastrando arriba/abajo (o con la rueda); doble clic = valor por defecto
class ValueDrag : public juce::Component
{
public:
    ValueDrag (Base& b, const char* id, juce::Colour c) : col (c)
    {
        param = b.apvts.getParameter (id);
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }
    std::function<void()> onTouch;
    bool highlighted = false;
    void paint (juce::Graphics& g) override
    {
        if (param == nullptr) return;
        g.setColour (highlighted ? col : juce::Colour (0xffc9cfd6));
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (param->getCurrentValueAsText(), getLocalBounds(), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { if (param) { start = param->getValue(); pa->beginGesture(); } if (onTouch) onTouch(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (param == nullptr) return;
        const float k = e.mods.isShiftDown() ? 0.0008f : 0.004f;
        pa->setValueAsPartOfGesture (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() * k)));
    }
    void mouseUp (const juce::MouseEvent&) override { if (param) pa->endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (param) pa->setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (param) pa->setValueAsCompleteGesture (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, param->getValue() + (w.deltaY > 0 ? 0.01f : -0.01f))));
    }
private:
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    juce::Colour col;
    float start = 0.0f;
};

class ColorCurve : public juce::Component, private juce::Timer
{
public:
    explicit ColorCurve (PilloColor& p) : proc (p) { startTimerHz (30); }
    ~ColorCurve() override { stopTimer(); }
    std::function<void (int)> onSelect;
    int selected = 1;

    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (34.0f, 14.0f).withTrimmedBottom (16.0f); }
    float fx (float f) const { const auto r = plot(); return r.getX() + r.getWidth() * (std::log10 (f / 20.0f) / 3.0f); }
    float xf (float x) const { const auto r = plot(); return 20.0f * std::pow (10.0f, 3.0f * juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
    float gy (float db) const { const auto r = plot(); return r.getCentreY() - db / 15.0f * r.getHeight() * 0.5f; }
    float yg (float y) const { const auto r = plot(); return juce::jlimit (-12.0f, 12.0f, (r.getCentreY() - y) / (r.getHeight() * 0.5f) * 15.0f); }
    float val (int b, const char* base) const { return proc.get (PilloColor::pid (base, b)); }
    void setVal (int b, const char* base, float v) { proc.setParam (PilloColor::pid (base, b), v); }

    void paint (juce::Graphics& g) override
    {
        const auto r = plot();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff15171c), 0.0f, 0.0f, juce::Colour (0xff0b0c0f), 0.0f, (float) getHeight(), false));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        g.setFont (juce::FontOptions (10.5f));
        for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
        {
            g.setColour (db == 0.0f ? juce::Colour (0xff3e444c) : juce::Colour (0xff20242a));
            g.drawHorizontalLine ((int) gy (db), r.getX(), r.getRight());
            g.setColour (juce::Colour (0xff6f7884));
            g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), 2, (int) gy (db) - 7, 28, 14, juce::Justification::centredRight);
        }
        for (float f : { 30.0f, 50.0f, 100.0f, 200.0f, 300.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            g.setColour (juce::Colour (0xff20242a));
            g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
            g.setColour (juce::Colour (0xff6f7884));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) fx (f) - 18, (int) r.getBottom() + 2, 36, 13, juce::Justification::centred);
        }

        // respuesta (modelo lineal: entrada + suma de lo que anade o quita cada banda)
        const double sr = 96000.0;
        juce::IIRCoefficients cs[PilloColor::nb];
        float amt[PilloColor::nb];
        for (int b = 0; b < PilloColor::nb; ++b)
        {
            cs[b] = PilloColor::bandCoeffs (b, val (b, "f"), val (b, "q"), sr);
            amt[b] = juce::Decibels::decibelsToGain (val (b, "g")) - 1.0f;
        }
        juce::Path curve, fill;
        const int steps = (int) r.getWidth();
        std::vector<float> ys ((size_t) steps + 1);
        for (int i = 0; i <= steps; ++i)
        {
            const double f = (double) xf (r.getX() + (float) i);
            std::complex<double> h (1.0, 0.0);
            for (int b = 0; b < PilloColor::nb; ++b) h += (double) amt[b] * colorui::resp (cs[b], f, sr);
            const float db = (float) juce::jlimit (-15.0, 15.0, 20.0 * std::log10 (std::max (1.0e-6, std::abs (h))));
            ys[(size_t) i] = juce::jlimit (r.getY(), r.getBottom(), gy (db));
        }
        fill.startNewSubPath (r.getX(), gy (0.0f));
        for (int i = 0; i <= steps; ++i)
        {
            const float x = r.getX() + (float) i;
            if (i == 0) curve.startNewSubPath (x, ys[0]); else curve.lineTo (x, ys[(size_t) i]);
            fill.lineTo (x, ys[(size_t) i]);
        }
        fill.lineTo (r.getRight(), gy (0.0f));
        fill.closeSubPath();
        // relleno con los colores de las bandas de izquierda a derecha
        juce::ColourGradient grad (colorui::band (0).withAlpha (0.45f), r.getX(), 0.0f, colorui::band (4).withAlpha (0.45f), r.getRight(), 0.0f, false);
        for (int b = 1; b < 4; ++b) grad.addColour ((fx (val (b, "f")) - r.getX()) / r.getWidth(), colorui::band (b).withAlpha (0.45f));
        g.setGradientFill (grad);
        g.fillPath (fill);
        juce::ColourGradient line (grad);
        for (int k = 0; k < line.getNumColours(); ++k) line.setColour (k, line.getColour (k).withAlpha (1.0f));
        g.setGradientFill (line);
        g.strokePath (curve, juce::PathStrokeType (2.2f));

        // puntos
        for (int b = 0; b < PilloColor::nb; ++b)
        {
            const float x = fx (val (b, "f")), y = gy (val (b, "g"));
            const float rr = b == selected ? 9.0f : 7.0f;
            if (b == selected)
            {
                g.setColour (colorui::band (b).withAlpha (0.25f));
                g.fillEllipse (x - 16.0f, y - 16.0f, 32.0f, 32.0f);
            }
            g.setColour (colorui::band (b));
            g.fillEllipse (x - rr, y - rr, rr * 2.0f, rr * 2.0f);
            g.setColour (juce::Colour (0xff0b0c0f));
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (juce::String (b + 1), (int) (x - rr), (int) (y - rr), (int) (rr * 2.0f), (int) (rr * 2.0f), juce::Justification::centred);
        }
    }

    int hit (juce::Point<float> p) const
    {
        int best = -1; float bd = 16.0f;
        for (int b = 0; b < PilloColor::nb; ++b)
        {
            const float d = p.getDistanceFrom ({ fx (val (b, "f")), gy (val (b, "g")) });
            if (d < bd) { bd = d; best = b; }
        }
        return best;
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = hit (e.position);
        if (drag >= 0) { selected = drag; if (onSelect) onSelect (drag); }
        if (e.getNumberOfClicks() > 1 && drag >= 0) setVal (drag, "g", 0.0f);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        auto* pf = proc.apvts.getParameter (PilloColor::pid ("f", drag));
        const auto rng = pf->getNormalisableRange();
        setVal (drag, "f", juce::jlimit (rng.start, rng.end, xf (e.position.x)));
        setVal (drag, "g", std::round (yg (e.position.y) * 10.0f) / 10.0f);
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        int b = hit (e.position);
        if (b < 0) b = selected;
        setVal (b, "q", juce::jlimit (0.3f, 4.0f, val (b, "q") * (w.deltaY > 0 ? 1.12f : 0.89f)));
    }

private:
    void timerCallback() override { repaint(); }
    PilloColor& proc;
    int drag = -1;
};

class ColorEditor : public juce::AudioProcessorEditor
{
public:
    explicit ColorEditor (PilloColor& p)
        : juce::AudioProcessorEditor (p), proc (p), curve (p),
          inK (p, "in", "Entrada", ac), outK (p, "out", "Salida", ac), mixK (p, "mix", "Mezcla", ac), mode (p, "mode", ac)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (curve);
        curve.onSelect = [this] (int b) { select (b); };
        for (int b = 0; b < PilloColor::nb; ++b)
        {
            const auto c = colorui::band (b);
            for (const char* base : { "f", "g", "q" })
            {
                auto* v = values.add (new ValueDrag (p, PilloColor::pid (base, b), c));
                v->onTouch = [this, b] { select (b); };
                addAndMakeVisible (v);
            }
            addAndMakeVisible (types.add (new LcdChoice (p, PilloColor::pid ("t", b), c)));
            addAndMakeVisible (zones.add (new LcdChoice (p, PilloColor::pid ("s", b), c)));
        }
        for (auto* c : std::initializer_list<juce::Component*> { &inK, &outK, &mixK, &mode }) addAndMakeVisible (c);
        setSize (980, 640);
        select (1);
    }
    ~ColorEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff25272c), juce::Colour (0xff121316));
        g.setColour (juce::Colour (0xff3a3d44));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo: cinco barras de colores
        for (int b = 0; b < 5; ++b)
        {
            const float hgt = 10.0f + 4.0f * (float) (b == 2 ? 3 : b == 1 || b == 3 ? 2 : 1);
            g.setColour (colorui::band (b));
            g.fillRoundedRectangle (24.0f + (float) b * 7.0f, 46.0f - hgt, 5.0f, hgt, 2.0f);
        }
        g.setColour (juce::Colour (0xff8a919c));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 70, 18, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffeef0f3));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("COLOR", 70, 30, 200, 24, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8a919c));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (juce::String::fromUTF8 ("EQ DE ARM\xc3\x93NICOS"), getWidth() - 330, 30, 300, 20, juce::Justification::centredRight);

        // iconos de forma encima de cada columna y cabecera de la tabla
        const auto tbl = table();
        const float cw = (float) tbl.getWidth() / 5.0f;
        for (int b = 0; b < 5; ++b)
        {
            const auto col = juce::Rectangle<float> ((float) tbl.getX() + cw * (float) b, (float) tbl.getY(), cw, (float) tbl.getHeight()).reduced (5.0f, 0.0f);
            g.setColour (b == sel ? colorui::band (b).withAlpha (0.14f) : juce::Colour (0xff1a1c21));
            g.fillRoundedRectangle (col, 8.0f);
            g.setColour (b == sel ? colorui::band (b).withAlpha (0.8f) : juce::Colour (0xff2e3138));
            g.drawRoundedRectangle (col, 8.0f, b == sel ? 1.6f : 1.0f);
            colorui::drawShape (g, juce::Rectangle<float> (col.getCentreX() - 16.0f, col.getY() + 8.0f, 32.0f, 16.0f), b, colorui::band (b));
        }
        g.setColour (juce::Colour (0xff6f7884));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        const int lx = tbl.getX() - 92;
        const char* rows[5] = { "FRECUENCIA", "GANANCIA", "ANCHO", "COLOR", "ZONA" };
        for (int k = 0; k < 5; ++k) g.drawText (rows[k], lx, rowY (k), 84, rowH, juce::Justification::centredRight);
        g.drawText ("INTENSIDAD", mode.getX(), mode.getY() - 18, mode.getWidth(), 14, juce::Justification::centred);
    }

    void resized() override
    {
        curve.setBounds (20, 70, getWidth() - 40, 250);
        const auto tbl = table();
        const int cw = tbl.getWidth() / 5;
        for (int b = 0; b < 5; ++b)
        {
            const int x = tbl.getX() + cw * b + 12, w = cw - 24;
            for (int k = 0; k < 3; ++k) values[b * 3 + k]->setBounds (x, rowY (k), w, rowH);
            types[b]->setBounds (x, rowY (3) + 1, w, rowH - 2);
            zones[b]->setBounds (x, rowY (4) + 1, w, rowH - 2);
        }
        const int by = getHeight() - 112;
        inK.setBounds (140, by, 90, 104);
        outK.setBounds (250, by, 90, 104);
        mixK.setBounds (360, by, 90, 104);
        mode.setBounds (getWidth() - 230, by + 30, 190, 44);
    }

private:
    juce::Rectangle<int> table() const { return { 120, 330, getWidth() - 140, 182 }; }
    static constexpr int rowH = 26;
    int rowY (int k) const { return table().getY() + 32 + k * (rowH + 4); }
    void select (int b)
    {
        sel = b;
        curve.selected = b;
        for (int i = 0; i < values.size(); ++i) { values[i]->highlighted = (i / 3 == b); values[i]->repaint(); }
        repaint();
    }

    PilloColor& proc;
    const juce::Colour ac { 0xffe6a04e };
    FaceLnF look;
    ColorCurve curve;
    juce::OwnedArray<ValueDrag> values;
    juce::OwnedArray<LcdChoice> types, zones;
    FaceKnob inK, outK, mixK;
    LcdChoice mode;
    int sel = 1;
};
inline juce::AudioProcessorEditor* PilloColor::createEditor() { return new ColorEditor (*this); }
