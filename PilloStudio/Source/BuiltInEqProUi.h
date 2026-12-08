#pragma once
// Interfaz de Pillo EQ Pro (se incluye dentro de namespace builtin desde BuiltInUi.h, despues de BuiltInColorUi.h).
// Pantalla grande con el analizador (lo que suena a la salida) y la curva.
//   doble clic en un hueco = nueva banda ahi | arrastrar un punto = frecuencia y dB | rueda = ancho (Q)
//   clic derecho en un punto = tipo, pendiente o quitar | doble clic en un punto = quitarlo
// Abajo, los controles de la banda elegida.

namespace eqpro
{
    inline juce::Colour band (int b)
    {
        static const juce::uint32 c[8] = { 0xffff6b6b, 0xffffa94d, 0xffffd43b, 0xff8ce99a, 0xff4fd6c0, 0xff74c0fc, 0xffb197fc, 0xfff783ac };
        return juce::Colour (c[juce::jlimit (0, 7, b)]);
    }
    inline bool hasGain (int type) { return type <= 2; }
}

class EqProDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EqProDisplay (PilloEqPro& p) : proc (p), fft (PilloEqPro::fftOrder),
        window ((size_t) PilloEqPro::fftSize, juce::dsp::WindowingFunction<float>::hann)
    {
        hist.assign ((size_t) PilloEqPro::fftSize, 0.0f);
        spec.assign ((size_t) PilloEqPro::fftSize / 2, -120.0f);
        startTimerHz (30);
    }
    ~EqProDisplay() override { stopTimer(); }
    std::function<void (int)> onSelect;
    int selected = -1;

    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (10.0f, 10.0f).withTrimmedRight (40.0f).withTrimmedBottom (18.0f); }
    float fx (float f) const { const auto r = plot(); return r.getX() + r.getWidth() * (std::log10 (f / 20.0f) / 3.0f); }
    float xf (float x) const { const auto r = plot(); return 20.0f * std::pow (10.0f, 3.0f * juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
    float gy (float db) const { const auto r = plot(); return r.getCentreY() - db / range * r.getHeight() * 0.5f; }
    float yg (float y) const { const auto r = plot(); return juce::jlimit (-24.0f, 24.0f, (r.getCentreY() - y) / (r.getHeight() * 0.5f) * range); }
    float v (char k, int b) const { return proc.get (PilloEqPro::pid (k, b)); }
    void setV (char k, int b, float val) { proc.setParam (PilloEqPro::pid (k, b), val); }
    bool on (int b) const { return v ('o', b) > 0.5f; }
    juce::Point<float> nodePos (int b) const
    {
        const int t = (int) v ('t', b);
        return { fx (v ('f', b)), eqpro::hasGain (t) ? gy (v ('g', b)) : gy (0.0f) };
    }

    double bandDb (int b, double f, double sr) const
    {
        const int t = (int) v ('t', b), s = (int) v ('s', b), secs = PilloEqPro::sections (t, s);
        double db = 0.0;
        for (int k = 0; k < secs; ++k)
        {
            double q = v ('q', b);
            if (secs == 2) q = (k == 0 ? 0.54 : 1.31) * q / 0.71;
            if (secs == 4) { static const double bq[4] = { 0.51, 0.60, 0.90, 2.56 }; q = bq[k] * q / 0.71; }
            const auto c = PilloEqPro::coeffs (t, v ('f', b), v ('g', b), q, sr);
            db += 20.0 * std::log10 (std::max (1.0e-7, std::abs (colorui::resp (c, f, sr))));
        }
        return db;
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = plot();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff15161b), 0.0f, 0.0f, juce::Colour (0xff0a0b0e), 0.0f, (float) getHeight(), false));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        // rejilla
        g.setFont (juce::FontOptions (10.5f));
        for (float f : { 20.0f, 30.0f, 50.0f, 100.0f, 200.0f, 300.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            const bool big = f == 100.0f || f == 1000.0f || f == 10000.0f;
            g.setColour (big ? juce::Colour (0xff272a32) : juce::Colour (0xff1c1e24));
            g.drawVerticalLine ((int) fx (f), r.getY(), r.getBottom());
            g.setColour (juce::Colour (0xff6c7380));
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) fx (f) - 18, (int) r.getBottom() + 3, 36, 13, juce::Justification::centred);
        }
        for (float db = -range; db <= range + 0.01f; db += range / 4.0f)
        {
            g.setColour (db == 0.0f ? juce::Colour (0xff353944) : juce::Colour (0xff1c1e24));
            g.drawHorizontalLine ((int) gy (db), r.getX(), r.getRight());
            g.setColour (juce::Colour (0xffd6a84a).withAlpha (0.85f));
            g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), (int) r.getRight() + 4, (int) gy (db) - 7, 34, 14, juce::Justification::centredLeft);
        }

        // analizador
        {
            juce::Path a;
            const double sr = juce::jmax (8000.0, proc.getRate());
            a.startNewSubPath (r.getX(), r.getBottom());
            for (int x = 0; x <= (int) r.getWidth(); x += 2)
            {
                const float f = xf (r.getX() + (float) x);
                const float bin = f / (float) sr * (float) PilloEqPro::fftSize;
                const int b0 = juce::jlimit (1, (int) spec.size() - 2, (int) bin);
                const float fr = juce::jlimit (0.0f, 1.0f, bin - (float) b0);
                const float db = spec[(size_t) b0] * (1.0f - fr) + spec[(size_t) b0 + 1] * fr;
                const float y = r.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 90.0f) / 90.0f) * r.getHeight();
                a.lineTo (r.getX() + (float) x, y);
            }
            a.lineTo (r.getRight(), r.getBottom());
            a.closeSubPath();
            g.setGradientFill (juce::ColourGradient (juce::Colour (0x5574c0fc), 0.0f, r.getY(), juce::Colour (0x1074c0fc), 0.0f, r.getBottom(), false));
            g.fillPath (a);
        }

        // relleno de cada banda y curva total
        const double sr = 48000.0;
        const int steps = (int) r.getWidth();
        std::vector<float> total ((size_t) steps + 1, 0.0f);
        for (int b = 0; b < PilloEqPro::nb; ++b)
        {
            if (! on (b)) continue;
            juce::Path pb;
            pb.startNewSubPath (r.getX(), gy (0.0f));
            for (int i = 0; i <= steps; ++i)
            {
                const float x = r.getX() + (float) i;
                const float db = (float) bandDb (b, xf (x), sr);
                total[(size_t) i] += db;
                pb.lineTo (x, juce::jlimit (r.getY(), r.getBottom(), gy (db)));
            }
            pb.lineTo (r.getRight(), gy (0.0f));
            pb.closeSubPath();
            g.setColour (eqpro::band (b).withAlpha (b == selected ? 0.22f : 0.10f));
            g.fillPath (pb);
        }
        juce::Path curve;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = r.getX() + (float) i, y = juce::jlimit (r.getY(), r.getBottom(), gy (total[(size_t) i]));
            if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xffffd166));
        g.strokePath (curve, juce::PathStrokeType (2.2f));

        // puntos
        for (int b = 0; b < PilloEqPro::nb; ++b)
        {
            if (! on (b)) continue;
            const auto p = nodePos (b);
            const float rr = b == selected ? 9.0f : 7.0f;
            if (b == selected || b == hover)
            {
                g.setColour (eqpro::band (b).withAlpha (0.25f));
                g.fillEllipse (p.x - 16.0f, p.y - 16.0f, 32.0f, 32.0f);
            }
            g.setColour (eqpro::band (b));
            g.fillEllipse (p.x - rr, p.y - rr, rr * 2.0f, rr * 2.0f);
            g.setColour (juce::Colour (0xff0a0b0e));
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (juce::String (b + 1), (int) (p.x - rr), (int) (p.y - rr), (int) (rr * 2.0f), (int) (rr * 2.0f), juce::Justification::centred);
        }
        // ayuda o lectura
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        if (hover >= 0)
        {
            const int b = hover;
            juce::String t = PilloEqPro::typeNames()[(int) v ('t', b)] + "   ";
            if (auto* pf = proc.apvts.getParameter (PilloEqPro::pid ('f', b))) t << pf->getCurrentValueAsText();
            if (eqpro::hasGain ((int) v ('t', b))) if (auto* pg = proc.apvts.getParameter (PilloEqPro::pid ('g', b))) t << "   " << pg->getCurrentValueAsText();
            if (auto* pq = proc.apvts.getParameter (PilloEqPro::pid ('q', b))) t << "   " << pq->getCurrentValueAsText();
            g.setColour (eqpro::band (b));
            g.drawText (t, plot().toNearestInt().reduced (8, 4), juce::Justification::topLeft);
        }
        else
        {
            g.setColour (juce::Colour (0xff6c7380));
            g.drawText (juce::String::fromUTF8 ("doble clic = nueva banda \xc2\xb7 arrastrar = Hz y dB \xc2\xb7 rueda = ancho \xc2\xb7 clic derecho = tipo o quitar"),
                        plot().toNearestInt().reduced (8, 4), juce::Justification::topLeft);
        }
    }

    int hit (juce::Point<float> p) const
    {
        int best = -1; float bd = 15.0f;
        for (int b = 0; b < PilloEqPro::nb; ++b)
            if (on (b)) { const float d = p.getDistanceFrom (nodePos (b)); if (d < bd) { bd = d; best = b; } }
        return best;
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = hit (e.position);
        if (drag >= 0) { selected = drag; if (onSelect) onSelect (drag); }
        if (e.mods.isPopupMenu() && drag >= 0) { showMenu (drag); drag = -1; }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int h = hit (e.position);
        if (h >= 0) { setV ('o', h, 0.0f); selected = -1; if (onSelect) onSelect (-1); return; }
        for (int b = 0; b < PilloEqPro::nb; ++b)
            if (! on (b))
            {
                const float f = xf (e.position.x);
                const int type = f < 35.0f ? 3 : f > 17000.0f ? 4 : 0;
                setV ('t', b, (float) type); setV ('f', b, f); setV ('g', b, type == 0 ? std::round (yg (e.position.y) * 10.0f) / 10.0f : 0.0f);
                setV ('q', b, type == 0 ? 1.0f : 0.71f); setV ('o', b, 1.0f);
                selected = b; if (onSelect) onSelect (b);
                return;
            }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0 || e.mods.isPopupMenu()) return;
        setV ('f', drag, juce::jlimit (20.0f, 20000.0f, xf (e.position.x)));
        if (eqpro::hasGain ((int) v ('t', drag))) setV ('g', drag, std::round (yg (e.position.y) * 10.0f) / 10.0f);
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        int b = hit (e.position);
        if (b < 0) b = selected;
        if (b < 0) return;
        setV ('q', b, juce::jlimit (0.1f, 18.0f, v ('q', b) * (w.deltaY > 0 ? 1.12f : 0.89f)));
    }

private:
    void showMenu (int b)
    {
        juce::PopupMenu m, sl;
        const auto names = PilloEqPro::typeNames();
        for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, names[i], true, (int) v ('t', b) == i);
        static const char* sls[3] = { "12 dB/oct", "24 dB/oct", "48 dB/oct" };
        for (int i = 0; i < 3; ++i) sl.addItem (20 + i, sls[i], true, (int) v ('s', b) == i);
        m.addSubMenu ("Pendiente (cortes)", sl);
        m.addSeparator();
        m.addItem (99, "Quitar banda");
        juce::Component::SafePointer<EqProDisplay> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [sp, b] (int r)
        {
            if (sp == nullptr || r == 0) return;
            if (r == 99) { sp->setV ('o', b, 0.0f); sp->selected = -1; if (sp->onSelect) sp->onSelect (-1); }
            else if (r >= 20) sp->setV ('s', b, (float) (r - 20));
            else sp->setV ('t', b, (float) (r - 1));
        });
    }
    void timerCallback() override
    {
        std::vector<float> fresh;
        proc.readAnalyzer (fresh);
        if (! fresh.empty())
        {
            const size_t N = hist.size();
            if (fresh.size() >= N) std::copy (fresh.end() - (long) N, fresh.end(), hist.begin());
            else { std::move (hist.begin() + (long) fresh.size(), hist.end(), hist.begin()); std::copy (fresh.begin(), fresh.end(), hist.end() - (long) fresh.size()); }
        }
        std::vector<float> work ((size_t) PilloEqPro::fftSize * 2, 0.0f);
        std::copy (hist.begin(), hist.end(), work.begin());
        window.multiplyWithWindowingTable (work.data(), (size_t) PilloEqPro::fftSize);
        fft.performFrequencyOnlyForwardTransform (work.data());
        const float norm = 2.0f / (float) PilloEqPro::fftSize * 2.0f;
        for (size_t k = 0; k < spec.size(); ++k)
        {
            const float db = juce::Decibels::gainToDecibels (work[k] * norm, -120.0f);
            spec[k] = db > spec[k] ? spec[k] + (db - spec[k]) * 0.6f : spec[k] + (db - spec[k]) * 0.15f;
        }
        repaint();
    }

    PilloEqPro& proc;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::vector<float> hist, spec;
    const float range = 24.0f;
    int drag = -1, hover = -1;
};

class EqProEditor : public juce::AudioProcessorEditor
{
public:
    explicit EqProEditor (PilloEqPro& p) : juce::AudioProcessorEditor (p), proc (p), display (p), outK (p, "out", "Salida", ac)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (display);
        addAndMakeVisible (outK);
        display.onSelect = [this] (int b) { select (b); };
        int first = -1;
        for (int b = 0; b < PilloEqPro::nb && first < 0; ++b) if (p.get (PilloEqPro::pid ('o', b)) > 0.5f) first = b;
        setSize (1000, 620);
        select (first);
    }
    ~EqProEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        fillFaceBackground (g, getLocalBounds(), juce::Colour (0xff22242a), juce::Colour (0xff111215));
        g.setColour (juce::Colour (0xff363944));
        g.drawRoundedRectangle (8.5f, 8.5f, (float) getWidth() - 17.0f, (float) getHeight() - 17.0f, 12.0f, 1.5f);
        // logotipo: curva
        juce::Path lg;
        lg.startNewSubPath (22.0f, 38.0f); lg.cubicTo (30.0f, 38.0f, 30.0f, 18.0f, 38.0f, 18.0f); lg.cubicTo (46.0f, 18.0f, 44.0f, 44.0f, 52.0f, 30.0f);
        g.setColour (juce::Colour (0xffffd166));
        g.strokePath (lg, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colour (0xff8c919c));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("P I L L O", 62, 14, 200, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffeef0f4));
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("EQ PRO", 62, 26, 200, 24, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8c919c));
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText ("ECUALIZADOR DE 8 BANDAS CON ANALIZADOR", getWidth() - 400, 26, 370, 20, juce::Justification::centredRight);

        // panel de la banda elegida
        const auto pr = juce::Rectangle<int> (20, getHeight() - 132, getWidth() - 170, 112);
        g.setColour (juce::Colour (0xff18191e));
        g.fillRoundedRectangle (pr.toFloat(), 12.0f);
        g.setColour (sel >= 0 ? eqpro::band (sel).withAlpha (0.7f) : juce::Colour (0xff33363f));
        g.drawRoundedRectangle (pr.toFloat().reduced (0.5f), 12.0f, 1.4f);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        if (sel < 0)
        {
            g.setColour (juce::Colour (0xff8c919c));
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (juce::String::fromUTF8 ("Haz doble clic en la pantalla para a\xc3\xb1" "adir una banda, o elige un punto."), pr, juce::Justification::centred);
            return;
        }
        g.setColour (eqpro::band (sel));
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("BANDA " + juce::String (sel + 1), pr.getX() + 18, pr.getY() + 12, 120, 24, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff8c919c));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        const char* heads[5] = { "TIPO", "FRECUENCIA", "GANANCIA", "ANCHO", "PENDIENTE" };
        for (int k = 0; k < 5; ++k)
            g.drawText (heads[k], colX (k), pr.getY() + 14, colW (k), 14, juce::Justification::centred);
    }

    void resized() override
    {
        display.setBounds (20, 62, getWidth() - 40, getHeight() - 210);
        outK.setBounds (getWidth() - 136, getHeight() - 136, 110, 120);
        layoutBand();
    }

private:
    int colX (int k) const { static const int xs[5] = { 160, 372, 494, 616, 724 }; return xs[k]; }
    int colW (int k) const { return k == 0 ? 200 : k == 4 ? 118 : 110; }
    void layoutBand()
    {
        const int y = getHeight() - 132 + 40;
        if (onT) onT->setBounds (36, y + 8, 110, 28);
        if (type) type->setBounds (colX (0), y + 3, colW (0), 34);
        if (fq) fq->setBounds (colX (1), y, colW (1), 40);
        if (gn) gn->setBounds (colX (2), y, colW (2), 40);
        if (qq) qq->setBounds (colX (3), y, colW (3), 40);
        if (sl) sl->setBounds (colX (4), y + 3, colW (4), 34);
    }
    void select (int b)
    {
        sel = b;
        display.selected = b;
        onT.reset(); type.reset(); fq.reset(); gn.reset(); qq.reset(); sl.reset();
        if (b >= 0)
        {
            const auto c = eqpro::band (b);
            onT = std::make_unique<FaceToggle> (proc, PilloEqPro::pid ('o', b), "Activa", c);
            type = std::make_unique<LcdChoice> (proc, PilloEqPro::pid ('t', b), c);
            fq = std::make_unique<ValueDrag> (proc, PilloEqPro::pid ('f', b), c);
            gn = std::make_unique<ValueDrag> (proc, PilloEqPro::pid ('g', b), c);
            qq = std::make_unique<ValueDrag> (proc, PilloEqPro::pid ('q', b), c);
            sl = std::make_unique<LcdChoice> (proc, PilloEqPro::pid ('s', b), c);
            for (auto* v : { fq.get(), gn.get(), qq.get() }) v->highlighted = true;
            for (auto* comp : std::initializer_list<juce::Component*> { onT.get(), type.get(), fq.get(), gn.get(), qq.get(), sl.get() }) addAndMakeVisible (comp);
            layoutBand();
        }
        repaint();
    }

    PilloEqPro& proc;
    const juce::Colour ac { 0xffffd166 };
    FaceLnF look;
    EqProDisplay display;
    FaceKnob outK;
    int sel = -1;
    std::unique_ptr<FaceToggle> onT;
    std::unique_ptr<LcdChoice> type, sl;
    std::unique_ptr<ValueDrag> fq, gn, qq;
};
inline juce::AudioProcessorEditor* PilloEqPro::createEditor() { return new EqProEditor (*this); }
