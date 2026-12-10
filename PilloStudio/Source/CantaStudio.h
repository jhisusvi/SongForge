#pragma once
// Pillo Canta: cantante virtual. Escribes notas + letra en un piano roll,
// Pillo genera una voz guia y la convierte a una voz del Modulo de voces.
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_basics/juce_audio_basics.h>

namespace canta
{
    inline juce::String es (const char* s) { return juce::String::fromUTF8 (s); }

    namespace col
    {
        const juce::Colour bg     { 0xff141118 };
        const juce::Colour panel  { 0xff1d1922 };
        const juce::Colour panel2 { 0xff26212c };
        const juce::Colour line   { 0xff332c3a };
        const juce::Colour text   { 0xffece6f0 };
        const juce::Colour dim    { 0xff8f8698 };
        const juce::Colour accent { 0xffff4d6d };   // rouge
        const juce::Colour gold   { 0xffffc857 };
        const juce::Colour blue   { 0xff5fa8d3 };
    }

    struct Note
    {
        double start = 0, len = 1;   // en tiempos (negras)
        int pitch = 60;
        juce::String lyric, phon;
        bool phonEdited = false;     // fonemas cambiados a mano (se mandan al servidor)
        float vibDepth = 0.4f, vibRate = 0.5f, breath = 0.2f, tension = 0.5f, glide = 0.5f;
    };

    struct LnF : public juce::LookAndFeel_V4
    {
        LnF()
        {
            setColour (juce::ComboBox::backgroundColourId, col::panel2);
            setColour (juce::ComboBox::textColourId, col::text);
            setColour (juce::ComboBox::outlineColourId, col::line);
            setColour (juce::ComboBox::arrowColourId, col::dim);
            setColour (juce::PopupMenu::backgroundColourId, col::panel2);
            setColour (juce::PopupMenu::textColourId, col::text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent);
            setColour (juce::TextEditor::backgroundColourId, col::panel2);
            setColour (juce::TextEditor::textColourId, col::text);
            setColour (juce::TextEditor::outlineColourId, col::line);
            setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
            setColour (juce::Label::textColourId, col::text);
            setColour (juce::ScrollBar::thumbColourId, col::accent.withAlpha (0.7f));
            setColour (juce::ScrollBar::trackColourId, col::panel2);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float a0, float a1, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
            auto d = juce::jmin (r.getWidth(), r.getHeight());
            r = r.withSizeKeepingCentre (d, d);
            const auto c = r.getCentre();
            const float rad = d * 0.5f, ang = a0 + pos * (a1 - a0);
            const bool on = s.isEnabled();
            const auto acc = s.findColour (juce::Slider::rotarySliderFillColourId);

            juce::Path bgArc; bgArc.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true);
            g.setColour (col::line);
            g.strokePath (bgArc, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path v; v.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, ang, true);
            g.setColour (on ? acc : col::dim);
            g.strokePath (v, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (col::panel2.brighter (0.08f));
            g.fillEllipse (r.reduced (rad * 0.32f));
            juce::Point<float> p (c.x + std::sin (ang) * rad * 0.52f, c.y - std::cos (ang) * rad * 0.52f);
            g.setColour (col::text);
            g.drawLine ({ c.getPointOnCircumference (rad * 0.12f, ang), p }, 1.8f);
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                               juce::Slider::SliderStyle, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y + h * 0.5f - 2.0f, (float) w, 4.0f);
            g.setColour (col::line); g.fillRoundedRectangle (r, 2.0f);
            g.setColour (s.findColour (juce::Slider::trackColourId));
            g.fillRoundedRectangle (r.withRight (pos), 2.0f);
            g.setColour (col::text);
            g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ pos, r.getCentreY() }));
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.5f)); }
    };

    // ---------- Boton plano con icono o texto ----------
    class Btn : public juce::Button
    {
    public:
        enum Icon { none, play, stop, loop, rec, home, select, pencil, curve, wave, eraser, vibrato, bend };
        Btn (juce::String t, Icon i = none, bool primary = false) : juce::Button (t), icon (i), prim (primary) {}
        bool active = false;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            juce::Colour f = prim ? col::accent : (active ? col::accent.withAlpha (0.22f) : col::panel2);
            if (over) f = f.brighter (0.12f);
            if (down) f = f.darker (0.1f);
            g.setColour (f); g.fillRoundedRectangle (r, 6.0f);
            if (! prim) { g.setColour (active ? col::accent : col::line); g.drawRoundedRectangle (r, 6.0f, 1.0f); }
            const auto fg = prim ? juce::Colours::white : (active ? col::accent : col::text);
            g.setColour (fg);
            if (icon == none)
            {
                g.setFont (juce::Font (juce::FontOptions (13.5f, prim ? juce::Font::bold : juce::Font::plain)));
                g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
                return;
            }
            auto c = r.getCentre(); const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.28f;
            juce::Path p;
            switch (icon)
            {
                case play:  p.addTriangle (c.x - s * 0.7f, c.y - s, c.x - s * 0.7f, c.y + s, c.x + s, c.y); g.fillPath (p); break;
                case stop:  g.fillRoundedRectangle (juce::Rectangle<float> (s * 1.7f, s * 1.7f).withCentre (c), 2.0f); break;
                case rec:   g.setColour (col::accent); g.fillEllipse (juce::Rectangle<float> (s * 1.8f, s * 1.8f).withCentre (c)); break;
                case loop:
                    p.addCentredArc (c.x, c.y, s, s * 0.8f, 0, 0.6f, 5.6f, true);
                    g.strokePath (p, juce::PathStrokeType (1.8f));
                    { juce::Path a; const float ax = c.x + s * std::sin (5.6f), ay = c.y - s * 0.8f * std::cos (5.6f);
                      a.addTriangle (ax - 4, ay - 3, ax + 3, ay - 4, ax, ay + 3); g.fillPath (a); }
                    break;
                case home:  p.addTriangle (c.x - s, c.y, c.x + s * 0.2f, c.y - s, c.x + s * 0.2f, c.y + s); g.fillPath (p);
                            g.fillRect (c.x - s * 1.2f, c.y - s, 2.0f, s * 2.0f); break;
                case select:
                    p.startNewSubPath (c.x - s * 0.6f, c.y - s); p.lineTo (c.x - s * 0.6f, c.y + s * 0.8f);
                    p.lineTo (c.x - s * 0.1f, c.y + s * 0.3f); p.lineTo (c.x + s * 0.7f, c.y + s * 0.3f); p.closeSubPath();
                    g.fillPath (p); break;
                case pencil:
                    p.startNewSubPath (c.x - s, c.y + s); p.lineTo (c.x + s * 0.7f, c.y - s * 0.7f);
                    g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt)); break;
                case curve:
                    p.startNewSubPath (c.x - s * 1.2f, c.y + s * 0.6f);
                    p.cubicTo (c.x - s * 0.4f, c.y - s * 1.4f, c.x + s * 0.4f, c.y + s * 1.4f, c.x + s * 1.2f, c.y - s * 0.6f);
                    g.strokePath (p, juce::PathStrokeType (1.8f)); break;
                case eraser:
                {
                    juce::Path e; e.addRoundedRectangle (-s * 1.1f, -s * 0.5f, s * 2.2f, s * 1.0f, 2.0f);
                    e.applyTransform (juce::AffineTransform::rotation (-0.6f).translated (c.x, c.y));
                    g.strokePath (e, juce::PathStrokeType (1.8f));
                    juce::Path tip; tip.addRectangle (-s * 1.1f, -s * 0.5f, s * 0.9f, s * 1.0f);
                    tip.applyTransform (juce::AffineTransform::rotation (-0.6f).translated (c.x, c.y));
                    g.fillPath (tip);
                    break;
                }
                case vibrato:
                {
                    juce::Path v; v.startNewSubPath (c.x - s * 1.3f, c.y);
                    for (int k = 1; k <= 24; ++k)
                    {
                        const float t = k / 24.0f, amp = s * 0.8f * std::sin (t * juce::MathConstants<float>::pi);
                        v.lineTo (c.x - s * 1.3f + t * s * 2.6f, c.y - amp * std::sin (t * 12.0f));
                    }
                    g.strokePath (v, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    break;
                }
                case bend:
                {
                    juce::Path v; v.startNewSubPath (c.x - s * 1.3f, c.y + s * 0.7f);
                    v.lineTo (c.x - s * 0.5f, c.y + s * 0.7f);
                    v.cubicTo (c.x - s * 0.1f, c.y + s * 0.7f, c.x - s * 0.1f, c.y - s * 1.1f, c.x + s * 0.4f, c.y - s * 0.7f);
                    v.lineTo (c.x + s * 1.3f, c.y - s * 0.7f);
                    g.strokePath (v, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    g.fillEllipse (c.x - s * 0.5f - 2.5f, c.y + s * 0.7f - 2.5f, 5, 5);
                    g.fillEllipse (c.x + s * 0.4f - 2.5f, c.y - s * 0.7f - 2.5f, 5, 5);
                    break;
                }
                case wave:
                    for (int k = -3; k <= 3; ++k) { float hh = s * (0.4f + 0.6f * std::abs (std::sin (k * 1.3f)));
                        g.fillRect (c.x + k * s * 0.38f - 0.8f, c.y - hh, 1.6f, hh * 2.0f); }
                    break;
                default: break;
            }
        }
    private:
        Icon icon; bool prim;
    };

    // ---------- Campo numerico de la barra superior ----------
    struct Field : public juce::Component
    {
        juce::String value;
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::panel2); g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
            g.setColour (col::text); g.setFont (juce::Font (juce::FontOptions (15.0f)).withExtraKerningFactor (0.04f));
            g.drawText (value, getLocalBounds(), juce::Justification::centred);
        }
    };

    // ---------- Pistas (arriba) ----------
    class Lanes : public juce::Component
    {
    public:
        std::vector<Note>* notes = nullptr;
        juce::String voiceName = "Yeli Rouge";
        double viewBeats = 32.0, winStart = 0.0, winLen = 16.0;
        std::function<void (double)> onJump;          // clic: mover la zona visible del piano roll
        juce::Rectangle<int> laneArea;
        std::function<void()> onRef;                  // clic en "Voz de referencia"
        juce::Rectangle<int> refRow;
        juce::String refName;
        juce::Array<float> refPeaks; double refPerBeat = 8.0;
        std::function<void (double)> onSeek;          // clic en la regla de arriba
        bool muted[3] = { false, false, false };       // M de cada carril: voz principal, proyecto, referencia
        juce::Rectangle<int> muteBtn[3];
        std::function<void (int, bool)> onMute;
        bool inRuler (juce::Point<int> p) const { return p.y < 24 && p.x >= laneArea.getX(); }
        double beatAt (float x) const { return juce::jmax (0.0, (x - laneArea.getX()) / (double) juce::jmax (1, laneArea.getWidth()) * viewBeats); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < 3; ++i)
                if (muteBtn[i].contains (e.getPosition()))
                {
                    muted[i] = ! muted[i]; repaint();
                    if (onMute) onMute (i, muted[i]);
                    return;
                }
            if (inRuler (e.getPosition())) { if (onSeek) onSeek (beatAt (e.position.x)); return; }
            if (refRow.contains (e.getPosition())) { if (onRef) onRef(); return; }
            jump (e.position.x);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            for (auto& mb : muteBtn) if (mb.contains (e.getMouseDownPosition())) return;
            if (inRuler (e.getMouseDownPosition())) { if (onSeek) onSeek (beatAt (e.position.x)); return; }
            if (! refRow.contains (e.getMouseDownPosition())) jump (e.position.x);
        }
        void mouseMove (const juce::MouseEvent& e) override
        {
            bool overMute = false; for (auto& mb : muteBtn) overMute = overMute || mb.contains (e.getPosition());
            setMouseCursor (overMute || refRow.contains (e.getPosition()) || inRuler (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        }
        void jump (float x)
        {
            if (laneArea.isEmpty() || ! onJump) return;
            onJump ((x - laneArea.getX()) / (double) laneArea.getWidth() * viewBeats - winLen * 0.5);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds();
            g.fillAll (col::panel);
            auto head = r.removeFromTop (24);
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)).withExtraKerningFactor (0.08f));
            g.drawText ("PISTAS", head.withTrimmedLeft (12), juce::Justification::centredLeft);
            auto names = r.removeFromLeft (190);
            auto ruler = head.withTrimmedLeft (190);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            laneArea = r;
            const int every = viewBeats > 96 ? 4 : viewBeats > 48 ? 2 : 1;
            for (int b = 0; b < (int) viewBeats / 4; b += every)
            {
                float x = ruler.getX() + ruler.getWidth() * (b * 4.0f / (float) viewBeats);
                g.drawText (juce::String (b + 1), (int) x + 3, ruler.getY(), 30, ruler.getHeight(), juce::Justification::centredLeft);
                g.setColour (col::line); g.drawVerticalLine ((int) x, (float) ruler.getBottom() - 6, (float) ruler.getBottom()); g.setColour (col::dim);
            }
            const int lh = r.getHeight() / 3;
            for (int i = 0; i < 3; ++i)
            {
                auto n = names.removeFromTop (lh).reduced (6, 3);
                auto lane = juce::Rectangle<int> (r.getX(), n.getY(), r.getWidth(), n.getHeight());
                auto ac = i == 0 ? col::accent : i == 1 ? col::blue : col::gold;
                if (i == 2) refRow = n.getUnion (lane);
                g.setColour (col::panel2); g.fillRoundedRectangle (n.toFloat(), 5.0f);
                g.setColour (ac); g.fillRoundedRectangle (n.removeFromLeft (4).toFloat(), 2.0f);
                // boton M (silenciar este carril)
                {
                    muteBtn[i] = juce::Rectangle<int> (n.getRight() - 26, n.getCentreY() - 10, 22, 20);
                    auto mb = muteBtn[i].toFloat();
                    g.setColour (muted[i] ? col::gold : col::panel); g.fillRoundedRectangle (mb, 4.0f);
                    g.setColour (muted[i] ? col::gold : col::line); g.drawRoundedRectangle (mb, 4.0f, 1.0f);
                    g.setColour (muted[i] ? col::bg : col::dim); g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
                    g.drawText ("M", muteBtn[i], juce::Justification::centred);
                    n.removeFromRight (28);
                }
                g.setColour (col::text); g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
                g.drawText (i == 0 ? es ("Voz principal") : i == 1 ? es ("Proyecto") : es ("Voz de referencia"),
                            n.withTrimmedLeft (8).withHeight (n.getHeight() / 2 + 2), juce::Justification::bottomLeft);
                g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (11.5f)));
                g.drawText (i == 0 ? voiceName : i == 1 ? es ("lo que ya tienes") : (refName.isNotEmpty() ? refName : es ("clic para subir")),
                            n.withTrimmedLeft (8).withTrimmedTop (n.getHeight() / 2 + 2), juce::Justification::topLeft);

                if (muted[i]) ac = ac.withMultipliedSaturation (0.2f).withMultipliedBrightness (0.6f);
                g.setColour (ac.withAlpha (0.18f)); g.fillRoundedRectangle (lane.toFloat().reduced (0, 0), 4.0f);
                g.setColour (ac.withAlpha (0.8f)); g.drawRoundedRectangle (lane.toFloat(), 4.0f, 1.0f);
                if (i == 0 && notes != nullptr)
                {
                    g.setColour (ac);
                    for (auto& nt : *notes)
                    {
                        float x0 = lane.getX() + lane.getWidth() * (float) (nt.start / viewBeats);
                        float x1 = lane.getX() + lane.getWidth() * (float) ((nt.start + nt.len) / viewBeats);
                        float y = lane.getBottom() - 6 - (nt.pitch - 55) * (lane.getHeight() - 12) / 20.0f;
                        g.fillRoundedRectangle (x0, y - 1.5f, juce::jmax (2.0f, x1 - x0 - 1), 3.0f, 1.5f);
                    }
                }
                else if (i == 2)
                {
                    if (refPeaks.isEmpty())
                    {
                        g.setColour (col::gold.withAlpha (0.9f)); g.setFont (juce::Font (juce::FontOptions (12.0f)));
                        g.drawText (es ("Clic aqu\xc3\xad: sube una voz limpia y la paso a notas y letra en el piano roll"), lane, juce::Justification::centred);
                    }
                    else
                    {
                        g.setColour (ac.withAlpha (0.8f));
                        for (int x = lane.getX() + 2; x < lane.getRight() - 2; x += 2)
                        {
                            const int k = (int) ((x - lane.getX()) / (double) lane.getWidth() * viewBeats * refPerBeat);
                            if (k < 0 || k >= refPeaks.size()) continue;
                            const float a = refPeaks[k] * (lane.getHeight() * 0.45f);
                            g.drawVerticalLine (x, lane.getCentreY() - a, lane.getCentreY() + a);
                        }
                    }
                }
                else if (instrumental.isEmpty())
                {
                    g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (12.0f)));
                    g.drawText (es ("Sin audio en el proyecto"), lane, juce::Justification::centred);
                }
                else
                {
                    g.setColour (ac.withAlpha (0.75f));
                    const int nPk = instrumental.size();
                    for (int x = lane.getX() + 2; x < lane.getRight() - 2; x += 2)
                    {
                        const double beat = (x - lane.getX()) / (double) lane.getWidth() * viewBeats;
                        const int k = (int) (beat * instPerBeat);
                        if (k < 0 || k >= nPk) continue;
                        const float a = instrumental[k] * (lane.getHeight() * 0.45f);
                        g.drawVerticalLine (x, lane.getCentreY() - a, lane.getCentreY() + a);
                    }
                }
            }
            // posicion de reproduccion
            {
                const float px = laneArea.getX() + laneArea.getWidth() * (float) (playhead / viewBeats);
                g.setColour (col::gold); g.drawVerticalLine ((int) px, 0.0f, (float) getHeight());
            }
            // zona que se ve en el piano roll
            const float wx0 = laneArea.getX() + laneArea.getWidth() * (float) (winStart / viewBeats);
            const float wx1 = laneArea.getX() + laneArea.getWidth() * (float) ((winStart + winLen) / viewBeats);
            g.setColour (col::text.withAlpha (0.08f)); g.fillRect (juce::Rectangle<float> (wx0, (float) laneArea.getY(), wx1 - wx0, (float) laneArea.getHeight()));
            g.setColour (col::text.withAlpha (0.45f)); g.drawRect (juce::Rectangle<float> (wx0, (float) laneArea.getY(), wx1 - wx0, (float) laneArea.getHeight()), 1.0f);
        }
        double playhead = 0.0;
        juce::Array<float> instrumental;   // picos del audio del proyecto (0..1)
        double instPerBeat = 8.0;          // picos por tiempo
    };

    struct Curves
    {
        static constexpr int numParams = 8, res = 32;          // 32 puntos por tiempo
        // 0 Tono, 1 Respiracion (bloques), 2 Aire, 3 Falsete, 4 Tension, 5 Energia, 6 Formante, 7 Vibrato
        enum { pPitch = 0, pBreath, pAir, pFalsete, pTension, pEnergy, pFormant, pVibrato };
        struct BreathEv { double start = 0, len = 0.5; float level = 0.6f; };
        std::vector<BreathEv> breaths;
        std::array<std::vector<float>, numParams> v;           // -1..1, 0 = sin cambio
        float at (int p, double beat) const
        {
            const auto& c = v[(size_t) p];
            const double x = beat * res;
            const int i = (int) std::floor (x);
            if (i < 0 || i >= (int) c.size()) return 0.0f;
            const float a = c[(size_t) i], b = i + 1 < (int) c.size() ? c[(size_t) i + 1] : a;
            return a + (b - a) * (float) (x - i);
        }
        void set (int p, double beat, float value)
        {
            auto& c = v[(size_t) p];
            const int i = (int) std::round (beat * res);
            if (i < 0 || i > 200000) return;
            if ((int) c.size() <= i) c.resize ((size_t) i + 1, 0.0f);
            c[(size_t) i] = juce::jlimit (-1.0f, 1.0f, value);
        }
        void trim() { for (auto& c : v) { while (! c.empty() && std::abs (c.back()) < 1e-4f) c.pop_back(); } }
        bool empty (int p) const
        {
            if (p == pBreath) return breaths.empty();
            for (float x : v[(size_t) p]) if (std::abs (x) > 1e-4f) return false;
            return true;
        }
    };

    // ---------- Piano roll con letra y curva de tono ----------

    class Roll : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Roll() { setWantsKeyboardFocus (true); }
        std::function<void()> onSpace;
        std::vector<Note>* notes = nullptr;
        int selected = -1, tool = 1;               // 0 seleccionar, 1 lapiz, 3 goma (borrar notas)
        int lowPitch = 57, highPitch = 74;
        double viewStart = 0.0, viewBeats = 16.0, grid = 0.5, playhead = 0.0;
        bool showCurve = true, showWave = true;
        std::function<void (int)> onSelect;
        std::function<void()> onView, onChanged;   // zona visible cambiada / notas cambiadas
        std::function<void (int)> onAudition;      // tocar una nota de prueba
        const Curves* pitchCurves = nullptr; // curva de tono dibujada abajo (se suma a la de las notas)
        int scaleRoot = -1; bool scaleMinor = false, snap = false;   // tonalidad (-1 = sin tonalidad)

        bool inScale (int p) const
        {
            if (scaleRoot < 0) return true;
            static const int major[] = { 0, 2, 4, 5, 7, 9, 11 }, minor[] = { 0, 2, 3, 5, 7, 8, 10 };
            const int d = ((p - scaleRoot) % 12 + 12) % 12;
            for (int k : (scaleMinor ? minor : major)) if (k == d) return true;
            return false;
        }
        int snapPitch (int p) const
        {
            if (scaleRoot < 0 || inScale (p)) return p;
            return inScale (p - 1) ? p - 1 : p + 1;   // la nota de la escala mas cercana
        }

        static constexpr int keyW = 46;
        static constexpr int rulerH = 18;             // regla de tiempo arriba (clic = mover la reproduccion)
        std::function<void (double)> onSeek;
        bool seeking = false;
        float rowH() const { return (float) (getHeight() - rulerH) / (float) (highPitch - lowPitch + 1); }
        float xOf (double beat) const { return keyW + (float) ((beat - viewStart) / viewBeats) * (getWidth() - keyW); }
        double beatOf (float x) const { return viewStart + (x - keyW) / (double) (getWidth() - keyW) * viewBeats; }

        void zoomH (double factor)          // <1 acerca, >1 aleja (centrado)
        {
            const double mid = viewStart + viewBeats * 0.5;
            viewBeats = juce::jlimit (2.0, 96.0, viewBeats * factor);
            viewStart = juce::jmax (0.0, mid - viewBeats * 0.5);
            if (onView) onView();
            repaint();
        }
        void zoomV (int rowsDelta)          // filas visibles (+ aleja, - acerca)
        {
            const int mid = (lowPitch + highPitch) / 2;
            const int span = juce::jlimit (8, 60, highPitch - lowPitch + rowsDelta);
            lowPitch = juce::jlimit (12, 120 - span, mid - span / 2); highPitch = lowPitch + span;
            if (onView) onView();
            repaint();
        }
        // Rueda: hacia los lados. Mayus + rueda: arriba/abajo. Ctrl + rueda: zoom
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            // Rueda: zoom (a lo ancho, donde esta el raton). Ctrl + rueda: zoom a lo alto.
            // Mayus + rueda (o rueda lateral): mover a los lados. Alt + rueda: subir / bajar.
            const bool sideways = std::abs (w.deltaX) > std::abs (w.deltaY);
            const float d = (sideways ? w.deltaX : w.deltaY) * (w.isReversed ? -1.0f : 1.0f);
            if (d == 0.0f) return;
            if (sideways || e.mods.isShiftDown())
                viewStart = juce::jmax (0.0, viewStart - d * viewBeats * 0.35);
            else if (e.mods.isAltDown())
            {
                const int st = d > 0 ? 2 : -2, span = highPitch - lowPitch;
                lowPitch = juce::jlimit (24, 108 - span, lowPitch + st); highPitch = lowPitch + span;
            }
            else if (e.mods.isCtrlDown() || e.mods.isCommandDown())
            {
                const float at = (float) pitchOf (e.position.y);
                const int span = juce::jlimit (8, 60, (highPitch - lowPitch) + (d > 0 ? -2 : 2));
                const float frac = e.position.y / (float) juce::jmax (1, getHeight());
                lowPitch = juce::jlimit (24, 108 - span, (int) std::round (at - (1.0f - frac) * span)); highPitch = lowPitch + span;
            }
            else
            {
                const double at = beatOf (e.position.x);
                viewBeats = juce::jlimit (2.0, 96.0, viewBeats * (d > 0 ? 0.85 : 1.18));
                viewStart = juce::jmax (0.0, at - (e.position.x - keyW) / (double) (getWidth() - keyW) * viewBeats);
            }
            if (onView) onView();
            repaint();
        }
        float yOf (float pitch) const { return rulerH + (highPitch - pitch + 0.5f) * rowH(); }
        int pitchOf (float y) const { return highPitch - (int) std::floor ((y - rulerH) / rowH()); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (col::bg);
            const float rh = rowH();
            for (int p = lowPitch; p <= highPitch; ++p)
            {
                const bool black = juce::MidiMessage::isMidiNoteBlack (p);
                const float y = rulerH + (highPitch - p) * rh;
                g.setColour (black ? col::bg.darker (0.25f) : col::bg);
                if (scaleRoot >= 0)
                    g.setColour (! inScale (p) ? juce::Colour (0xff0c0a0f)
                                               : (((p - scaleRoot) % 12 + 12) % 12 == 0 ? juce::Colour (0xff3a2430) : col::panel2));
                g.fillRect ((float) keyW, y, (float) getWidth() - keyW, rh);
                g.setColour (col::line.withAlpha (0.45f)); g.drawHorizontalLine ((int) y, (float) keyW, (float) getWidth());
                g.setColour (black ? juce::Colour (0xff2a2530) : juce::Colour (0xffd9d3de));
                g.fillRect (0.0f, y + 0.5f, (float) keyW - 2, rh - 1.0f);
                if (p % 12 == 0)
                {
                    g.setColour (col::bg.withAlpha (0.8f)); g.setFont (juce::Font (juce::FontOptions (10.0f)));
                    g.drawText ("C" + juce::String (p / 12 - 1), 0, (int) y, keyW - 5, (int) rh, juce::Justification::centredRight);
                }
            }
            for (double b = std::floor (viewStart); b <= viewStart + viewBeats; b += grid)
            {
                if (b < viewStart) continue;
                const bool bar = std::fmod (b, 4.0) < 1e-6, beat = std::fmod (b, 1.0) < 1e-6;
                g.setColour (col::line.withAlpha (bar ? 1.0f : beat ? 0.55f : 0.25f));
                g.drawVerticalLine ((int) xOf (b), (float) rulerH, (float) getHeight());
            }
            // regla de tiempo
            g.setColour (col::panel); g.fillRect (0, 0, getWidth(), rulerH);
            g.setColour (col::line); g.drawHorizontalLine (rulerH - 1, 0.0f, (float) getWidth());
            for (double b = std::ceil (viewStart); b <= viewStart + viewBeats; b += 1.0)
            {
                const bool bar = std::fmod (b, 4.0) < 1e-6;
                const float x = xOf (b);
                g.setColour (bar ? col::dim : col::line);
                g.drawVerticalLine ((int) x, bar ? 3.0f : (float) rulerH - 6.0f, (float) rulerH - 1.0f);
                if (bar)
                {
                    g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (10.5f)));
                    g.drawText (juce::String ((int) (b / 4) + 1), (int) x + 3, 2, 30, rulerH - 4, juce::Justification::left);
                }
            }
            if (notes == nullptr) return;

            if (showWave) paintWave (g);
            for (int i = 0; i < (int) notes->size(); ++i) paintNote (g, (*notes)[(size_t) i], isSel (i));
            if (banding)
            {
                g.setColour (col::accent.withAlpha (0.12f)); g.fillRect (band);
                g.setColour (col::accent.withAlpha (0.8f)); g.drawRect (band, 1.0f);
            }
            if (showCurve) paintCurve (g);

            g.setColour (col::gold); const float px = xOf (playhead);
            g.drawVerticalLine ((int) px, 0.0f, (float) getHeight());
            juce::Path t; t.addTriangle (px - 5, 0, px + 5, 0, px, 7); g.fillPath (t);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.y < rulerH)
            {
                if (e.x >= keyW && onSeek) { seeking = true; onSeek (juce::jmax (0.0, beatOf (e.position.x))); }
                return;
            }
            if (e.x < keyW) { if (onAudition) onAudition (pitchOf (e.position.y)); return; }
            if (notes == nullptr) return;
            grabKeyboardFocus();
            if (tool == 3 || e.mods.isRightButtonDown()) { erasing = true; eraseAt (e.position); return; }
            if (tool == 5)
            {
                vibIdx = hit (e.position);
                if (vibIdx >= 0)
                {
                    auto& n = (*notes)[(size_t) vibIdx];
                    vibStartDepth = n.tension; vibStartRate = n.glide;
                    select (vibIdx); repaint();
                }
                return;
            }
            if (tool == 4)
            {
                vibIdx = hit (e.position);
                if (vibIdx >= 0)
                {
                    auto& n = (*notes)[(size_t) vibIdx];
                    if (n.vibDepth < 0.05f) n.vibDepth = 0.5f;            // un clic pone vibrato
                    vibStartDepth = n.vibDepth; vibStartRate = n.vibRate;
                    select (vibIdx); repaint();
                }
                return;
            }
            dragIdx = hit (e.position); resizing = false;
            const bool addMod = e.mods.isCtrlDown() || e.mods.isCommandDown() || e.mods.isShiftDown();
            if (dragIdx >= 0 && addMod)
            {
                // Ctrl / Mayus + clic: anadir o quitar de la seleccion
                if (isSel (dragIdx)) multi.erase (std::find (multi.begin(), multi.end(), dragIdx));
                else multi.push_back (dragIdx);
                selected = multi.empty() ? -1 : multi.back();
                if (onSelect) onSelect (selected);
                dragIdx = -1; repaint();
                return;
            }
            if (dragIdx >= 0)
            {
                auto& n = (*notes)[(size_t) dragIdx];
                resizing = e.position.x > xOf (n.start + n.len) - 6;
                dragStart = n.start; dragLen = n.len; dragPitch = n.pitch; downBeat = beatOf (e.position.x); downPitch = pitchOf (e.position.y);
                if (! isSel (dragIdx)) select (dragIdx);
                else { selected = dragIdx; if (onSelect) onSelect (dragIdx); }
                dragOrig.clear(); dragOrigLen.clear();
                for (int i : multi) { dragOrig.push_back ({ (*notes)[(size_t) i].start, (*notes)[(size_t) i].pitch }); dragOrigLen.push_back ((*notes)[(size_t) i].len); }
                if (onAudition && ! resizing) onAudition (n.pitch);
            }
            else if (tool == 0)
            {
                // arrastrar en vacio: rectangulo para seleccionar varias
                banding = true; band = { e.position, e.position };
                if (! addMod) select (-1);
                return;
            }
            else if (tool == 1)
            {
                Note n; n.start = std::floor (beatOf (e.position.x) / grid) * grid; n.len = grid;
                n.pitch = snap ? snapPitch (pitchOf (e.position.y)) : pitchOf (e.position.y);
                if (onAudition) onAudition (n.pitch);
                n.lyric = "la"; n.phon = "l a";
                if (! notes->empty()) { auto& last = notes->back(); n.vibDepth = last.vibDepth; n.vibRate = last.vibRate;
                                         n.breath = last.breath; n.tension = last.tension; n.glide = last.glide; }
                notes->push_back (n); dragIdx = (int) notes->size() - 1; resizing = true;
                dragStart = n.start; dragLen = n.len; downBeat = n.start + n.len; downPitch = n.pitch; dragPitch = n.pitch;
                select (dragIdx);
            }
            else select (-1);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (seeking) { if (onSeek) onSeek (juce::jmax (0.0, beatOf (e.position.x))); return; }
            if (tool == 5)
            {
                if (vibIdx < 0 || vibIdx >= (int) notes->size()) return;
                auto& n = (*notes)[(size_t) vibIdx];
                const float dy = (float) -e.getDistanceFromDragStartY() / 120.0f, dx = (float) e.getDistanceFromDragStartX() / 200.0f;
                n.tension = juce::jlimit (0.0f, 1.0f, vibStartDepth + dy);   // arriba / abajo: cuanto se pasa al llegar a la nota
                n.glide = juce::jlimit (0.0f, 1.0f, vibStartRate + dx);      // izquierda / derecha: transicion mas corta o mas larga
                if (onSelect) onSelect (vibIdx);
                repaint();
                return;
            }
            if (tool == 4)
            {
                if (vibIdx < 0 || vibIdx >= (int) notes->size()) return;
                auto& n = (*notes)[(size_t) vibIdx];
                const float dy = (float) -e.getDistanceFromDragStartY() / 120.0f, dx = (float) e.getDistanceFromDragStartX() / 200.0f;
                n.vibDepth = juce::jlimit (0.0f, 1.0f, vibStartDepth + dy);      // arriba / abajo: profundidad
                n.vibRate = juce::jlimit (0.0f, 1.0f, vibStartRate + dx);        // izquierda / derecha: velocidad
                if (onSelect) onSelect (vibIdx);
                repaint();
                return;
            }
            if (erasing) { eraseAt (e.position); return; }
            if (banding)
            {
                band = juce::Rectangle<float> (e.mouseDownPosition, e.position);
                multi.clear();
                for (int i = 0; i < (int) notes->size(); ++i)
                    if (noteRect ((*notes)[(size_t) i]).intersects (band)) multi.push_back (i);
                selected = multi.empty() ? -1 : multi.front();
                repaint();
                return;
            }
            if (dragIdx < 0 || notes == nullptr) return;
            auto& n = (*notes)[(size_t) dragIdx];
            const double db = std::round ((beatOf (e.position.x) - downBeat) / grid) * grid;
            const int dp = pitchOf (e.position.y) - downPitch;
            if (multi.size() > 1 && dragOrig.size() == multi.size())
            {
                // mover / alargar todas las seleccionadas juntas
                for (size_t k = 0; k < multi.size(); ++k)
                {
                    auto& m = (*notes)[(size_t) multi[k]];
                    if (resizing) m.len = juce::jmax (grid, dragOrigLen[k] + db);
                    else
                    {
                        m.start = juce::jmax (0.0, dragOrig[k].first + db);
                        int np = juce::jlimit (lowPitch, highPitch, dragOrig[k].second + dp);
                        if (snap) np = snapPitch (np);
                        m.pitch = np;
                    }
                }
                if (! resizing && onAudition && n.pitch != lastAud) { lastAud = n.pitch; onAudition (n.pitch); }
                repaint();
                return;
            }
            if (resizing) n.len = juce::jmax (grid, dragLen + db);
            else
            {
                n.start = juce::jmax (0.0, dragStart + db);
                int np = juce::jlimit (lowPitch, highPitch, dragPitch + dp);
                if (snap) np = snapPitch (np);
                if (np != n.pitch && onAudition) onAudition (np);
                n.pitch = np;
            }
            repaint();
        }
        void mouseMove (const juce::MouseEvent& e) override
        {
            if (e.y < rulerH) { setMouseCursor (juce::MouseCursor::PointingHandCursor); return; }
            const int h = hit (e.position);
            const bool edge = h >= 0 && e.position.x > xOf ((*notes)[(size_t) h].start + (*notes)[(size_t) h].len) - 6;
            setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor
                                 : h >= 0 ? juce::MouseCursor::DraggingHandCursor
                                          : tool == 1 ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
            if (tool == 3) setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            if (tool == 4 || tool == 5) setMouseCursor (h >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }
        juce::Rectangle<float> phonRect (const Note& n) const
        {
            auto r = noteRect (n);
            return r.translated (0, -r.getHeight() - 1).withWidth (juce::jmax (60.0f, r.getWidth())).reduced (3, 0);
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            // doble clic encima de una nota: cambiar sus fonemas
            if (notes != nullptr)
                for (int i = (int) notes->size(); --i >= 0;)
                    if (phonRect ((*notes)[(size_t) i]).expanded (0, 2).contains (e.position) && ! noteRect ((*notes)[(size_t) i]).contains (e.position))
                    {
                        auto* ed = new juce::TextEditor();
                        ed->setText ((*notes)[(size_t) i].phon); ed->selectAll();
                        ed->setTooltip (es ("Fonemas separados por espacios (ej.: k e  \xc2\xb7  ch i  \xc2\xb7  x o). Vac\xc3\xado = volver a los de la letra"));
                        ed->setBounds (phonRect ((*notes)[(size_t) i]).toNearestInt().expanded (2, 4).withWidth (juce::jmax (90, (int) phonRect ((*notes)[(size_t) i]).getWidth())));
                        addAndMakeVisible (ed); ed->grabKeyboardFocus();
                        auto finish = [this, ed, i]
                        {
                            if (i < (int) notes->size())
                            {
                                auto& n = (*notes)[(size_t) i];
                                const auto t = ed->getText().trim().toLowerCase().replace ("[", " ").replace ("]", " ");
                                if (t.isEmpty()) { n.phon = toPhon (n.lyric); n.phonEdited = false; }
                                else { juce::StringArray p; p.addTokens (t, " ,", ""); p.removeEmptyStrings(); n.phon = p.joinIntoString (" "); n.phonEdited = true; }
                                if (onChanged) onChanged();
                            }
                            juce::MessageManager::callAsync ([this, ed] { removeChildComponent (ed); delete ed; repaint(); });
                        };
                        ed->onReturnKey = finish; ed->onFocusLost = finish; ed->onEscapeKey = finish;
                        return;
                    }
            const int h = hit (e.position); if (h < 0) return;
            auto* ed = new juce::TextEditor();
            ed->setText ((*notes)[(size_t) h].lyric); ed->selectAll();
            auto r = noteRect ((*notes)[(size_t) h]).toNearestInt().expanded (0, 3).withWidth (juce::jmax (70, (int) noteRect ((*notes)[(size_t) h]).getWidth()));
            ed->setBounds (r); addAndMakeVisible (ed); ed->grabKeyboardFocus();
            auto finish = [this, ed, h]
            {
                if (h < (int) notes->size()) { (*notes)[(size_t) h].lyric = ed->getText().trim(); (*notes)[(size_t) h].phon = toPhon (ed->getText().trim()); (*notes)[(size_t) h].phonEdited = false;
                                               if (onChanged) onChanged(); }
                juce::MessageManager::callAsync ([this, ed] { removeChildComponent (ed); delete ed; repaint(); });
            };
            ed->onReturnKey = finish; ed->onFocusLost = finish; ed->onEscapeKey = finish;
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (seeking) { seeking = false; return; }
            if (tool == 4 || tool == 5) { if (vibIdx >= 0 && onChanged) onChanged(); vibIdx = -1; return; }
            if (banding) { banding = false; if (onSelect) onSelect (selected); repaint(); return; }
            if (erasing) { erasing = false; if (erased && onChanged) onChanged(); erased = false; return; }
            if (dragIdx >= 0 && onChanged) onChanged();
            dragIdx = -1;
        }
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::spaceKey) { if (onSpace) onSpace(); return true; }
            if (k == juce::KeyPress ('a', juce::ModifierKeys::ctrlModifier, 0) || k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
            { selectAll(); return true; }
            if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && ! multi.empty() && notes != nullptr)
            {
                auto del = multi;
                std::sort (del.begin(), del.end(), std::greater<int>());
                for (int i : del) if (i >= 0 && i < (int) notes->size()) notes->erase (notes->begin() + i);
                select (-1); if (onChanged) onChanged(); return true;
            }
            return false;
        }

        // Fonetica simple en espanol, solo para mostrar encima de la nota
        static juce::String toPhon (const juce::String& s)
        {
            juce::String out; auto t = s.toLowerCase();
            for (int i = 0; i < t.length(); ++i)
            {
                auto c = t[i]; juce::String p;
                if (c == 'q' && t[i + 1] == 'u') { p = "k"; ++i; }
                else if (c == 'c' && (t[i + 1] == 'h')) { p = "ch"; ++i; }
                else if (c == 'l' && t[i + 1] == 'l') { p = "y"; ++i; }
                else if (c == 'c') p = (t[i + 1] == 'e' || t[i + 1] == 'i') ? "s" : "k";
                else if (c == 'z') p = "s";
                else if (c == 'v') p = "b";
                else if (c == 'h') continue;
                else if (c == 'j') p = "x";
                else if (c == 'g' && (t[i + 1] == 'e' || t[i + 1] == 'i')) p = "x";
                else if (juce::CharacterFunctions::isLetter (c)) p = juce::String::charToString (c);
                else continue;
                out << (out.isEmpty() ? "" : " ") << p;
            }
            return out;
        }

    private:
        int dragIdx = -1, dragPitch = 0, downPitch = 0; bool resizing = false, erasing = false, erased = false;
        int vibIdx = -1, lastAud = -1; float vibStartDepth = 0.0f, vibStartRate = 0.5f;
        void eraseAt (juce::Point<float> p)
        {
            const int h = hit (p);
            if (h < 0 || notes == nullptr) return;
            notes->erase (notes->begin() + h);
            erased = true;
            select (-1);
        }
        double dragStart = 0, dragLen = 0, downBeat = 0;

        void select (int i)
        {
            selected = i;
            multi.clear();
            if (i >= 0) multi.push_back (i);
            if (onSelect) onSelect (i);
            repaint();
        }
        // seleccion de varias notas
    public:
        std::vector<int> multi;
        bool isSel (int i) const { return std::find (multi.begin(), multi.end(), i) != multi.end(); }
        void selectAll()
        {
            if (notes == nullptr) return;
            multi.clear(); for (int i = 0; i < (int) notes->size(); ++i) multi.push_back (i);
            selected = multi.empty() ? -1 : 0;
            if (onSelect) onSelect (selected);
            repaint();
        }
    private:
        bool banding = false; juce::Rectangle<float> band;
        std::vector<std::pair<double, int>> dragOrig;   // inicio y tono de cada nota seleccionada al empezar a arrastrar
        std::vector<double> dragOrigLen;
        juce::Rectangle<float> noteRect (const Note& n) const
        {
            const float rh = rowH();
            return { xOf (n.start) + 1.0f, yOf ((float) n.pitch) - rh * 0.5f + 1.0f, xOf (n.start + n.len) - xOf (n.start) - 2.0f, rh - 2.0f };
        }
        int hit (juce::Point<float> p) const
        {
            if (notes == nullptr) return -1;
            for (int i = (int) notes->size(); --i >= 0;) if (noteRect ((*notes)[(size_t) i]).expanded (0, 2).contains (p)) return i;
            return -1;
        }
        void paintNote (juce::Graphics& g, const Note& n, bool sel)
        {
            auto r = noteRect (n);
            g.setColour (sel ? col::accent.brighter (0.25f) : col::accent.withAlpha (0.85f));
            g.fillRoundedRectangle (r, 4.0f);
            if (sel) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r, 4.0f, 1.4f); }
            g.setColour (juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            g.drawText (n.lyric, r.withTrimmedLeft (5).withWidth (juce::jmax (r.getWidth() - 5, 60.0f)), juce::Justification::centredLeft, false);
            g.setColour (n.phonEdited ? col::gold : col::dim); g.setFont (juce::Font (juce::FontOptions (10.5f)));
            juce::StringArray ph; ph.addTokens (n.phon, " ", ""); ph.removeEmptyStrings();
            juce::String shown; for (auto& x : ph) shown << "[" << x << "]";
            g.drawText (shown, phonRect (n), juce::Justification::bottomLeft, false);
        }
        // Curva de tono: transiciones suaves entre notas + vibrato en notas largas
        void paintCurve (juce::Graphics& g)
        {
            auto ns = *notes;
            std::sort (ns.begin(), ns.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
            juce::Path p; bool started = false;
            for (size_t i = 0; i < ns.size(); ++i)
            {
                auto& n = ns[i];
                const double steps = juce::jmax (8.0, n.len * 24.0);
                for (int k = 0; k <= (int) steps; ++k)
                {
                    const double b = n.start + n.len * k / steps;
                    float pitch = (float) n.pitch;
                    const double into = b - n.start;
                    if (i > 0 && into < 0.25 * (0.4 + n.glide)) // entrada desde la nota anterior
                    {
                        const float prev = (float) ns[i - 1].pitch, t = (float) (into / (0.25 * (0.4 + n.glide)));
                        const float s = t * t * (3 - 2 * t);
                        pitch = prev + (pitch - prev) * s - (1 - s) * 0.25f;
                    }
                    if (n.len >= 1.0 && into > 0.6)
                    {
                        const float ramp = (float) juce::jmin (1.0, (into - 0.6) / 0.6);
                        const float env = pitchCurves != nullptr ? juce::jmax (0.0f, 1.0f + pitchCurves->at (Curves::pVibrato, b)) : 1.0f;
                        pitch += env * ramp * n.vibDepth * 0.55f * std::sin ((float) (into * (4.0 + n.vibRate * 6.0) * juce::MathConstants<double>::twoPi / 2));
                    }
                    if (pitchCurves != nullptr) pitch += pitchCurves->at (0, b) * 2.0f;
                    const float x = xOf (b), y = yOf (pitch);
                    if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
                }
                const bool gap = i + 1 < ns.size() && ns[i + 1].start - (n.start + n.len) > 0.6;
                if (gap) started = false;
            }
            g.setColour (col::text.withAlpha (0.55f));
            g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        void paintWave (juce::Graphics& g)
        {
            g.setColour (col::text.withAlpha (0.07f));
            for (auto& n : *notes)
            {
                const float y = yOf ((float) n.pitch) + rowH() * 2.2f;
                juce::Path w; const float x0 = xOf (n.start), x1 = xOf (n.start + n.len);
                w.startNewSubPath (x0, y);
                for (float x = x0; x <= x1; x += 2)
                {
                    const float t = (x - x0) / juce::jmax (1.0f, x1 - x0);
                    w.lineTo (x, y - rowH() * 1.1f * std::sin (t * juce::MathConstants<float>::pi) * (0.7f + 0.3f * std::sin (x * 0.4f)));
                }
                for (float x = x1; x >= x0; x -= 2)
                {
                    const float t = (x - x0) / juce::jmax (1.0f, x1 - x0);
                    w.lineTo (x, y + rowH() * 1.1f * std::sin (t * juce::MathConstants<float>::pi) * (0.7f + 0.3f * std::sin (x * 0.4f)));
                }
                w.closeSubPath(); g.fillPath (w);
            }
        }
    };

    // ---------- Curvas de expresion (panel de abajo): tono, volumen, respiracion, tension, formante ----------
    class ParamLane : public juce::Component
    {
    public:
        Curves* curves = nullptr;
        std::vector<Note>* notes = nullptr;
        Roll* roll = nullptr;                    // para seguir el mismo zoom y posicion
        int param = 0, tool = 0;                 // 0 lapiz, 1 linea, 2 goma
        std::function<void()> onChanged;
        static constexpr int tabsH = 30, toolW = 46;

        static juce::String name (int p)
        {
            static const char* n[8] = { "Tono", "Respiraci\xc3\xb3n", "Aire", "Falsete", "Tensi\xc3\xb3n", "Energ\xc3\xad" "a", "Formante", "Vibrato" };
            return es (n[juce::jlimit (0, 7, p)]);
        }
        static juce::String rangeText (int p, bool top)
        {
            switch (p)
            {
                case 0: return top ? "+2 st" : "-2 st";
                case 2: return top ? "m\xc3\xa1s aire" : "menos aire";
                case 3: return top ? "falsete" : "pecho";
                case 4: return top ? "tensa" : "suave";
                case 5: return top ? "+12 dB" : "-12 dB";
                case 6: return top ? "aguda" : "grave";
                case 7: return top ? "2x" : "0x";
                default: return top ? "+" : "-";
            }
        }
        juce::Rectangle<int> area() const { return getLocalBounds().withTrimmedLeft (toolW).withTrimmedBottom (tabsH).reduced (0, 6); }
        juce::Rectangle<int> tabRect (int p) const
        {
            auto t = getLocalBounds().removeFromBottom (tabsH).withTrimmedLeft (toolW + 24);
            const int w = juce::jmin (120, t.getWidth() / Curves::numParams);
            return { t.getCentreX() - w * Curves::numParams / 2 + p * w, t.getY() + 3, w - 4, tabsH - 6 };
        }
        juce::Rectangle<int> toolRect (int k) const
        {
            const int h = juce::jlimit (22, 34, (getHeight() - tabsH - 12) / 3 - 4);
            return { 8, 6 + k * (h + 4), toolW - 14, h };
        }
        juce::Rectangle<int> resetRect() const { return { 4, getHeight() - tabsH + 4, toolW + 20, tabsH - 8 }; }

        float xOf (double beat) const
        {
            auto a = area();
            if (roll == nullptr) return (float) a.getX();
            const float rx = roll->xOf (beat);                // en coordenadas del piano roll
            return (float) a.getX() + (rx - (float) Roll::keyW) * a.getWidth() / (float) juce::jmax (1, roll->getWidth() - Roll::keyW);
        }
        double beatOf (float x) const
        {
            auto a = area();
            if (roll == nullptr) return 0.0;
            return roll->viewStart + (x - a.getX()) / (double) juce::jmax (1, a.getWidth()) * roll->viewBeats;
        }
        float yOf (float v) const { auto a = area(); return a.getCentreY() - v * a.getHeight() * 0.5f; }
        float valOf (float y) const { auto a = area(); return juce::jlimit (-1.0f, 1.0f, (a.getCentreY() - y) / (a.getHeight() * 0.5f)); }

        juce::Rectangle<int> addBreathRect() const { return { 4, 8, toolW - 6, juce::jmax (40, getHeight() - tabsH - 16) }; }
        juce::Rectangle<float> breathRect (const Curves::BreathEv& b) const
        {
            auto a = area().toFloat();
            const float x0 = xOf (b.start), x1 = xOf (b.start + b.len);
            const float h = a.getHeight() * (0.35f + 0.6f * b.level);
            return { x0, a.getBottom() - h, juce::jmax (4.0f, x1 - x0), h };
        }
        int hitBreath (juce::Point<float> p) const
        {
            if (curves == nullptr) return -1;
            for (int i = (int) curves->breaths.size(); --i >= 0;) if (breathRect (curves->breaths[(size_t) i]).contains (p)) return i;
            return -1;
        }
        double newBreathAt = -1.0;       // donde poner la siguiente (el panel lo rellena con la nota elegida)

        void paint (juce::Graphics& g) override
        {
            g.fillAll (col::panel);
            g.setColour (col::line); g.drawHorizontalLine (0, 0.0f, (float) getWidth());
            auto a = area();
            g.setColour (col::bg); g.fillRect (a);
            if (param == Curves::pBreath)
            {
                paintBreaths (g); paintTabs (g);
                auto rr = resetRect().toFloat();
                g.setColour (col::panel2); g.fillRoundedRectangle (rr, 5.0f);
                g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (10.5f)));
                g.drawText ("Reset", resetRect(), juce::Justification::centred);
                return;
            }
            // herramientas
            static const char* tips[3] = { "lapiz", "linea", "goma" };
            for (int k = 0; k < 3; ++k)
            {
                auto r = toolRect (k).toFloat();
                g.setColour (tool == k ? col::accent.withAlpha (0.25f) : col::panel2); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (tool == k ? col::accent : col::line); g.drawRoundedRectangle (r, 6.0f, 1.0f);
                g.setColour (tool == k ? col::accent : col::text);
                const auto c = r.getCentre(); juce::Path p;
                if (k == 0) { p.startNewSubPath (c.x - 8, c.y + 6); p.cubicTo (c.x - 3, c.y - 8, c.x + 2, c.y + 8, c.x + 8, c.y - 6); g.strokePath (p, juce::PathStrokeType (2.0f)); }
                else if (k == 1) { g.drawLine (c.x - 8, c.y + 7, c.x + 8, c.y - 7, 2.0f); g.fillEllipse (c.x - 10, c.y + 5, 4, 4); g.fillEllipse (c.x + 6, c.y - 9, 4, 4); }
                else { juce::Path e; e.addRoundedRectangle (-9.0f, -4.5f, 18.0f, 9.0f, 2.0f); e.applyTransform (juce::AffineTransform::rotation (-0.6f).translated (c.x, c.y)); g.strokePath (e, juce::PathStrokeType (1.6f)); }
                juce::ignoreUnused (tips);
            }
            {
                auto rr = resetRect().toFloat();
                g.setColour (col::panel2); g.fillRoundedRectangle (rr, 5.0f);
                g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (10.5f)));
                g.drawText ("Reset", resetRect(), juce::Justification::centred);
            }
            // rejilla y notas de fondo
            if (roll != nullptr)
            {
                for (double b = std::floor (roll->viewStart); b <= roll->viewStart + roll->viewBeats; b += 1.0)
                {
                    g.setColour (col::line.withAlpha (std::fmod (b, 4.0) < 1e-6 ? 0.9f : 0.35f));
                    g.drawVerticalLine ((int) xOf (b), (float) a.getY(), (float) a.getBottom());
                }
            }
            if (notes != nullptr)
                for (auto& n : *notes)
                {
                    const float x0 = xOf (n.start), x1 = xOf (n.start + n.len);
                    if (x1 < a.getX() || x0 > a.getRight()) continue;
                    juce::Path w; w.startNewSubPath (x0, (float) a.getBottom());
                    for (float x = x0; x <= x1; x += 2.0f)
                    {
                        const float t = (x - x0) / juce::jmax (1.0f, x1 - x0);
                        w.lineTo (x, a.getBottom() - a.getHeight() * 0.55f * std::pow (std::sin (t * juce::MathConstants<float>::pi), 0.35f));
                    }
                    w.lineTo (x1, (float) a.getBottom()); w.closeSubPath();
                    g.setColour (col::accent.withAlpha (0.12f)); g.fillPath (w);
                    g.setColour (col::line.withAlpha (0.8f)); g.drawVerticalLine ((int) x0, (float) a.getY(), (float) a.getBottom());
                }
            g.setColour (col::dim.withAlpha (0.6f));
            const float dashes[] = { 4.0f, 4.0f };
            for (float yv : { 0.5f, -0.5f }) g.drawDashedLine ({ (float) a.getX(), yOf (yv), (float) a.getRight(), yOf (yv) }, dashes, 2, 1.0f);
            g.setColour (col::dim); g.drawHorizontalLine ((int) yOf (0.0f), (float) a.getX(), (float) a.getRight());
            g.setFont (juce::Font (juce::FontOptions (10.0f)));
            g.drawText (rangeText (param, true), a.getX() + 4, a.getY() + 1, 60, 12, juce::Justification::left);
            g.drawText (rangeText (param, false), a.getX() + 4, a.getBottom() - 13, 60, 12, juce::Justification::left);
            // curva
            if (curves != nullptr && roll != nullptr)
            {
                juce::Path p; bool started = false;
                const double step = roll->viewBeats / juce::jmax (1, a.getWidth()) * 2.0;
                for (double b = roll->viewStart; b <= roll->viewStart + roll->viewBeats; b += step)
                {
                    const float x = xOf (b), y = yOf (curves->at (param, b));
                    if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
                }
                g.setColour (col::gold); g.strokePath (p, juce::PathStrokeType (1.8f));
            }
            if (lineActive)
            {
                g.setColour (col::gold.withAlpha (0.6f));
                g.drawLine (lineA.x, lineA.y, lineB.x, lineB.y, 1.5f);
            }
            paintTabs (g);
        }
        void paintTabs (juce::Graphics& g)
        {
            // pestanas
            for (int k = 0; k < Curves::numParams; ++k)
            {
                auto r = tabRect (k).toFloat();
                const bool sel = k == param, used = curves != nullptr && ! curves->empty (k);
                if (sel) { g.setColour (col::panel2.brighter (0.15f)); g.fillRoundedRectangle (r, 6.0f); }
                g.setColour (sel ? col::text : col::dim);
                g.setFont (juce::Font (juce::FontOptions (12.5f, sel ? juce::Font::bold : juce::Font::plain)));
                g.drawText (name (k), r.toNearestInt(), juce::Justification::centred);
                if (used) { g.setColour (col::gold); g.fillEllipse (r.getRight() - 9, r.getY() + 4, 5, 5); }
            }
        }

        void paintBreaths (juce::Graphics& g)
        {
            auto a = area();
            {
                auto r = addBreathRect().toFloat();
                g.setColour (col::panel2); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (col::line); g.drawRoundedRectangle (r, 6.0f, 1.0f);
                g.setColour (col::text); g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
                g.drawFittedText (es ("A\xc3\xb1" "adir\nresp."), addBreathRect(), juce::Justification::centred, 2);
            }
            if (roll != nullptr)
                for (double b = std::floor (roll->viewStart); b <= roll->viewStart + roll->viewBeats; b += 1.0)
                {
                    g.setColour (col::line.withAlpha (std::fmod (b, 4.0) < 1e-6 ? 0.9f : 0.35f));
                    g.drawVerticalLine ((int) xOf (b), (float) a.getY(), (float) a.getBottom());
                }
            if (notes != nullptr)
                for (auto& n : *notes)
                {
                    const float x0 = xOf (n.start), x1 = xOf (n.start + n.len);
                    g.setColour (col::accent.withAlpha (0.10f)); g.fillRect (juce::Rectangle<float> (x0, (float) a.getY(), x1 - x0, (float) a.getHeight()));
                }
            if (curves == nullptr) return;
            for (int i = 0; i < (int) curves->breaths.size(); ++i)
            {
                auto r = breathRect (curves->breaths[(size_t) i]);
                g.setColour (juce::Colour (0xff9d8cff).withAlpha (i == selBreath ? 1.0f : 0.85f)); g.fillRoundedRectangle (r, 4.0f);
                if (i == selBreath) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r, 4.0f, 1.4f); }
                g.setColour (col::bg); g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
                g.drawText ("Resp.", r.reduced (4, 2).toNearestInt(), juce::Justification::centredLeft, true);
            }
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (10.5f)));
            g.drawText (es ("Arrastra para mover \xc2\xb7 borde derecho = duraci\xc3\xb3n \xc2\xb7 arriba/abajo = fuerza \xc2\xb7 clic derecho = borrar"),
                        a.reduced (6, 2), juce::Justification::topRight, true);
        }
        int selBreath = -1, breathDrag = 0;          // 0 mover, 1 alargar
        Curves::BreathEv breathOrig;

        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int k = 0; k < Curves::numParams; ++k) if (tabRect (k).contains (e.getPosition())) { param = k; repaint(); return; }
            if (param == Curves::pBreath && curves != nullptr)
            {
                if (resetRect().contains (e.getPosition())) { curves->breaths.clear(); selBreath = -1; changed(); return; }
                if (addBreathRect().contains (e.getPosition()))
                {
                    Curves::BreathEv b;
                    b.start = newBreathAt >= 0.0 ? newBreathAt : (roll != nullptr ? roll->viewStart + 0.5 : 0.0);
                    b.start = juce::jmax (0.0, b.start); b.len = 0.5;
                    curves->breaths.push_back (b);
                    selBreath = (int) curves->breaths.size() - 1;
                    changed();
                    return;
                }
                selBreath = hitBreath (e.position);
                if (selBreath >= 0 && e.mods.isRightButtonDown())
                {
                    curves->breaths.erase (curves->breaths.begin() + selBreath); selBreath = -1; changed(); return;
                }
                if (selBreath >= 0)
                {
                    breathOrig = curves->breaths[(size_t) selBreath];
                    breathDrag = e.position.x > breathRect (breathOrig).getRight() - 6 ? 1 : 0;
                }
                repaint();
                return;
            }
            for (int k = 0; k < 3; ++k) if (toolRect (k).contains (e.getPosition())) { tool = k; repaint(); return; }
            if (resetRect().contains (e.getPosition()))
            {
                if (curves != nullptr) { curves->v[(size_t) param].clear(); changed(); }
                return;
            }
            if (! area().contains (e.getPosition()) || curves == nullptr) return;
            last = e.position;
            if (tool == 1) { lineActive = true; lineA = lineB = e.position; repaint(); return; }
            apply (e.position, e.position);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (param == Curves::pBreath)
            {
                if (curves == nullptr || selBreath < 0 || selBreath >= (int) curves->breaths.size()) return;
                auto& b = curves->breaths[(size_t) selBreath];
                const double db = beatOf (e.position.x) - beatOf (e.mouseDownPosition.x);
                const double q = 1.0 / 16.0;
                if (breathDrag == 1) b.len = juce::jlimit (0.125, 2.0, std::round ((breathOrig.len + db) / q) * q);
                else
                {
                    b.start = juce::jmax (0.0, std::round ((breathOrig.start + db) / q) * q);
                    b.level = juce::jlimit (0.1f, 1.0f, breathOrig.level - (float) e.getDistanceFromDragStartY() / (float) juce::jmax (1, area().getHeight()));
                }
                dirty = true; repaint();
                return;
            }
            if (curves == nullptr || ! area().contains (e.getMouseDownPosition())) return;
            if (tool == 1) { lineB = e.position; repaint(); return; }
            apply (last, e.position);
            last = e.position;
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (param == Curves::pBreath) { if (dirty) changed(); return; }
            if (lineActive && curves != nullptr)
            {
                lineActive = false;
                auto a = lineA, b = lineB;
                if (a.x > b.x) std::swap (a, b);
                const double b0 = beatOf (a.x), b1 = beatOf (b.x);
                const float v0 = valOf (a.y), v1 = valOf (b.y);
                for (double bt = b0; bt <= b1; bt += 1.0 / Curves::res)
                    curves->set (param, bt, v0 + (v1 - v0) * (float) ((bt - b0) / juce::jmax (1e-6, b1 - b0)));
                changed();
            }
            else if (dirty) changed();
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (roll != nullptr) roll->mouseWheelMove (e.getEventRelativeTo (roll), w);
        }

    private:
        juce::Point<float> last, lineA, lineB;
        bool lineActive = false, dirty = false;
        void apply (juce::Point<float> from, juce::Point<float> to)
        {
            if (from.x > to.x) std::swap (from, to);
            const double b0 = beatOf (from.x), b1 = beatOf (to.x);
            const float v0 = tool == 2 ? 0.0f : valOf (from.y), v1 = tool == 2 ? 0.0f : valOf (to.y);
            if (b1 - b0 < 1.0 / Curves::res) curves->set (param, b0, v1);
            else for (double bt = b0; bt <= b1; bt += 1.0 / Curves::res)
                curves->set (param, bt, v0 + (v1 - v0) * (float) ((bt - b0) / (b1 - b0)));
            dirty = true;
            repaint();
        }
        void changed() { dirty = false; curves->trim(); repaint(); if (onChanged) onChanged(); }
    };

    // ---------- Perilla con etiqueta ----------
    struct Knob : public juce::Component
    {
        juce::Slider s; juce::String label;
        Knob (juce::String l, float v, juce::Colour c = col::accent) : label (std::move (l))
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRange (0, 1); s.setValue (v, juce::dontSendNotification);
            s.setColour (juce::Slider::rotarySliderFillColourId, c);
            s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            addAndMakeVisible (s);
        }
        void resized() override { s.setBounds (getLocalBounds().withTrimmedBottom (15)); }
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (label, getLocalBounds().removeFromBottom (15), juce::Justification::centred);
        }
    };

    // ---------- Estilo vocal (fila con 3 perillas) ----------
    struct StyleRow : public juce::Component
    {
        juce::String name; bool on = false;
        Knob tone { "Tono", 0.5f }, timbre { "Timbre", 0.5f }, dic { es ("Dicci\xc3\xb3n"), 0.5f };
        juce::Slider amount;
        StyleRow (juce::String n, float a, float t1, float t2, float t3) : name (std::move (n))
        {
            on = a > 0.01f;
            tone.s.setValue (t1); timbre.s.setValue (t2); dic.s.setValue (t3);
            for (auto* k : { &tone, &timbre, &dic }) addAndMakeVisible (k);
            amount.setSliderStyle (juce::Slider::LinearHorizontal); amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            amount.setRange (0, 1); amount.setValue (a, juce::dontSendNotification);
            amount.setColour (juce::Slider::trackColourId, col::accent);
            amount.onValueChange = [this] { on = amount.getValue() > 0.01f; refresh(); };
            addAndMakeVisible (amount);
            refresh();
        }
        void refresh() { for (auto* k : { &tone, &timbre, &dic }) k->s.setEnabled (on); repaint(); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 6);
            auto top = r.removeFromTop (20);
            amount.setBounds (top.removeFromRight (110));
            r.removeFromTop (4);
            const int w = r.getWidth() / 3;
            tone.setBounds (r.removeFromLeft (w)); timbre.setBounds (r.removeFromLeft (w)); dic.setBounds (r);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2, 2);
            g.setColour (on ? col::panel2 : col::panel2.withAlpha (0.5f)); g.fillRoundedRectangle (r, 7.0f);
            if (on) { g.setColour (col::accent.withAlpha (0.45f)); g.drawRoundedRectangle (r, 7.0f, 1.0f); }
            g.setColour (on ? col::text : col::dim);
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            g.drawText (name, getLocalBounds().reduced (12, 6).removeFromTop (20), juce::Justification::centredLeft);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.setColour (col::dim);
            g.drawText (juce::String (juce::roundToInt (amount.getValue() * 100)) + "%",
                        getLocalBounds().reduced (10, 6).removeFromTop (20).withTrimmedRight (112).removeFromRight (40),
                        juce::Justification::centredRight);
        }
    };

    // ---------- Ajustes que se mandan al servidor ----------
    struct Settings
    {
        juce::String voiceId;            // "" = voz guia sin convertir
        juce::String language = "es";
        float soft = 0, urban = 0, power = 0, whisper = 0;
        float cents = 0, bright = 0, diction = 0.5f, gender = 0.5f;
    };

    // ---------- Panel de la derecha ----------
    class Side : public juce::Component
    {
    public:
        juce::ComboBox voice, language;
        juce::StringArray voiceIds;
        juce::OwnedArray<StyleRow> styles;
        Knob vibD { "Vibrato", 0.4f, col::gold }, vibR { "Velocidad", 0.5f, col::gold },
             breath { es ("Respiraci\xc3\xb3n"), 0.2f, col::gold }, tension { es ("Tensi\xc3\xb3n"), 0.5f, col::gold },
             glide { es ("Transici\xc3\xb3n"), 0.5f, col::gold }, gender { es ("G\xc3\xa9nero"), 0.5f, col::gold };
        juce::String noteInfo = es ("Sin nota elegida: los cambios van a todas");
        std::function<void()> onNoteKnob;          // vibrato, respiracion... cambiados

        Side()
        {
            setVoices ({ "Yeli Rouge", "loren", "electra", "kimii" }, { "a", "b", "c", "d" }, "a");
            language.addItem (es ("Espa\xc3\xb1ol"), 1); language.addItem (es ("Ingl\xc3\xa9s"), 2);
            language.setSelectedId (1, juce::dontSendNotification);
            addAndMakeVisible (voice); addAndMakeVisible (language);
            styles.add (new StyleRow ("Suave", 0.7f, 0.45f, 0.55f, 0.5f));
            styles.add (new StyleRow ("Urbano", 0.5f, 0.6f, 0.5f, 0.65f));
            styles.add (new StyleRow ("Potente", 0.0f, 0.5f, 0.5f, 0.5f));
            styles.add (new StyleRow ("Susurro", 0.0f, 0.5f, 0.5f, 0.5f));
            for (auto* s : styles) addAndMakeVisible (s);
            for (auto* k : { &vibD, &vibR, &breath, &tension, &glide, &gender }) addAndMakeVisible (k);
            for (auto* k : { &vibD, &vibR, &breath, &tension, &glide })
                k->s.onValueChange = [this] { if (! loading && onNoteKnob) onNoteKnob(); };
        }

        void setVoices (const juce::StringArray& names, const juce::StringArray& ids, const juce::String& active)
        {
            voice.clear (juce::dontSendNotification); voiceIds.clear();
            voice.addItem (es ("Voz gu\xc3\xad" "a (sin convertir)"), 1); voiceIds.add ({});
            for (int i = 0; i < names.size(); ++i) { voice.addItem (names[i], i + 2); voiceIds.add (ids[i]); }
            const int at = ids.indexOf (active);
            voice.setSelectedId (at >= 0 ? at + 2 : (names.isEmpty() ? 1 : 2), juce::dontSendNotification);
        }

        void showNote (const Note* n)
        {
            loading = true;
            if (n != nullptr)
            {
                vibD.s.setValue (n->vibDepth); vibR.s.setValue (n->vibRate); breath.s.setValue (n->breath);
                tension.s.setValue (n->tension); glide.s.setValue (n->glide);
            }
            loading = false;
        }
        void writeNote (Note& n) const
        {
            n.vibDepth = (float) vibD.s.getValue(); n.vibRate = (float) vibR.s.getValue(); n.breath = (float) breath.s.getValue();
            n.tension = (float) tension.s.getValue(); n.glide = (float) glide.s.getValue();
        }

        Settings settings() const
        {
            Settings st;
            st.voiceId = voiceIds[voice.getSelectedId() - 1];
            st.language = language.getSelectedId() == 2 ? "en" : "es";
            float* amt[] = { &st.soft, &st.urban, &st.power, &st.whisper };
            float sum = 0, cents = 0, bright = 0, dic = 0;
            for (int i = 0; i < styles.size(); ++i)
            {
                const float a = (float) styles[i]->amount.getValue();
                *amt[i] = a; sum += a;
                cents  += a * ((float) styles[i]->tone.s.getValue() - 0.5f) * 100.0f;
                bright += a * ((float) styles[i]->timbre.s.getValue() - 0.5f) * 2.0f;
                dic    += a * (float) styles[i]->dic.s.getValue();
            }
            if (sum > 0.001f) { st.cents = cents / sum; st.bright = bright / sum; st.diction = dic / sum; }
            st.gender = (float) gender.s.getValue();
            return st;
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12, 0);
            r.removeFromTop (30);
            voice.setBounds (r.removeFromTop (34));
            r.removeFromTop (8);
            auto l = r.removeFromTop (28); l.removeFromLeft (70); language.setBounds (l);
            r.removeFromTop (34);
            for (auto* s : styles) s->setBounds (r.removeFromTop (92));
            r.removeFromTop (34 + 18);
            auto row1 = r.removeFromTop (66), row2 = r.removeFromTop (66);
            const int w = row1.getWidth() / 3;
            vibD.setBounds (row1.removeFromLeft (w)); vibR.setBounds (row1.removeFromLeft (w)); breath.setBounds (row1);
            tension.setBounds (row2.removeFromLeft (w)); glide.setBounds (row2.removeFromLeft (w)); gender.setBounds (row2);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (col::panel);
            g.setColour (col::line); g.drawVerticalLine (0, 0.0f, (float) getHeight());
            auto tag = [&g] (juce::String t, int y)
            {
                g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)).withExtraKerningFactor (0.08f));
                g.drawText (t, 12, y, 260, 22, juce::Justification::centredLeft);
            };
            tag ("VOZ", 6);
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (12.5f)));
            g.drawText ("Idioma", 12, language.getY(), 70, language.getHeight(), juce::Justification::centredLeft);
            tag ("ESTILO VOCAL", language.getBottom() + 8);
            const int y = styles.getLast()->getBottom() + 8;
            tag ("NOTA SELECCIONADA", y);
            g.setColour (col::text.withAlpha (0.8f)); g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawText (noteInfo, 12, y + 20, getWidth() - 24, 18, juce::Justification::centredLeft);
        }
    private:
        bool loading = false;
    };

    // ======================================================================
    class CantaPanel : public juce::Component, private juce::Timer, private juce::ScrollBar::Listener
    {
    public:
        // Lo conecta la ventana principal
        std::function<void (const juce::String& json, const Settings&)> onGenerate;   // json con notas y ajustes
        std::function<void (const juce::String& theme, int syllables, std::function<void (juce::String, juce::String)>)> onWriteLyrics;
        std::function<void()> onPlay, onStop, onHome;
        std::function<double()> getSeconds;          // posicion del transporte
        std::function<double()> getBpm;
        std::function<bool()> isPlaying;
        std::function<void (double seconds)> onSeek;   // mover la reproduccion
        std::function<void (int)> onAudition;        // tocar una nota (teclado / al dibujar)
        std::function<void (const std::vector<Note>&)> onNotesChanged;   // para la melodia guia del motor
        std::function<void()> onDetectKey;           // pide detectar la tonalidad del proyecto
        std::function<void (juce::Component*)> onRefVoice;   // subir voz de referencia -> notas + letra

        void setReference (const juce::String& name, const juce::Array<float>& peaks, double perBeat)
        {
            lanes.refName = name; lanes.refPeaks = peaks; lanes.refPerBeat = perBeat; lanes.repaint();
        }
        // Respuesta del servidor: {notes:[{start,len,pitch,lyric}], text}
        void loadMelody (const juce::var& reply)
        {
            auto* arr = reply["notes"].getArray();
            if (arr == nullptr) return;
            saveFile().getSiblingFile ("antes_de_referencia.json").replaceWithText (toJson());   // copia de lo que habia
            notes.clear();
            juce::StringArray words;
            for (auto& o : *arr)
            {
                Note n; n.start = (double) o["start"]; n.len = juce::jmax (0.125, (double) o["len"]);
                n.pitch = juce::jlimit (24, 108, (int) o["pitch"]);
                n.lyric = o.getProperty ("lyric", "la").toString(); n.phon = Roll::toPhon (n.lyric);
                if (! notes.empty()) { n.vibDepth = notes.back().vibDepth; }
                notes.push_back (n);
            }
            const auto text = reply["text"].toString().trim();
            if (text.isNotEmpty()) lyrics.setText (text, false);
            double lo = 127, hi = 0;
            for (auto& n : notes) { lo = juce::jmin (lo, (double) n.pitch); hi = juce::jmax (hi, (double) n.pitch); }
            if (! notes.empty())
            {
                const int span = juce::jmax (roll.highPitch - roll.lowPitch, (int) (hi - lo) + 6);
                roll.lowPitch = juce::jlimit (12, 120 - span, (int) ((lo + hi) / 2) - span / 2); roll.highPitch = roll.lowPitch + span;
                roll.viewStart = juce::jmax (0.0, std::floor (notes.front().start / 4.0) * 4.0);
            }
            roll.selected = -1; showNote (-1); syncLanes(); save(); notesChanged(); repaint();
        }
        bool guideWanted() const { return bGuide.active; }
        bool projectMuted() const { return lanes.muted[1]; }
        bool referenceWanted() const { return ! lanes.muted[2] && ! lanes.refPeaks.isEmpty(); }

        // Tonalidad detectada del instrumental (root 0..11, -1 = no se pudo)
        void setDetectedKey (int root, bool minor)
        {
            detRoot = root; detMinor = minor;
            const bool autoSel = keyBox.getSelectedId() == 1;
            keyBox.changeItemText (1, root < 0 ? es ("Auto: sin detectar") : "Auto: " + keyName (root, minor));
            if (autoSel) { keyBox.setSelectedId (1, juce::dontSendNotification); applyKey(); }
            repaint();
        }
        static juce::String keyName (int root, bool minor)
        {
            static const char* n[] = { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
            return juce::String (n[(root % 12 + 12) % 12]) + (minor ? " menor" : " mayor");
        }

        CantaPanel()
        {
            setLookAndFeel (&lnf);
            roll.notes = &notes; lanes.notes = &notes;
            roll.onSelect = [this] (int i) { showNote (i); };
            roll.onView = [this] { syncLanes(); paramLane.repaint(); };
            roll.pitchCurves = &curves;
            paramLane.curves = &curves; paramLane.notes = &notes; paramLane.roll = &roll;
            paramLane.onChanged = [this] { roll.repaint(); save(); notesChanged(); };
            addAndMakeVisible (paramLane);
            bParams.active = true;
            bParams.setTooltip (es ("Curvas de expresi\xc3\xb3n: tono, volumen, respiraci\xc3\xb3n, tensi\xc3\xb3n y formante"));
            bParams.onClick = [this] { bParams.active = ! bParams.active; paramLane.setVisible (bParams.active); resized(); repaint(); };
            addAndMakeVisible (bParams);
            hBar.setAutoHide (false);
            hBar.addListener (this);
            addAndMakeVisible (hBar);
            vBar.setAutoHide (false);
            vBar.addListener (this);
            addAndMakeVisible (vBar);
            setWantsKeyboardFocus (true);
            roll.onSpace = [this] { togglePlay(); };
            roll.onSeek = [this] (double beat) { seekBeat (beat); };
            lanes.onSeek = [this] (double beat) { seekBeat (beat); };
            for (auto* b : { &zHin, &zHout, &zVin, &zVout }) addAndMakeVisible (b);
            zHin.setTooltip ("Acercar (horizontal)"); zHout.setTooltip ("Alejar (horizontal)");
            zVin.setTooltip ("Notas mas altas (acercar vertical)"); zVout.setTooltip ("Ver mas notas (alejar vertical)");
            zHin.onClick = [this] { roll.zoomH (0.8); };  zHout.onClick = [this] { roll.zoomH (1.25); };
            zVin.onClick = [this] { roll.zoomV (-4); };   zVout.onClick = [this] { roll.zoomV (4); };
            roll.onChanged = [this] { syncLanes(); save(); notesChanged(); };
            roll.onAudition = [this] (int p) { if (onAudition) onAudition (p); };
            lanes.onJump = [this] (double b) { roll.viewStart = juce::jmax (0.0, b); roll.repaint(); syncLanes(); };
            lanes.onRef = [this] { if (onRefVoice) onRefVoice (&lanes); };
            side.onNoteKnob = [this]
            {
                if (! roll.multi.empty()) { for (int i : roll.multi) if (i >= 0 && i < (int) notes.size()) side.writeNote (notes[(size_t) i]); }
                else for (auto& n : notes) side.writeNote (n);
                roll.repaint();
            };
            keyBox.addItem (es ("Auto: detectando..."), 1);
            keyBox.addItem (es ("Sin tonalidad"), 2);
            for (int m = 0; m < 2; ++m)
                for (int r = 0; r < 12; ++r) keyBox.addItem (keyName (r, m == 1), 10 + m * 12 + r);
            keyBox.setSelectedId (1, juce::dontSendNotification);
            keyBox.setTooltip (es ("Tonalidad del instrumental (Auto = la detecta Pillo). Las filas fuera de la escala salen m\xc3\xa1s oscuras"));
            keyBox.onChange = [this] { applyKey(); };
            bSnap.setTooltip (es ("Afinar: las notas nuevas o movidas caen siempre en la escala"));
            bSnap.active = true;
            bSnap.onClick = [this] { bSnap.active = ! bSnap.active; roll.snap = bSnap.active; repaint(); };
            bFit.setTooltip (es ("Ajusta a la escala las notas que est\xc3\xa1n fuera (solo las mueve un semitono)"));
            bFit.onClick = [this] { fitToScale(); };
            bGuide.active = true;
            bGuide.setTooltip (es ("O\xc3\xadr la melod\xc3\xad" "a guia al reproducir (y al tocar el teclado)"));
            bGuide.onClick = [this] { bGuide.active = ! bGuide.active; lanes.muted[0] = ! bGuide.active; lanes.repaint(); repaint(); };
            lanes.onMute = [this] (int i, bool m) { if (i == 0) { bGuide.active = ! m; repaint(); } };
            roll.setTooltip (es ("Rueda: mover \xc2\xb7 May\xc3\xbas+rueda: tono \xc2\xb7 Ctrl+rueda: zoom \xc2\xb7 Doble clic: s\xc3\xadlaba \xc2\xb7 Supr: borrar \xc2\xb7 Clic en el teclado: o\xc3\xadr la nota"));
            for (auto* c : std::initializer_list<juce::Component*> { &keyBox, &bSnap, &bFit, &bGuide })
                addAndMakeVisible (c);
            for (auto* c : std::initializer_list<juce::Component*> { &bPlay, &bStop, &bHome, &fSig, &fTempo, &fTime,
                                                                     &bLyrics, &bGenerate, &lanes, &roll, &side, &tSel, &tPen, &tCurve, &tWave,
                                                                     &grid, &lyrics, &bSpread, &bClear })
                addAndMakeVisible (c);
            fSig.value = "4/4"; fTempo.value = "95.00"; fTime.value = "00:00.00";
            grid.addItem ("Rejilla 1/4", 1); grid.addItem ("Rejilla 1/8", 2); grid.addItem ("Rejilla 1/16", 3);
            grid.setSelectedId (2, juce::dontSendNotification);
            grid.onChange = [this] { roll.grid = grid.getSelectedId() == 1 ? 1.0 : grid.getSelectedId() == 2 ? 0.5 : 0.25; roll.repaint(); };
            auto setTool = [this] (int t) { roll.tool = t; tSel.active = t == 0; tPen.active = t == 1; tErase.active = t == 3; tVib.active = t == 4; tBend.active = t == 5; repaint(); };
            tSel.onClick = [setTool] { setTool (0); }; tPen.onClick = [setTool] { setTool (1); }; tErase.onClick = [setTool] { setTool (3); };
            tVib.onClick = [setTool] { setTool (4); };
            tBend.onClick = [setTool] { setTool (5); };
            tBend.setTooltip (es ("Modulaci\xc3\xb3n del tono: arrastra sobre una nota. Izquierda/derecha = transici\xc3\xb3n m\xc3\xa1s corta o m\xc3\xa1s larga desde la nota anterior; arriba/abajo = cu\xc3\xa1nto se pasa al llegar (m\xc3\xa1s expresivo)"));
            addAndMakeVisible (tBend);
            tVib.setTooltip (es ("Vibrato: clic en una nota para ponerlo; arrastra arriba/abajo = m\xc3\xa1s o menos, izquierda/derecha = m\xc3\xa1s lento o r\xc3\xa1pido. La pesta\xc3\xb1" "a Vibrato de abajo lo dosifica en el tiempo"));
            addAndMakeVisible (tVib);
            tErase.setTooltip (es ("Goma: clic (o arrastra) sobre las notas para borrarlas. Tambi\xc3\xa9n con clic derecho"));
            addAndMakeVisible (tErase);
            tCurve.onClick = [this] { tCurve.active = ! tCurve.active; roll.showCurve = tCurve.active; repaint(); };
            tSel.setTooltip ("Seleccionar y mover"); tPen.setTooltip (es ("L\xc3\xa1piz: dibuja notas")); tCurve.setTooltip ("Ver curva de tono");
            tWave.setTooltip ("Ver onda"); bHome.setTooltip ("Al principio");
            tWave.active = true; tWave.onClick = [this] { tWave.active = ! tWave.active; roll.showWave = tWave.active; repaint(); };
            setTool (1); tCurve.active = true;
            lyrics.setMultiLine (false); lyrics.setFont (juce::Font (juce::FontOptions (14.0f)));
            lyrics.setTextToShowWhenEmpty (es ("Escribe la letra y pulsa Repartir. S\xc3\xadlabas con - (gu\xc3\xad-a), + alarga la vocal anterior"), col::dim);
            bSpread.onClick = [this] { spreadLyrics(); };
            bClear.onClick  = [this]
            {
                notes.clear(); roll.selected = -1; showNote (-1); syncLanes(); save(); notesChanged(); repaint();
            };
            bGenerate.onClick = [this] { generate(); };
            bLyrics.onClick = [this] { askLyrics(); };
            bPlay.onClick = [this] { if (onPlay) onPlay(); };
            bStop.onClick = [this] { if (onStop) onStop(); };
            bHome.onClick = [this] { if (onHome) onHome(); };
            load();
            if (notes.empty()) demo();
            roll.snap = true;
            showNote (-1);
            syncLanes();
            setSize (1180, 780);
            startTimerHz (25);
        }
        ~CantaPanel() override { stopTimer(); hBar.removeListener (this); save(); setLookAndFeel (nullptr); }
        void scrollBarMoved (juce::ScrollBar* bar, double start) override
        {
            if (bar == &vBar)
            {
                const int span = roll.highPitch - roll.lowPitch;
                const int hi = juce::jlimit (24 + span, 108, 108 - (int) std::round (start));
                if (hi == roll.highPitch) return;
                roll.highPitch = hi; roll.lowPitch = hi - span; roll.repaint();
                return;
            }
            if (std::abs (start - roll.viewStart) < 1e-6) return;
            roll.viewStart = juce::jmax (0.0, start); roll.repaint(); syncLanes();
        }
        // Espacio: reproducir / parar (si no estas escribiendo en un campo de texto)
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::spaceKey) { togglePlay(); return true; }
            return false;
        }
        void seekBeat (double beat)
        {
            roll.playhead = beat; roll.repaint();
            if (onSeek) onSeek (beat * 60.0 / juce::jmax (30.0, bpm));
        }
        void togglePlay()
        {
            const bool playing = isPlaying ? isPlaying() : false;
            if (playing) { if (onStop) onStop(); }
            else if (onPlay) onPlay();
        }

        void setVoices (const juce::StringArray& names, const juce::StringArray& ids, const juce::String& active) { side.setVoices (names, ids, active); }
        void setVoiceName() { lanes.voiceName = side.voice.getText(); lanes.repaint(); }
        void setInstrumental (const juce::Array<float>& peaks, double peaksPerBeat) { lanes.instrumental = peaks; lanes.instPerBeat = peaksPerBeat; lanes.repaint(); }
        void setBusy (bool b, const juce::String& msg = {})
        {
            busy = b; status = msg;
            bGenerate.setEnabled (! b);
            bGenerate.setButtonText (b ? es ("Generando...") : juce::String ("Generar voz"));
            repaint();
        }
        void setStatus (const juce::String& msg) { status = msg; repaint(); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (col::bg);
            auto top = getLocalBounds().removeFromTop (topH);
            g.setColour (col::panel); g.fillRect (top);
            g.setColour (col::line); g.drawHorizontalLine (topH - 1, 0.0f, (float) getWidth());
            auto brand = top.removeFromLeft (200).reduced (16, 0);
            g.setColour (col::accent); g.fillEllipse (brand.getX() + 0.0f, top.getCentreY() - 9.0f, 18.0f, 18.0f);
            g.setColour (col::bg); g.fillRoundedRectangle (brand.getX() + 7.0f, top.getCentreY() - 6.0f, 4.0f, 9.0f, 2.0f);
            g.setColour (col::text); g.setFont (juce::Font (juce::FontOptions (19.0f, juce::Font::bold)));
            g.drawText ("Pillo Canta", brand.withTrimmedLeft (26), juce::Justification::centredLeft);
            if (status.isNotEmpty())
            {
                g.setColour (busy ? col::gold : col::dim); g.setFont (juce::Font (juce::FontOptions (12.5f)));
                g.drawFittedText (status, statusArea, juce::Justification::centredRight, 2);
            }
            g.setColour (col::panel); g.fillRect (tools.withLeft (0).withRight (side.getX()));
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)).withExtraKerningFactor (0.08f));
            g.drawText ("NOTAS", 12, tools.getY(), 100, tools.getHeight(), juce::Justification::centredLeft);
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawText ("Tonalidad", keyBox.getX() - 66, tools.getY(), 62, tools.getHeight(), juce::Justification::centredRight);
            g.setColour (col::panel); g.fillRect (bottom.withRight (side.getX()));
            g.setColour (col::line); g.drawHorizontalLine (bottom.getY(), 0.0f, (float) side.getX());
            g.drawHorizontalLine (tools.getY(), 0.0f, (float) side.getX());
            g.setColour (col::dim); g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
            g.drawText ("Letra", 14, bottom.getY(), 50, bottom.getHeight(), juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto top = r.removeFromTop (topH);
            top.removeFromLeft (200);
            auto t = top.withSizeKeepingCentre (top.getWidth(), 34);
            for (auto* b : { &bHome, &bPlay, &bStop }) { b->setBounds (t.removeFromLeft (36)); t.removeFromLeft (4); }
            bGuide.setBounds (t.removeFromLeft (96)); t.removeFromLeft (4);
            t.removeFromLeft (14);
            fSig.setBounds (t.removeFromLeft (52)); t.removeFromLeft (6);
            fTempo.setBounds (t.removeFromLeft (70)); t.removeFromLeft (6);
            fTime.setBounds (t.removeFromLeft (96));
            t.removeFromRight (14); bGenerate.setBounds (t.removeFromRight (150)); t.removeFromRight (10);
            bLyrics.setBounds (t.removeFromRight (150));
            statusArea = t.reduced (12, 0);

            side.setBounds (r.removeFromRight (318));
            lanes.setBounds (r.removeFromTop (156));
            bottom = r.removeFromBottom (52);
            auto lb = bottom.reduced (10, 9); lb.removeFromLeft (50);
            bClear.setBounds (lb.removeFromRight (100)); lb.removeFromRight (8);
            bSpread.setBounds (lb.removeFromRight (110)); lb.removeFromRight (8);
            lyrics.setBounds (lb);
            tools = r.removeFromTop (40);
            auto tb = tools.reduced (0, 6); tb.removeFromLeft (118);
            for (auto* b : { &tSel, &tPen, &tErase, &tVib, &tBend, &tCurve }) { b->setBounds (tb.removeFromLeft (34)); tb.removeFromLeft (4); }
            tb.removeFromLeft (8); tWave.setBounds (tb.removeFromLeft (34)); tb.removeFromLeft (8);
            grid.setBounds (tb.removeFromLeft (112));

            tb.removeFromLeft (70);
            keyBox.setBounds (tb.removeFromLeft (140)); tb.removeFromLeft (6);
            bSnap.setBounds (tb.removeFromLeft (62)); tb.removeFromLeft (4);
            bFit.setBounds (tb.removeFromLeft (juce::jmin (140, tb.getWidth())));
            if (bParams.active)
                paramLane.setBounds (r.removeFromBottom (juce::jlimit (130, 220, r.getHeight() / 3)).withTrimmedRight (14));
            {
                auto zb = r.removeFromBottom (20);
                for (auto* b : { &zVin, &zVout, &zHin, &zHout }) { b->setBounds (zb.removeFromRight (30).reduced (1)); }
                bParams.setBounds (zb.removeFromLeft (Roll::keyW + 60).reduced (1));
                hBar.setBounds (zb.reduced (0, 3));
            }
            vBar.setBounds (r.removeFromRight (14).reduced (2, 0));
            roll.setBounds (r);
            syncLanes();
        }

        // ---- datos ----
        juce::String toJson() const
        {
            auto* root = new juce::DynamicObject();
            root->setProperty ("bpm", bpm);
            juce::Array<juce::var> arr;
            for (auto& n : notes)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("start", n.start); o->setProperty ("len", n.len); o->setProperty ("pitch", n.pitch);
                o->setProperty ("lyric", n.lyric);
                if (n.phonEdited) o->setProperty ("phon", n.phon);
                o->setProperty ("vib", n.vibDepth); o->setProperty ("vibRate", n.vibRate); o->setProperty ("breath", n.breath);
                o->setProperty ("tension", n.tension); o->setProperty ("glide", n.glide);
                arr.add (juce::var (o));
            }
            root->setProperty ("notes", arr);
            const auto st = side.settings();
            auto* so = new juce::DynamicObject();
            so->setProperty ("soft", st.soft); so->setProperty ("urban", st.urban); so->setProperty ("power", st.power);
            so->setProperty ("whisper", st.whisper); so->setProperty ("cents", st.cents); so->setProperty ("bright", st.bright);
            so->setProperty ("diction", st.diction); so->setProperty ("gender", st.gender);
            root->setProperty ("style", juce::var (so));
            root->setProperty ("language", st.language);
            root->setProperty ("lyricsText", lyrics.getText());
            {
                static const char* keys[Curves::numParams] = { "pitch", "breathEv", "air", "falsetto", "tension", "energy", "formant", "vibrato" };
                auto* co = new juce::DynamicObject();
                co->setProperty ("res", Curves::res);
                for (int k = 0; k < Curves::numParams; ++k)
                {
                    juce::Array<juce::var> a;
                    for (float x : curves.v[(size_t) k]) a.add (std::round (x * 1000.0f) / 1000.0f);
                    co->setProperty (keys[k], a);
                }
                juce::Array<juce::var> br;
                for (auto& b : curves.breaths)
                {
                    auto* bo = new juce::DynamicObject();
                    bo->setProperty ("start", b.start); bo->setProperty ("len", b.len); bo->setProperty ("level", b.level);
                    br.add (juce::var (bo));
                }
                co->setProperty ("breaths", br);
                root->setProperty ("curves", juce::var (co));
            }
            return juce::JSON::toString (juce::var (root));
        }
        static juce::File saveFile()
        {
            auto d = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("canta");
            d.createDirectory();
            return d.getChildFile ("ultima.json");
        }
        void save() const { saveFile().replaceWithText (toJson()); }
        void load()
        {
            const auto v = juce::JSON::parse (saveFile());
            if (auto* arr = v["notes"].getArray())
            {
                notes.clear();
                for (auto& o : *arr)
                {
                    Note n; n.start = (double) o["start"]; n.len = juce::jmax (0.125, (double) o["len"]); n.pitch = (int) o["pitch"];
                    n.lyric = o["lyric"].toString(); n.phon = Roll::toPhon (n.lyric);
                    if (o["phon"].toString().isNotEmpty()) { n.phon = o["phon"].toString(); n.phonEdited = true; }
                    n.vibDepth = (float) (double) o.getProperty ("vib", 0.4); n.vibRate = (float) (double) o.getProperty ("vibRate", 0.5);
                    n.breath = (float) (double) o.getProperty ("breath", 0.2); n.tension = (float) (double) o.getProperty ("tension", 0.5);
                    n.glide = (float) (double) o.getProperty ("glide", 0.5);
                    notes.push_back (n);
                }
                lyrics.setText (v["lyricsText"].toString(), false);
                static const char* keys[Curves::numParams] = { "pitch", "breathEv", "air", "falsetto", "tension", "energy", "formant", "vibrato" };
                for (int k = 0; k < Curves::numParams; ++k)
                {
                    curves.v[(size_t) k].clear();
                    if (auto* a = v["curves"][keys[k]].getArray())
                        for (auto& x : *a) curves.v[(size_t) k].push_back ((float) (double) x);
                }
                curves.breaths.clear();
                if (auto* br = v["curves"]["breaths"].getArray())
                    for (auto& o : *br)
                    {
                        Curves::BreathEv b; b.start = (double) o["start"]; b.len = juce::jmax (0.125, (double) o["len"]);
                        b.level = (float) (double) o.getProperty ("level", 0.6);
                        curves.breaths.push_back (b);
                    }
            }
        }

        std::vector<Note> notes;
        Curves curves;
        Lanes lanes; Roll roll; Side side;
        ParamLane paramLane;

    private:
        static constexpr int topH = 56;
        LnF lnf;
        juce::Rectangle<int> tools, bottom, statusArea;
        Btn bHome { "inicio", Btn::home }, bPlay { "play", Btn::play }, bStop { "stop", Btn::stop };
        Field fSig, fTempo, fTime;
        Btn bLyrics { es ("Escribir con Jhivi") }, bGenerate { "Generar voz", Btn::none, true };
        Btn tSel { "sel", Btn::select }, tPen { "lapiz", Btn::pencil }, tErase { "goma", Btn::eraser }, tVib { "vibrato", Btn::vibrato }, tBend { "modulacion", Btn::bend }, tCurve { "curva", Btn::curve }, tWave { "onda", Btn::wave };
        juce::ComboBox grid;
        juce::TextEditor lyrics;
        Btn bSpread { "Repartir" }, bClear { "Borrar notas" };
        juce::ComboBox keyBox;
        juce::ScrollBar hBar { false }, vBar { true };
        Btn bParams { "Curvas" };
        Btn zHin { "+" }, zHout { "-" }, zVin { es ("\xe2\x86\x95+") }, zVout { es ("\xe2\x86\x95-") };
        Btn bSnap { "Afinar" }, bFit { "Ajustar" }, bGuide { es ("O\xc3\xadr gu\xc3\xad" "a") };
        int detRoot = -1; bool detMinor = false;

        void applyKey()
        {
            const int id = keyBox.getSelectedId();
            if (id == 1) { roll.scaleRoot = detRoot; roll.scaleMinor = detMinor; }
            else if (id == 2) roll.scaleRoot = -1;
            else { roll.scaleRoot = (id - 10) % 12; roll.scaleMinor = id >= 22; }
            roll.repaint();
        }
        void fitToScale()
        {
            if (roll.scaleRoot < 0) { setStatus (es ("Elige o detecta antes la tonalidad")); return; }
            int moved = 0;
            for (auto& n : notes) { const int p = roll.snapPitch (n.pitch); if (p != n.pitch) { n.pitch = p; ++moved; } }
            setStatus (moved > 0 ? juce::String (moved) + es (" notas ajustadas a ") + keyName (roll.scaleRoot, roll.scaleMinor)
                                 : es ("Todas las notas ya est\xc3\xa1n en la escala"));
            save(); notesChanged(); repaint();
        }
        void notesChanged() { if (onNotesChanged) onNotesChanged (notes); }
        double bpm = 95.0;
        bool busy = false;
        juce::String status;

        void timerCallback() override
        {
            if (getBpm) { const double b = getBpm(); if (std::abs (b - bpm) > 1e-6) { bpm = b; fTempo.value = juce::String (bpm, 2); fTempo.repaint(); } }
            if (getSeconds)
            {
                const double secs = getSeconds();
                const double beat = secs * bpm / 60.0;
                if (std::abs (beat - roll.playhead) > 1e-4)
                {
                    roll.playhead = beat; roll.repaint(); lanes.playhead = beat; lanes.repaint();
                    const int m = (int) (secs / 60.0);
                    fTime.value = juce::String (m).paddedLeft ('0', 2) + ":" + juce::String (std::fmod (secs, 60.0), 2).paddedLeft ('0', 5);
                    fTime.repaint();
                }
            }
            const auto vn = side.voice.getText();
            if (vn != lanes.voiceName) { lanes.voiceName = vn; lanes.repaint(); }
        }

        void syncLanes()
        {
            double end = 0; for (auto& n : notes) end = juce::jmax (end, n.start + n.len);
            lanes.viewBeats = juce::jmax (32.0, std::ceil ((juce::jmax (end, roll.viewStart + roll.viewBeats) + 8.0) / 4.0) * 4.0);
            lanes.winStart = roll.viewStart; lanes.winLen = roll.viewBeats;
            lanes.repaint();
            hBar.setRangeLimits (0.0, lanes.viewBeats, juce::dontSendNotification);
            hBar.setCurrentRange (roll.viewStart, roll.viewBeats, juce::dontSendNotification);
            vBar.setRangeLimits (0.0, 84.0, juce::dontSendNotification);
            vBar.setCurrentRange (108.0 - roll.highPitch, roll.highPitch - roll.lowPitch, juce::dontSendNotification);
        }

        void showNote (int i)
        {
            paramLane.newBreathAt = (i >= 0 && i < (int) notes.size()) ? juce::jmax (0.0, notes[(size_t) i].start - 0.5) : -1.0;
            if (i < 0 || i >= (int) notes.size()) { side.noteInfo = es ("Sin nota elegida: los cambios van a todas"); side.showNote (notes.empty() ? nullptr : &notes.front()); }
            else
            {
                auto& n = notes[(size_t) i];
                side.noteInfo = roll.multi.size() > 1
                              ? juce::String ((int) roll.multi.size()) + " notas seleccionadas (los cambios van a todas)"
                              : "\"" + n.lyric + "\"  " + juce::MidiMessage::getMidiNoteName (n.pitch, true, true, 4)
                                  + "  " + juce::String (n.len, 2) + " tiempos";
                side.showNote (&n);
            }
            side.repaint();
        }

        static juce::StringArray syllables (const juce::String& text)
        {
            juce::StringArray out;
            juce::StringArray words; words.addTokens (text.replace ("\n", " "), " ", "\""); words.removeEmptyStrings();
            for (auto w : words)
            {
                w = w.removeCharacters (",.;:!?\xc2\xa1\xc2\xbf\"()");
                juce::StringArray parts; parts.addTokens (w, "-", ""); parts.removeEmptyStrings();
                for (auto& p : parts) out.add (p);
            }
            return out;
        }
        void spreadLyrics()
        {
            const auto syl = syllables (lyrics.getText());
            std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
            for (size_t i = 0; i < notes.size(); ++i)
            {
                notes[i].lyric = i < (size_t) syl.size() ? syl[(int) i] : juce::String ("+");
                notes[i].phon = Roll::toPhon (notes[i].lyric);
            }
            if (syl.size() > (int) notes.size())
                setStatus (juce::String (syl.size() - (int) notes.size()) + es (" s\xc3\xadlabas no caben: a\xc3\xb1" "ade m\xc3\xa1s notas"));
            else setStatus ({});
            roll.selected = -1; save(); notesChanged(); repaint();
        }
        void askLyrics()
        {
            if (! onWriteLyrics) return;
            auto* w = new juce::AlertWindow ("Escribir con Jhivi", es ("\xc2\xbf" "De qu\xc3\xa9 trata la frase? Jhivi escribe una s\xc3\xadlaba por nota (") + juce::String ((int) notes.size()) + " notas).",
                                             juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("tema", "", "Tema");
            w->addButton ("Escribir", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<CantaPanel> sp (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w] (int r)
            {
                if (sp == nullptr || r != 1) return;
                const auto theme = w->getTextEditorContents ("tema");
                sp->setBusy (true, es ("Jhivi est\xc3\xa1 escribiendo..."));
                sp->onWriteLyrics (theme, juce::jmax (1, (int) sp->notes.size()), [sp] (juce::String text, juce::String err)
                {
                    if (sp == nullptr) return;
                    sp->setBusy (false, err);
                    if (err.isEmpty() && text.isNotEmpty()) { sp->lyrics.setText (text, false); sp->spreadLyrics(); }
                });
            }), true);
        }
        void generate()
        {
            if (busy) return;
            if (notes.empty()) { setStatus (es ("Dibuja algunas notas primero")); return; }
            save();
            if (onGenerate) onGenerate (toJson(), side.settings());
        }
        void demo()
        {
            struct D { double s, l; int p; const char* w; };
            const D d[] = { {0.5,0.5,64,"tu"}, {1.0,1.0,67,"luz"}, {2.0,0.5,66,"me"}, {2.5,0.5,64,"gu\xc3\xad"}, {3.0,1.5,62,"a"},
                            {5.0,0.5,62,"en"}, {5.5,0.5,64,"la"}, {6.0,1.0,66,"no"}, {7.0,2.5,64,"che"} };
            for (auto& x : d) { Note n; n.start = x.s; n.len = x.l; n.pitch = x.p; n.lyric = es (x.w); n.phon = Roll::toPhon (n.lyric); notes.push_back (n); }
            lyrics.setText (es ("tu luz me gu\xc3\xad-a en la no-che"), false);
        }
    };

    // Ventana
    class CantaWindow : public juce::DocumentWindow
    {
    public:
        CantaWindow() : juce::DocumentWindow ("Pillo Canta", col::bg, juce::DocumentWindow::allButtons)
        {
            panel = new CantaPanel();
            setUsingNativeTitleBar (true);
            setContentOwned (panel, true);
            setResizable (true, false);
            setResizeLimits (980, 640, 2400, 1600);
            centreWithSize (1180, 780);
        }
        void closeButtonPressed() override { panel->save(); setVisible (false); }
        CantaPanel* panel = nullptr;
    };
}
