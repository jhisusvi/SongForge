#pragma once
// Interfaces de Pillo Doble y Pillo Hueco (se incluye dentro de namespace builtin desde BuiltInUi.h).

namespace dobleui
{
    const juce::Colour bg { 0xff17191e }, panel { 0xff20232a }, box { 0xff2a2e36 }, line { 0xff3a3f49 }, txt { 0xffe8e6e1 }, dim { 0xff8d929c };
    const juce::Colour voiceCol[4] = { juce::Colour (0xffff6b6b), juce::Colour (0xffffb84d), juce::Colour (0xffa88bff), juce::Colour (0xff4fd1a5) };
    inline juce::String es (const char* s) { return juce::String::fromUTF8 (s); }

    inline void tag (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (upperEs (t), r, juce::Justification::centredLeft);
    }
}

// Interruptor de voz: cuadrado de su color (lleno = activa)
class VoiceChip : public juce::Component
{
public:
    VoiceChip (Base& b, const juce::String& id, juce::Colour c, juce::String label) : col (c), text (std::move (label))
    {
        param = b.apvts.getParameter (id);
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paint (juce::Graphics& g) override
    {
        const bool on = param != nullptr && param->getValue() > 0.5f;
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        g.setColour (on ? col : col.withAlpha (0.18f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col);
        g.drawRoundedRectangle (r, 5.0f, 1.5f);
        g.setColour (on ? juce::Colour (0xff111214) : col);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (text, getLocalBounds(), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (param != nullptr) pa->setValueAsCompleteGesture (param->getValue() > 0.5f ? 0.0f : 1.0f);
    }
private:
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
    juce::Colour col;
    juce::String text;
};

// Campo numerico que se arrastra (con caja y color propios)
class DobleField : public juce::Component
{
public:
    DobleField (Base& b, const juce::String& id, juce::Colour c) : col (c)
    {
        param = b.apvts.getParameter (id);
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }
    std::function<void()> onTouch;
    bool active = true;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (dobleui::box);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (col.withAlpha (active ? 0.75f : 0.25f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        if (param == nullptr) return;
        g.setColour (active ? dobleui::txt : dobleui::dim);
        g.setFont (juce::FontOptions (13.0f));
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

// Pantallas de Pillo Doble: campo estereo, mapa retardo / afinacion y EQ de las voces
class DobleViews : public juce::Component, private juce::Timer
{
public:
    explicit DobleViews (PilloDoble& p) : proc (p) { startTimerHz (20); }
    ~DobleViews() override { stopTimer(); }
    juce::Rectangle<int> field, map, eq;

    void resized() override
    {
        auto r = getLocalBounds();
        const int w = (r.getWidth() - 24) / 3;
        field = r.removeFromLeft (w); r.removeFromLeft (12);
        map = r.removeFromLeft (w); r.removeFromLeft (12);
        eq = r;
    }
    void paint (juce::Graphics& g) override
    {
        using namespace dobleui;
        for (auto rr : { field, map, eq })
        {
            g.setColour (juce::Colour (0xff101216)); g.fillRoundedRectangle (rr.toFloat(), 8.0f);
            g.setColour (line); g.drawRoundedRectangle (rr.toFloat().reduced (0.5f), 8.0f, 1.0f);
        }
        tag (g, field.reduced (10, 6).removeFromTop (14), es ("Campo est\xc3\xa9reo"));
        tag (g, map.reduced (10, 6).removeFromTop (14), es ("Retardo y afinaci\xc3\xb3n"));
        tag (g, eq.reduced (10, 6).removeFromTop (14), "EQ de las voces");

        // --- campo estereo: oyente abajo, voces en arco (angulo = panorama, distancia = volumen)
        {
            auto a = field.reduced (14).withTrimmedTop (16).toFloat();
            const float cx = a.getCentreX(), cy = a.getBottom() - 4.0f, R = juce::jmin (a.getWidth() * 0.5f, a.getHeight()) - 4.0f;
            for (float k : { 1.0f, 0.66f, 0.33f })
            {
                juce::Path arc; arc.addCentredArc (cx, cy, R * k, R * k, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.setColour (line.withAlpha (k == 1.0f ? 1.0f : 0.5f)); g.strokePath (arc, juce::PathStrokeType (1.0f));
            }
            g.drawLine (cx, cy, cx, cy - R, 1.0f);
            g.setColour (dim); g.setFont (juce::FontOptions (10.0f));
            g.drawText ("L", (int) (cx - R) - 2, (int) cy - 14, 12, 12, juce::Justification::centred);
            g.drawText ("R", (int) (cx + R) - 10, (int) cy - 14, 12, 12, juce::Justification::centred);
            auto dot = [&] (float pan, float gainDb, juce::Colour c, bool on, const juce::String& t)
            {
                const float ang = juce::jlimit (-100.0f, 100.0f, pan) / 100.0f * juce::MathConstants<float>::halfPi;
                const float dist = R * (0.25f + 0.75f * juce::jlimit (0.0f, 1.0f, (gainDb + 30.0f) / 36.0f));
                const float x = cx + std::sin (ang) * dist, y = cy - std::cos (ang) * dist;
                g.setColour (c.withAlpha (on ? 0.25f : 0.08f)); g.fillEllipse (x - 11, y - 11, 22, 22);
                g.setColour (on ? c : c.withAlpha (0.3f)); g.fillEllipse (x - 6, y - 6, 12, 12);
                g.setColour (juce::Colour (0xff101216)); g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
                g.drawText (t, (int) x - 6, (int) y - 6, 12, 12, juce::Justification::centred);
            };
            dot (proc.get ("dPan"), proc.get ("dGain"), txt, proc.get ("dOn") > 0.5f, "D");
            for (int v = 0; v < PilloDoble::numVoices; ++v)
                dot (proc.vget (v, "Pan"), proc.vget (v, "Gain"), voiceCol[v], proc.vget (v, "On") > 0.5f, juce::String (v + 1));
        }
        // --- mapa: retardo (x) y afinacion (y)
        {
            auto a = map.reduced (14).withTrimmedTop (16).withTrimmedBottom (12).withTrimmedLeft (18).toFloat();
            g.setColour (line.withAlpha (0.6f));
            g.drawLine (a.getX(), a.getCentreY(), a.getRight(), a.getCentreY(), 1.0f);
            for (int k = 0; k <= 4; ++k)
            {
                const float x = a.getX() + a.getWidth() * k / 4.0f;
                g.setColour (line.withAlpha (0.35f)); g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
                g.setColour (dim); g.setFont (juce::FontOptions (9.5f));
                g.drawText (juce::String (k * 20), (int) x - 12, (int) a.getBottom() + 1, 24, 11, juce::Justification::centred);
            }
            g.drawText ("+50", (int) a.getX() - 20, (int) a.getY() - 5, 18, 10, juce::Justification::centredRight);
            g.drawText ("0", (int) a.getX() - 20, (int) a.getCentreY() - 5, 18, 10, juce::Justification::centredRight);
            g.drawText ("-50", (int) a.getX() - 20, (int) a.getBottom() - 5, 18, 10, juce::Justification::centredRight);
            for (int v = 0; v < PilloDoble::numVoices; ++v)
            {
                const bool on = proc.vget (v, "On") > 0.5f;
                const float x = a.getX() + a.getWidth() * juce::jlimit (0.0f, 1.0f, proc.vget (v, "Delay") / 80.0f);
                const float y = a.getCentreY() - a.getHeight() * 0.5f * juce::jlimit (-1.0f, 1.0f, proc.vget (v, "Detune") / 50.0f);
                const float mv = proc.vget (v, "Depth") * 0.08f;
                g.setColour (voiceCol[v].withAlpha (on ? 0.22f : 0.06f)); g.fillEllipse (x - 7 - mv, y - 7 - mv, 14 + 2 * mv, 14 + 2 * mv);
                g.setColour (on ? voiceCol[v] : voiceCol[v].withAlpha (0.3f)); g.fillEllipse (x - 5, y - 5, 10, 10);
            }
        }
        // --- EQ
        {
            auto a = eq.reduced (14).withTrimmedTop (16).withTrimmedBottom (12).toFloat();
            const float top = 12.0f, bot = -18.0f;
            auto yOf = [&] (float db) { return a.getY() + (top - db) / (top - bot) * a.getHeight(); };
            g.setColour (line.withAlpha (0.4f));
            for (float db : { 6.0f, 0.0f, -6.0f, -12.0f }) g.drawHorizontalLine ((int) yOf (db), a.getX(), a.getRight());
            for (double f : { 100.0, 1000.0, 10000.0 })
            {
                const float x = a.getX() + a.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0));
                g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
                g.setColour (dim); g.setFont (juce::FontOptions (9.5f));
                g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x - 12, (int) a.getBottom() + 1, 24, 11, juce::Justification::centred);
                g.setColour (line.withAlpha (0.4f));
            }
            juce::Path p;
            for (int i = 0; i <= 120; ++i)
            {
                const double f = 20.0 * std::pow (1000.0, i / 120.0);
                const float x = a.getX() + a.getWidth() * i / 120.0f, y = juce::jlimit (a.getY(), a.getBottom(), yOf (proc.eqDbAt (f)));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (juce::Colour (0xff5fc9ff)); g.strokePath (p, juce::PathStrokeType (2.0f));
            for (auto pr : { std::pair<const char*, const char*> { "loF", "loG" }, { "hiF", "hiG" } })
            {
                const float f = proc.get (pr.first), db = proc.get (pr.second);
                const float x = a.getX() + a.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0));
                const float y = juce::jlimit (a.getY(), a.getBottom(), yOf (db * 0.5f));
                g.setColour (juce::Colour (0xff101216)); g.fillEllipse (x - 6, y - 6, 12, 12);
                g.setColour (txt); g.drawEllipse (x - 6, y - 6, 12, 12, 1.6f);
            }
        }
    }
private:
    PilloDoble& proc;
    void timerCallback() override { repaint(); }
};

class DobleEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DobleEditor (PilloDoble& p)
        : juce::AudioProcessorEditor (p), proc (p), views (p),
          dOn (p, "dOn", dobleui::txt, "D"),
          dGain (p, "dGain", dobleui::txt), dPan (p, "dPan", dobleui::txt), fb (p, "fb", dobleui::txt),
          loF (p, "loF", juce::Colour (0xff5fc9ff)), loG (p, "loG", juce::Colour (0xff5fc9ff)),
          hiF (p, "hiF", juce::Colour (0xff5fc9ff)), hiG (p, "hiG", juce::Colour (0xff5fc9ff)),
          out (p, "out", dobleui::txt)
    {
        addAndMakeVisible (views);
        for (auto* c : std::initializer_list<juce::Component*> { &dOn, &dGain, &dPan, &fb, &loF, &loG, &hiF, &hiG, &out })
            addAndMakeVisible (c);
        static const char* what[6] = { "Gain", "Pan", "Delay", "Detune", "Depth", "Rate" };
        for (int v = 0; v < PilloDoble::numVoices; ++v)
        {
            chips.add (new VoiceChip (p, PilloDoble::vid (v + 1, "On"), dobleui::voiceCol[v], juce::String (v + 1)));
            addAndMakeVisible (chips.getLast());
            for (int k = 0; k < 6; ++k)
            {
                fields.add (new DobleField (p, PilloDoble::vid (v + 1, what[k]), dobleui::voiceCol[v]));
                addAndMakeVisible (fields.getLast());
            }
        }
        setSize (980, 620);
        startTimerHz (20);
    }
    ~DobleEditor() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        using namespace dobleui;
        g.fillAll (bg);
        // cabecera
        auto head = getLocalBounds().removeFromTop (52);
        g.setColour (panel); g.fillRect (head);
        g.setColour (line); g.drawHorizontalLine (51, 0.0f, (float) getWidth());
        for (int v = 0; v < 4; ++v)
        {
            g.setColour (voiceCol[v]);
            g.fillRoundedRectangle (22.0f + v * 9.0f, 16.0f + (v % 2) * 4.0f, 6.0f, 16.0f - (v % 2) * 4.0f, 2.0f);
        }
        g.setColour (txt); g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
        g.drawText ("PILLO DOBLE", 68, 0, 220, 52, juce::Justification::centredLeft);
        g.setColour (dim); g.setFont (juce::FontOptions (12.5f));
        g.drawText (es ("doblador de voces \xc2\xb7 hasta 4 copias con retardo, afinaci\xc3\xb3n y movimiento propios"), 230, 0, 520, 52, juce::Justification::centredLeft);

        // tabla de voces
        auto t = table.toFloat();
        g.setColour (panel); g.fillRoundedRectangle (t, 8.0f);
        static const char* heads[8] = { "Voz", "Ganancia", "Panorama", "Retardo", "Afinaci\xc3\xb3n", "Movimiento", "Velocidad", "" };
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        for (int k = 0; k < 7; ++k)
        {
            g.setColour (dim);
            g.drawText (upperEs (es (heads[k])), colX (k), table.getY() + 8, colW (k), 16, juce::Justification::centred);
        }
        // directa
        auto d = direct.toFloat();
        g.setColour (panel); g.fillRoundedRectangle (d, 8.0f);
        tag (g, direct.reduced (12, 6).removeFromTop (16), es ("Se\xc3\xb1" "al directa"));
        g.setColour (dim); g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Ganancia", dGain.getX(), dGain.getY() - 16, dGain.getWidth(), 14, juce::Justification::centred);
        g.drawText ("Panorama", dPan.getX(), dPan.getY() - 16, dPan.getWidth(), 14, juce::Justification::centred);
        g.drawText (es ("Realimentaci\xc3\xb3n"), fb.getX() - 10, fb.getY() - 16, fb.getWidth() + 20, 14, juce::Justification::centred);
        // EQ y salida
        auto e = eqBox.toFloat();
        g.setColour (panel); g.fillRoundedRectangle (e, 8.0f);
        tag (g, eqBox.reduced (12, 6).removeFromTop (16), "Ajustes del EQ");
        g.setColour (dim); g.setFont (juce::FontOptions (11.0f));
        g.drawFittedText (es ("Arrastra los valores arriba o abajo (May\xc3\xbas = fino, doble clic = inicial). Bajar graves y subir un poco los agudos separa las copias de la voz principal."),
                          eqBox.reduced (14).withTrimmedTop (80), juce::Justification::topLeft, 5);
        g.setColour (dim); g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Graves", loF.getX(), loF.getY() - 16, loF.getWidth() * 2 + 6, 14, juce::Justification::centred);
        g.drawText ("Agudos", hiF.getX(), hiF.getY() - 16, hiF.getWidth() * 2 + 6, 14, juce::Justification::centred);
        auto o = outBox.toFloat();
        g.setColour (panel); g.fillRoundedRectangle (o, 8.0f);
        tag (g, outBox.reduced (12, 6).removeFromTop (16), "Salida");
        // medidores
        auto m = meterArea.toFloat();
        for (int c = 0; c < 2; ++c)
        {
            auto b = juce::Rectangle<float> (m.getX() + c * (m.getWidth() * 0.5f + 2.0f), m.getY(), m.getWidth() * 0.5f - 2.0f, m.getHeight());
            g.setColour (juce::Colour (0xff101216)); g.fillRoundedRectangle (b, 3.0f);
            const float db = juce::Decibels::gainToDecibels (proc.outPk[c].load(), -60.0f);
            const float h = b.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (db > -1.0f ? juce::Colour (0xffff5a5a) : juce::Colour (0xff4fd1a5));
            g.fillRoundedRectangle (b.withTop (b.getBottom() - h), 3.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        r.removeFromTop (52);
        views.setBounds (r.removeFromTop (190));
        r.removeFromTop (12);
        auto right = r.removeFromRight (250);
        table = r.withTrimmedRight (12);
        const int rowH = 38, y0 = table.getY() + 30;
        for (int v = 0; v < PilloDoble::numVoices; ++v)
        {
            const int y = y0 + v * (rowH + 6);
            chips[v]->setBounds (colX (0) + 8, y, colW (0) - 16, rowH);
            for (int k = 0; k < 6; ++k) fields[v * 6 + k]->setBounds (colX (k + 1) + 4, y + 3, colW (k + 1) - 8, rowH - 6);
        }
        table = table.withHeight (30 + 4 * (rowH + 6) + 6);
        direct = juce::Rectangle<int> (table.getX(), table.getBottom() + 12, table.getWidth(), r.getBottom() - table.getBottom() - 12);
        {
            auto d = direct.reduced (12, 0).withTrimmedTop (22);
            const int y = d.getY() + 18;
            dOn.setBounds (d.getX() + 4, d.getY() + 8, 52, 40);
            dGain.setBounds (d.getX() + 90, y, 110, 30);
            dPan.setBounds (d.getX() + 214, y, 110, 30);
            fb.setBounds (d.getRight() - 130, y, 110, 30);
        }
        eqBox = right.removeFromTop (table.getHeight());
        {
            auto e = eqBox.reduced (12).withTrimmedTop (34);
            const int w = (e.getWidth() - 18) / 4;
            loF.setBounds (e.getX(), e.getY(), w, 30);
            loG.setBounds (e.getX() + w + 6, e.getY(), w, 30);
            hiF.setBounds (e.getX() + 2 * (w + 6), e.getY(), w, 30);
            hiG.setBounds (e.getX() + 3 * (w + 6), e.getY(), w, 30);
        }
        right.removeFromTop (12);
        outBox = right;
        {
            auto o = outBox.reduced (12).withTrimmedTop (26);
            meterArea = o.removeFromRight (36);
            out.setBounds (o.getX() + 10, o.getCentreY() - 15, 110, 30);
        }
    }

private:
    PilloDoble& proc;
    DobleViews views;
    VoiceChip dOn;
    DobleField dGain, dPan, fb, loF, loG, hiF, hiG, out;
    juce::OwnedArray<VoiceChip> chips;
    juce::OwnedArray<DobleField> fields;
    juce::Rectangle<int> table, direct, eqBox, outBox, meterArea;

    int colW (int k) const { const int first = 60; return k == 0 ? first : (table.getWidth() - first) / 6; }
    int colX (int k) const { return table.getX() + (k == 0 ? 0 : colW (0) + (k - 1) * colW (1)); }
    void timerCallback() override { repaint (meterArea); }
};
inline juce::AudioProcessorEditor* PilloDoble::createEditor() { return new DobleEditor (*this); }

//==============================================================================
// Pillo Hueco
class HuecoDisplay : public juce::Component, private juce::Timer
{
public:
    explicit HuecoDisplay (PilloHueco& p) : proc (p) { startTimerHz (30); }
    ~HuecoDisplay() override { stopTimer(); }
    juce::Rectangle<int> bars, pickerLabel, modeLabel;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff12161b)); g.fillRoundedRectangle (r, 14.0f);
        g.setColour (juce::Colour (0xff2b333d)); g.drawRoundedRectangle (r.reduced (1.0f), 14.0f, 1.5f);
        const juce::Colour ac (0xff3fd5c7), gold (0xffffc857);
        auto a = bars.toFloat();
        // zona activa (desde / hasta)
        auto xOfHz = [&] (double hz) { return a.getX() + a.getWidth() * (float) juce::jlimit (0.0, 1.0, std::log (hz / 20.0) / std::log (1000.0)); };
        const float x0 = xOfHz (proc.get ("lowcut")), x1 = xOfHz (proc.get ("highcut"));
        g.setColour (ac.withAlpha (0.06f)); g.fillRect (juce::Rectangle<float> (x0, a.getY(), juce::jmax (0.0f, x1 - x0), a.getHeight()));
        g.setColour (ac.withAlpha (0.4f));
        g.drawVerticalLine ((int) x0, a.getY(), a.getBottom()); g.drawVerticalLine ((int) x1, a.getY(), a.getBottom());
        const float mid = a.getY() + a.getHeight() * 0.42f;
        g.setColour (juce::Colour (0xff2b333d)); g.drawHorizontalLine ((int) mid, a.getX(), a.getRight());
        const int nb = PilloHueco::numBands;
        const float bw = a.getWidth() / nb;
        for (int b = 0; b < nb; ++b)
        {
            const float x = xOfHz (proc.bandCentre (b)) - bw * 0.32f;
            const float sc = juce::jlimit (0.0f, 1.0f, (proc.bandSc[b].load() + 60.0f) / 54.0f);
            const float red = juce::jlimit (0.0f, 1.0f, proc.bandRed[b].load() / 30.0f);
            // arriba: lo que suena en el canal que manda
            const float hs = (mid - a.getY() - 4.0f) * sc;
            g.setColour (gold.withAlpha (0.85f)); g.fillRoundedRectangle (x, mid - 2.0f - hs, bw * 0.64f, hs, 2.0f);
            // abajo: cuanto se baja este canal en esa banda
            const float hr = (a.getBottom() - mid - 4.0f) * red;
            g.setColour (ac); g.fillRoundedRectangle (x, mid + 2.0f, bw * 0.64f, hr, 2.0f);
        }
        g.setFont (juce::FontOptions (10.5f));
        g.setColour (gold.withAlpha (0.8f));
        g.drawText ("canal que manda", (int) a.getX(), (int) a.getY() - 16, 160, 12, juce::Justification::left);
        g.setColour (ac.withAlpha (0.9f));
        g.drawText (juce::String::fromUTF8 ("reducci\xc3\xb3n de este canal"), (int) a.getX(), (int) a.getBottom() + 3, 200, 12, juce::Justification::left);
        g.setColour (juce::Colour (0xff8fa3b0)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("CANAL QUE MANDA", pickerLabel, juce::Justification::left);
        g.drawText ("MODO", modeLabel, juce::Justification::centred);
        if (! proc.scConnected.load())
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f)); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (juce::String::fromUTF8 ((int) proc.get ("sc") == 0 ? "Elige abajo el canal que manda (por ejemplo, la voz)"
                                                                             : "Reproduce para ver el hueco"),
                        bars.withTrimmedTop (bars.getHeight() / 2 - 30).withHeight (20), juce::Justification::centred);
        }
    }
private:
    PilloHueco& proc;
    void timerCallback() override { repaint(); }
};

// Selector del canal que manda (con los nombres reales de los canales del proyecto)
class ScPicker : public juce::Component
{
public:
    explicit ScPicker (Base& b)
    {
        param = b.apvts.getParameter ("sc");
        if (param != nullptr) pa = std::make_unique<juce::ParameterAttachment> (*param, [this] (float) { repaint(); });
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    juce::String text() const
    {
        const int v = param != nullptr ? juce::roundToInt (param->convertFrom0to1 (param->getValue())) : 0;
        if (v <= 0) return "Ninguno";
        const auto& nm = sideChain().names;
        return juce::String (v) + ". " + (v - 1 < nm.size() ? nm[v - 1] : juce::String ("Canal ") + juce::String (v));
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xff1c2229)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colour (0xff3fd5c7)); g.drawRoundedRectangle (r, 6.0f, 1.2f);
        g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (13.0f));
        g.drawText (text(), getLocalBounds().reduced (10, 0).withTrimmedRight (14), juce::Justification::centredLeft, true);
        juce::Path tri; const float cx = r.getRight() - 14.0f, cy = r.getCentreY();
        tri.addTriangle (cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 3);
        g.setColour (juce::Colour (0xff3fd5c7)); g.fillPath (tri);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (param == nullptr) return;
        juce::PopupMenu m;
        m.addItem (1, "Ninguno");
        const auto& nm = sideChain().names;
        for (int i = 0; i < juce::jmin (nm.size(), SideChainHub::maxT); ++i) m.addItem (i + 2, juce::String (i + 1) + ". " + nm[i]);
        if (nm.isEmpty()) for (int i = 0; i < 16; ++i) m.addItem (i + 2, "Canal " + juce::String (i + 1));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r <= 0 || param == nullptr) return;
            pa->setValueAsCompleteGesture ((float) (r - 1));
        });
    }
private:
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> pa;
};

class HuecoEditor : public juce::AudioProcessorEditor
{
public:
    explicit HuecoEditor (PilloHueco& p)
        : juce::AudioProcessorEditor (p), proc (p), display (p), picker (p),
          amount (p, "amount", "CANTIDAD", juce::Colour (0xff1f8f86), true),
          low (p, "lowcut", "DESDE", juce::Colour (0xff1f8f86), true),
          high (p, "highcut", "HASTA", juce::Colour (0xff1f8f86), true),
          pan (p, "pan", juce::String::fromUTF8 ("D\xc3\x93NDE"), juce::Colour (0xff3fd5c7)),
          atk (p, "atk", "ATAQUE", juce::Colour (0xff3fd5c7)),
          rel (p, "rel", juce::String::fromUTF8 ("LIBERACI\xc3\x93N"), juce::Colour (0xff3fd5c7)),
          mode (p, "mode", juce::Colour (0xff3fd5c7)),
          freeze (p, "freeze", "", juce::Colour (0xff1f8f86))
    {
        setLookAndFeel (&look);
        for (auto* c : std::initializer_list<juce::Component*> { &display, &picker, &amount, &low, &high, &pan, &atk, &rel, &mode, &freeze })
            addAndMakeVisible (c);
        setSize (560, 700);
    }
    ~HuecoEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff2a2d33));
        auto body = getLocalBounds().toFloat().reduced (10.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff1efea), body.getX(), body.getY(), juce::Colour (0xffd9d5cd), body.getX(), body.getBottom(), false));
        g.fillRoundedRectangle (body, 26.0f);
        g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawRoundedRectangle (body.reduced (1.5f), 25.0f, 1.5f);
        // marca
        g.setColour (juce::Colour (0xff2a2d33)); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("PILLO HUECO", getLocalBounds().withY (getHeight() - 60).withHeight (20), juce::Justification::centred);
        g.setColour (juce::Colour (0xff6c6f75)); g.setFont (juce::FontOptions (11.0f));
        g.drawText (juce::String::fromUTF8 ("hace sitio en este canal a lo que suena en otro"), getLocalBounds().withY (getHeight() - 42).withHeight (16), juce::Justification::centred);
        g.setColour (juce::Colour (0xff2a2d33)); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("CONGELAR", freeze.getRight() + 6, freeze.getY(), 90, freeze.getHeight(), juce::Justification::centredLeft);
        // escala de cantidad
        g.setColour (juce::Colour (0xff55585e)); g.setFont (juce::FontOptions (11.0f));
        g.drawText ("0", amount.getX() + 8, amount.getBottom() - 20, 20, 14, juce::Justification::centred);
        g.drawText ("100", amount.getRight() - 32, amount.getBottom() - 20, 28, 14, juce::Justification::centred);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (34, 30);
        auto disp = r.removeFromTop (320);
        display.setBounds (disp);
        auto d = disp.reduced (18, 16);
        display.bars = juce::Rectangle<int> (18, 34, d.getWidth(), 140);
        auto row = d.withTrimmedTop (182);
        picker.setBounds (row.getX(), row.getY() + 18, 230, 30);
        mode.setBounds (row.getX() + 246, row.getY() + 18, 104, 30);
        display.pickerLabel = juce::Rectangle<int> (picker.getX() - disp.getX(), picker.getY() - disp.getY() - 16, 200, 14);
        display.modeLabel = juce::Rectangle<int> (mode.getX() - disp.getX(), mode.getY() - disp.getY() - 16, mode.getWidth(), 14);
        auto knobs = row.withTrimmedTop (56);
        const int kw = knobs.getWidth() / 3;
        pan.setBounds (knobs.removeFromLeft (kw).reduced (6, 0));
        atk.setBounds (knobs.removeFromLeft (kw).reduced (6, 0));
        rel.setBounds (knobs.reduced (6, 0));
        r.removeFromTop (18);
        freeze.setBounds (r.getX(), r.getY(), 56, 30);
        amount.setBounds (r.getCentreX() - 95, r.getY() + 4, 190, 200);
        low.setBounds (r.getX(), r.getY() + 120, 120, 130);
        high.setBounds (r.getRight() - 120, r.getY() + 120, 120, 130);
    }

private:
    PilloHueco& proc;
    FaceLnF look;
    HuecoDisplay display;
    ScPicker picker;
    FaceKnob amount, low, high, pan, atk, rel;
    PillRow mode;
    FaceToggle freeze;
};
inline juce::AudioProcessorEditor* PilloHueco::createEditor() { return new HuecoEditor (*this); }
