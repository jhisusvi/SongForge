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

// Editor de curvas de automatizacion (volumen en dB o pan) de un canal.
// Clic en vacio = punto nuevo; arrastrar = mover; clic derecho o doble clic sobre un punto = borrarlo.
class AutomationEditor : public juce::Component, private juce::Timer
{
public:
    AutomationEditor (Engine& e, int trackIndex) : engine (e), track (trackIndex)
    {
        for (int k = 0; k < 2; ++k)
            pts[k] = engine.getAutomation (track, k == 1, en[k]);

        paramBox.addItem (juce::String::fromUTF8 ("Volumen (dB)"), 1);
        paramBox.addItem ("Pan (izquierda - derecha)", 2);
        paramBox.setSelectedId (1, juce::dontSendNotification);
        paramBox.onChange = [this] { which = paramBox.getSelectedId() - 1; syncToggle(); repaint(); };
        addAndMakeVisible (paramBox);

        onBox.setButtonText ("Activada");
        onBox.onClick = [this] { en[which] = onBox.getToggleState(); push(); };
        addAndMakeVisible (onBox);

        clearBtn.setButtonText ("Borrar curva");
        clearBtn.onClick = [this] { pts[which].clear(); en[which] = false; syncToggle(); push(); repaint(); };
        addAndMakeVisible (clearBtn);

        help.setText (juce::String::fromUTF8 ("Clic = punto nuevo. Arrastra para moverlo. Clic derecho = borrarlo. "
                                               "La curva se suma al volumen del canal (o reemplaza el pan)."),
                      juce::dontSendNotification);
        help.setColour (juce::Label::textColourId, theme::muted);
        help.setFont (juce::Font (juce::FontOptions (13.0f)));
        addAndMakeVisible (help);
        syncToggle();
        startTimerHz (20);
    }
    ~AutomationEditor() override { stopTimer(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        auto top = r.removeFromTop (28);
        paramBox.setBounds (top.removeFromLeft (200));
        top.removeFromLeft (10);
        onBox.setBounds (top.removeFromLeft (110));
        clearBtn.setBounds (top.removeFromLeft (120));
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
        // rejilla de tiempo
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
        // lineas de valor
        const double lo = lowV(), hi = highV();
        const int nLines = 4;
        for (int i = 0; i <= nLines; ++i)
        {
            const double v = lo + (hi - lo) * i / nLines;
            const int y = vToY (v);
            g.setColour (theme::line.withAlpha (0.6f));
            g.drawHorizontalLine (y, (float) plot.getX(), (float) plot.getRight());
            g.setColour (theme::muted);
            g.drawText (which == 0 ? juce::String (v, 0) + " dB" : juce::String (v, 1), plot.getX() + 3, y - 14, 60, 14, juce::Justification::left);
        }
        // curva
        const auto& p = pts[which];
        juce::Path path;
        if (! p.empty())
        {
            path.startNewSubPath ((float) plot.getX(), (float) vToY (p.front().v));
            for (auto& q : p) path.lineTo ((float) tToX (q.t), (float) vToY (q.v));
            path.lineTo ((float) plot.getRight(), (float) vToY (p.back().v));
            g.setColour (en[which] ? theme::strong : theme::muted);
            g.strokePath (path, juce::PathStrokeType (en[which] ? 2.0f : 1.2f));
        }
        for (size_t i = 0; i < p.size(); ++i)
        {
            const float x = (float) tToX (p[i].t), y = (float) vToY (p[i].v);
            g.setColour ((int) i == drag ? juce::Colours::white : theme::strong);
            g.fillEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f);
            g.setColour (theme::strong);
            g.drawEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f, 1.5f);
        }
        // cursor de reproduccion
        const int px = tToX (engine.getPositionSeconds());
        if (px >= plot.getX() && px <= plot.getRight())
        {
            g.setColour (juce::Colour (0xffd32f2f));
            g.drawVerticalLine (px, (float) plot.getY(), (float) plot.getBottom());
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! plot.contains (e.getPosition())) return;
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
        // mantener el orden mientras se arrastra
        while (drag > 0 && pts[which][(size_t) drag].t < pts[which][(size_t) drag - 1].t) { std::swap (pts[which][(size_t) drag], pts[which][(size_t) drag - 1]); --drag; }
        while (drag + 1 < (int) pts[which].size() && pts[which][(size_t) drag].t > pts[which][(size_t) drag + 1].t) { std::swap (pts[which][(size_t) drag], pts[which][(size_t) drag + 1]); ++drag; }
        push();
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { drag = -1; repaint(); }

private:
    void timerCallback() override { repaint(); }
    double viewSeconds() const { return juce::jmax (30.0, std::ceil (engine.getLongestSeconds() + 5.0)); }
    double lowV() const  { return which == 0 ? -30.0 : -1.0; }
    double highV() const { return which == 0 ? 12.0 : 1.0; }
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
    void push() { engine.setAutomation (track, which == 1, pts[which], en[which]); }
    void syncToggle() { onBox.setToggleState (en[which], juce::dontSendNotification); }

    Engine& engine;
    int track;
    int which = 0;               // 0 volumen, 1 pan
    std::vector<AutoPoint> pts[2];
    bool en[2] = { false, false };
    int drag = -1;
    juce::Rectangle<int> plot;
    juce::ComboBox paramBox;
    juce::ToggleButton onBox;
    juce::TextButton clearBtn;
    juce::Label help;
};

class AutomationWindow : public juce::DocumentWindow
{
public:
    AutomationWindow (Engine& e, int trackIndex, const juce::String& title, std::function<void (AutomationWindow*)> onCloseFn)
        : juce::DocumentWindow (juce::String::fromUTF8 ("Automatizaci\xc3\xb3n - ") + title, juce::Colour (0xffe8e8e8),
                                juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          track (trackIndex), onClose (std::move (onCloseFn))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new AutomationEditor (e, trackIndex), true);
        setResizable (true, false);
        setResizeLimits (520, 320, 3000, 1600);
        centreWithSize (900, 460);
        setVisible (true);
    }
    void closeButtonPressed() override { if (onClose) onClose (this); }
    int track;
private:
    std::function<void (AutomationWindow*)> onClose;
};
