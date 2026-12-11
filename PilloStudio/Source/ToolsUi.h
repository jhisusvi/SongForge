#pragma once
#include "Engine.h"
#include "Theme.h"
#include <functional>

// Tarea larga en segundo plano (afinar, estirar el tiempo...). El resultado se aplica en el hilo de la interfaz.
class BackgroundJob : public juce::Thread
{
public:
    BackgroundJob() : juce::Thread ("pillo-job") {}
    ~BackgroundJob() override { stopThread (120000); }
    bool busy() const { return isThreadRunning(); }
    void launch (std::function<void (BackgroundJob&)> fn)
    {
        stopThread (120000);
        work = std::move (fn);
        startThread();
    }
    void run() override { if (work) work (*this); }
private:
    std::function<void (BackgroundJob&)> work;
};

// Editor de curvas de automatizacion de un canal: volumen (dB), pan o cualquier parametro de sus plugins.
// Clic en vacio = punto nuevo; arrastrar = mover; clic derecho o doble clic sobre un punto = borrarlo.
// "Grabar movimientos": mientras suena, lo que muevas en la ventana del plugin se escribe en la curva.
class AutomationEditor : public juce::Component, private juce::Timer
{
public:
    AutomationEditor (Engine& e, int trackIndex) : engine (e), track (trackIndex)
    {
        for (int k = 0; k < 2; ++k)
            pts[k] = engine.getAutomation (track, k == 1, en[k]);

        paramBox.onChange = [this] { selectFromBox(); };
        addAndMakeVisible (paramBox);
        fillBox();

        onBox.setButtonText ("Activada");
        onBox.onClick = [this] { en[which] = onBox.getToggleState(); push(); };
        addAndMakeVisible (onBox);

        recBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x97\x8f Grabar movimientos"));
        recBtn.setClickingTogglesState (true);
        recBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd32f2f));
        recBtn.setTooltip (juce::String::fromUTF8 ("Dale a Play y mueve el control en la ventana del plugin: se escribe en la curva"));
        recBtn.onClick = [this] { toggleRecord(); };
        recBtn.setEnabled (false);
        addAndMakeVisible (recBtn);

        clearBtn.setButtonText ("Borrar curva");
        clearBtn.onClick = [this] { pts[which].clear(); en[which] = false; syncToggle(); push(); repaint(); };
        addAndMakeVisible (clearBtn);

        help.setText (juce::String::fromUTF8 ("Clic = punto nuevo. Arrastra para moverlo. Clic derecho = borrarlo. "
                                               "El volumen se suma al del canal; el pan y los plugins siguen la curva."),
                      juce::dontSendNotification);
        help.setColour (juce::Label::textColourId, theme::muted);
        help.setFont (juce::Font (juce::FontOptions (13.0f)));
        addAndMakeVisible (help);
        syncToggle();
        startTimerHz (20);
    }
    ~AutomationEditor() override { stopTimer(); if (recording) toggleRecord(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        auto top = r.removeFromTop (28);
        paramBox.setBounds (top.removeFromLeft (juce::jmin (380, top.getWidth() / 2)));
        top.removeFromLeft (10);
        onBox.setBounds (top.removeFromLeft (100));
        recBtn.setBounds (top.removeFromLeft (170));
        top.removeFromLeft (6);
        clearBtn.setBounds (top.removeFromLeft (110));
        help.setBounds (r.removeFromBottom (36));
        r.removeFromTop (6);
        plot = r;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::waveBg);
        g.fillRect (plot);
        g.setColour (theme::line);
        g.drawRect (plot);
        const double span = viewSeconds();
        const double step = span > 120 ? 30.0 : (span > 40 ? 10.0 : 5.0);
        g.setFont (11.0f);
        for (double t = 0.0; t <= span; t += step)
        {
            const int x = tToX (t);
            g.setColour (theme::line.withAlpha (0.6f));
            g.drawVerticalLine (x, (float) plot.getY(), (float) plot.getBottom());
            g.setColour (theme::muted);
            g.drawText (juce::String ((int) t) + " s", x + 2, plot.getBottom() - 16, 50, 14, juce::Justification::left);
        }
        const double lo = lowV(), hi = highV();
        const int nLines = 4;
        for (int i = 0; i <= nLines; ++i)
        {
            const double v = lo + (hi - lo) * i / nLines;
            const int y = vToY (v);
            g.setColour (theme::line.withAlpha (0.6f));
            g.drawHorizontalLine (y, (float) plot.getX(), (float) plot.getRight());
            g.setColour (theme::muted);
            g.drawText (valueText (v), plot.getX() + 3, y - 14, 120, 14, juce::Justification::left);
        }
        if (which == 2 && param() == nullptr)
        {
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (juce::String::fromUTF8 ("Ese plugin ya no est\xc3\xa1 en el canal."), plot, juce::Justification::centred);
            return;
        }
        const auto& p = pts[which];
        juce::Path path;
        if (! p.empty())
        {
            path.startNewSubPath ((float) plot.getX(), (float) vToY (p.front().v));
            for (auto& q : p) path.lineTo ((float) tToX (q.t), (float) vToY (q.v));
            path.lineTo ((float) plot.getRight(), (float) vToY (p.back().v));
            g.setColour (en[which] || recording ? theme::strong : theme::muted);
            g.strokePath (path, juce::PathStrokeType (en[which] ? 2.0f : 1.2f));
        }
        for (size_t i = 0; i < p.size() && p.size() < 400; ++i)
        {
            const float x = (float) tToX (p[i].t), y = (float) vToY (p[i].v);
            g.setColour ((int) i == drag ? juce::Colours::white : theme::strong);
            g.fillEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f);
            g.setColour (theme::strong);
            g.drawEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f, 1.5f);
        }
        const int px = tToX (engine.getPositionSeconds());
        if (px >= plot.getX() && px <= plot.getRight())
        {
            g.setColour (juce::Colour (0xffd32f2f));
            g.drawVerticalLine (px, (float) plot.getY(), (float) plot.getBottom());
        }
        if (recording)
        {
            g.setColour (juce::Colour (0xffd32f2f));
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (engine.isPlaying() ? juce::String::fromUTF8 ("\xe2\x97\x8f Grabando: mueve el control en el plugin")
                                           : juce::String::fromUTF8 ("Dale a Play para grabar"),
                        plot.reduced (8, 6), juce::Justification::topRight);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! plot.contains (e.getPosition()) || (which == 2 && param() == nullptr)) return;
        drag = hit (e.getPosition());
        if (e.mods.isPopupMenu() || e.getNumberOfClicks() > 1)
        {
            if (drag >= 0) { pts[which].erase (pts[which].begin() + drag); drag = -1; push(); repaint(); }
            return;
        }
        if (drag < 0)
        {
            AutoPoint np { juce::jmax (0.0, xToT (e.x)), (float) yToV (e.y) };
            pts[which].push_back (np);
            std::sort (pts[which].begin(), pts[which].end(), [] (const AutoPoint& a, const AutoPoint& b) { return a.t < b.t; });
            for (size_t i = 0; i < pts[which].size(); ++i)
                if (pts[which][i].t == np.t && pts[which][i].v == np.v) drag = (int) i;
            if (! en[which]) { en[which] = true; syncToggle(); }
            push();
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0 || drag >= (int) pts[which].size()) return;
        auto& pt = pts[which][(size_t) drag];
        pt.t = juce::jmax (0.0, xToT (e.x));
        pt.v = (float) yToV (e.y);
        while (drag > 0 && pts[which][(size_t) drag].t < pts[which][(size_t) drag - 1].t) { std::swap (pts[which][(size_t) drag], pts[which][(size_t) drag - 1]); --drag; }
        while (drag + 1 < (int) pts[which].size() && pts[which][(size_t) drag].t > pts[which][(size_t) drag + 1].t) { std::swap (pts[which][(size_t) drag], pts[which][(size_t) drag + 1]); ++drag; }
        push();
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { drag = -1; repaint(); }

private:
    void timerCallback() override
    {
        if (recording && which == 2 && engine.isPlaying())
            if (auto* pp = param())
            {
                const double t = engine.getPositionSeconds();
                const float v = pp->getValue();
                auto& p = pts[2];
                // lo que habia entre el ultimo punto grabado y ahora se sustituye
                p.erase (std::remove_if (p.begin(), p.end(), [&] (const AutoPoint& q) { return q.t > recLastT && q.t <= t; }), p.end());
                if (recLastT < 0.0 || std::abs (v - recLastV) > 0.002f || t - recLastT > 0.5)
                {
                    p.push_back ({ t, v });
                    std::sort (p.begin(), p.end(), [] (const AutoPoint& a, const AutoPoint& b) { return a.t < b.t; });
                    recLastV = v;
                }
                recLastT = t;
                engine.setParamAutomation (track, curSlot, curParam, p, false);   // mientras grabas, manda tu mano
            }
        if (++boxTick % 40 == 0) fillBox();          // los plugins del canal pueden cambiar
        repaint();
    }
    double viewSeconds() const { return juce::jmax (30.0, std::ceil (engine.getLongestSeconds() + 5.0)); }
    double lowV() const  { return which == 0 ? -30.0 : (which == 1 ? -1.0 : 0.0); }
    double highV() const { return which == 0 ? 12.0 : 1.0; }
    juce::String valueText (double v) const
    {
        if (which == 0) return juce::String (v, 0) + " dB";
        if (which == 1) return juce::String (v, 1);
        if (auto* pp = param()) return pp->getText ((float) v, 24) + " " + pp->getLabel();
        return juce::String (v, 2);
    }
    int tToX (double t) const { return plot.getX() + (int) std::lround (t / viewSeconds() * plot.getWidth()); }
    double xToT (int x) const { return (double) (x - plot.getX()) / juce::jmax (1, plot.getWidth()) * viewSeconds(); }
    int vToY (double v) const { return plot.getBottom() - (int) std::lround ((v - lowV()) / (highV() - lowV()) * plot.getHeight()); }
    double yToV (int y) const
    {
        const double f = (double) (plot.getBottom() - y) / juce::jmax (1, plot.getHeight());
        return juce::jlimit (lowV(), highV(), lowV() + f * (highV() - lowV()));
    }
    int hit (juce::Point<int> p) const
    {
        for (size_t i = 0; i < pts[which].size(); ++i)
            if (std::abs (tToX (pts[which][i].t) - p.x) <= 8 && std::abs (vToY (pts[which][i].v) - p.y) <= 8)
                return (int) i;
        return -1;
    }
    juce::AudioProcessorParameter* param() const { return engine.getPluginParam (track, curSlot, curParam); }
    void push()
    {
        if (which < 2) engine.setAutomation (track, which == 1, pts[which], en[which]);
        else engine.setParamAutomation (track, curSlot, curParam, pts[2], en[2] && ! recording);
    }
    void syncToggle() { onBox.setToggleState (en[which], juce::dontSendNotification); }

    // lista: volumen, pan y los parametros de cada plugin (los automatizados llevan un punto)
    void fillBox()
    {
        juce::String sig;
        juce::Array<juce::AudioPluginInstance*> plugs;
        juce::Array<int> slots;
        if (auto* ip = engine.getInstrument (track)) { plugs.add (ip); slots.add (-1); }
        for (int s = 0; s < Track::maxInserts; ++s) if (auto* p = engine.getInsert (track, s)) { plugs.add (p); slots.add (s); }
        const auto lanes = engine.getParamLanes (track);
        for (int k = 0; k < plugs.size(); ++k) sig << slots[k] << plugs[k]->getName() << ";";
        for (auto& ln : lanes) sig << ln.slot << "." << ln.param << ",";
        if (sig == boxSig) return;
        boxSig = sig;
        const int keep = paramBox.getSelectedId();
        paramBox.clear (juce::dontSendNotification);
        paramBox.addItem (juce::String::fromUTF8 ("Volumen (dB)"), 1);
        paramBox.addItem ("Pan (izquierda - derecha)", 2);
        for (int k = 0; k < plugs.size(); ++k)
        {
            paramBox.addSectionHeading ((slots[k] < 0 ? juce::String ("Instrumento: ") : "Plugin " + juce::String (slots[k] + 1) + ": ") + plugs[k]->getName());
            const auto& ps = plugs[k]->getParameters();
            for (int pi = 0; pi < ps.size() && pi < 900; ++pi)
            {
                bool has = false;
                for (auto& ln : lanes) has = has || (ln.slot == slots[k] && ln.param == pi && ! ln.pts.empty());
                const auto nm = ps[pi]->getName (60);
                if (nm.isEmpty()) continue;
                paramBox.addItem ((has ? juce::String::fromUTF8 ("\xe2\x97\x8f ") : juce::String()) + nm, idFor (slots[k], pi));
            }
        }
        paramBox.setSelectedId (keep > 0 && paramBox.indexOfItemId (keep) >= 0 ? keep : 1, juce::dontSendNotification);
    }
    static int idFor (int slot, int param) { return 100000 + (slot + 1) * 1000 + param; }
    void selectFromBox()
    {
        if (recording) toggleRecord();
        const int id = paramBox.getSelectedId();
        if (id <= 2) which = id - 1;
        else
        {
            which = 2;
            curSlot = (id - 100000) / 1000 - 1;
            curParam = (id - 100000) % 1000;
            pts[2] = engine.getParamAutomation (track, curSlot, curParam, en[2]);
        }
        recBtn.setEnabled (which == 2);
        syncToggle();
        repaint();
    }
    void toggleRecord()
    {
        if (which != 2) { recBtn.setToggleState (false, juce::dontSendNotification); return; }
        recording = ! recording;
        recBtn.setToggleState (recording, juce::dontSendNotification);
        recLastT = -1.0;
        if (! recording)
        {
            en[2] = ! pts[2].empty();
            syncToggle();
        }
        push();
    }

    Engine& engine;
    int track;
    int which = 0;               // 0 volumen, 1 pan, 2 parametro de plugin
    int curSlot = 0, curParam = 0;
    std::vector<AutoPoint> pts[3];
    bool en[3] = { false, false, false };
    bool recording = false;
    double recLastT = -1.0;
    float recLastV = -1.0f;
    int drag = -1, boxTick = 0;
    juce::String boxSig;
    juce::Rectangle<int> plot;
    juce::ComboBox paramBox;
    juce::ToggleButton onBox;
    juce::TextButton recBtn, clearBtn;
    juce::Label help;
};

class AutomationWindow : public juce::DocumentWindow
{
public:
    AutomationWindow (Engine& e, int trackIndex, const juce::String& title, std::function<void (AutomationWindow*)> onCloseFn)
        : juce::DocumentWindow (juce::String::fromUTF8 ("Automatizaci\xc3\xb3n - ") + title, juce::Colour (0xffe8e8e8),
                                juce::DocumentWindow::allButtons),
          track (trackIndex), onClose (std::move (onCloseFn))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new AutomationEditor (e, trackIndex), true);
        setResizable (true, false);
        setResizeLimits (720, 320, 3000, 1600);
        centreWithSize (980, 480);
        setVisible (true);
    }
    void closeButtonPressed() override { if (onClose) onClose (this); }
    int track;
private:
    std::function<void (AutomationWindow*)> onClose;
};
