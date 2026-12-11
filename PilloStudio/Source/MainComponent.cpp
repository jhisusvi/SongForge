#include "MainComponent.h"
#include "AudioToMidi.h"
#include "Theme.h"
#include "Loudness.h"
#include "Composer.h"
#include "BuiltIn.h"
#include <BinaryData.h>

namespace
{
    juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
    const int kHeaderW = 330;
    const juce::Colour kArmRed (0xffd32f2f);

    // botones y deslizadores no toman el foco: asi la barra espaciadora siempre es Play/Stop
    void noFocus (juce::Component& c)
    {
        if (dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::Slider*> (&c) != nullptr)
            c.setWantsKeyboardFocus (false);
        for (auto* ch : c.getChildren())
            noFocus (*ch);
    }

    struct Picker : juce::ColourSelector, juce::ChangeListener
    {
        std::function<void (juce::Colour)> cb;
        explicit Picker (juce::Colour c)
            : juce::ColourSelector (juce::ColourSelector::showColourAtTop | juce::ColourSelector::showSliders
                                    | juce::ColourSelector::showColourspace)
        {
            setCurrentColour (c);
            addChangeListener (this);
            setSize (280, 300);
        }
        ~Picker() override { removeChangeListener (this); }
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (cb) cb (getCurrentColour()); }
    };
}

//==============================================================================
TrackStrip::TrackStrip (Engine& e, int index) : engine (e), idx (index)
{
    auto& t = engine.tracks[(size_t) idx];

    nameLabel.setText (t.name, juce::dontSendNotification);
    nameLabel.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    nameLabel.setEditable (false, true, false);     // doble clic para cambiar el nombre
    nameLabel.onTextChange = [this]
    {
        auto txt = nameLabel.getText().trim();
        if (txt.isEmpty())
            txt = engine.tracks[(size_t) idx].name;
        engine.tracks[(size_t) idx].name = txt;
        nameLabel.setText (txt, juce::dontSendNotification);
    };
    volLabel.setText ("Vol", juce::dontSendNotification);
    revLabel.setText ("Rev", juce::dontSendNotification);
    panLabel.setText ("Pan", juce::dontSendNotification);
    for (auto* l : { &volLabel, &revLabel, &panLabel })
        l->setColour (juce::Label::textColourId, theme::muted);

    armBtn.onClick = [this] { engine.tracks[(size_t) idx].armed = armBtn.getToggleState(); repaint(); };
    muteBtn.onClick = [this] { engine.tracks[(size_t) idx].mute = muteBtn.getToggleState(); };
    soloBtn.onClick = [this] { engine.tracks[(size_t) idx].solo = soloBtn.getToggleState(); };
    importBtn.onClick = [this]
    {
        if (engine.tracks[(size_t) idx].isInstrument.load()) { if (onOpenRoll) onOpenRoll (idx); }
        else if (onImport) onImport (idx);
    };

    volSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    volSlider.setRange (-60.0, 6.0, 0.1);
    volSlider.setTextValueSuffix (" dB");
    volSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    volSlider.setDoubleClickReturnValue (true, 0.0);
    volSlider.onValueChange = [this] { engine.tracks[(size_t) idx].gainDb = (float) volSlider.getValue(); };

    revSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    revSlider.setRange (0.0, 1.0, 0.01);
    revSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    revSlider.onValueChange = [this] { engine.tracks[(size_t) idx].reverb = (float) revSlider.getValue(); };

    panSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    panSlider.setRange (-1.0, 1.0, 0.01);
    panSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    panSlider.setDoubleClickReturnValue (true, 0.0);
    panSlider.textFromValueFunction = [] (double v)
    {
        if (std::abs (v) < 0.005) return juce::String ("C");
        return juce::String (juce::roundToInt (std::abs (v) * 100.0)) + (v < 0 ? " I" : " D");
    };
    panSlider.onValueChange = [this] { engine.tracks[(size_t) idx].pan = (float) panSlider.getValue(); };
    panSlider.updateText();

    colourBtn.setTooltip ("Color del canal");
    colourBtn.onClick = [this]
    {
        auto cur = engine.tracks[(size_t) idx].colour.load();
        auto p = std::make_unique<Picker> (cur == 0 ? theme::wave : juce::Colour (cur));
        juce::Component::SafePointer<TrackStrip> sp (this);
        p->cb = [sp] (juce::Colour col)
        {
            if (sp != nullptr)
            {
                sp->engine.tracks[(size_t) sp->idx].colour = col.getARGB();
                sp->syncFromTrack();
                sp->repaint();
            }
        };
        juce::CallOutBox::launchAsynchronously (std::move (p), colourBtn.getScreenBounds(), nullptr);
    };

    fxBtn.onClick = [this] { if (onFx) onFx (idx, &fxBtn); };
    for (juce::Component* c : { (juce::Component*) &fxBtn, (juce::Component*) &panLabel, (juce::Component*) &panSlider, (juce::Component*) &colourBtn,
                                (juce::Component*) &nameLabel, (juce::Component*) &volLabel, (juce::Component*) &revLabel,
                                (juce::Component*) &armBtn, (juce::Component*) &muteBtn, (juce::Component*) &soloBtn, (juce::Component*) &importBtn,
                                (juce::Component*) &volSlider, (juce::Component*) &revSlider })
        addAndMakeVisible (c);

    syncFromTrack();
}

void TrackStrip::syncFromTrack()
{
    auto& t = engine.tracks[(size_t) idx];
    if (! nameLabel.isBeingEdited() && nameLabel.getText() != t.name)
        nameLabel.setText (t.name, juce::dontSendNotification);
    volSlider.setValue (t.gainDb.load(), juce::dontSendNotification);
    revSlider.setValue (t.reverb.load(), juce::dontSendNotification);
    panSlider.setValue (t.pan.load(), juce::dontSendNotification);
    panSlider.updateText();
    importBtn.setButtonText (t.isInstrument.load() ? "PR" : "+");
    importBtn.setTooltip (t.isInstrument.load() ? "Abrir piano roll" : "Importar audio");
    {
        const int n = engine.countInserts (idx);
        fxBtn.setButtonText (n > 0 ? "FX " + juce::String (n) : juce::String ("FX"));
        fxBtn.setColour (juce::TextButton::buttonColourId, n > 0 ? juce::Colour (0xff8a8a8a) : theme::panelDk);
        fxBtn.setColour (juce::TextButton::textColourOffId, n > 0 ? juce::Colours::white : theme::text);
    }
    {
        const auto col = t.colour.load();
        colourBtn.setColour (juce::TextButton::buttonColourId, col == 0 ? theme::panelDk : juce::Colour (col));
        colourBtn.setColour (juce::TextButton::textColourOffId, col == 0 ? theme::text : juce::Colour (col).contrasting());
    }
    muteBtn.setToggleState (t.mute.load(), juce::dontSendNotification);
    soloBtn.setToggleState (t.solo.load(), juce::dontSendNotification);
    armBtn.setToggleState (t.armed.load(), juce::dontSendNotification);
}

juce::Rectangle<int> TrackStrip::waveBounds() const
{
    return juce::Rectangle<int> (kHeaderW, 4, getWidth() - kHeaderW - 4, getHeight() - 8);
}

void TrackStrip::resized()
{
    auto r = getLocalBounds().reduced (6, 4).removeFromLeft (kHeaderW - 12);
    auto top = r.removeFromTop (28);
    importBtn.setBounds (top.removeFromRight (30));
    colourBtn.setBounds (top.removeFromRight (30));
    top.removeFromRight (2);
    soloBtn.setBounds (top.removeFromRight (44));
    muteBtn.setBounds (top.removeFromRight (44));
    armBtn.setBounds (top.removeFromRight (44));
    nameLabel.setBounds (top);

    const int hh = getHeight();                        // canal pequeno: se ocultan Rev y Pan para que quepa
    const bool showVol = hh >= 76, showRev = hh >= 108, showPan = hh >= 140;
    for (auto* c : { (juce::Component*) &volLabel, (juce::Component*) &volSlider }) c->setVisible (showVol);
    for (auto* c : { (juce::Component*) &revLabel, (juce::Component*) &revSlider }) c->setVisible (showRev);
    for (auto* c : { (juce::Component*) &panLabel, (juce::Component*) &panSlider, (juce::Component*) &fxBtn }) c->setVisible (showPan);
    auto v = r.removeFromTop (30);
    volLabel.setBounds (v.removeFromLeft (34));
    volSlider.setBounds (v);
    auto rv = r.removeFromTop (30);
    revLabel.setBounds (rv.removeFromLeft (34));
    revSlider.setBounds (rv);
    auto pv = r.removeFromTop (30);
    panLabel.setBounds (pv.removeFromLeft (34));
    fxBtn.setBounds (pv.removeFromRight (52).reduced (0, 3));
    pv.removeFromRight (4);
    panSlider.setBounds (pv);
}

double TrackStrip::xToSeconds (int x) const
{
    const auto w = waveBounds();
    const double f = juce::jlimit (0.0, 1.0, (double) (x - w.getX()) / (double) juce::jmax (1, w.getWidth()));
    return viewStart + f * viewSeconds;
}

void TrackStrip::rebuildPeaks (int width)
{
    auto& t = engine.tracks[(size_t) idx];
    const juce::ScopedTryLock sl (t.lock);
    if (! sl.isLocked())
        return;

    const int len = t.length.load();
    peaks.clearQuick();
    peaks.insertMultiple (0, 0.0f, juce::jmax (1, width));

    if (len > 0 && t.clip.getNumChannels() > 0 && engine.getSampleRate() > 0.0)
    {
        const double perPixel = (viewSeconds * engine.getSampleRate()) / (double) juce::jmax (1, width);
        const juce::int64 off = (juce::int64) (viewStart * engine.getSampleRate());
        const float* d = t.clip.getReadPointer (0);
        const int limit = juce::jmin (len, t.clip.getNumSamples());
        for (int x = 0; x < width; ++x)
        {
            const juce::int64 a64 = off + (juce::int64) (x * perPixel);
            const int a = (int) std::min<juce::int64> (a64, (juce::int64) 2000000000);
            const int b = (int) std::min<juce::int64> ((juce::int64) limit, off + (juce::int64) ((x + 1) * perPixel));
            if (a >= limit) break;
            if (a < 0) continue;
            const int step = juce::jmax (1, (b - a) / 24);
            float m = 0.0f;
            for (int i = a; i < b; i += step)
                m = juce::jmax (m, std::abs (d[i]));
            peaks.set (x, m);
        }
    }
    cachedLen = len;
    cachedRev = t.rev.load();
    cachedW = width;
    cachedView = viewSeconds;
    cachedStart = viewStart;
}

void TrackStrip::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f);

    const auto w = waveBounds();
    g.setColour (theme::waveBg);
    g.fillRoundedRectangle (w.toFloat(), 6.0f);

    if (gridOn)
    {   // rejilla del tempo: compases, pulsos y subdivisiones para colocar el audio a mano (se configura en Vista)
        const double spb = 60.0 / juce::jmax (30.0, engine.bpm.load());
        const double pxPerBeat = (double) w.getWidth() * spb / juce::jmax (0.001, viewSeconds);
        double step = 4.0;                                                     // en pulsos: compas
        if (gridFixed > 0.0)
        {
            step = gridFixed;
            while (step * pxPerBeat < 5.0 && step < 4.0) step *= 2.0;          // si no cabe, se agrupa (no se pinta una pared de lineas)
            if (step * pxPerBeat < 5.0) step = 4.0;
        }
        else
            for (double s : { 4.0, 1.0, 0.5, 0.25, 0.125, 0.0625 })
                if (s * pxPerBeat >= 12.0) step = s;
        const float k = gridStrong ? 1.9f : 1.0f;
        const double firstBeat = std::floor (viewStart / spb / step) * step;
        juce::Graphics::ScopedSaveState gridClip (g);
        g.reduceClipRegion (w);
        int drawn = 0;
        for (double bt = firstBeat; drawn < 2000; bt += step, ++drawn)
        {
            const double sec = bt * spb;
            if (sec > viewStart + viewSeconds) break;
            const int x = w.getX() + (int) std::round ((sec - viewStart) / viewSeconds * (double) w.getWidth());
            if (x < w.getX()) continue;
            const bool bar = std::fmod (std::abs (bt), 4.0) < 1.0e-6, beat = std::fmod (std::abs (bt), 1.0) < 1.0e-6;
            g.setColour (juce::Colour (0xff707880).withAlpha (juce::jmin (1.0f, (bar ? 0.33f : beat ? 0.22f : 0.12f) * k)));
            g.drawVerticalLine (x, (float) w.getY(), (float) w.getBottom());
        }
    }

    const auto& t = engine.tracks[(size_t) idx];
    const int len = t.length.load();
    if (len != cachedLen || t.rev.load() != cachedRev || w.getWidth() != cachedW || viewSeconds != cachedView || viewStart != cachedStart)
        rebuildPeaks (w.getWidth());
    refreshRegions();

    // seleccion
    if (selActive && viewSeconds > 0.0)
    {
        const int x1 = w.getX() + (int) (w.getWidth() * ((selA - viewStart) / viewSeconds));
        const int x2 = w.getX() + (int) (w.getWidth() * ((selB - viewStart) / viewSeconds));
        g.setColour (juce::Colour (0x30000000));
        g.fillRect (juce::Rectangle<int> (x1, w.getY(), juce::jmax (1, x2 - x1), w.getHeight()).getIntersection (w));
    }

    const auto tc = t.colour.load();
    const juce::Colour waveCol = tc == 0 ? theme::wave : juce::Colour (tc);
    if (tc != 0)
    {
        g.setColour (waveCol);
        g.fillRoundedRectangle (4.0f, 8.0f, 4.0f, (float) getHeight() - 16.0f, 2.0f);
    }
    g.setColour (t.mute.load() ? waveCol.withAlpha (0.35f) : waveCol);
    const float midY = (float) w.getCentreY();
    const float half = (float) w.getHeight() * 0.45f;
    const int liveOx = (shifting && dragging) ? shiftPx : 0;      // el audio se ve moverse mientras arrastras
    {
        juce::Graphics::ScopedSaveState waveClip (g);
        g.reduceClipRegion (w);
        if (liveOx != 0)
        {
            g.setColour (waveCol.withAlpha (0.18f));                  // sombra del sitio original
            for (int x = 0; x < peaks.size() && x < w.getWidth(); ++x)
            {
                const float h = peaks[x] * half;
                if (h > 0.5f) g.drawVerticalLine (w.getX() + x, midY - h, midY + h);
            }
            g.setColour (t.mute.load() ? waveCol.withAlpha (0.35f) : waveCol);
        }
        for (int x = 0; x < peaks.size() && x < w.getWidth(); ++x)
        {
            const float h = peaks[x] * half;
            if (h > 0.5f)
                g.drawVerticalLine (w.getX() + x + liveOx, midY - h, midY + h);
        }
    }

    // clips
    if (! t.isInstrument.load() && ! regs.empty())
    {
        juce::Graphics::ScopedSaveState cs (g);
        g.reduceClipRegion (w);
        const int hh = 15;
        for (int i = 0; i < (int) regs.size(); ++i)
        {
            const auto& r = regs[(size_t) i];
            auto b = clipBox (r);
            const bool dragged = i == clipIdx && clipDrag == cdMove && clipMoved;
            const bool sel = idx == selClipTrack && i == selClipIdx;
            if (b.getRight() < w.getX() || b.getX() > w.getRight()) { if (! dragged) continue; }
            const auto bf = b.toFloat();
            g.setColour (waveCol.withAlpha (sel ? 0.16f : 0.08f));
            g.fillRoundedRectangle (bf, 4.0f);
            g.setColour (waveCol.withAlpha (sel ? 0.75f : 0.45f));
            g.fillRoundedRectangle (bf.withHeight ((float) hh), 4.0f);
            g.setColour (sel ? theme::strong : waveCol.darker (0.2f).withAlpha (0.8f));
            g.drawRoundedRectangle (bf.reduced (0.5f), 4.0f, sel ? 2.0f : 1.0f);
            // nombre y volumen del clip
            int rank = 1;                                     // numerados de izquierda a derecha
            for (auto& o : regs) if (o.pos < r.pos) ++rank;
            juce::String label = U ("Clip ") + juce::String (rank);
            if (std::abs (r.gainDb) > 0.05f) label << "  " << (r.gainDb > 0 ? "+" : "") << juce::String (r.gainDb, 1) << " dB";
            if (r.muted) label << U ("  (silenciado)");
            if (r.takeGroup != 0) label << U ("  \xc2\xb7 toma ") << (r.takeIdx + 1) << "/" << engine.takeCount (idx, r.takeGroup);
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (label, b.withHeight (hh).reduced (6, 0), juce::Justification::centredLeft, true);
            // fundidos: curva y asa en las esquinas de arriba
            const float pxPerSample = (float) w.getWidth() / (float) (viewSeconds * sr());
            const float fi = (float) r.fadeIn * pxPerSample, fo = (float) r.fadeOut * pxPerSample;
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            if (fi > 1.0f)
            {
                juce::Path pth; pth.startNewSubPath (bf.getX(), bf.getBottom());
                pth.quadraticTo (bf.getX() + fi * 0.1f, bf.getY() + hh, bf.getX() + fi, bf.getY() + hh);
                g.strokePath (pth, juce::PathStrokeType (1.4f));
            }
            if (fo > 1.0f)
            {
                juce::Path pth; pth.startNewSubPath (bf.getRight(), bf.getBottom());
                pth.quadraticTo (bf.getRight() - fo * 0.1f, bf.getY() + hh, bf.getRight() - fo, bf.getY() + hh);
                g.strokePath (pth, juce::PathStrokeType (1.4f));
            }
            if (sel || b.getWidth() > 40)
            {
                g.fillRect (bf.getX() + fi - 3.0f, bf.getY() + hh - 3.0f, 6.0f, 6.0f);
                g.fillRect (bf.getRight() - fo - 3.0f, bf.getY() + hh - 3.0f, 6.0f, 6.0f);
            }
            if (r.muted)
            {
                g.setColour (juce::Colour (0x66000000));
                g.fillRoundedRectangle (bf.withTrimmedTop ((float) hh), 4.0f);
            }
        }
        // clip que se esta arrastrando: sombra en su sitio nuevo
        if (clipIdx >= 0 && clipIdx < (int) regs.size() && clipDrag == cdMove && clipMoved)
        {
            auto b = clipBox (regs[(size_t) clipIdx]);
            const auto nb = b.translated (clipDx, 0);
            g.setColour (waveCol.withAlpha (0.25f));
            g.fillRoundedRectangle (nb.toFloat(), 4.0f);
            g.setColour (waveCol.brighter (0.3f));
            for (int x = juce::jmax (0, b.getX() - w.getX()); x < juce::jmin (peaks.size(), b.getRight() - w.getX()); ++x)
            {
                const float h = peaks[x] * half;
                if (h > 0.5f) g.drawVerticalLine (w.getX() + x + clipDx, midY - h, midY + h);
            }
            g.setColour (theme::strong);
            g.drawRoundedRectangle (nb.toFloat().reduced (0.5f), 4.0f, 2.0f);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            const double ns = (double) regs[(size_t) clipIdx].pos / sr() + (double) clipDx * viewSeconds / (double) juce::jmax (1, w.getWidth());
            g.drawText (clipOutside ? U ("Suelta en otro canal para llevarlo all\xc3\xad") : U ("empieza en ") + juce::String (juce::jmax (0.0, ns), 2) + " s",
                        nb.withTrimmedTop (16).reduced (6, 2), juce::Justification::topLeft, false);
        }
    }

    if (t.isInstrument.load())
    {
        const auto nv = engine.getNotes (idx);
        if (nv.empty())
        {
            g.setColour (theme::muted);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (U ("Doble clic para abrir el piano roll"), w, juce::Justification::centred);
        }
        else
        {
            int lo = 127, hi = 0;
            for (auto& n : nv) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
            const int range = juce::jmax (12, hi - lo + 1);
            const double secPerBeat = 60.0 / juce::jmax (30.0, engine.bpm.load());
            const float usableH = (float) w.getHeight() - 16.0f;
            juce::Graphics::ScopedSaveState clipState (g);
            g.reduceClipRegion (w);
            g.setColour (waveCol);
            for (auto& n : nv)
            {
                const float x1 = (float) liveOx + (float) w.getX() + (float) w.getWidth() * (float) ((n.start * secPerBeat - viewStart) / viewSeconds);
                const float wd = juce::jmax (2.0f, (float) w.getWidth() * (float) (n.len * secPerBeat / viewSeconds));
                const float y = (float) w.getBottom() - 8.0f - ((float) (n.pitch - lo) + 0.5f) / (float) range * usableH;
                g.fillRect (x1, y - 2.0f, wd, 4.0f);
            }
        }
    }

    const bool armed = t.armed.load();
    g.setColour (armed ? kArmRed : theme::line);
    g.drawRoundedRectangle (w.toFloat(), 6.0f, armed ? 2.5f : 1.0f);
    if (armed)
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f, 2.0f);
    if (isSelected)
    {
        g.setColour (theme::muted);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f, 1.5f);
    }

    if (shifting && dragging)
    {
        const double secs = viewSeconds * (double) shiftPx / (double) juce::jmax (1, w.getWidth());
        g.setColour (theme::strong);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (U ("mover ") + juce::String (secs, 2) + " s  (suelta para colocar)", w.reduced (8, 4), juce::Justification::topRight);
    }
}

void TrackStrip::refreshRegions()
{
    const int rv = engine.tracks[(size_t) idx].rev.load();
    if (rv == regsRev) return;
    regs = engine.getRegions (idx);
    regsRev = rv;
}

int TrackStrip::secToX (double sec) const
{
    const auto w = waveBounds();
    return w.getX() + (int) std::round ((sec - viewStart) / juce::jmax (1.0e-6, viewSeconds) * (double) w.getWidth());
}

juce::Rectangle<int> TrackStrip::clipBox (const Track::Region& r) const
{
    const auto w = waveBounds();
    const int x1 = secToX ((double) r.pos / sr()), x2 = secToX ((double) (r.pos + r.len) / sr());
    return { x1, w.getY() + 1, juce::jmax (3, x2 - x1), w.getHeight() - 2 };
}

double TrackStrip::snapSec (double sec, bool off) const
{
    if (off || ! gridOn) return sec;
    const double spb = 60.0 / juce::jmax (30.0, engine.bpm.load());
    const double pxPerBeat = (double) waveBounds().getWidth() * spb / juce::jmax (0.001, viewSeconds);
    double step = 4.0;
    if (gridFixed > 0.0) step = gridFixed;
    else for (double s2 : { 4.0, 1.0, 0.5, 0.25, 0.125, 0.0625 }) if (s2 * pxPerBeat >= 12.0) step = s2;
    const double q = step * spb;
    const double snapped = std::round (sec / q) * q;
    // solo se pega si esta cerca (8 px), para poder colocarlo libre entre lineas
    const double px = std::abs (snapped - sec) / juce::jmax (1.0e-6, viewSeconds) * (double) waveBounds().getWidth();
    return px <= 8.0 ? snapped : sec;
}

int TrackStrip::hitClip (juce::Point<int> p, ClipDrag& mode) const
{
    mode = cdNone;
    if (engine.tracks[(size_t) idx].isInstrument.load()) return -1;
    const float pxPerSample = (float) waveBounds().getWidth() / (float) (viewSeconds * sr());
    for (int i = (int) regs.size() - 1; i >= 0; --i)
    {
        const auto& r = regs[(size_t) i];
        const auto b = clipBox (r);
        if (! b.expanded (4, 0).contains (p)) continue;
        const int fiX = b.getX() + (int) ((float) r.fadeIn * pxPerSample), foX = b.getRight() - (int) ((float) r.fadeOut * pxPerSample);
        const bool top = p.y < b.getY() + 20;
        if (top && std::abs (p.x - fiX) <= 6 && p.x < b.getCentreX()) { mode = cdFadeIn; return i; }
        if (top && std::abs (p.x - foX) <= 6 && p.x >= b.getCentreX()) { mode = cdFadeOut; return i; }
        if (std::abs (p.x - b.getX()) <= 5) { mode = cdTrimL; return i; }
        if (std::abs (p.x - b.getRight()) <= 5) { mode = cdTrimR; return i; }
        if (b.contains (p)) { mode = cdMove; return i; }
    }
    return -1;
}

void TrackStrip::mouseMove (const juce::MouseEvent& e)
{
    ClipDrag m = cdNone;
    if (waveBounds().contains (e.getPosition()) && ! selectMode && ! e.mods.isCtrlDown())
        hitClip (e.getPosition(), m);
    setMouseCursor (m == cdTrimL || m == cdTrimR ? juce::MouseCursor::LeftRightResizeCursor
                  : m == cdFadeIn || m == cdFadeOut ? juce::MouseCursor::CrosshairCursor
                  : m == cdMove ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void TrackStrip::clipsChanged (int otherTrack)
{
    regsRev = -1;
    cachedRev = -1;
    repaint();
    if (onClipsChanged) onClipsChanged (otherTrack >= 0 ? otherTrack : idx);
}

void TrackStrip::clipMenu (int i, double atSec)
{
    if (i < 0 || i >= (int) regs.size()) return;
    const auto r = regs[(size_t) i];
    juce::PopupMenu m, vol;
    int rank = 1;
    for (auto& o : regs) if (o.pos < r.pos) ++rank;
    m.addSectionHeader (U ("Clip ") + juce::String (rank));
    m.addItem (1, U ("Dividir aqu\xc3\xad"));
    m.addItem (2, U ("Duplicar (Ctrl+D)"));
    m.addItem (3, r.muted ? U ("Activar el clip") : U ("Silenciar el clip"));
    for (int k = 0; k < 7; ++k)
    {
        const float dbs[7] = { 6.0f, 3.0f, 1.0f, 0.0f, -1.0f, -3.0f, -6.0f };
        const float target = dbs[k] == 0.0f ? 0.0f : r.gainDb + dbs[k];
        vol.addItem (20 + k, dbs[k] == 0.0f ? U ("Volver a 0 dB") : (dbs[k] > 0 ? "+" : "") + juce::String ((int) dbs[k]) + " dB  (" + juce::String (target, 1) + " dB)");
    }
    m.addSubMenu (U ("Volumen del clip"), vol);
    if (r.takeGroup != 0)
    {
        juce::PopupMenu tk;
        const int nt = engine.takeCount (idx, r.takeGroup);
        for (int k = 0; k < nt; ++k)
            tk.addItem (40 + k, U ("Toma ") + juce::String (k + 1), true, k == r.takeIdx);
        m.addSubMenu (U ("Tomas (elige cu\xc3\xa1l suena)"), tk);
    }
    m.addItem (4, U ("Fundidos cortos (entrada y salida)"));
    m.addItem (5, U ("Quitar fundidos"), r.fadeIn > 0 || r.fadeOut > 0);
    m.addSeparator();
    m.addItem (6, U ("Borrar el clip (Supr)"));
    m.addItem (7, U ("Unir los clips del canal en un solo audio"), engine.hasRegions (idx));
    juce::Component::SafePointer<TrackStrip> sp (this);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [sp, i, atSec, r] (int res)
    {
        if (sp == nullptr || res == 0) return;
        auto& en = sp->engine;
        const int ti = sp->idx;
        bool ok = false;
        juce::String msg;
        switch (res)
        {
            case 1: ok = en.splitRegion (ti, (juce::int64) (atSec * sp->sr())); msg = U ("Clip dividido."); break;
            case 2: ok = en.duplicateRegion (ti, i); msg = U ("Clip duplicado."); break;
            case 3: ok = en.setRegionMuted (ti, i, ! r.muted); msg = r.muted ? U ("Clip activado.") : U ("Clip silenciado."); break;
            case 4: { const int f = (int) (0.015 * sp->sr()); ok = en.setRegionFades (ti, i, f, f); msg = U ("Fundidos de 15 ms puestos."); break; }
            case 5: ok = en.setRegionFades (ti, i, 0, 0); msg = U ("Fundidos quitados."); break;
            case 6: ok = en.deleteRegion (ti, i); msg = U ("Clip borrado."); selClipIdx = -1; break;
            case 7: ok = en.consolidateRegions (ti); msg = U ("Clips unidos en un solo audio."); selClipIdx = -1; break;
            default:
                if (res >= 40 && res < 140)
                {
                    ok = en.setRegionTake (ti, i, res - 40);
                    msg = U ("Suena la toma ") + juce::String (res - 39) + U (" en este trozo.");
                }
                else if (res >= 20 && res < 27)
                {
                    const float dbs[7] = { 6.0f, 3.0f, 1.0f, 0.0f, -1.0f, -3.0f, -6.0f };
                    const float target = dbs[res - 20] == 0.0f ? 0.0f : r.gainDb + dbs[res - 20];
                    ok = en.setRegionGain (ti, i, target);
                    msg = U ("Volumen del clip: ") + juce::String (target, 1) + " dB.";
                }
        }
        if (ok) { sp->clipsChanged(); if (sp->onStatus) sp->onStatus (msg); }
    });
}

bool TrackStrip::keyPressed (const juce::KeyPress& k)
{
    if (selClipTrack != idx || selClipIdx < 0) return false;
    const int code = k.getKeyCode();
    bool ok = false;
    juce::String msg;
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        ok = engine.deleteRegion (idx, selClipIdx); msg = U ("Clip borrado."); selClipIdx = -1;
    }
    else if (k == juce::KeyPress ('d', juce::ModifierKeys::commandModifier, 0))
    {
        ok = engine.duplicateRegion (idx, selClipIdx); msg = U ("Clip duplicado.");
        if (ok) selClipIdx = (int) engine.getRegions (idx).size() - 1;
    }
    else if (! k.getModifiers().isAnyModifierKeyDown() && (code == 'S' || code == 's'))
    {
        ok = engine.splitRegion (idx, (juce::int64) (engine.getPositionSeconds() * sr()));
        msg = ok ? U ("Clip dividido en el cursor.") : U ("El cursor no est\xc3\xa1 dentro de un clip de este canal.");
        if (! ok && onStatus) onStatus (msg);
    }
    else
        return false;
    if (ok) { clipsChanged(); if (onStatus) onStatus (msg); }
    return true;
}

void TrackStrip::mouseDown (const juce::MouseEvent& e)
{
    dragging = waveBounds().contains (e.getPosition());
    if (! dragging)
        return;
    clipDrag = cdNone; clipIdx = -1; clipDx = 0; clipMoved = false; clipOutside = false;
    if (! selectMode && ! e.mods.isCtrlDown() && ! e.mods.isCommandDown() && ! e.mods.isShiftDown())
    {
        refreshRegions();
        ClipDrag m;
        const int hit = hitClip (e.getPosition(), m);
        if (hit >= 0)
        {
            const int prevTrack = selClipTrack;
            selClipTrack = idx; selClipIdx = hit;
            setWantsKeyboardFocus (true);
            grabKeyboardFocus();
            if (prevTrack != idx && onClipsChanged) onClipsChanged (prevTrack);   // quitar la marca del otro canal
            if (e.mods.isPopupMenu())
            {
                dragging = false;
                repaint();
                clipMenu (hit, xToSeconds (e.x));
                return;
            }
            clipDrag = m; clipIdx = hit;
            dragStartX = e.x;
            repaint();
            return;
        }
        if (selClipTrack == idx) { selClipIdx = -1; repaint(); }
    }
    dragStartX = e.x;
    // arrastrar sobre el audio/las notas lo mueve; Ctrl+arrastrar (o fuera del audio) selecciona un rango
    {
        const auto& tr = engine.tracks[(size_t) idx];
        double extent = (double) tr.length.load() / juce::jmax (1.0, engine.getSampleRate());
        if (tr.isInstrument.load())
        {
            const double spb = 60.0 / juce::jmax (1.0, engine.bpm.load());
            double endBeat = 0.0;
            for (auto& n : engine.getNotes (idx)) endBeat = juce::jmax (endBeat, n.start + n.len);
            extent = endBeat * spb;
        }
        const bool onClip = extent > 0.0 && xToSeconds (e.x) <= extent;
        // audio: los clips se arrastran uno a uno (arriba); Shift mueve todo el canal
        shifting = e.mods.isShiftDown() || (onClip && tr.isInstrument.load() && ! selectMode && ! e.mods.isCtrlDown() && ! e.mods.isCommandDown());
    }
    selecting = false;
    shiftPx = 0;
}

void TrackStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    if (clipDrag != cdNone)
    {
        clipDx = e.x - dragStartX;
        if (std::abs (clipDx) > 2) clipMoved = true;
        if (clipDrag == cdMove)
        {
            // pegar a la rejilla el principio del clip (Alt = libre)
            const auto& r = regs[(size_t) clipIdx];
            const double start = (double) r.pos / sr() + (double) clipDx * viewSeconds / (double) juce::jmax (1, waveBounds().getWidth());
            const double snapped = juce::jmax (0.0, snapSec (start, e.mods.isAltDown()));
            clipDx = secToX (snapped) - secToX ((double) r.pos / sr());
            clipOutside = ! getLocalBounds().contains (e.getPosition()) && trackAtScreen && trackAtScreen (e.getScreenPosition()) >= 0
                          && trackAtScreen (e.getScreenPosition()) != idx;
        }
        if (clipMoved)
        {
            if (clipDrag != cdMove)
            {
                // recorte y fundidos se ven en vivo: se aplican al soltar, aqui solo se dibuja
                regs = engine.getRegions (idx);
                auto& r = regs[(size_t) clipIdx];
                const juce::int64 d = (juce::int64) ((double) clipDx * viewSeconds / (double) juce::jmax (1, waveBounds().getWidth()) * sr());
                if (clipDrag == cdTrimL) { const auto np = std::clamp<juce::int64> (r.pos + d, std::max<juce::int64> (0, r.pos - r.off), r.pos + r.len - 64); r.off += np - r.pos; r.len -= np - r.pos; r.pos = np; }
                if (clipDrag == cdTrimR) r.len = std::max<juce::int64> (64, r.len + d);
                if (clipDrag == cdFadeIn)  r.fadeIn = (int) std::clamp<juce::int64> (r.fadeIn + d, 0, r.len - r.fadeOut);
                if (clipDrag == cdFadeOut) r.fadeOut = (int) std::clamp<juce::int64> (r.fadeOut - d, 0, r.len - r.fadeIn);
            }
            repaint();
        }
        return;
    }
    if (shifting)
    {
        shiftPx = e.x - dragStartX;
        repaint();
        return;
    }
    if (std::abs (e.x - dragStartX) > 4)
    {
        selecting = true;
        const double a = xToSeconds (dragStartX), b = xToSeconds (e.x);
        if (onSelect)
            onSelect (idx, juce::jmin (a, b), juce::jmax (a, b));
    }
}

void TrackStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (engine.tracks[(size_t) idx].isInstrument.load() && waveBounds().contains (e.getPosition()) && onOpenRoll)
        onOpenRoll (idx);
}

void TrackStrip::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    dragging = false;
    if (clipDrag != cdNone)
    {
        const auto mode = clipDrag;
        clipDrag = cdNone;
        const int i = clipIdx;
        clipIdx = -1;
        if (! clipMoved)
        {
            if (onSeek) onSeek (xToSeconds (e.x));
            repaint();
            return;
        }
        const auto w = waveBounds();
        const double dSec = (double) clipDx * viewSeconds / (double) juce::jmax (1, w.getWidth());
        bool ok = false;
        juce::String msg;
        if (mode == cdMove)
        {
            const auto orig = engine.getRegions (idx);
            if (i < (int) orig.size())
            {
                const juce::int64 np = std::max<juce::int64> (0, orig[(size_t) i].pos + (juce::int64) std::llround (dSec * sr()));
                const int target = trackAtScreen ? trackAtScreen (e.getScreenPosition()) : idx;
                if (clipOutside && target >= 0 && target != idx)
                {
                    ok = engine.moveRegionToTrack (idx, i, target, np);
                    msg = ok ? U ("Clip llevado a ") + engine.tracks[(size_t) target].name + "."
                             : U ("Ese canal no admite audio (es de instrumento).");
                    if (ok) { selClipTrack = target; selClipIdx = (int) engine.getRegions (target).size() - 1; clipOutside = false; clipsChanged (target); }
                    else if (onStatus) onStatus (msg);
                    if (ok && onStatus) onStatus (msg);
                    clipOutside = false;
                    repaint();
                    return;
                }
                ok = engine.moveRegion (idx, i, np);
                if (ok) selClipIdx = (int) engine.getRegions (idx).size() - 1;
                msg = U ("Clip movido a ") + juce::String ((double) np / sr(), 2) + " s.";
            }
        }
        else if (i >= 0 && i < (int) regs.size())
        {
            const auto& r = regs[(size_t) i];          // ya tiene el recorte/fundido del arrastre
            if (mode == cdTrimL || mode == cdTrimR) { ok = engine.trimRegion (idx, i, r.pos, r.pos + r.len); msg = U ("Clip recortado."); }
            else { ok = engine.setRegionFades (idx, i, r.fadeIn, r.fadeOut); msg = U ("Fundido: entrada ") + juce::String (r.fadeIn / sr(), 2) + " s, salida " + juce::String (r.fadeOut / sr(), 2) + " s."; }
        }
        clipOutside = false;
        if (ok) { clipsChanged(); if (onStatus) onStatus (msg); }
        else { regsRev = -1; repaint(); }
        return;
    }

    if (shifting)
    {
        const double secs = viewSeconds * (double) (e.x - dragStartX) / (double) juce::jmax (1, waveBounds().getWidth());
        shiftPx = 0;
        if (std::abs (e.x - dragStartX) > 2 && onShift)
            onShift (idx, secs);
        else
        {
            if (onSeek) onSeek (xToSeconds (e.x));
            if (onSelect) onSelect (idx, -1.0, -1.0);
        }
        repaint();
        return;
    }
    if (! selecting)
    {
        if (onSeek) onSeek (xToSeconds (e.x));
        if (onSelect) onSelect (idx, -1.0, -1.0);
    }
}

//==============================================================================
JhiviBubble::JhiviBubble()
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setSize (108, 152);                       // un poco de espacio arriba para los saltos y los puntos de "trabajando"
    constrainer.setMinimumOnscreenAmounts (0xffffff, 0xffffff, 0xffffff, 0xffffff);   // siempre dentro de la ventana
    lastT = juce::Time::getMillisecondCounterHiRes() * 0.001;
    startTimerHz (30);
}

// Coordenadas de referencia: imagen de 618 x 860 (se escalan si el tamano es otro)
void JhiviBubble::setAvatar (const juce::Image& img)
{
    avatar = img;
    micLayer = juce::Image();
    if (! avatar.isValid()) return;
    const int aw = avatar.getWidth(), ah = avatar.getHeight();
    const float k = (float) aw / 618.0f;
    juce::Image src = avatar.convertedToFormat (juce::Image::ARGB);
    micLayer = juce::Image (juce::Image::ARGB, aw, ah, true);
    juce::Image::BitmapData sd (src, juce::Image::BitmapData::readOnly), md (micLayer, juce::Image::BitmapData::readWrite);
    const float cx = 490.0f * k, cy = 612.0f * k, ang = juce::degreesToRadians (40.0f);
    const float ca = std::cos (ang), sa = std::sin (ang), a2 = 105.0f * k, b2 = 46.0f * k;
    const int r = (int) (115.0f * k);
    for (int y = juce::jmax (0, (int) cy - r); y < juce::jmin (ah, (int) cy + r); ++y)
        for (int x = juce::jmax (0, (int) cx - r); x < juce::jmin (aw, (int) cx + r); ++x)
        {
            const float u = ((float) x - cx) * ca + ((float) y - cy) * sa;
            const float v = -((float) x - cx) * sa + ((float) y - cy) * ca;
            const float d = std::sqrt ((u / a2) * (u / a2) + (v / b2) * (v / b2));
            const float al = juce::jlimit (0.0f, 1.0f, (1.0f - d) / 0.18f);      // borde suave
            if (al <= 0.0f) continue;
            juce::PixelARGB p = *((juce::PixelARGB*) sd.getPixelPointer (x, y));
            p.multiplyAlpha (al);
            *((juce::PixelARGB*) md.getPixelPointer (x, y)) = p;
        }
}

void JhiviBubble::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double dt = juce::jlimit (0.0, 0.2, now - lastT);
    lastT = now;
    t += dt;
    if (blinkLeft > 0.0)
    {
        blinkLeft -= dt;
        if (blinkLeft <= 0.0)
        {
            blinkLeft = 0.0;
            nextBlink = t + 2.2 + 3.3 * (double) rnd.nextFloat();
            if (rnd.nextFloat() < 0.2f) nextBlink = t + 0.25;               // a veces parpadea dos veces
        }
    }
    else if (t >= nextBlink)
        blinkLeft = 0.18;
    if (greetLeft > 0.0) greetLeft = juce::jmax (0.0, greetLeft - dt);
    if (singLeft > 0.0) singLeft -= dt;
    else if (t >= nextSing && ! working && greetLeft <= 0.0)
    {
        singLeft = 2.6;                                                     // de vez en cuando "canta" con el micro
        nextSing = t + 8.0 + 6.0 * (double) rnd.nextFloat();
    }
    if (isShowing()) repaint();
}

void JhiviBubble::paint (juce::Graphics& g)
{
    if (! avatar.isValid())
        return;
    const float pi = juce::MathConstants<float>::pi;
    const float aw = (float) avatar.getWidth(), ah = (float) avatar.getHeight(), k = aw / 618.0f;
    const float tt = (float) t;

    // --- movimiento ---
    const float breath = std::sin (2.0f * pi * tt / 3.8f);                    // respiracion
    float sx = 1.0f - 0.004f * breath, sy = 1.0f + 0.012f * breath;
    float rot = 0.0f, dy = 0.0f, mouth = 0.0f;
    float micRot = -3.0f * std::sin (2.0f * pi * tt / 2.6f), micSc = 1.0f + 0.015f * (1.0f + std::sin (2.0f * pi * tt / 2.6f));
    float micDx = 0.0f, micDy = 0.0f;
    if (singLeft > 0.0)
    {
        const float kf = std::sin (pi * (float) (1.0 - singLeft / 2.6));       // entra y sale suave
        rot += kf * 0.03f * std::sin (2.0f * pi * tt * 0.9f);
        micRot += kf * -7.0f * std::sin (2.0f * pi * tt * 1.7f);
        micSc += kf * 0.03f;
        mouth = kf * std::abs (std::sin (2.0f * pi * tt * 1.6f));
    }
    if (working)
    {
        const float w = std::sin (2.0f * pi * tt * 2.3f);
        rot += 0.025f * w;
        dy += -7.0f * k * 3.0f * std::abs (w);
        micRot += -7.0f * w;
        micSc += 0.03f * std::abs (w);
        mouth = juce::jmax (mouth, 0.5f + 0.5f * std::sin (2.0f * pi * tt * 3.1f));
    }
    if (greetLeft > 0.0)
    {
        const float gt = 2.2f - (float) greetLeft;
        // saltitos durante 1.5 s y despues se queda saludando con el micro
        dy += -20.0f * k * 3.0f * std::abs (std::sin (2.0f * pi * gt)) * (gt < 1.5f ? 1.0f : 0.0f);
        rot += 0.05f * std::sin (2.0f * pi * gt / 0.75f) * (gt < 1.5f ? 1.0f : 0.5f);
        micRot += -14.0f + 12.0f * std::sin (2.0f * pi * 3.0f * gt);
        micSc += 0.05f;
        micDy += -8.0f * k * 3.0f;
        mouth = juce::jmax (mouth, 0.75f);
    }

    // --- transformaciones (el personaje se mueve apoyado en los pies) ---
    const float areaW = (float) getWidth() - 8.0f, areaH = (float) getHeight() - 12.0f;
    const float s = juce::jmin (areaW / aw, areaH / ah);
    const float ox = ((float) getWidth() - aw * s) * 0.5f, oy = (float) getHeight() - ah * s;
    const float px = aw * 0.5f, py = ah;
    const auto body = juce::AffineTransform::translation (-px, -py).scaled (sx, sy).rotated (rot).translated (px, py + dy)
                          .scaled (s).translated (ox, oy);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (avatar, body, false);

    if (micLayer.isValid())
    {
        const float cx = 490.0f * k, cy = 612.0f * k;
        const auto mic = juce::AffineTransform::translation (-cx, -cy).scaled (micSc).translated (cx, cy)
                             .rotated (juce::degreesToRadians (micRot), 520.0f * k, 640.0f * k).translated (micDx, micDy).followedBy (body);
        g.drawImageTransformed (micLayer, mic, false);
    }

    {   // parpadeo y boca (dibujados en las coordenadas de la imagen)
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (body);
        const float closed = blinkLeft > 0.0 ? std::sin (pi * (float) (1.0 - blinkLeft / 0.18)) : 0.0f;
        if (closed > 0.02f)
        {
            struct Eye { float x, y, rx, ry; };
            for (auto e : { Eye { 280.0f, 398.0f, 71.0f, 75.0f }, Eye { 469.0f, 391.0f, 69.0f, 73.0f } })
            {
                const float h = 2.0f * e.ry * closed * k;
                g.setColour (juce::Colour (0xfffec5a4));
                g.fillEllipse ((e.x - e.rx) * k, (e.y - e.ry) * k, 2.0f * e.rx * k, h);
                if (closed > 0.6f)
                {
                    const float yb = (e.y - e.ry) * k + h;
                    juce::Path lash;
                    lash.startNewSubPath ((e.x - e.rx + 6.0f) * k, yb - 4.0f * k);
                    lash.quadraticTo (e.x * k, yb + 12.0f * k, (e.x + e.rx - 6.0f) * k, yb - 4.0f * k);
                    g.setColour (juce::Colour (0xff2d1c16));
                    g.strokePath (lash, juce::PathStrokeType (5.0f * k));
                }
            }
        }
        if (mouth > 0.05f)
        {
            g.setColour (juce::Colour (0xff461419));
            const float mx = 368.0f * k, my = 530.0f * k;
            g.fillEllipse (mx - (10.0f + 5.0f * mouth) * k, my - 6.0f * k, (20.0f + 10.0f * mouth) * k, (8.0f + 20.0f * mouth) * k);
        }
    }

    if (working)    // tres puntos arriba a la derecha mientras trabaja
        for (int i = 0; i < 3; ++i)
        {
            const float bob = std::sin (2.0f * pi * (tt * 1.6f - 0.18f * (float) i));
            g.setColour (juce::Colour (0xff4a90c8).withAlpha (0.55f + 0.45f * (0.5f + 0.5f * bob)));
            g.fillEllipse ((float) getWidth() - 34.0f + 9.0f * (float) i, 4.0f - 2.5f * bob, 6.0f, 6.0f);
        }
}

void JhiviBubble::mouseDown (const juce::MouseEvent& e) { dragger.startDraggingComponent (this, e); }

void JhiviBubble::mouseDrag (const juce::MouseEvent& e)
{
    dragger.dragComponent (this, e, &constrainer);
    if (onMoved) onMoved (false);
}

void JhiviBubble::mouseUp (const juce::MouseEvent&)
{
    if (onMoved) onMoved (true);
}

void JhiviBubble::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onDoubleClick) onDoubleClick();
}

//==============================================================================
ChatPanel::ChatPanel()
{
    title.setText ("Jhivi", juce::dontSendNotification);
    title.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    addAndMakeVisible (title);
    addAndMakeVisible (closeBtn);
    addAndMakeVisible (sendBtn);
    addAndMakeVisible (micBtn);
    micBtn.setTooltip (U ("Habla con Jhivi: pulsa, di lo que quieres y vuelve a pulsar (o espera a que pare solo)"));
    micBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd84a3a));
    micBtn.onClick = [this] { if (onMic) onMic(); };
    addAndMakeVisible (log);
    addAndMakeVisible (input);

    closeBtn.onClick = [this] { if (onClose) onClose(); };
    sendBtn.onClick  = [this]
    {
        const auto t = input.getText().trim();
        if (t.isEmpty()) return;
        input.clear();
        if (onSend) onSend (t);
    };
    input.onReturnKey = [this] { sendBtn.onClick(); };
    input.setTextToShowWhenEmpty (U ("Escribe o pulsa Mic y habla... (ej: sube la voz)"), theme::muted);

    log.setMultiLine (true, true);
    log.setReadOnly (true);
    log.setScrollbarsShown (true);
}

void ChatPanel::setMicState (int st)
{
    micBtn.setToggleState (st == 1, juce::dontSendNotification);
    micBtn.setButtonText (st == 1 ? U ("Parar") : st == 2 ? U ("...") : U ("Mic"));
    micBtn.setEnabled (st != 2);
    input.setTextToShowWhenEmpty (st == 1 ? U ("Te escucho... habla y pulsa Parar") : st == 2 ? U ("Entendiendo lo que dijiste...")
                                          : U ("Escribe o pulsa Mic y habla... (ej: sube la voz)"), theme::muted);
    input.repaint();
}

void ChatPanel::addLine (const juce::String& who, const juce::String& text)
{
    log.moveCaretToEnd();
    log.insertTextAtCaret (who + ": " + text + "\n\n");
    log.moveCaretToEnd();
}

void ChatPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    juce::DropShadow (juce::Colour (0x40000000), 10, { 0, 3 }).drawForRectangle (g, getLocalBounds().reduced (6));
    g.setColour (theme::bg);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (theme::panel);
    g.fillRoundedRectangle (r.withHeight (40.0f), 10.0f);
    g.fillRect (r.withTop (30.0f).withHeight (10.0f));
    g.setColour (theme::line);
    g.drawRoundedRectangle (r, 10.0f, 1.0f);
}

void ChatPanel::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto head = r.removeFromTop (30);
    closeBtn.setBounds (head.removeFromRight (34));
    title.setBounds (head);
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (34);
    sendBtn.setBounds (bottom.removeFromRight (72));
    bottom.removeFromRight (6);
    micBtn.setBounds (bottom.removeFromRight (56));
    bottom.removeFromRight (6);
    input.setBounds (bottom);
    r.removeFromBottom (6);
    log.setBounds (r);
}

//==============================================================================
// Piano roll
PianoRoll::PianoRoll (Engine& e, int trackIndex) : engine (e), track (trackIndex)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (hBar);
    addAndMakeVisible (vBar);
    hBar.addListener (this);
    vBar.addListener (this);
    hBar.setAutoHide (false);
    vBar.setAutoHide (false);
    notes = engine.getNotes (track);
    version = engine.noteVersion.load();
    startTimerHz (30);
}

PianoRoll::~PianoRoll()
{
    if (auditioned >= 0)
        engine.noteOff (track, auditioned);
    hBar.removeListener (this);
    vBar.removeListener (this);
}

double PianoRoll::totalBeats() const
{
    double end = 0.0;
    for (auto& n : notes) end = juce::jmax (end, n.start + n.len);
    return juce::jmax (32.0, std::ceil ((end + 8.0) / 4.0) * 4.0);
}

void PianoRoll::updateBars()
{
    const double viewW = juce::jmax (1, getWidth() - barH - keyW);
    const double viewH = juce::jmax (1, gridBottom() - rulerH);
    hBar.setRangeLimits (0.0, totalBeats() * beatW);
    hBar.setCurrentRange (scrollX, viewW, juce::dontSendNotification);
    vBar.setRangeLimits (0.0, 128.0 * rowH);
    vBar.setCurrentRange (scrollY, viewH, juce::dontSendNotification);
}

void PianoRoll::clampScroll()
{
    const double viewW = juce::jmax (1, getWidth() - barH - keyW);
    const double viewH = juce::jmax (1, gridBottom() - rulerH);
    scrollX = juce::jlimit (0.0, juce::jmax (0.0, totalBeats() * beatW - viewW), scrollX);
    scrollY = juce::jlimit (0.0, juce::jmax (0.0, 128.0 * rowH - viewH), scrollY);
}

void PianoRoll::resized()
{
    hBar.setBounds (keyW, getHeight() - barH, getWidth() - keyW - barH, barH);
    vBar.setBounds (getWidth() - barH, rulerH, barH, gridBottom() - rulerH);
    if (firstLayout && getHeight() > 100)
    {
        firstLayout = false;
        scrollY = (double) ((127 - 76) * rowH);        // empieza cerca de C4
    }
    clampScroll();
    updateBars();
}

void PianoRoll::scrollBarMoved (juce::ScrollBar* bar, double newStart)
{
    if (bar == &hBar) scrollX = newStart; else scrollY = newStart;
    repaint();
}

void PianoRoll::timerCallback()
{
    if (mode == Mode::none && engine.noteVersion.load() != version)
    {
        notes = engine.getNotes (track);
        version = engine.noteVersion.load();
        updateBars();
    }
    repaint();
}

void PianoRoll::pushUndo()
{
    undoStack.push_back (notes);
    if (undoStack.size() > 60)
        undoStack.erase (undoStack.begin());
}

void PianoRoll::commit()
{
    engine.setNotes (track, notes);
    version = engine.noteVersion.load();
}

void PianoRoll::selectNone()
{
    for (auto& n : notes) n.selected = false;
}

void PianoRoll::deleteSelected()
{
    bool any = false;
    for (auto& n : notes) any = any || n.selected;
    if (! any) return;
    pushUndo();
    notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const Note& n) { return n.selected; }), notes.end());
    commit();
}

void PianoRoll::copySelected (bool cut)
{
    std::vector<Note> sel;
    double minStart = 1.0e9;
    for (auto& n : notes) if (n.selected) { sel.push_back (n); minStart = juce::jmin (minStart, n.start); }
    if (sel.empty()) return;
    for (auto& n : sel) { n.start -= minStart; n.selected = false; }
    clipboard = sel;
    if (cut) deleteSelected();
}

void PianoRoll::paste (double atBeat)
{
    if (clipboard.empty()) return;
    pushUndo();
    selectNone();
    for (auto n : clipboard)
    {
        n.start += atBeat;
        n.selected = true;
        notes.push_back (n);
    }
    commit();
    updateBars();
}

void PianoRoll::duplicateSelected()
{
    std::vector<Note> sel;
    double minStart = 1.0e9, maxEnd = 0.0;
    for (auto& n : notes) if (n.selected) { sel.push_back (n); minStart = juce::jmin (minStart, n.start); maxEnd = juce::jmax (maxEnd, n.start + n.len); }
    if (sel.empty()) return;
    pushUndo();
    selectNone();
    const double shift = snap (maxEnd) - minStart;
    for (auto n : sel)
    {
        n.start += shift;
        n.selected = true;
        notes.push_back (n);
    }
    commit();
    updateBars();
}

void PianoRoll::nudgeSelected (double dBeat, int dPitch)
{
    bool any = false;
    double minStart = 1.0e9; int lo = 127, hi = 0;
    for (auto& n : notes) if (n.selected) { any = true; minStart = juce::jmin (minStart, n.start); lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
    if (! any) return;
    dBeat = juce::jmax (dBeat, -minStart);
    dPitch = juce::jlimit (-lo, 127 - hi, dPitch);
    pushUndo();
    for (auto& n : notes) if (n.selected) { n.start += dBeat; n.pitch += dPitch; }
    commit();
}

juce::Rectangle<float> PianoRoll::noteRect (const Note& n) const
{
    return { (float) beatToX (n.start), (float) pitchToY (n.pitch) + 1.0f,
             juce::jmax (4.0f, (float) (n.len * beatW)), (float) rowH - 2.0f };
}

int PianoRoll::hitTest (juce::Point<int> p) const
{
    for (int i = (int) notes.size(); --i >= 0;)
        if (noteRect (notes[(size_t) i]).contains (p.toFloat()))
            return i;
    return -1;
}

int PianoRoll::velHit (juce::Point<int> p) const
{
    int best = -1;
    float bestD = 7.0f;
    for (int i = (int) notes.size(); --i >= 0;)
    {
        const float d = std::abs ((float) beatToX (notes[(size_t) i].start) + 2.0f - (float) p.x);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

int PianoRoll::velFromY (int y) const
{
    const int top = gridBottom() + 6, bottom = gridBottom() + velH - 4;
    return juce::jlimit (1, 127, juce::roundToInt (127.0 * (double) (bottom - y) / (double) (bottom - top)));
}

static bool isBlackKey (int p)
{
    const int k = p % 12;
    return k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
}

void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    const int viewW = getWidth() - barH, gb = gridBottom();

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (keyW, rulerH, viewW - keyW, gb - rulerH);

        for (int p = 127; p >= 0; --p)
        {
            const int y = pitchToY (p);
            if (y + rowH < rulerH || y > gb) continue;
            g.setColour (isBlackKey (p) ? juce::Colour (0xffe9e9e9) : juce::Colour (0xfffafafa));
            g.fillRect (keyW, y, viewW - keyW, rowH);
            g.setColour (p % 12 == 0 ? juce::Colour (0xffb8b8b8) : juce::Colour (0xffe2e2e2));
            g.drawHorizontalLine (y + rowH - 1, (float) keyW, (float) viewW);
        }

        const double b0 = std::floor (juce::jmax (0.0, xToBeat (keyW))), b1 = xToBeat (viewW);
        for (double b = b0; b <= b1 + 1.0; b += 0.25)
        {
            const float x = (float) beatToX (b);
            const bool isBeat = std::abs (b - std::floor (b)) < 0.001;
            const bool isBar = isBeat && ((int) std::floor (b + 0.001)) % 4 == 0;
            if (! isBeat && beatW < 48.0) continue;
            g.setColour (isBar ? juce::Colour (0xff9a9a9a) : isBeat ? juce::Colour (0xffcfcfcf) : juce::Colour (0xffeaeaea));
            g.drawVerticalLine ((int) x, (float) rulerH, (float) gb);
        }

        const auto tc = engine.tracks[(size_t) track].colour.load();
        const juce::Colour nc = tc == 0 ? juce::Colour (0xff6ec6f0) : juce::Colour (tc);      // azul claro
        for (auto& n : notes)
        {
            const auto r = noteRect (n);
            g.setColour (nc.withMultipliedAlpha ((0.35f + 0.65f * (float) n.vel / 127.0f) * (n.muted ? 0.25f : 1.0f)));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (n.selected ? theme::strong : nc.darker (0.5f));
            g.drawRoundedRectangle (r, 3.0f, n.selected ? 2.2f : 1.0f);
            if (r.getWidth() > 24.0f)
            {
                static const char* nn[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.setFont (juce::FontOptions (10.0f));
                g.drawText (juce::String (nn[n.pitch % 12]) + juce::String (n.pitch / 12 - 1), r.reduced (3.0f, 0.0f), juce::Justification::centredLeft);
            }
        }

        if (mode == Mode::marquee)
        {
            g.setColour (juce::Colour (0x22000000));
            g.fillRect (marquee);
            g.setColour (theme::strong);
            g.drawRect (marquee, 1);
        }

        const double posBeats = engine.getPositionSeconds() * engine.bpm.load() / 60.0;
        g.setColour (theme::strong);
        g.drawVerticalLine ((int) beatToX (posBeats), (float) rulerH, (float) gb);
    }
    {   // cuadrito de zoom vertical (rueda del raton encima)
        const auto zb = juce::Rectangle<float> ((float) getWidth() - (float) barH + 1.0f, 4.0f, (float) barH - 2.0f, (float) rulerH - 8.0f);
        g.setColour (juce::Colour (0xffc8c8c8));
        g.fillRoundedRectangle (zb, 3.0f);
        g.setColour (theme::muted);
        g.drawRoundedRectangle (zb, 3.0f, 1.0f);
        g.fillEllipse (zb.getCentreX() - 1.5f, zb.getCentreY() - 1.5f, 3.0f, 3.0f);
    }

    // carril de velocidad
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (0, gb, viewW, velH);
        g.setColour (theme::panel);
        g.fillRect (0, gb, viewW, velH);
        g.setColour (theme::line);
        g.drawHorizontalLine (gb, 0.0f, (float) viewW);
        g.setColour (theme::muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Velocidad", 0, gb, keyW - 4, velH, juce::Justification::centredRight);
        g.reduceClipRegion (keyW, gb, viewW - keyW, velH);
        const int top = gb + 6, bottom = gb + velH - 4;
        for (auto& n : notes)
        {
            const float x = (float) beatToX (n.start);
            const float h = (float) (bottom - top) * (float) n.vel / 127.0f;
            g.setColour (n.selected ? theme::strong : juce::Colour (0xff7a7a7a));
            g.fillRect (x, (float) bottom - h, 5.0f, h);
            g.fillEllipse (x - 1.0f, (float) bottom - h - 3.0f, 7.0f, 7.0f);
        }
    }

    // regla
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), rulerH);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (keyW, 0, viewW - keyW, rulerH);
        g.setFont (juce::FontOptions (12.0f));
        const double b0 = std::floor (juce::jmax (0.0, xToBeat (keyW))), b1 = xToBeat (viewW);
        for (int b = (int) b0; b <= (int) b1 + 1; ++b)
        {
            const float x = (float) beatToX (b);
            g.setColour (theme::muted);
            g.drawVerticalLine ((int) x, (float) rulerH - (b % 4 == 0 ? 12.0f : 6.0f), (float) rulerH);
            if (b % 4 == 0)
                g.drawText (juce::String (b / 4 + 1), (int) x + 3, 0, 40, rulerH - 6, juce::Justification::centredLeft);
        }
        const double posBeats = engine.getPositionSeconds() * engine.bpm.load() / 60.0;
        g.setColour (theme::strong);
        g.fillRect ((float) beatToX (posBeats) - 1.0f, 0.0f, 2.0f, (float) rulerH);
    }
    g.setColour (theme::line);
    g.drawHorizontalLine (rulerH - 1, 0.0f, (float) getWidth());

    // teclas
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (0, rulerH, keyW, gb - rulerH);
        for (int p = 127; p >= 0; --p)
        {
            const int y = pitchToY (p);
            if (y + rowH < rulerH || y > gb) continue;
            g.setColour (juce::Colours::white);
            g.fillRect (0, y, keyW, rowH);
            g.setColour (theme::line);
            g.drawHorizontalLine (y + rowH - 1, 0.0f, (float) keyW);
            if (isBlackKey (p))
            {
                g.setColour (juce::Colour (0xff2a2a2a));
                g.fillRect (0, y + 1, (int) (keyW * 0.62f), rowH - 2);
            }
            if (p % 12 == 0)
            {
                g.setColour (theme::muted);
                g.setFont (juce::FontOptions (11.0f));
                g.drawText ("C" + juce::String (p / 12 - 1), 0, y, keyW - 4, rowH, juce::Justification::centredRight);
            }
        }
        g.setColour (theme::line);
        g.drawVerticalLine (keyW - 1, (float) rulerH, (float) gb);
    }
}

void PianoRoll::mouseMove (const juce::MouseEvent& e)
{
    const int h = e.y < gridBottom() ? hitTest (e.getPosition()) : -1;
    if (h >= 0 && e.x > noteRect (notes[(size_t) h]).getRight() - 6.0f)
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (e.x >= getWidth() - barH || e.y >= getHeight() - barH)
        return;
    downPos = e.getPosition();

    if (e.y < rulerH)
    {
        mode = Mode::seek;
        engine.setPositionFraction (juce::jmax (0.0, xToBeat (e.x)) * 60.0 / engine.bpm.load());
        return;
    }
    if (e.y >= gridBottom())          // carril de velocidad
    {
        const int h = velHit (e.getPosition());
        if (h < 0 || e.x < keyW) return;
        if (! notes[(size_t) h].selected)
        {
            selectNone();
            notes[(size_t) h].selected = true;
        }
        pushUndo();
        mode = Mode::velEdit;
        const int v = velFromY (e.y);
        for (auto& n : notes) if (n.selected) n.vel = v;
        commit();
        return;
    }
    if (e.x < keyW)
    {
        mode = Mode::keyAudition;
        auditioned = yToPitch (e.y);
        engine.noteOn (track, auditioned);
        return;
    }

    const int h = hitTest (e.getPosition());
    if (tool == Tool::zoom)
    {
        const double anchorBeat = xToBeat (e.x);
        beatW = juce::jlimit (16.0, 160.0, e.mods.isPopupMenu() ? beatW / 1.4 : beatW * 1.4);
        scrollX = anchorBeat * beatW - (e.x - keyW);
        clampScroll(); updateBars(); repaint();
        return;
    }
    if (tool == Tool::erase && ! e.mods.isPopupMenu())
    {
        pushUndo();
        if (h >= 0) { notes.erase (notes.begin() + h); commit(); }
        mode = Mode::erasing;
        return;
    }
    if (tool == Tool::mute && ! e.mods.isPopupMenu())
    {
        if (h >= 0) { pushUndo(); notes[(size_t) h].muted = ! notes[(size_t) h].muted; commit(); }
        return;
    }
    if (tool == Tool::slice && ! e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            const double at = snap (xToBeat (e.x));
            auto n = notes[(size_t) h];
            if (at > n.start + 0.01 && at < n.start + n.len - 0.01)
            {
                pushUndo();
                Note b = n;
                b.start = at; b.len = n.start + n.len - at; b.selected = false;
                notes[(size_t) h].len = at - n.start;
                notes.push_back (b);
                commit();
            }
        }
        return;
    }
    if (tool == Tool::paint && ! e.mods.isPopupMenu() && h < 0)
    {
        pushUndo();
        selectNone();
        mode = Mode::painting;
        paintAt (e);
        return;
    }
    if (tool == Tool::select && h < 0 && ! e.mods.isPopupMenu())
    {
        mode = Mode::marquee;
        marquee = {};
        if (! (e.mods.isCtrlDown() || e.mods.isCommandDown()))
            selectNone();
        return;
    }
    if (e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            pushUndo();
            notes.erase (notes.begin() + h);
            commit();
        }
        return;
    }

    downBeat = xToBeat (e.x);
    downPitch = yToPitch (e.y);

    if (h >= 0)
    {
        const bool additive = e.mods.isCtrlDown() || e.mods.isShiftDown() || e.mods.isCommandDown();
        if (additive)
        {
            notes[(size_t) h].selected = ! notes[(size_t) h].selected;
            if (! notes[(size_t) h].selected) return;
        }
        else if (! notes[(size_t) h].selected)
        {
            selectNone();
            notes[(size_t) h].selected = true;
        }
        pushUndo();
        orig = notes;
        hitIndex = h;
        mode = (e.x > noteRect (notes[(size_t) h]).getRight() - 6.0f) ? Mode::resize : Mode::move;
        auditioned = notes[(size_t) h].pitch;
        engine.noteOn (track, auditioned, notes[(size_t) h].vel);
        return;
    }

    if (e.mods.isShiftDown())
    {
        mode = Mode::marquee;
        marquee = {};
        if (! (e.mods.isCtrlDown() || e.mods.isCommandDown()))
            selectNone();
        return;
    }

    pushUndo();
    selectNone();
    Note n;
    n.start = juce::jmax (0.0, snapDown (downBeat));
    n.len = lastLen;
    n.pitch = downPitch;
    n.selected = true;
    notes.push_back (n);
    {
        static const std::vector<std::vector<int>> chords = { {}, { 4, 7 }, { 3, 7 }, { 4, 7, 10 }, { 4, 7, 11 }, { 3, 7, 10 }, { 5, 7 }, { 7, 12 }, { 3, 6 } };
        if (stampChord > 0 && stampChord < (int) chords.size())
            for (int iv : chords[(size_t) stampChord])
                if (n.pitch + iv <= 127) { Note c = n; c.pitch = n.pitch + iv; notes.push_back (c); }
    }
    orig = notes;
    hitIndex = (int) notes.size() - 1;
    mode = Mode::resize;
    auditioned = n.pitch;
    engine.noteOn (track, auditioned);
    commit();
    updateBars();
}

void PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == Mode::seek)
    {
        engine.setPositionFraction (juce::jmax (0.0, xToBeat (e.x)) * 60.0 / engine.bpm.load());
        return;
    }
    if (mode == Mode::keyAudition)
    {
        const int p = yToPitch (e.y);
        if (p != auditioned) { engine.noteOff (track, auditioned); auditioned = p; engine.noteOn (track, p); }
        return;
    }
    if (mode == Mode::velEdit)
    {
        const int v = velFromY (e.y);
        for (auto& n : notes) if (n.selected) n.vel = v;
        commit();
        return;
    }
    if (mode == Mode::painting) { paintAt (e); return; }
    if (mode == Mode::erasing)
    {
        const int hh = hitTest (e.getPosition());
        if (hh >= 0) { notes.erase (notes.begin() + hh); commit(); }
        return;
    }
    if (mode == Mode::marquee)
    {
        marquee = juce::Rectangle<int> (downPos, e.getPosition());
        for (auto& n : notes)
            if (noteRect (n).toNearestInt().intersects (marquee))
                n.selected = true;
        return;
    }
    if (orig.size() != notes.size() || hitIndex < 0)
        return;

    if (mode == Mode::move)
    {
        double dBeat = snap (xToBeat (e.x) - downBeat);
        int dPitch = yToPitch (e.y) - downPitch;
        double minStart = 1.0e9; int lo = 127, hi = 0;
        for (auto& n : orig) if (n.selected) { minStart = juce::jmin (minStart, n.start); lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        dBeat = juce::jmax (dBeat, -minStart);
        dPitch = juce::jlimit (-lo, 127 - hi, dPitch);
        for (size_t i = 0; i < notes.size(); ++i)
            if (orig[i].selected)
            {
                notes[i].start = orig[i].start + dBeat;
                notes[i].pitch = orig[i].pitch + dPitch;
            }
        const int hp = orig[(size_t) hitIndex].pitch + dPitch;
        if (hp != auditioned)
        {
            engine.noteOff (track, auditioned);
            auditioned = hp;
            engine.noteOn (track, hp);
        }
        commit();
    }
    else if (mode == Mode::resize)
    {
        const double dLen = snap (xToBeat (e.x) - downBeat);
        for (size_t i = 0; i < notes.size(); ++i)
            if (orig[i].selected)
                notes[i].len = juce::jmax (0.25, orig[i].len + dLen);
        lastLen = notes[(size_t) hitIndex].len;
        commit();
    }
}

void PianoRoll::paintAt (const juce::MouseEvent& e)
{
    if (e.x < keyW || e.y < rulerH || e.y >= gridBottom()) return;
    const double st = juce::jmax (0.0, snapDown (xToBeat (e.x)));
    const int p = yToPitch (e.y);
    const double len = snapOn ? gridStep : 0.25;
    for (auto& n : notes)
        if (n.pitch == p && std::abs (n.start - st) < len * 0.5) return;       // ya hay una nota ahi
    Note n;
    n.start = st; n.len = len; n.pitch = p;
    notes.push_back (n);
    commit();
}

void PianoRoll::mouseUp (const juce::MouseEvent&)
{
    if (auditioned >= 0)
        engine.noteOff (track, auditioned);
    auditioned = -1;
    if (mode == Mode::marquee)
        commit();
    mode = Mode::none;
    hitIndex = -1;
    updateBars();
}

void PianoRoll::zoomVertical (double factor)
{
    const int cy = (rulerH + gridBottom()) / 2;
    const double p = 127.0 - ((double) (cy - rulerH) + scrollY) / rowH;          // nota en el centro
    rowH = juce::jlimit (8, 40, (int) std::lround (rowH * factor));
    scrollY = (127.0 - p) * rowH - (double) (cy - rulerH);
    clampScroll(); updateBars(); repaint();
}

void PianoRoll::zoomHorizontal (double factor, double anchorX)
{
    const double anchorBeat = xToBeat (anchorX);
    beatW = juce::jlimit (16.0, 160.0, beatW * factor);
    scrollX = anchorBeat * beatW - (anchorX - keyW);
    clampScroll(); updateBars(); repaint();
}

void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.y < rulerH && e.x >= getWidth() - barH)                 // cuadrito de zoom vertical
    {
        zoomVertical (1.0 + w.deltaY * 0.6);
        return;
    }
    if (e.y < rulerH && e.x >= keyW)                              // linea de tiempo: zoom horizontal
    {
        zoomHorizontal (1.0 + w.deltaY * 0.6, e.x);
        return;
    }
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        const double anchorBeat = xToBeat (e.x);
        beatW = juce::jlimit (16.0, 160.0, beatW * (1.0 + w.deltaY * 0.6));
        scrollX = anchorBeat * beatW - (e.x - keyW);
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        scrollX -= (std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY) * 500.0;
    else
        scrollY -= w.deltaY * 500.0;
    clampScroll();
    updateBars();
    repaint();
}

bool PianoRoll::keyPressed (const juce::KeyPress& k)
{
    const bool cmd = k.getModifiers().isCommandDown();
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
    if (cmd && k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0))
    {
        if (! undoStack.empty())
        {
            notes = undoStack.back();
            undoStack.pop_back();
            commit();
        }
        return true;
    }
    if (cmd && k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { for (auto& n : notes) n.selected = true; return true; }
    if (cmd && k == juce::KeyPress ('c', juce::ModifierKeys::commandModifier, 0)) { copySelected (false); return true; }
    if (cmd && k == juce::KeyPress ('x', juce::ModifierKeys::commandModifier, 0)) { copySelected (true);  return true; }
    if (cmd && k == juce::KeyPress ('d', juce::ModifierKeys::commandModifier, 0)) { duplicateSelected(); return true; }
    if (cmd && k == juce::KeyPress ('v', juce::ModifierKeys::commandModifier, 0))
    {
        paste (juce::jmax (0.0, snap (engine.getPositionSeconds() * engine.bpm.load() / 60.0)));
        return true;
    }
    const bool shift = k.getModifiers().isShiftDown();
    if (code == juce::KeyPress::upKey)    { nudgeSelected (0.0, shift ? 12 : 1);   return true; }
    if (code == juce::KeyPress::downKey)  { nudgeSelected (0.0, shift ? -12 : -1); return true; }
    if (code == juce::KeyPress::leftKey)  { nudgeSelected (-0.25, 0); return true; }
    if (code == juce::KeyPress::rightKey) { nudgeSelected (0.25, 0);  return true; }
    return false;
}


//==============================================================================
// Herramientas del piano roll
void PianoRoll::undoLast()
{
    if (undoStack.empty()) return;
    notes = undoStack.back();
    undoStack.pop_back();
    commit();
}

void PianoRoll::quantizeNotes (double step)
{
    if (notes.empty()) return;
    const bool sel = anySelected();
    pushUndo();
    for (auto& n : notes)
    {
        if (sel && ! n.selected) continue;
        n.start = juce::jmax (0.0, std::floor (n.start / step + 0.5) * step);
        n.len = juce::jmax (step, std::floor (n.len / step + 0.5) * step);
    }
    commit();
}

void PianoRoll::transposeNotes (int semis)
{
    if (notes.empty()) return;
    const bool sel = anySelected();
    int lo = 127, hi = 0;
    for (auto& n : notes) if (! sel || n.selected) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
    semis = juce::jlimit (-lo, 127 - hi, semis);
    if (semis == 0) return;
    pushUndo();
    for (auto& n : notes) if (! sel || n.selected) n.pitch += semis;
    commit();
}

void PianoRoll::legatoNotes()
{
    if (notes.empty()) return;
    const bool sel = anySelected();
    std::vector<int> idx;
    for (int i = 0; i < (int) notes.size(); ++i) if (! sel || notes[(size_t) i].selected) idx.push_back (i);
    std::sort (idx.begin(), idx.end(), [this] (int a, int b) { return notes[(size_t) a].start < notes[(size_t) b].start; });
    pushUndo();
    for (size_t k = 0; k < idx.size(); ++k)
    {
        auto& n = notes[(size_t) idx[k]];
        for (size_t j = k + 1; j < idx.size(); ++j)
        {
            const double ns = notes[(size_t) idx[j]].start;
            if (ns > n.start + 0.001) { n.len = ns - n.start; break; }
        }
    }
    commit();
}

void PianoRoll::humanizeNotes()
{
    if (notes.empty()) return;
    const bool sel = anySelected();
    juce::Random r;
    pushUndo();
    for (auto& n : notes)
    {
        if (sel && ! n.selected) continue;
        n.start = juce::jmax (0.0, n.start + (r.nextDouble() - 0.5) * 0.06);
        n.vel = juce::jlimit (1, 127, n.vel + r.nextInt (17) - 8);
    }
    commit();
}

void PianoRoll::reverseNotes()
{
    if (notes.empty()) return;
    const bool sel = anySelected();
    double lo = 1.0e9, hi = 0.0;
    for (auto& n : notes) if (! sel || n.selected) { lo = juce::jmin (lo, n.start); hi = juce::jmax (hi, n.start + n.len); }
    pushUndo();
    for (auto& n : notes) if (! sel || n.selected) n.start = lo + (hi - (n.start + n.len));
    commit();
}

void PianoRoll::sendToTrack (int dst, bool move)
{
    if (dst < 0 || dst >= engine.getNumTracks() || dst == track || notes.empty()) return;
    const bool sel = anySelected();
    auto target = engine.getNotes (dst);
    for (auto n : notes)
    {
        if (sel && ! n.selected) continue;
        n.selected = false;
        target.push_back (n);
    }
    engine.setNotes (dst, target);
    if (move)
    {
        pushUndo();
        notes.erase (std::remove_if (notes.begin(), notes.end(), [sel] (const Note& n) { return ! sel || n.selected; }), notes.end());
        commit();
    }
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    const bool on = getToggleState();
    if (on || down) { g.setColour (juce::Colour (0xff555555)); g.fillRoundedRectangle (r, 5.0f); }
    else if (over)  { g.setColour (juce::Colour (0x18000000)); g.fillRoundedRectangle (r, 5.0f); }
    const auto col = (on || down) ? juce::Colours::white : juce::Colour (0xff444444);
    g.setColour (col);
    auto c = r.reduced (r.getWidth() * 0.22f);
    const float s = c.getWidth(), x = c.getX(), y = c.getY();
    const juce::PathStrokeType st (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p;
    switch (icon)
    {
        case Icon::wrench:
            p.startNewSubPath (x + s * 0.15f, y + s * 0.85f); p.lineTo (x + s * 0.62f, y + s * 0.38f);
            g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawEllipse (x + s * 0.5f, y + s * 0.02f, s * 0.46f, s * 0.46f, 2.0f);
            break;
        case Icon::magnet:
            p.startNewSubPath (x + s * 0.2f, y + s * 0.95f); p.lineTo (x + s * 0.2f, y + s * 0.45f);
            p.addCentredArc (x + s * 0.5f, y + s * 0.45f, s * 0.3f, s * 0.35f, 0.0f, -juce::MathConstants<float>::halfPi * 2.0f, 0.0f, false);
            p.lineTo (x + s * 0.8f, y + s * 0.95f);
            g.strokePath (p, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            break;
        case Icon::stamp:
            for (int i = 0; i < 3; ++i) g.fillEllipse (x + s * 0.3f, y + s * (0.05f + 0.32f * (float) i), s * 0.4f, s * 0.25f);
            break;
        case Icon::draw:
            p.startNewSubPath (x + s * 0.15f, y + s * 0.9f); p.lineTo (x + s * 0.75f, y + s * 0.25f);
            g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            g.fillEllipse (x + s * 0.02f, y + s * 0.8f, s * 0.2f, s * 0.2f);
            break;
        case Icon::paint:
            p.startNewSubPath (x + s * 0.3f, y + s * 0.65f); p.lineTo (x + s * 0.85f, y + s * 0.1f);
            g.strokePath (p, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            g.fillEllipse (x + s * 0.05f, y + s * 0.55f, s * 0.45f, s * 0.4f);
            break;
        case Icon::erase:
            g.drawEllipse (x + s * 0.05f, y + s * 0.05f, s * 0.9f, s * 0.9f, 2.2f);
            g.drawLine (x + s * 0.15f, y + s * 0.85f, x + s * 0.85f, y + s * 0.15f, 2.2f);
            break;
        case Icon::slice:
            g.drawLine (x + s * 0.1f, y + s * 0.1f, x + s * 0.9f, y + s * 0.9f, 2.2f);
            g.drawLine (x + s * 0.1f, y + s * 0.9f, x + s * 0.9f, y + s * 0.1f, 2.2f);
            break;
        case Icon::mute:
            p.addTriangle (x + s * 0.05f, y + s * 0.38f, x + s * 0.4f, y + s * 0.38f, x + s * 0.4f, y + s * 0.62f);
            p.addRectangle (x + s * 0.05f, y + s * 0.38f, s * 0.15f, s * 0.24f);
            p.addTriangle (x + s * 0.4f, y + s * 0.15f, x + s * 0.4f, y + s * 0.85f, x + s * 0.05f, y + s * 0.5f);
            g.fillPath (p);
            g.drawLine (x + s * 0.55f, y + s * 0.3f, x + s * 0.95f, y + s * 0.7f, 2.0f);
            g.drawLine (x + s * 0.55f, y + s * 0.7f, x + s * 0.95f, y + s * 0.3f, 2.0f);
            break;
        case Icon::select:
        {
            const float dash[] = { 3.0f, 2.5f };
            juce::Path rp; rp.addRectangle (x + s * 0.05f, y + s * 0.15f, s * 0.9f, s * 0.7f);
            juce::Path dp; juce::PathStrokeType (1.8f).createDashedStroke (dp, rp, dash, 2);
            g.fillPath (dp);
            break;
        }
        case Icon::zoom:
            g.drawEllipse (x + s * 0.02f, y + s * 0.02f, s * 0.62f, s * 0.62f, 2.2f);
            g.drawLine (x + s * 0.55f, y + s * 0.55f, x + s * 0.97f, y + s * 0.97f, 3.0f);
            break;
        case Icon::undo:
            p.addCentredArc (x + s * 0.5f, y + s * 0.6f, s * 0.38f, s * 0.32f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi, true);
            g.strokePath (p, st);
            g.fillPath ([&] { juce::Path t; t.addTriangle (x + s * 0.25f, y + s * 0.02f, x + s * 0.25f, y + s * 0.5f, x - s * 0.02f, y + s * 0.26f); return t; }());
            break;
    }
}

void NoteOverview::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xffdcdcdc));
    const auto area = getLocalBounds().withTrimmedLeft (56).withTrimmedRight (14).reduced (0, 3);
    g.setColour (juce::Colour (0xfff2f2f2));
    g.fillRect (area);
    const double total = juce::jmax (1.0, roll.allBeats());
    const auto& nv = roll.noteList();
    int lo = 127, hi = 0;
    for (auto& n : nv) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
    if (hi < lo) { lo = 48; hi = 72; }
    hi = juce::jmax (hi, lo + 12);
    g.setColour (juce::Colour (0xff6ec6f0));
    for (auto& n : nv)
    {
        const float x = (float) area.getX() + (float) (n.start / total) * (float) area.getWidth();
        const float w = juce::jmax (1.5f, (float) (n.len / total) * (float) area.getWidth());
        const float y = (float) area.getBottom() - 2.0f - (float) (n.pitch - lo) / (float) (hi - lo + 1) * ((float) area.getHeight() - 4.0f);
        g.fillRect (x, y - 1.0f, w, 2.0f);
    }
    const float vx = (float) area.getX() + (float) (roll.viewStartBeat() / total) * (float) area.getWidth();
    const float vw = juce::jmin ((float) area.getRight() - vx, (float) (roll.viewBeats() / total) * (float) area.getWidth());
    g.setColour (juce::Colour (0x22000000));
    g.fillRect (vx, (float) area.getY(), vw, (float) area.getHeight());
    g.setColour (theme::muted);
    g.drawRect (vx, (float) area.getY(), vw, (float) area.getHeight(), 1.5f);
}

void NoteOverview::move (const juce::MouseEvent& e)
{
    const auto area = getLocalBounds().withTrimmedLeft (56).withTrimmedRight (14);
    const double total = roll.allBeats();
    const double beat = (double) (e.x - area.getX()) / (double) juce::jmax (1, area.getWidth()) * total;
    roll.setViewStartBeat (juce::jmax (0.0, beat - roll.viewBeats() * 0.5));
}

PianoRollHost::PianoRollHost (Engine& e, int trackIndex) : engine (e), track (trackIndex), roll (e, trackIndex)
{
    addAndMakeVisible (roll);
    addAndMakeVisible (overview);
    addIcon (IconButton::Icon::wrench, U ("Men\xc3\xba de edici\xc3\xb3n: copiar, pegar, cuantizar, transponer, rejilla..."), [this] { showToolsMenu(); });
    addIcon (IconButton::Icon::magnet, U ("Im\xc3\xa1n: las notas se ajustan a la rejilla (apagado = libre)"), [this]
    {
        roll.setSnapOn (icons[1]->getToggleState());
    }, true);
    icons[1]->setToggleState (true, juce::dontSendNotification);
    addIcon (IconButton::Icon::stamp, "Sello de acordes: al dibujar una nota se crea el acorde", [this]
    {
        juce::PopupMenu m;
        static const char* names[] = { "No (una nota)", "Mayor", "Menor", "7", "Mayor 7", "Menor 7", "Sus4", "Quinta (power)", "Disminuido" };
        for (int i = 0; i < 9; ++i) m.addItem (i + 1, names[i], true, roll.getStampChord() == i);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (icons[2]), [this] (int r) { if (r > 0) roll.setStampChord (r - 1); });
    });
    addIcon (IconButton::Icon::draw, "Dibujar: clic crea una nota; arrastra para mover o alargar", [this] { roll.setTool (PianoRoll::Tool::draw); }, true, true);
    addIcon (IconButton::Icon::paint, "Pintar: arrastra para pintar notas seguidas", [this] { roll.setTool (PianoRoll::Tool::paint); }, true, true);
    addIcon (IconButton::Icon::erase, "Borrar: clic o arrastra sobre las notas", [this] { roll.setTool (PianoRoll::Tool::erase); }, true, true);
    addIcon (IconButton::Icon::slice, "Cortar: clic sobre una nota para partirla", [this] { roll.setTool (PianoRoll::Tool::slice); }, true, true);
    addIcon (IconButton::Icon::mute, "Silenciar: clic sobre una nota para silenciarla o activarla", [this] { roll.setTool (PianoRoll::Tool::mute); }, true, true);
    addIcon (IconButton::Icon::select, "Seleccionar: arrastra para marcar varias notas", [this] { roll.setTool (PianoRoll::Tool::select); }, true, true);
    addIcon (IconButton::Icon::zoom, "Zoom: clic acerca, clic derecho aleja", [this] { roll.setTool (PianoRoll::Tool::zoom); }, true, true);
    addIcon (IconButton::Icon::undo, "Deshacer (Ctrl+Z)", [this] { roll.undoLast(); });
    icons[3]->setToggleState (true, juce::dontSendNotification);
}

void PianoRollHost::addIcon (IconButton::Icon icon, const juce::String& tip, std::function<void()> fn, bool toggle, bool radio)
{
    auto* b = icons.add (new IconButton (icon, tip));
    if (toggle) b->setClickingTogglesState (true);
    if (radio) b->setRadioGroupId (4711);
    b->onClick = [this, fn] { fn(); roll.grabKeyboardFocus(); };
    const int h = 28;
    const int n = icons.size() - 1;
    int x = 0;
    for (int i = 0; i < n; ++i) x += h + ((i == 2 || i == 9) ? 12 : 3);
    b->setBounds (x, 0, h, h);
    toolRow.addAndMakeVisible (b);
    toolRow.setSize (x + h, h);
}

void PianoRollHost::showToolsMenu()
{
    juce::PopupMenu m, q, t, grid;
    m.addItem (1, "Seleccionar todo (Ctrl+A)");
    m.addItem (2, "Copiar (Ctrl+C)");
    m.addItem (3, "Cortar (Ctrl+X)");
    m.addItem (4, "Pegar (Ctrl+V)");
    m.addItem (5, "Duplicar (Ctrl+D)");
    m.addItem (6, "Borrar (Supr)");
    m.addSeparator();
    q.addItem (11, "1/4 (negra)"); q.addItem (12, "1/8 (corchea)"); q.addItem (13, "1/16 (semicorchea)"); q.addItem (14, "1/32");
    m.addSubMenu ("Cuantizar", q);
    t.addItem (21, "+1 semitono"); t.addItem (22, "-1 semitono"); t.addItem (23, "+1 octava"); t.addItem (24, "-1 octava");
    t.addItem (25, "+7 (quinta)"); t.addItem (26, "-7 (quinta)");
    m.addSubMenu ("Transponer", t);
    m.addItem (7, "Legato");
    m.addItem (8, "Humanizar");
    m.addItem (9, "Invertir");
    m.addSeparator();
    const double cur = roll.getGrid();
    grid.addItem (31, "1/4", true, std::abs (cur - 1.0) < 1e-6); grid.addItem (32, "1/8", true, std::abs (cur - 0.5) < 1e-6);
    grid.addItem (33, "1/16", true, std::abs (cur - 0.25) < 1e-6); grid.addItem (34, "1/32", true, std::abs (cur - 0.125) < 1e-6);
    m.addSubMenu ("Rejilla", grid);
    m.addSeparator();
    m.addItem (41, "Copiar notas a otro canal...");
    m.addItem (42, "Mover notas a otro canal...");
    m.addSeparator();
    m.addItem (51, "Importar MIDI...");
    m.addItem (52, "Exportar MIDI de este piano roll...");
    m.addSeparator();
    {
        juce::PopupMenu snd;
        const int cur = engine.tracks[(size_t) track].transpose.load();
        static const int offs[] = { -24, -12, 0, 12, 24 };
        static const char* nm[] = { "2 octavas m\xc3\xa1s graves", "1 octava m\xc3\xa1s grave", "Normal", "1 octava m\xc3\xa1s aguda", "2 octavas m\xc3\xa1s agudas" };
        for (int i = 0; i < 5; ++i) snd.addItem (61 + i, U (nm[i]), true, cur == offs[i]);
        snd.addSeparator();
        snd.addItem (66, "Bajar 1 semitono");
        snd.addItem (67, "Subir 1 semitono");
        m.addSubMenu (U ("Sonido del canal (afinaci\xc3\xb3n al reproducir)") + (cur != 0 ? " [" + juce::String (cur > 0 ? "+" : "") + juce::String (cur) + "]" : juce::String()), snd);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (icons[0]), [this] (int r)
    {
        static const double qs[] = { 1.0, 0.5, 0.25, 0.125 };
        static const int ts[] = { 1, -1, 12, -12, 7, -7 };
        switch (r)
        {
            case 1: roll.selectAll(); break;
            case 2: roll.copyNotes (false); break;
            case 3: roll.copyNotes (true); break;
            case 4: roll.pasteAtCursor(); break;
            case 5: roll.duplicateNotes(); break;
            case 6: roll.deleteNotes(); break;
            case 7: roll.legatoNotes(); break;
            case 8: roll.humanizeNotes(); break;
            case 9: roll.reverseNotes(); break;
            case 41: sendMenu (false); break;
            case 42: sendMenu (true); break;
            case 51: if (importMidiFn) importMidiFn(); break;
            case 52: if (exportMidiFn) exportMidiFn(); break;
            case 61: case 62: case 63: case 64: case 65:
            {
                static const int offs2[] = { -24, -12, 0, 12, 24 };
                engine.tracks[(size_t) track].transpose = offs2[r - 61];
                engine.panic = true;
                break;
            }
            case 66: case 67:
                engine.tracks[(size_t) track].transpose = juce::jlimit (-48, 48, engine.tracks[(size_t) track].transpose.load() + (r == 66 ? -1 : 1));
                engine.panic = true;
                break;
            default:
                if (r >= 11 && r <= 14) roll.quantizeNotes (qs[r - 11]);
                else if (r >= 21 && r <= 26) roll.transposeNotes (ts[r - 21]);
                else if (r >= 31 && r <= 34) roll.setGrid (qs[r - 31]);
        }
        roll.grabKeyboardFocus();
    });
}

void PianoRollHost::sendMenu (bool move)
{
    juce::PopupMenu m;
    for (int i = 0; i < engine.getNumTracks(); ++i)
        if (i != track)
            m.addItem (i + 1, juce::String (i + 1) + ". " + engine.tracks[(size_t) i].name);
    if (m.getNumItems() == 0) return;
    m.showMenuAsync (juce::PopupMenu::Options(), [this, move] (int r)
    {
        if (r > 0) roll.sendToTrack (r - 1, move);
    });
}

void PianoRollHost::resized()
{
    auto r = getLocalBounds();
    overview.setBounds (r.removeFromTop (overviewH));
    roll.setBounds (r);
}

//==============================================================================
// Mixer
namespace
{
    float meterFrac (float level)
    {
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        return juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 6.0f, 0.0f, 1.0f));
    }

    void drawMeters (juce::Graphics& g, juce::Rectangle<int> area, float l, float r)
    {
        const int bw = juce::jmax (6, (area.getWidth() - 6) / 2);
        const juce::Rectangle<int> bars[2] = { { area.getX(), area.getY(), bw, area.getHeight() },
                                               { area.getX() + bw + 4, area.getY(), bw, area.getHeight() } };
        const float vals[2] = { l, r };
        for (int k = 0; k < 2; ++k)
        {
            g.setColour (theme::panelDk);
            g.fillRect (bars[k]);
            const float f = meterFrac (vals[k]);
            const int h = (int) (f * (float) bars[k].getHeight());
            g.setColour (vals[k] >= 0.95f ? juce::Colour (0xffd32f2f) : juce::Colour (0xff6a6a6a));
            g.fillRect (bars[k].getX(), bars[k].getBottom() - h, bars[k].getWidth(), h);
            g.setColour (theme::line);
            g.drawRect (bars[k], 1);
        }
        // marca de 0 dB
        const int y0 = area.getBottom() - (int) (meterFrac (1.0f) * (float) area.getHeight());
        g.setColour (theme::muted);
        g.drawHorizontalLine (y0, (float) area.getX() - 3.0f, (float) area.getRight() + 3.0f);
    }

    void styleFader (juce::Slider& s, double lo, double hi)
    {
        s.setSliderStyle (juce::Slider::LinearVertical);
        s.setRange (lo, hi, 0.1);
        s.setTextValueSuffix (" dB");
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        s.setDoubleClickReturnValue (true, 0.0);
    }

    void styleKnob (juce::Slider& s, double lo, double hi, double step)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setRange (lo, hi, step);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 16);
    }
}

// Envios de un canal: 4 filas con destino, nivel y antes/despues del fader
class SendsEditor : public juce::Component, private juce::Timer
{
public:
    SendsEditor (Engine& e, int track, std::function<void (int)> newBus) : engine (e), ti (track), onNewBus (std::move (newBus))
    {
        title.setText (U ("Env\xc3\xados de ") + engine.tracks[(size_t) ti].name, juce::dontSendNotification);
        title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        addAndMakeVisible (title);
        hint.setText (U ("Una copia del canal va a otro canal (bus): por ejemplo una reverb compartida."), juce::dontSendNotification);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setColour (juce::Label::textColourId, theme::muted);
        addAndMakeVisible (hint);
        for (int k = 0; k < Track::maxSends; ++k)
        {
            auto* row = rows.add (new Row());
            row->dest.onChange = [this, k] { apply (k); };
            row->level.setSliderStyle (juce::Slider::LinearHorizontal);
            row->level.setRange (-60.0, 6.0, 0.1);
            row->level.setSkewFactorFromMidPoint (-12.0);
            row->level.setTextValueSuffix (" dB");
            row->level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
            row->level.setDoubleClickReturnValue (true, -12.0);
            row->level.onValueChange = [this, k] { apply (k); };
            row->pre.setButtonText (U ("Pre"));
            row->pre.setTooltip (U ("Pre: env\xc3\xad" "a antes del fader (el volumen del canal no le afecta)"));
            row->pre.setClickingTogglesState (true);
            row->pre.onClick = [this, k] { apply (k); };
            for (auto* c : std::initializer_list<juce::Component*> { &row->dest, &row->level, &row->pre }) addAndMakeVisible (c);
        }
        load();
        setSize (470, 70 + Track::maxSends * 34);
        startTimerHz (4);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        title.setBounds (r.removeFromTop (20));
        hint.setBounds (r.removeFromTop (20));
        r.removeFromTop (6);
        for (auto* row : rows)
        {
            auto rr = r.removeFromTop (30).reduced (0, 3);
            row->dest.setBounds (rr.removeFromLeft (170));
            rr.removeFromLeft (6);
            row->pre.setBounds (rr.removeFromRight (46));
            rr.removeFromRight (6);
            row->level.setBounds (rr);
        }
    }
private:
    struct Row { juce::ComboBox dest; juce::Slider level; juce::TextButton pre; };
    Engine& engine;
    int ti;
    std::function<void (int)> onNewBus;
    juce::Label title, hint;
    juce::OwnedArray<Row> rows;
    bool loading = false;
    juce::String sig;

    juce::String signature() const
    {
        juce::String x;
        for (int j = 0; j < engine.getNumTracks(); ++j) x << engine.tracks[(size_t) j].name << "|";
        for (int k = 0; k < Track::maxSends; ++k) x << engine.tracks[(size_t) ti].sendTo[k].load() << ",";
        return x;
    }
    void timerCallback() override { if (signature() != sig) load(); }
    void load()
    {
        loading = true;
        sig = signature();
        auto& t = engine.tracks[(size_t) ti];
        const int n = engine.getNumTracks();
        for (int k = 0; k < Track::maxSends; ++k)
        {
            auto* row = rows[k];
            row->dest.clear (juce::dontSendNotification);
            row->dest.addItem (U ("(sin env\xc3\xado)"), 1);
            for (int j = 0; j < n; ++j)
            {
                if (j == ti) continue;
                const bool cycle = engine.reaches (j, ti) && t.sendTo[k].load() != j;
                row->dest.addItem (juce::String (j + 1) + ". " + engine.tracks[(size_t) j].name, 100 + j);
                row->dest.setItemEnabled (100 + j, ! cycle);
            }
            row->dest.addSeparator();
            row->dest.addItem (U ("+ Nuevo bus de reverb"), 2);
            const int to = t.sendTo[k].load();
            row->dest.setSelectedId (to >= 0 && to < n ? 100 + to : 1, juce::dontSendNotification);
            row->level.setValue (t.sendDb[k].load(), juce::dontSendNotification);
            row->pre.setToggleState (t.sendPre[k].load(), juce::dontSendNotification);
            row->level.setEnabled (to >= 0);
            row->pre.setEnabled (to >= 0);
        }
        loading = false;
    }
    void apply (int k)
    {
        if (loading) return;
        auto* row = rows[k];
        const int id = row->dest.getSelectedId();
        if (id == 2)
        {
            row->dest.setSelectedId (1, juce::dontSendNotification);
            if (onNewBus) onNewBus (k);
            return;
        }
        const int to = id >= 100 ? id - 100 : -1;
        if (! engine.setSend (ti, k, to, (float) row->level.getValue(), row->pre.getToggleState()))
            load();
        row->level.setEnabled (to >= 0);
        row->pre.setEnabled (to >= 0);
        sig = signature();
    }
};

MixerStrip::MixerStrip (Engine& e, int index) : engine (e), idx (index)
{
    nameLabel.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    nameLabel.setJustificationType (juce::Justification::centred);
    nameLabel.setEditable (false, true, false);
    nameLabel.onTextChange = [this]
    {
        auto txt = nameLabel.getText().trim();
        if (txt.isEmpty()) txt = engine.tracks[(size_t) idx].name;
        engine.tracks[(size_t) idx].name = txt;
        nameLabel.setText (txt, juce::dontSendNotification);
        if (onTrackChanged) onTrackChanged (idx);
    };
    panLabel.setText ("Pan", juce::dontSendNotification);
    revLabel.setText ("Rev", juce::dontSendNotification);
    for (auto* l : { &panLabel, &revLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, theme::muted);
    }

    styleKnob (panKnob, -1.0, 1.0, 0.01);
    panKnob.setDoubleClickReturnValue (true, 0.0);
    panKnob.textFromValueFunction = [] (double v)
    {
        if (std::abs (v) < 0.005) return juce::String ("C");
        return juce::String (juce::roundToInt (std::abs (v) * 100.0)) + (v < 0 ? " I" : " D");
    };
    panKnob.onValueChange = [this] { engine.tracks[(size_t) idx].pan = (float) panKnob.getValue(); };

    styleKnob (revKnob, 0.0, 1.0, 0.01);
    revKnob.onValueChange = [this] { engine.tracks[(size_t) idx].reverb = (float) revKnob.getValue(); };

    styleFader (fader, -60.0, 6.0);
    fader.setSkewFactorFromMidPoint (-18.0);
    fader.onValueChange = [this] { engine.tracks[(size_t) idx].gainDb = (float) fader.getValue(); };

    for (auto* b : { &armBtn, &muteBtn, &soloBtn })
        b->setClickingTogglesState (true);
    armBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd32f2f));
    muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff6a6a6a));
    soloBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff222222));
    for (auto* b : { &armBtn, &muteBtn, &soloBtn })
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    armBtn.onClick  = [this] { engine.tracks[(size_t) idx].armed = armBtn.getToggleState(); };
    muteBtn.onClick = [this] { engine.tracks[(size_t) idx].mute = muteBtn.getToggleState(); };
    soloBtn.onClick = [this] { engine.tracks[(size_t) idx].solo = soloBtn.getToggleState(); };

    addFxBtn.setTooltip ("Agregar plugin");
    addFxBtn.onClick = [this] { if (onAddFx) onAddFx (idx, &addFxBtn); };
    instBtn.onClick = [this] { if (onOpenInstrument) onOpenInstrument (idx); };
    rollBtn.onClick = [this] { if (onOpenRoll) onOpenRoll (idx); };

    routeBtn.setTooltip (U ("Salida del canal: al master o a otro canal (ruteo)"));
    routeBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader (U ("Enviar la salida de este canal a:"));
        m.addItem (1, "Master", true, engine.getRoute (idx) < 0);
        m.addSeparator();
        const int n = engine.getNumTracks();
        for (int j = 0; j < n; ++j)
        {
            if (j == idx) continue;
            bool loop = false;                      // no se puede enviar a un canal que ya envia a este
            int cur = j;
            for (int hop = 0; hop < Engine::maxTracks && ! loop; ++hop)
            {
                if (cur == idx) loop = true;
                const int nx = engine.getRoute (cur);
                if (nx < 0) break;
                cur = nx;
            }
            m.addItem (100 + j, juce::String (j + 1) + ". " + engine.tracks[(size_t) j].name, ! loop, engine.getRoute (idx) == j);
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&routeBtn), [this] (int r)
        {
            if (r == 0) return;
            engine.setRoute (idx, r == 1 ? -1 : r - 100);
            refresh();
            if (onTrackChanged) onTrackChanged (idx);
        });
    };

    sendBtn.setTooltip (U ("Env\xc3\xados auxiliares: copia de este canal hacia buses (reverb, delay...)"));
    sendBtn.onClick = [this]
    {
        juce::Component::SafePointer<MixerStrip> sp (this);
        auto ed = std::make_unique<SendsEditor> (engine, idx, [sp] (int slot) { if (sp != nullptr && sp->onNewBus) sp->onNewBus (sp->idx, slot); });
        juce::CallOutBox::launchAsynchronously (std::move (ed), sendBtn.getScreenBounds(), nullptr);
    };
    addAndMakeVisible (sendBtn);

    instLabel.setJustificationType (juce::Justification::centred);
    instLabel.setColour (juce::Label::textColourId, theme::muted);

    for (juce::Component* c : { (juce::Component*) &nameLabel, (juce::Component*) &routeBtn, (juce::Component*) &panLabel, (juce::Component*) &revLabel,
                                (juce::Component*) &instLabel, (juce::Component*) &panKnob, (juce::Component*) &revKnob,
                                (juce::Component*) &fader, (juce::Component*) &armBtn, (juce::Component*) &muteBtn,
                                (juce::Component*) &soloBtn, (juce::Component*) &addFxBtn, (juce::Component*) &instBtn,
                                (juce::Component*) &rollBtn })
        addAndMakeVisible (c);
    refresh();
}

void MixerStrip::rebuildInserts()
{
    insertBtns.clear();
    bypassBtns.clear();
    removeBtns.clear();
    insertSlots.clear();
    for (int s = 0; s < Track::maxInserts; ++s)
    {
        auto* p = engine.getInsert (idx, s);
        if (p == nullptr) continue;
        insertSlots.add (s);

        auto* nb = insertBtns.add (new juce::TextButton (p->getName()));
        nb->onClick = [this, s] { if (onOpenInsert) onOpenInsert (idx, s); };
        nb->setTooltip (p->getName());
        addAndMakeVisible (nb);

        auto* bb = bypassBtns.add (new juce::TextButton ("B"));
        bb->setClickingTogglesState (true);
        bb->setToggleState (engine.tracks[(size_t) idx].insertBypass[s].load(), juce::dontSendNotification);
        bb->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff9a9a9a));
        bb->setTooltip ("Bypass");
        bb->onClick = [this, s, bb] { engine.tracks[(size_t) idx].insertBypass[s] = bb->getToggleState(); repaint(); };
        addAndMakeVisible (bb);

        auto* rb = removeBtns.add (new juce::TextButton ("x"));
        rb->setTooltip ("Quitar plugin");
        rb->onClick = [this, s] { if (onRemoveInsert) onRemoveInsert (idx, s); };
        addAndMakeVisible (rb);
    }
    resized();
}

void MixerStrip::refresh()
{
    auto& t = engine.tracks[(size_t) idx];

    // misma informacion que la playlist
    if (! nameLabel.isBeingEdited() && nameLabel.getText() != t.name)
        nameLabel.setText (t.name, juce::dontSendNotification);

    if (! fader.isMouseButtonDown()) fader.setValue (t.gainDb.load(), juce::dontSendNotification);
    if (! panKnob.isMouseButtonDown()) { panKnob.setValue (t.pan.load(), juce::dontSendNotification); panKnob.updateText(); }
    if (! revKnob.isMouseButtonDown()) revKnob.setValue (t.reverb.load(), juce::dontSendNotification);
    armBtn.setToggleState (t.armed.load(), juce::dontSendNotification);
    muteBtn.setToggleState (t.mute.load(), juce::dontSendNotification);
    soloBtn.setToggleState (t.solo.load(), juce::dontSendNotification);
    {
        const int rt = engine.getRoute (idx);
        const bool ok = rt >= 0 && rt < engine.getNumTracks();
        const auto txt = ok ? juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92 ")) + engine.tracks[(size_t) rt].name : juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92 Master"));
        if (routeBtn.getButtonText() != txt) routeBtn.setButtonText (txt);
        routeBtn.setColour (juce::TextButton::buttonColourId, ok ? juce::Colour (0xffb9d3f2) : theme::panelDk);
        int ns = 0;
        for (int k = 0; k < Track::maxSends; ++k) if (t.sendTo[k].load() >= 0) ++ns;
        const auto st = ns == 0 ? U ("Env\xc3\xados") : U ("Env\xc3\xados (") + juce::String (ns) + ")";
        if (sendBtn.getButtonText() != st) sendBtn.setButtonText (st);
        sendBtn.setColour (juce::TextButton::buttonColourId, ns > 0 ? juce::Colour (0xffc9e8d4) : theme::panelDk);
    }

    const bool inst = t.isInstrument.load();
    juce::String inName;
    if (auto* ip = engine.getInstrument (idx)) inName = ip->getName();

    // firma: si cambian los insertos, se reconstruyen los botones
    juce::String sig = juce::String ((int) t.colour.load()) + "|" + (inst ? inName : juce::String ("a"));
    for (int s = 0; s < Track::maxInserts; ++s)
        if (auto* p = engine.getInsert (idx, s))
            sig << "|" << s << p->getName() << (t.insertBypass[s].load() ? "b" : "");
    if (sig != signature)
    {
        const bool insertsChanged = sig.fromFirstOccurrenceOf ("|", false, false).substring (0) != signature.fromFirstOccurrenceOf ("|", false, false);
        signature = sig;
        instBtn.setButtonText (inName);
        instBtn.setVisible (inst);
        rollBtn.setVisible (inst);
        instLabel.setVisible (! inst);
        instLabel.setText ("Audio", juce::dontSendNotification);
        if (insertsChanged) rebuildInserts();
        repaint();
    }

    // medidor con caida suave
    dispL = juce::jmax (t.meterL.exchange (0.0f), dispL * 0.86f);
    dispR = juce::jmax (t.meterR.exchange (0.0f), dispR * 0.86f);
    repaint (meterArea.expanded (6, 2));
}

void MixerStrip::resized()
{
    auto r = getLocalBounds().reduced (6, 0);
    r.removeFromTop (bandH);
    nameLabel.setBounds (r.removeFromTop (nameH));

    auto inst = r.removeFromTop (instH).reduced (0, 2);
    instLabel.setBounds (inst);
    rollBtn.setBounds (inst.removeFromRight (30));
    inst.removeFromRight (3);
    instBtn.setBounds (inst);

    auto ins = r.removeFromTop (rowH * maxRows);
    int y = ins.getY();
    for (int k = 0; k < insertBtns.size(); ++k)
    {
        auto row = juce::Rectangle<int> (ins.getX(), y, ins.getWidth(), rowH).reduced (0, 1);
        removeBtns[k]->setBounds (row.removeFromRight (20));
        row.removeFromRight (2);
        bypassBtns[k]->setBounds (row.removeFromRight (20));
        row.removeFromRight (2);
        insertBtns[k]->setBounds (row);
        y += rowH;
    }
    addFxBtn.setVisible (insertBtns.size() < Track::maxInserts);
    addFxBtn.setBounds (ins.getX(), y + 1, ins.getWidth(), rowH - 2);

    auto knobs = r.removeFromTop (84);
    auto kl = knobs.removeFromLeft (knobs.getWidth() / 2);
    panLabel.setBounds (kl.removeFromTop (14));
    panKnob.setBounds (kl);
    revLabel.setBounds (knobs.removeFromTop (14));
    revKnob.setBounds (knobs);

    auto btns = r.removeFromTop (28).reduced (0, 2);
    const int bw = btns.getWidth() / 3;
    armBtn.setBounds (btns.removeFromLeft (bw).reduced (1, 0));
    muteBtn.setBounds (btns.removeFromLeft (bw).reduced (1, 0));
    soloBtn.setBounds (btns.reduced (1, 0));
    routeBtn.setBounds (r.removeFromTop (26).reduced (1, 2));
    sendBtn.setBounds (r.removeFromTop (26).reduced (1, 2));

    r.removeFromBottom (4);
    auto faderArea = r.reduced (0, 4);
    auto meterCol = faderArea.removeFromRight (30);
    fader.setBounds (faderArea);
    meterArea = meterCol.withTrimmedBottom (18).withTrimmedTop (6);
}

void MixerStrip::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
    const auto col = engine.tracks[(size_t) idx].colour.load();
    g.setColour (col == 0 ? juce::Colour (0xff9a9a9a) : juce::Colour (col));
    g.fillRoundedRectangle (4.0f, 3.0f, (float) getWidth() - 8.0f, (float) bandH, 3.0f);
    g.setColour (theme::line);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 1.0f);
    // oculta rotulos de insertos si el plugin esta en bypass
    for (int k = 0; k < insertBtns.size(); ++k)
        if (engine.tracks[(size_t) idx].insertBypass[insertSlots[k]].load())
        {
            g.setColour (juce::Colour (0x66ffffff));
            g.fillRect (insertBtns[k]->getBounds());
        }
    drawMeters (g, meterArea, dispL, dispR);
}

void MixerStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.y > bandH + 4)
        return;
    auto cur = engine.tracks[(size_t) idx].colour.load();
    auto p = std::make_unique<Picker> (cur == 0 ? theme::wave : juce::Colour (cur));
    juce::Component::SafePointer<MixerStrip> sp (this);
    p->cb = [sp] (juce::Colour col)
    {
        if (sp == nullptr) return;
        sp->engine.tracks[(size_t) sp->idx].colour = col.getARGB();
        if (sp->onTrackChanged) sp->onTrackChanged (sp->idx);
        sp->repaint();
    };
    juce::CallOutBox::launchAsynchronously (std::move (p), localAreaToGlobal (juce::Rectangle<int> (0, 0, getWidth(), bandH + 4)), nullptr);
}

//------------------------------------------------------------------------------
MasterStrip::MasterStrip (Engine& e) : engine (e)
{
    title.setText ("Master", juce::dontSendNotification);
    title.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    title.setJustificationType (juce::Justification::centred);
    target.setJustificationType (juce::Justification::centred);
    target.setColour (juce::Label::textColourId, theme::muted);

    onBtn.setClickingTogglesState (true);
    onBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff222222));
    onBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    onBtn.setTooltip ("Filtro de graves + compresor suave + limitador");
    onBtn.onClick = [this] { engine.masterOn = onBtn.getToggleState(); };
    autoBtn.onClick = [this] { if (onAutoMix) onAutoMix(); };
    tplBtn.setTooltip (U ("Guardar o abrir una plantilla de mezcla (vol\xc3\xbamenes, panoramas, efectos y master)"));
    tplBtn.onClick = [this] { if (onTemplates) onTemplates (&tplBtn); };

    styleFader (fader, -60.0, 6.0);
    fader.setSkewFactorFromMidPoint (-18.0);
    fader.onValueChange = [this] { engine.masterFaderDb = (float) fader.getValue(); };

    for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &target, (juce::Component*) &onBtn,
                                (juce::Component*) &autoBtn, (juce::Component*) &tplBtn, (juce::Component*) &fader })
        addAndMakeVisible (c);
    refresh();
}

void MasterStrip::refresh()
{
    if (! fader.isMouseButtonDown()) fader.setValue (engine.masterFaderDb.load(), juce::dontSendNotification);
    onBtn.setToggleState (engine.masterOn.load(), juce::dontSendNotification);
    target.setText (engine.masterOn.load() ? "Objetivo " + juce::String ((int) engine.masterTarget.load()) + " LUFS" : juce::String ("Master apagado"),
                    juce::dontSendNotification);
    dispL = juce::jmax (engine.masterMeterL.exchange (0.0f), dispL * 0.86f);
    dispR = juce::jmax (engine.masterMeterR.exchange (0.0f), dispR * 0.86f);
    repaint (meterArea.expanded (6, 2));
}

void MasterStrip::resized()
{
    auto r = getLocalBounds().reduced (6, 0);
    r.removeFromTop (MixerStrip::bandH);
    title.setBounds (r.removeFromTop (MixerStrip::nameH));
    r.removeFromTop (MixerStrip::instH);
    auto top = r.removeFromTop (MixerStrip::rowH * MixerStrip::maxRows);
    onBtn.setBounds (top.removeFromTop (28).reduced (0, 2));
    autoBtn.setBounds (top.removeFromTop (28).reduced (0, 2));
    tplBtn.setBounds (top.removeFromTop (28).reduced (0, 2));
    target.setBounds (top.removeFromTop (22));
    r.removeFromTop (84 + 28);                       // alinea el fader con los de los canales
    r.removeFromBottom (4);
    auto faderArea = r.reduced (0, 4);
    auto meterCol = faderArea.removeFromRight (30);
    fader.setBounds (faderArea);
    meterArea = meterCol.withTrimmedBottom (18).withTrimmedTop (6);
}

void MasterStrip::paint (juce::Graphics& g)
{
    g.setColour (theme::panelDk);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
    g.setColour (theme::strong);
    g.fillRoundedRectangle (4.0f, 3.0f, (float) getWidth() - 8.0f, (float) MixerStrip::bandH, 3.0f);
    g.setColour (theme::line);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 1.0f);
    drawMeters (g, meterArea, dispL, dispR);
}

//------------------------------------------------------------------------------
MixerPanel::MixerPanel (Engine& e) : engine (e), master (e)
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, true);
    addAndMakeVisible (viewport);
    addAndMakeVisible (master);
    master.onAutoMix = [this] { if (onAutoMix) onAutoMix(); };
    master.onTemplates = [this] (juce::Component* c) { if (onTemplates) onTemplates (c); };
    rebuild();
    startTimerHz (30);
}

void MixerPanel::rebuild()
{
    strips.clear();
    const int n = engine.getNumTracks();
    for (int i = 0; i < n; ++i)
    {
        auto* s = strips.add (new MixerStrip (engine, i));
        s->onTrackChanged  = [this] (int t) { if (onTrackChanged) onTrackChanged (t); };
        s->onAddFx         = [this] (int t, juce::Component* a) { if (onAddFx) onAddFx (t, a); };
        s->onOpenInsert    = [this] (int t, int sl) { if (onOpenInsert) onOpenInsert (t, sl); };
        s->onRemoveInsert  = [this] (int t, int sl) { if (onRemoveInsert) onRemoveInsert (t, sl); };
        s->onOpenInstrument = [this] (int t) { if (onOpenInstrument) onOpenInstrument (t); };
        s->onOpenRoll      = [this] (int t) { if (onOpenRoll) onOpenRoll (t); };
        s->onNewBus        = [this] (int t, int sl) { if (onNewBus) onNewBus (t, sl); };
        content.addAndMakeVisible (s);
    }
    builtCount = n;
    resized();
}

void MixerPanel::timerCallback()
{
    if (! isShowing())
        return;
    if (engine.getNumTracks() != builtCount)
        rebuild();
    for (auto* s : strips) s->refresh();
    master.refresh();
}

void MixerPanel::resized()
{
    auto r = getLocalBounds().reduced (4);
    const int masterW = 140;
    master.setBounds (r.removeFromRight (masterW));
    r.removeFromRight (4);
    viewport.setBounds (r);

    const int minH = MixerStrip::bandH + MixerStrip::nameH + MixerStrip::instH + MixerStrip::rowH * MixerStrip::maxRows + 84 + 28 + 200;
    const int h = juce::jmax (minH, viewport.getMaximumVisibleHeight());
    int x = 0;
    for (auto* s : strips)
    {
        s->setBounds (x, 0, MixerStrip::stripW, h);
        x += MixerStrip::stripW;
    }
    content.setSize (juce::jmax (x, viewport.getMaximumVisibleWidth()), h);
}

//==============================================================================
// Mezcla / master automaticos
namespace
{
    enum Role { roleVocal, roleBacking, roleBass, roleDrums, roleOther, roleFx };

    Role roleOf (juce::String name)
    {
        name = name.toLowerCase();
        auto has = [&] (const char* s) { return name.contains (s); };
        if (has ("fx") || has ("efecto") || has ("riser") || has ("sfx")) return roleFx;
        if (has ("coro") || has ("backing") || has ("armon")) return roleBacking;
        if (has ("voz") || has ("vocal") || has ("cantante") || has ("lead") || has ("voice") || has ("vox")) return roleVocal;
        if (has ("bajo") || has ("bass") || has ("808") || has ("sub")) return roleBass;
        if (has ("drum") || has ("bater") || has ("perc") || has ("kick") || has ("bombo") || has ("hat") || has ("snare") || has ("caja")) return roleDrums;
        return roleOther;
    }

    double targetFor (Role r)
    {
        switch (r)
        {
            case roleVocal:   return -16.0;
            case roleDrums:   return -19.0;
            case roleBass:    return -20.0;
            case roleOther:   return -21.0;
            case roleBacking: return -22.0;
            case roleFx:      return -27.0;
        }
        return -21.0;
    }
}

// Reparto de energia por bandas (graves, medios bajos, medios, presencia, agudos) de una cancion
namespace
{
    class BandMeter
    {
    public:
        static constexpr int N = 4096, bands = 5;
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            win.resize ((size_t) N);
            for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / (float) N);
            buf.assign ((size_t) N, 0.0f);
            data.assign ((size_t) N * 2, 0.0f);
            fill = 0; frames = 0;
            for (auto& a : acc) a = 0.0;
        }
        void process (const float* l, const float* r, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                buf[(size_t) fill++] = 0.5f * (l[i] + r[i]);
                if (fill >= N)
                {
                    fill = 0;
                    double e = 0.0;
                    for (int k = 0; k < N; ++k) { data[(size_t) k] = buf[(size_t) k] * win[(size_t) k]; e += data[(size_t) k] * data[(size_t) k]; }
                    if (e < 1.0e-4) continue;                       // ignora silencios
                    std::fill (data.begin() + N, data.end(), 0.0f);
                    fft.performFrequencyOnlyForwardTransform (data.data(), true);
                    static const double edges[bands + 1] = { 30.0, 200.0, 800.0, 3200.0, 8000.0, 16000.0 };
                    for (int b = 0; b < bands; ++b)
                    {
                        const int k0 = (int) (edges[b] * N / sr), k1 = juce::jmin (N / 2, (int) (edges[b + 1] * N / sr));
                        double s = 0.0;
                        for (int k = k0; k < k1; ++k) s += (double) data[(size_t) k] * data[(size_t) k];
                        acc[b] += s;
                    }
                    ++frames;
                }
            }
        }
        bool valid() const { return frames > 4; }
        double db (int b) const { return 10.0 * std::log10 (acc[b] / juce::jmax (1, frames) + 1.0e-12); }
    private:
        juce::dsp::FFT fft { 12 };
        std::vector<float> win, buf, data;
        double acc[bands] {}, sr = 48000.0;
        int fill = 0, frames = 0;
    };

    // Lee la cancion de referencia y mide su volumen (LUFS) y su tono por bandas
    bool analyzeReference (const juce::File& f, double& lufs, double (&bandsDb)[BandMeter::bands])
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr || rd->lengthInSamples < 48000) return false;
        LoudnessMeter lm;
        lm.prepare (rd->sampleRate);
        BandMeter bm;
        bm.prepare (rd->sampleRate);
        juce::AudioBuffer<float> b (2, 65536);
        for (juce::int64 pos = 0; pos < rd->lengthInSamples; pos += 65536)
        {
            const int n = (int) std::min<juce::int64> (65536, rd->lengthInSamples - pos);
            b.clear();
            rd->read (&b, 0, n, pos, true, true);
            if (rd->numChannels < 2) b.copyFrom (1, 0, b, 0, 0, n);
            lm.process (b.getReadPointer (0), b.getReadPointer (1), n);
            bm.process (b.getReadPointer (0), b.getReadPointer (1), n);
        }
        lufs = lm.integrated();
        if (lufs < -60.0 || ! bm.valid()) return false;
        for (int i = 0; i < BandMeter::bands; ++i) bandsDb[i] = bm.db (i);
        return true;
    }
}

void AutoMixer::run()
{
    auto say = [this] (const juce::String& m) { report (m, false); };
    engine.stop();
    const double sr = engine.getSampleRate();

    juce::String addedFx;
    struct Info { int idx; double lufs; Role role; bool chained; std::vector<float> env; };
    std::vector<Info> infos;
    const int nt = engine.getNumTracks();
    for (int i = 0; i < nt; ++i)
    {
        auto& t = engine.tracks[(size_t) i];
        const bool has = t.length.load() > 0 || (t.isInstrument.load() && ! engine.getNotes (i).empty());
        if (! has)
            continue;
        // Efectos propios de Pillo segun el papel del canal (solo en canales de audio y en los huecos libres)
        bool chained = false;
        if (mix && ! t.isInstrument.load() && t.length.load() > 0)
        {
            const auto role = roleOf (t.name);
            auto has = [&] (const char* id)
            {
                for (int s = 0; s < Track::maxInserts; ++s)
                    if (auto* p = engine.getInsert (i, s))
                        if (p->getPluginDescription().fileOrIdentifier == id) return true;
                return false;
            };
            auto addFx = [&] (const char* id, std::initializer_list<std::pair<const char*, float>> params) -> bool
            {
                if (has (id)) return false;
                for (auto& d : engine.pluginTypes())
                    if (d.fileOrIdentifier == id)
                        for (int s = 0; s < Track::maxInserts; ++s)
                            if (engine.getInsert (i, s) == nullptr)
                            {
                                if (engine.setInsert (i, s, d).isNotEmpty()) return false;
                                if (auto* b = dynamic_cast<builtin::Base*> (engine.getInsert (i, s)))
                                    for (auto& pr : params) b->setParam (pr.first, pr.second);
                                return true;
                            }
                return false;
            };
            juce::String added;
            if (role == roleVocal)
            {
                if (addFx ("pillo:gate", { { "amount", 30.0f } })) added += "Pillo Gate";
                if (addFx ("pillo:vocal", { { "comp", 3.0f }, { "reverb", 1.5f } })) added += (added.isEmpty() ? "" : " + ") + juce::String ("Pillo Vocal");
                chained = has ("pillo:vocal");
            }
            else if (role == roleBacking)
            {
                if (addFx ("pillo:vocal", { { "comp", 2.5f }, { "reverb", 2.5f } })) added += "Pillo Vocal";
                chained = has ("pillo:vocal");
            }
            else if (role == roleDrums || role == roleBass || role == roleOther)
            {
                if (addFx ("pillo:tape", { { "drive", 3.0f }, { "mix", 0.5f }, { "hiss", 0.0f }, { "wow", 0.0f }, { "flutter", 0.0f } })) added += "Pillo Tape";
            }
            if (added.isNotEmpty()) addedFx += t.name + ": " + added + "; ";
        }
        say ("Analizando " + t.name + "...");
        LoudnessMeter m;
        m.prepare (sr);
        std::vector<double> winSum;            // energia por ventana de 1 s (para las automatizaciones)
        juce::int64 done = 0;
        engine.renderOffline (i, false, [&] (const float* l, const float* r, int n)
        {
            if (threadShouldExit()) return false;
            m.process (l, r, n);
            for (int k = 0; k < n; ++k)
            {
                const size_t w = (size_t) ((done + k) / (juce::int64) juce::jmax (1.0, sr));
                if (w >= winSum.size()) winSum.resize (w + 1, 0.0);
                winSum[w] += 0.5 * ((double) l[k] * l[k] + (double) r[k] * r[k]);
            }
            done += n;
            return true;
        });
        std::vector<float> env (winSum.size());
        for (size_t w = 0; w < winSum.size(); ++w)
            env[w] = (float) juce::Decibels::gainToDecibels (std::sqrt (winSum[w] / juce::jmax (1.0, sr)), -100.0);
        if (threadShouldExit()) return;
        const double l = m.integrated();
        if (l > -90.0)
            infos.push_back ({ i, l, roleOf (t.name), chained, std::move (env) });
    }
    if (infos.empty())
    {
        report ("No hay audio para mezclar.", true);
        return;
    }

    juce::String summary;
    if (mix)
    {
        say ("Equilibrando niveles...");
        int backCount = 0;
        for (auto& inf : infos)
        {
            auto& t = engine.tracks[(size_t) inf.idx];
            const double diff = juce::jlimit (-18.0, 18.0, targetFor (inf.role) - inf.lufs);
            t.gainDb = (float) juce::jlimit (-30.0, 6.0, (double) t.gainDb.load() + diff);
            t.mute = false;
            if (inf.role == roleBacking && std::abs (t.pan.load()) < 0.01f)
                t.pan = (backCount++ % 2 == 0) ? -0.3f : 0.3f;
            if (inf.role == roleVocal && ! inf.chained && t.reverb.load() < 0.01f)
                t.reverb = 0.12f;
            // limpieza de graves y compresor segun el papel del canal (sin tocar lo que el usuario ya puso)
            juce::String tone;
            const bool wantHpf = inf.role == roleVocal || inf.role == roleBacking;
            if (wantHpf && ! t.hpfOn.load()) { t.hpfOn = true; tone += " graves limpios"; }
            const float wantComp = inf.role == roleVocal ? 0.5f : inf.role == roleBacking ? 0.3f
                                 : inf.role == roleBass ? 0.4f : inf.role == roleDrums ? 0.3f : 0.0f;
            if (wantComp > 0.0f && ! inf.chained && t.comp.load() < 0.01f) { t.comp = wantComp; tone += (tone.isEmpty() ? " " : ", ") + juce::String ("compresor"); }
            summary += t.name + " " + (diff >= 0 ? "+" : "") + juce::String (diff, 1) + " dB"
                       + (tone.isNotEmpty() ? " (" + tone.trim() + ")" : juce::String()) + ", ";
        }
        summary = summary.dropLastCharacters (2);

        // Automatizaciones segun la cancion (no toca canales que ya tienen automatizacion propia)
        {
            size_t nWin = 0;
            for (auto& inf : infos) nWin = juce::jmax (nWin, inf.env.size());
            std::vector<double> mixPow (nWin, 0.0), leadPow (nWin, 0.0);
            for (auto& inf : infos)
                for (size_t w = 0; w < inf.env.size(); ++w)
                {
                    const double p = std::pow (10.0, inf.env[w] / 10.0);
                    mixPow[w] += p;
                    if (inf.role == roleVocal) leadPow[w] += p;
                }
            std::vector<float> mixDb (nWin), leadDb (nWin);
            for (size_t w = 0; w < nWin; ++w)
            {
                mixDb[w] = (float) (10.0 * std::log10 (mixPow[w] + 1.0e-10));
                leadDb[w] = (float) (10.0 * std::log10 (leadPow[w] + 1.0e-10));
            }
            auto avgActive = [] (const std::vector<float>& v, float floorDb)
            {
                double s = 0.0; int c = 0;
                for (auto x : v) if (x > floorDb) { s += x; ++c; }
                return c > 0 ? (float) (s / c) : -100.0f;
            };
            const float mixAvg = avgActive (mixDb, -60.0f), leadAvg = avgActive (leadDb, -60.0f);
            const bool hasLead = leadAvg > -60.0f;
            // secciones fuertes (coros): ventanas por encima del promedio del mix
            std::vector<bool> loud (nWin, false);
            int loudCount = 0;
            for (size_t w = 0; w < nWin; ++w) { loud[w] = mixDb[w] > mixAvg + 1.5f; if (loud[w]) ++loudCount; }
            auto smooth = [] (std::vector<float> v)
            {
                auto o = v;
                for (size_t k = 0; k < v.size(); ++k)
                {
                    const float a = v[k > 0 ? k - 1 : k], b = v[k], c = v[k + 1 < v.size() ? k + 1 : k];
                    o[k] = (a + 2.0f * b + c) * 0.25f;
                }
                return o;
            };
            auto toPoints = [] (const std::vector<float>& v)
            {
                std::vector<AutoPoint> pts;
                for (size_t k = 0; k < v.size(); ++k)
                {
                    const float x = std::round (v[k] * 2.0f) / 2.0f;          // pasos de 0.5 dB
                    const bool same = ! pts.empty() && std::abs (pts.back().v - x) < 0.01f
                                      && (k + 1 >= v.size() || std::abs (std::round (v[k + 1] * 2.0f) / 2.0f - x) < 0.01f);
                    if (! same) pts.push_back ({ (double) k + 0.5, x });
                }
                return pts;
            };
            int nAuto = 0;
            juce::StringArray autoDone;
            for (auto& inf : infos)
            {
                auto& t = engine.tracks[(size_t) inf.idx];
                if (t.autoVolOn.load() || ! t.autoVol.empty() || inf.env.size() < 4) continue;
                std::vector<float> v (inf.env.size(), 0.0f);
                bool any = false;
                if (inf.role == roleVocal)
                {
                    const float avg = avgActive (inf.env, -50.0f);
                    for (size_t w = 0; w < v.size(); ++w)
                        if (inf.env[w] > -50.0f) { v[w] = juce::jlimit (-3.0f, 3.0f, 0.5f * (avg - inf.env[w])); any = true; }
                    if (any) autoDone.add (t.name + ": nivelado de la voz");
                }
                else if (inf.role == roleBacking)
                {
                    for (size_t w = 0; w < v.size() && w < loud.size(); ++w)
                        if (loud[w] && inf.env[w] > -50.0f) { v[w] = 2.0f; any = true; }
                    if (any && loudCount > 0) autoDone.add (t.name + ": +2 dB en las partes fuertes");
                }
                else if (hasLead && (inf.role == roleOther))
                {
                    for (size_t w = 0; w < v.size() && w < leadDb.size(); ++w)
                        if (leadDb[w] > leadAvg - 10.0f) { v[w] = -1.5f; any = true; }
                    if (any) autoDone.add (t.name + ": -1.5 dB cuando canta la voz");
                }
                if (! any) continue;
                auto pts = toPoints (smooth (v));
                if (pts.size() < 2) continue;
                engine.setAutomation (inf.idx, false, std::move (pts), true);
                ++nAuto;
            }
            if (nAuto > 0)
                summary += juce::String::fromUTF8 (". Automatizaciones: ") + autoDone.joinIntoString ("; ");
            // sugerencias para algo personalizado
            juce::StringArray tips;
            if (loudCount > 0 && loudCount < (int) nWin)
                tips.add (juce::String::fromUTF8 ("hay ") + juce::String (loudCount) + juce::String::fromUTF8 (" s de partes fuertes (coros): puedes subir ah\xc3\xad el volumen del bajo o la bater\xc3\xad" "a"));
            if ((double) nWin >= 20.0)
                tips.add (juce::String::fromUTF8 ("fade-out de 4 a 6 s en los \xc3\xbaltimos segundos"));
            if (hasLead)
                tips.add (juce::String::fromUTF8 ("paneo suave en las armon\xc3\xad" "as o dobles"));
            tips.add (juce::String::fromUTF8 ("filtro de agudos o volumen en la intro"));
            summary += juce::String::fromUTF8 (". Para una automatizaci\xc3\xb3n personalizada, abre el men\xc3\xba del canal > Automatizaci\xc3\xb3n. Ideas: ")
                       + tips.joinIntoString ("; ");
        }
        if (addedFx.isNotEmpty())
            summary += juce::String::fromUTF8 (". Efectos a\xc3\xb1" "adidos: ") + addedFx.dropLastCharacters (2) + juce::String::fromUTF8 (" (los puedes quitar en el mixer)");
    }

    if (master)
    {
        double target = targetLufs;
        juce::String refNote;
        double refBands[BandMeter::bands] {};
        bool useRef = false;
        if (reference != juce::File())
        {
            say (U ("Analizando la canci\xc3\xb3n de referencia..."));
            double refLufs = -100.0;
            if (analyzeReference (reference, refLufs, refBands))
            {
                useRef = true;
                target = juce::jlimit (-20.0, -6.0, refLufs);
                refNote = U ("Referencia: ") + reference.getFileNameWithoutExtension() + " (" + juce::String (refLufs, 1) + " LUFS). ";
            }
            else
                refNote = U ("No pude leer la canci\xc3\xb3n de referencia, uso el objetivo normal. ");
            if (threadShouldExit()) return;
        }
        engine.masterTarget = (float) target;
        engine.masterMakeupDb = 0.0f;
        for (auto& e : engine.masterEq) e = 0.0f;
        engine.masterOn = true;
        juce::String toneNote;
        if (useRef)
        {
            say (U ("Comparando el tono con la referencia..."));
            LoudnessMeter lm0;
            lm0.prepare (sr);
            BandMeter bm;
            bm.prepare (sr);
            engine.renderOffline (-1, true, [&] (const float* l, const float* r, int n)
            {
                if (threadShouldExit()) return false;
                lm0.process (l, r, n);
                bm.process (l, r, n);
                return true;
            });
            if (threadShouldExit()) return;
            if (bm.valid())
            {
                double d[BandMeter::bands], mean = 0.0;
                for (int b = 0; b < BandMeter::bands; ++b) { d[b] = refBands[b] - bm.db (b); mean += d[b]; }
                mean /= BandMeter::bands;                                   // solo importa la forma del tono, no el volumen
                static const char* names[] = { "graves", "medios bajos", "medios", "presencia", "agudos" };
                for (int b = 0; b < BandMeter::bands; ++b)
                {
                    const double g = juce::jlimit (-6.0, 6.0, 0.85 * (d[b] - mean));
                    engine.masterEq[b] = (float) g;
                    if (std::abs (g) >= 0.5) toneNote += juce::String (names[b]) + " " + (g >= 0 ? "+" : "") + juce::String (g, 1) + " dB, ";
                }
                toneNote = toneNote.isEmpty() ? U ("tono ya parecido, sin cambios. ") : U ("Tono: ") + toneNote.dropLastCharacters (2) + ". ";
            }
        }
        double makeup = 0.0, lufs = -100.0;
        float peak = 0.0f;
        for (int pass = 0; pass < 4; ++pass)
        {
            say ("Masterizando (pasada " + juce::String (pass + 1) + ")...");
            LoudnessMeter mm;
            mm.prepare (sr);
            engine.renderOffline (-1, true, [&] (const float* l, const float* r, int n)
            {
                if (threadShouldExit()) return false;
                mm.process (l, r, n);
                return true;
            });
            if (threadShouldExit()) return;
            lufs = mm.integrated();
            peak = mm.peak;
            if (lufs < -90.0 || std::abs (target - lufs) < 0.4)
                break;
            makeup = juce::jlimit (-12.0, 18.0, makeup + (target - lufs));
            engine.masterMakeupDb = (float) makeup;
        }
        summary += juce::String (summary.isEmpty() ? "" : ". ") + refNote + toneNote + "Master: " + juce::String (lufs, 1) + " LUFS (objetivo "
                   + juce::String (target, 1) + "), pico " + juce::String (juce::Decibels::gainToDecibels (peak), 1) + " dBFS";
    }
    report (summary, true);
}

//==============================================================================
// MIDI
int MainComponent::midiTargetTrack() const
{
    if (rollWin != nullptr)
        return rollWin->track;
    int first = -1;
    for (int i = 0; i < engine.getNumTracks(); ++i)
        if (engine.tracks[(size_t) i].isInstrument.load())
        {
            if (engine.tracks[(size_t) i].armed.load()) return i;
            if (first < 0) first = i;
        }
    return first;
}

void MainComponent::importMidi (const juce::File& f)
{
    const int target = midiTargetTrack();
    if (target < 0)
    {
        setStatus (U ("Primero agrega un instrumento (+ Agregar instrumento) para poner las notas del MIDI."));
        return;
    }
    juce::FileInputStream in (f);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        setStatus (U ("No pude leer ese archivo MIDI."));
        return;
    }
    const int tpq = mf.getTimeFormat();
    if (tpq <= 0)
    {
        setStatus (U ("Ese MIDI usa tiempo SMPTE y no lo soporto."));
        return;
    }
    auto nv = engine.getNotes (target);
    int added = 0;
    double tempoBpm = 0.0;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();
        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            auto* ev = seq.getEventPointer (i);
            const auto& m = ev->message;
            if (m.isNoteOn() && ev->noteOffObject != nullptr)
            {
                Note n;
                n.start = m.getTimeStamp() / (double) tpq;
                n.len = juce::jmax (0.0625, (ev->noteOffObject->message.getTimeStamp() - m.getTimeStamp()) / (double) tpq);
                n.pitch = m.getNoteNumber();
                n.vel = juce::jmax (1, (int) m.getVelocity());
                nv.push_back (n);
                ++added;
            }
            else if (m.isTempoMetaEvent() && tempoBpm == 0.0)
                tempoBpm = 60.0 / m.getTempoSecondsPerQuarterNote();
        }
    }
    engine.setNotes (target, std::move (nv));
    if (tempoBpm >= 30.0 && tempoBpm <= 300.0)
    {
        engine.bpm = (double) juce::roundToInt (tempoBpm);
        engine.panic = true;
    }
    syncAll();
    setStatus (juce::String (added) + " notas importadas en " + engine.tracks[(size_t) target].name
               + (tempoBpm > 0.0 ? " (BPM del MIDI: " + juce::String (juce::roundToInt (tempoBpm)) + ")." : "."));
}

void MainComponent::exportMidi()
{
    const int target = midiTargetTrack();
    if (target < 0 || engine.getNotes (target).empty())
    {
        setStatus (U ("No hay notas que exportar (usa un instrumento con notas)."));
        return;
    }
    chooser = std::make_unique<juce::FileChooser> ("Guardar MIDI",
                  juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (engine.tracks[(size_t) target].name + ".mid"), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, target] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        f = f.withFileExtension ("mid");
        const int tpq = 960;
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / juce::jmax (30.0, engine.bpm.load()))));
        for (auto& n : engine.getNotes (target))
        {
            auto on = juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) juce::jlimit (1, 127, n.vel));
            on.setTimeStamp (n.start * tpq);
            auto off = juce::MidiMessage::noteOff (1, n.pitch);
            off.setTimeStamp ((n.start + n.len) * tpq);
            seq.addEvent (on);
            seq.addEvent (off);
        }
        seq.updateMatchedPairs();
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (tpq);
        mf.addTrack (seq);
        f.deleteFile();
        juce::FileOutputStream out (f);
        setStatus (out.openedOk() && mf.writeTo (out) ? "MIDI guardado: " + f.getFileName() : U ("No pude guardar el MIDI."));
    });
}

void MainComponent::importMidiDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Elige un MIDI", juce::File(), "*.mid;*.midi");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f != juce::File()) importMidi (f);
    });
}

void MainComponent::showMidiMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Importar MIDI...");
    m.addItem (2, "Exportar MIDI...");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&midiBtn), [this] (int r)
    {
        if (r == 1)
        {
            chooser = std::make_unique<juce::FileChooser> ("Elige un MIDI", juce::File(), "*.mid;*.midi");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f != juce::File()) importMidi (f);
            });
        }
        else if (r == 2)
            exportMidi();
    });
}

void MainComponent::importAudioAsTrack (const juce::File& f)
{
    if (! engine.addTrack())
    {
        setStatus (U ("Ya tienes el m\xc3\xa1ximo de canales."));
        return;
    }
    const int t = engine.getNumTracks() - 1;
    engine.clearTrack (t);
    auto& tr = engine.tracks[(size_t) t];
    tr.name = f.getFileNameWithoutExtension().substring (0, 14);
    tr.armed = false; tr.solo = false; tr.mute = false;
    const bool ok = engine.importFile (t, f);
    syncStripCount();
    if (t < strips.size()) strips[t]->syncFromTrack();
    setStatus (ok ? "Importado: " + f.getFileName() : U ("No pude leer ") + f.getFileName());
    if (ok) offerDetectedTempo (t);
}

// Detecta el tempo del audio recien importado y propone usarlo en el proyecto
void MainComponent::offerDetectedTempo (int track)
{
    if (track < 0 || track >= engine.getNumTracks()) return;
    juce::AudioBuffer<float> tmp;
    int len = 0;
    if (! engine.getAudioCopy (track, tmp, len) || len <= 0) return;
    const double sr = engine.getSampleRate();
    len = juce::jmin (len, (int) (sr * 120.0));         // con 2 minutos basta
    const double det = dsptools::detectBpm (tmp, len, sr);
    if (det < 50.0 || det > 220.0) { setStatus (U ("No pude detectar el tempo de ese audio.")); return; }
    const double proj = engine.bpm.load();
    if (std::abs (det - proj) < 1.0) return;
    const double alt = det >= 110.0 ? det / 2.0 : det * 2.0;
    auto* aw = new juce::AlertWindow (U ("Tempo detectado"),
                                      U ("Este audio parece estar a ") + juce::String (det, 1) + U (" BPM (el proyecto est\xc3\xa1 a ")
                                          + juce::String (proj, 0) + U (").\n\xc2\xbfQuieres usar ese tempo en el proyecto?"),
                                      juce::MessageBoxIconType::QuestionIcon, this);
    aw->addButton (U ("Usar ") + juce::String (juce::roundToInt (det)) + " BPM", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton (U ("Usar ") + juce::String (juce::roundToInt (alt)) + (det >= 110.0 ? " (mitad)" : " (doble)"), 2);
    aw->addButton ("Mantener", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> sp (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, det, alt] (int r)
    {
        if (sp == nullptr || r == 0) return;
        const int v = juce::jlimit (40, 300, juce::roundToInt (r == 1 ? det : alt));
        sp->engine.bpm = v;
        sp->engine.panic = true;
        sp->bpmLabel.setText (juce::String (v), juce::dontSendNotification);
        sp->setStatus (U ("Tempo del proyecto: ") + juce::String (v) + " BPM");
    }), true);
}

void MainComponent::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& path : files)
    {
        const juce::File f (path);
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".mid" || ext == ".midi")
            importMidi (f);
        else if (ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".aiff" || ext == ".aif" || ext == ".ogg")
            importAudioAsTrack (f);
        else if (ext == ".pillo")
        {
            pluginWindows.clear();
            rollWin.reset();
            const bool ok = engine.loadProject (f);
            if (ok) currentProject = f;
            selTrack = -1;
            syncAll();
            setStatus (ok ? "Proyecto abierto: " + f.getFileName() : U ("No pude abrir ese proyecto."));
        }
    }
}

bool MainComponent::startAutoMix (bool mix, bool master, double target, bool fromChat, const juce::File& reference)
{
    if (autoMixer != nullptr && autoMixer->isThreadRunning())
    {
        setStatus (U ("Ya estoy mezclando, espera un momento."));
        return false;
    }
    jhivi.pushUndo();
    juce::Component::SafePointer<MainComponent> sp (this);
    autoMixer = std::make_unique<AutoMixer> (engine, mix, master, target, [sp, fromChat, mix] (juce::String msg, bool finished)
    {
        juce::MessageManager::callAsync ([sp, msg, finished, fromChat, mix]
        {
            if (sp == nullptr) return;
            if (finished)
            {
                sp->syncAll();
                const auto text = U ("Listo. ") + msg;
                sp->setStatus (text);
                if (fromChat) sp->chat.addLine ("Jhivi", text + U (" (dime \"deshacer\" para volver atr\xc3\xa1s)"));
                else if (mix)
                    juce::NativeMessageBox::showAsync (
                        juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon,
                                                                      U ("Propuesta de mezcla de Jhivi"),
                                                                      msg + U ("\n\n\xc2\xbf" "Dejar la mezcla as\xc3\xad?"),
                                                                      "Dejarla", "Deshacer"),
                        [sp] (int result)
                        {
                            if (sp == nullptr || result == 0) return;
                            sp->jhivi.handle ("deshacer");
                            sp->syncAll();
                            sp->setStatus (U ("Mezcla deshecha."));
                        });
            }
            else
                sp->setStatus (msg);
        });
    });
    autoMixer->setReference (reference);
    autoMixer->startThread();
    return true;
}

static juce::File viewIniFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PilloStudio");
    dir.createDirectory();
    return dir.getChildFile ("view.ini");
}

//==============================================================================
// Vista general de la cancion (playlist)
void SongOverview::timerCallback()
{
    if (! isShowing()) return;
    const int n = engine.getNumTracks();
    bool changed = (int) lanes.size() != n || widthKey != usable || totalSeconds == nullptr || totalKey != totalSeconds();
    for (int i = 0; ! changed && i < n; ++i)
        if (lenKey[(size_t) i] != engine.tracks[(size_t) i].length.load()) changed = true;
    if (changed) rebuild();
    repaint();
}

void SongOverview::rebuild()
{
    const int n = engine.getNumTracks();
    const int w = juce::jmax (1, usable);
    const double total = totalSeconds ? juce::jmax (1.0, totalSeconds()) : 30.0;
    const double sr = engine.getSampleRate();
    lanes.assign ((size_t) n, std::vector<float> ((size_t) w, 0.0f));
    lenKey.assign ((size_t) n, 0);
    widthKey = usable;
    totalKey = total;
    if (sr <= 0.0) return;
    const double perPx = total * sr / (double) w;
    for (int i = 0; i < n; ++i)
    {
        auto& t = engine.tracks[(size_t) i];
        const juce::ScopedTryLock sl (t.lock);
        if (! sl.isLocked()) { lenKey[(size_t) i] = -1; continue; }   // se vuelve a intentar en el siguiente tic
        const int len = t.length.load();
        lenKey[(size_t) i] = len;
        if (len <= 0 || t.clip.getNumChannels() == 0) continue;
        const float* d = t.clip.getReadPointer (0);
        const int limit = juce::jmin (len, t.clip.getNumSamples());
        auto& lane = lanes[(size_t) i];
        for (int x = 0; x < w; ++x)
        {
            const juce::int64 a = (juce::int64) (x * perPx), b = juce::jmin ((juce::int64) limit, (juce::int64) ((x + 1) * perPx));
            if (a >= limit) break;
            const juce::int64 step = juce::jmax ((juce::int64) 1, (b - a) / 32);
            float m = 0.0f;
            for (juce::int64 k = a; k < b; k += step) m = juce::jmax (m, std::abs (d[(size_t) k]));
            lane[(size_t) x] = m;
        }
    }
}

void SongOverview::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xffdcdcdc));
    const auto area = juce::Rectangle<int> (left, 3, juce::jmax (1, usable), getHeight() - 6);
    g.setColour (juce::Colour (0xfff2f2f2));
    g.fillRect (area);
    g.setColour (theme::muted);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (juce::String::fromUTF8 ("CANCI\xc3\x93N"), 4, 0, juce::jmax (0, left - 8), getHeight(), juce::Justification::centredRight);

    const int n = (int) lanes.size();
    if (n > 0)
    {
        const float laneH = (float) area.getHeight() / (float) n;
        for (int i = 0; i < n && i < engine.getNumTracks(); ++i)
        {
            const auto tc = engine.tracks[(size_t) i].colour.load();
            g.setColour ((tc == 0 ? theme::wave : juce::Colour (tc)).withAlpha (engine.tracks[(size_t) i].mute.load() ? 0.3f : 0.9f));
            const float mid = (float) area.getY() + laneH * ((float) i + 0.5f), half = juce::jmax (0.5f, laneH * 0.45f);
            const auto& lane = lanes[(size_t) i];
            for (int x = 0; x < (int) lane.size() && x < area.getWidth(); ++x)
            {
                const float h = juce::jmin (1.0f, lane[(size_t) x]) * half;
                if (h > 0.25f) g.drawVerticalLine (area.getX() + x, mid - h, mid + h);
            }
        }
    }

    const double total = totalSeconds ? juce::jmax (1.0, totalSeconds()) : 30.0;
    if (engine.getSampleRate() > 0.0)
    {
        const float px = (float) area.getX() + (float) (engine.getPositionSeconds() / total) * (float) area.getWidth();
        g.setColour (juce::Colour (0xffd84a3a));
        g.drawVerticalLine ((int) px, (float) area.getY(), (float) area.getBottom());
    }
    if (viewStart && viewSpan)
    {
        const float vx = (float) area.getX() + (float) (viewStart() / total) * (float) area.getWidth();
        const float vw = juce::jmin ((float) area.getRight() - vx, juce::jmax (4.0f, (float) (viewSpan() / total) * (float) area.getWidth()));
        g.setColour (juce::Colour (0x1a000000));
        g.fillRect (vx, (float) area.getY(), vw, (float) area.getHeight());
        g.setColour (theme::text.withAlpha (0.7f));
        g.drawRect (vx, (float) area.getY(), vw, (float) area.getHeight(), 1.5f);
    }
}

void SongOverview::move (const juce::MouseEvent& e)
{
    if (! totalSeconds || ! viewSpan || ! onMove) return;
    const double total = juce::jmax (1.0, totalSeconds());
    const double sec = (double) (e.x - left) / (double) juce::jmax (1, usable) * total;
    onMove (sec - viewSpan() * 0.5);
}

void SongOverview::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (! viewStart || ! viewSpan || ! onMove) return;
    const float d = w.deltaX != 0.0f ? w.deltaX : w.deltaY;     // rueda normal o lateral: moverse a los lados
    onMove (viewStart() - (double) d * viewSpan() * 0.5);
}

void MainComponent::loadViewSettings()
{
    const auto parts = juce::StringArray::fromTokens (viewIniFile().loadFileAsString().trim(), ",", "");
    if (parts.size() >= 3)
    {
        TrackStrip::gridOn = parts[0].getIntValue() != 0;
        TrackStrip::gridFixed = parts[1].getDoubleValue();
        TrackStrip::gridStrong = parts[2].getIntValue() != 0;
    }
    toolbarColour = parts.size() >= 4 ? (juce::uint32) parts[3].getHexValue64() : 0;
    showOverview = parts.size() >= 5 ? parts[4].getIntValue() != 0 : true;
    btnColours.clear();
    juce::StringArray lines;
    lines.addLines (viewIniFile().getSiblingFile ("buttons.ini").loadFileAsString());
    for (auto& l : lines)
        if (l.contains ("="))
            btnColours[l.upToFirstOccurrenceOf ("=", false, false)] = (juce::uint32) l.fromFirstOccurrenceOf ("=", false, false).getHexValue64();
}

void MainComponent::saveViewSettings()
{
    viewIniFile().replaceWithText (juce::String (TrackStrip::gridOn ? 1 : 0) + "," + juce::String (TrackStrip::gridFixed) + ","
                                   + juce::String (TrackStrip::gridStrong ? 1 : 0) + "," + juce::String::toHexString ((juce::int64) toolbarColour)
                                   + "," + juce::String (showOverview ? 1 : 0));
    juce::String t;
    for (auto& kv : btnColours) t << kv.first << "=" << juce::String::toHexString ((juce::int64) kv.second) << "\n";
    viewIniFile().getSiblingFile ("buttons.ini").replaceWithText (t);
}

std::vector<juce::TextButton*> MainComponent::toolbarButtons()
{
    return { &newBtn, &audioBtn, &saveBtn, &openBtn, &exportBtn, &selBtn, &delBtn, &silBtn, &undoBtn, &redoBtn, &editBtn,
             &pluginBtn, &songBtn, &cantaBtn, &mixBtn, &rewindBtn, &playBtn, &stopBtn, &recBtn, &loopBtn, &punchBtn, &metroBtn, &midiBtn, &mixerBtn,
             &voicesBtn, &updBtn, &saveNowBtn, &profileBtn, &viewBtn };
}

void MainComponent::applyToolbarColour()
{
    for (auto* b : toolbarButtons())
    {
        juce::uint32 col = toolbarColour;
        const auto it = btnColours.find (b->getButtonText());
        if (it != btnColours.end()) col = it->second;
        const juce::Colour off = col == 0 ? theme::panelDk : juce::Colour (col);
        const juce::Colour on  = col == 0 ? juce::Colour (0xff444444) : off.darker (0.55f);
        b->setColour (juce::TextButton::buttonColourId, off);
        b->setColour (juce::TextButton::buttonOnColourId, on);
        b->setColour (juce::TextButton::textColourOffId, off.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff1c1c1c) : juce::Colours::white);
        b->setColour (juce::TextButton::textColourOnId, on.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff1c1c1c) : juce::Colours::white);
        b->repaint();
    }
}

namespace
{
    struct ColourPickerBox : public juce::Component, private juce::ChangeListener
    {
        ColourPickerBox (juce::Colour start, std::function<void (juce::Colour)> cb) : onPick (std::move (cb))
        {
            sel.setCurrentColour (start);
            sel.addChangeListener (this);
            addAndMakeVisible (sel);
            setSize (300, 320);
        }
        ~ColourPickerBox() override { sel.removeChangeListener (this); }
        void resized() override { sel.setBounds (getLocalBounds()); }
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (onPick) onPick (sel.getCurrentColour()); }
        juce::ColourSelector sel { juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders };
        std::function<void (juce::Colour)> onPick;
    };
}

void MainComponent::showViewMenu()
{
    juce::PopupMenu m;
    m.addItem (2, U ("Vista general de la canci\xc3\xb3n (encima de la l\xc3\xadnea de tiempo)"), true, showOverview);
    m.addItem (1, U ("Mostrar la rejilla en los canales"), true, TrackStrip::gridOn);
    m.addSeparator();
    m.addSectionHeader (U ("Tama\xc3\xb1o de la rejilla"));
    const double gv = TrackStrip::gridFixed;
    m.addItem (10, U ("Autom\xc3\xa1tico (se afina al acercar con el zoom)"), TrackStrip::gridOn, gv == 0.0);
    m.addItem (11, U ("Grande: compases"), TrackStrip::gridOn, gv == 4.0);
    m.addItem (12, U ("Negras (1/4)"), TrackStrip::gridOn, gv == 1.0);
    m.addItem (13, U ("Corcheas (1/8)"), TrackStrip::gridOn, gv == 0.5);
    m.addItem (14, U ("Semicorcheas (1/16)"), TrackStrip::gridOn, gv == 0.25);
    m.addItem (15, U ("Peque\xc3\xb1" "a: fusas (1/32)"), TrackStrip::gridOn, gv == 0.125);
    m.addSeparator();
    m.addItem (20, U ("Rejilla m\xc3\xa1s visible"), TrackStrip::gridOn, TrackStrip::gridStrong);
    m.addSeparator();
    static const struct { const char* name; juce::uint32 col; } presets[] = {
        { "Gris (como siempre)", 0 }, { "Azul", 0xff4f8ff7 }, { "Celeste", 0xff7fc8f0 }, { "Verde", 0xff5cb85c },
        { "Amarillo", 0xffefd24a }, { "Naranja", 0xfff0924a }, { "Rojo", 0xffe0564e }, { "Rosa", 0xfff08cb4 },
        { "Morado", 0xff9b6fd6 }, { "Negro", 0xff2b2b2b } };
    const int np = (int) (sizeof (presets) / sizeof (presets[0]));
    juce::PopupMenu cm;
    for (int i = 0; i < np; ++i)
        cm.addColouredItem (100 + i, presets[i].name, presets[i].col == 0 ? theme::panelDk : juce::Colour (presets[i].col),
                            true, toolbarColour == presets[i].col);
    cm.addSeparator();
    cm.addItem (130, U ("Elegir otro color..."));
    m.addSubMenu (U ("Color de todos los botones de arriba"), cm);
    const auto btns = toolbarButtons();
    juce::PopupMenu each;
    for (int bi = 0; bi < (int) btns.size(); ++bi)
    {
        juce::PopupMenu one;
        const auto it = btnColours.find (btns[(size_t) bi]->getButtonText());
        const juce::uint32 cur = it != btnColours.end() ? it->second : 0xffffffffu;
        for (int i = 0; i < np; ++i)
            one.addColouredItem (1000 + bi * 20 + i, presets[i].name, presets[i].col == 0 ? theme::panelDk : juce::Colour (presets[i].col),
                                 true, cur == presets[i].col);
        one.addSeparator();
        one.addItem (1000 + bi * 20 + 10, U ("Elegir otro color..."));
        one.addItem (1000 + bi * 20 + 11, U ("Quitar color propio (usa el de todos)"), it != btnColours.end());
        each.addSubMenu (btns[(size_t) bi]->getButtonText(), one, true, nullptr, it != btnColours.end(), 0);
    }
    m.addSubMenu (U ("Color de cada bot\xc3\xb3n..."), each);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&viewBtn), [this, btns, np] (int r)
    {
        if (r == 0) return;
        if (r >= 1000)
        {
            const int bi = (r - 1000) / 20, k = (r - 1000) % 20;
            if (bi >= (int) btns.size()) return;
            auto* bt = btns[(size_t) bi];
            const auto key = bt->getButtonText();
            if (k < np)
                btnColours[key] = presets[k].col;
            else if (k == 11) btnColours.erase (key);
            else if (k == 10)
            {
                juce::Component::SafePointer<MainComponent> sp (this);
                auto box = std::make_unique<ColourPickerBox> (bt->findColour (juce::TextButton::buttonColourId),
                    [sp, key] (juce::Colour col) { if (sp == nullptr) return; sp->btnColours[key] = col.withAlpha ((juce::uint8) 255).getARGB();
                                                   sp->applyToolbarColour(); sp->saveViewSettings(); });
                juce::CallOutBox::launchAsynchronously (std::move (box), bt->getScreenBounds(), nullptr);
                return;
            }
            applyToolbarColour();
            saveViewSettings();
            return;
        }
        if (r >= 100 && r < 130)
        {
            toolbarColour = presets[r - 100].col;
            btnColours.clear();
            applyToolbarColour();
            saveViewSettings();
            return;
        }
        if (r == 130)
        {
            auto box = std::make_unique<ColourPickerBox> (toolbarColour == 0 ? theme::panelDk : juce::Colour (toolbarColour),
                [this] (juce::Colour col) { toolbarColour = col.withAlpha ((juce::uint8) 255).getARGB(); applyToolbarColour(); saveViewSettings(); });
            juce::CallOutBox::launchAsynchronously (std::move (box), viewBtn.getScreenBounds(), nullptr);
            return;
        }
        if (r == 2) { showOverview = ! showOverview; overview.setVisible (showOverview); resized(); saveViewSettings(); return; }
        if (r == 1) TrackStrip::gridOn = ! TrackStrip::gridOn;
        else if (r == 10) TrackStrip::gridFixed = 0.0;
        else if (r == 11) TrackStrip::gridFixed = 4.0;
        else if (r == 12) TrackStrip::gridFixed = 1.0;
        else if (r == 13) TrackStrip::gridFixed = 0.5;
        else if (r == 14) TrackStrip::gridFixed = 0.25;
        else if (r == 15) TrackStrip::gridFixed = 0.125;
        else if (r == 20) TrackStrip::gridStrong = ! TrackStrip::gridStrong;
        saveViewSettings();
        for (auto* s : strips) s->repaint();
    });
}

void MainComponent::showMixMenu()
{
    juce::PopupMenu m;
    m.addItem (1, U ("Mezcla + master autom\xc3\xa1ticos (-14 LUFS)"));
    m.addItem (2, U ("Solo mezcla autom\xc3\xa1tica"));
    juce::PopupMenu tg;
    tg.addItem (11, U ("-16 LUFS (suave, din\xc3\xa1mico)"));
    tg.addItem (12, U ("-14 LUFS (streaming)"));
    tg.addItem (13, U ("-11 LUFS (fuerte)"));
    tg.addItem (14, U ("-9 LUFS (muy fuerte)"));
    m.addSubMenu (U ("Solo master a..."), tg);
    m.addSeparator();
    m.addItem (30, referenceFile.existsAsFile() ? U ("Referencia: ") + referenceFile.getFileName() + U (" (cambiar...)")
                                                : U ("Elegir canci\xc3\xb3n de referencia (ya mezclada y masterizada)..."));
    m.addItem (31, U ("Mezcla + master igualando la referencia"), referenceFile.existsAsFile());
    m.addItem (32, U ("Solo master igualando la referencia"), referenceFile.existsAsFile());
    m.addItem (33, U ("Quitar la referencia"), referenceFile.existsAsFile());
    m.addSeparator();
    m.addItem (20, "Master activado", true, engine.masterOn.load());
    m.addItem (21, "Quitar master");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mixBtn), [this] (int r)
    {
        if (r == 1) startAutoMix (true, true, -14.0, false);
        else if (r == 2) startAutoMix (true, false, -14.0, false);
        else if (r >= 11 && r <= 14)
        {
            static const double t[] = { -16.0, -14.0, -11.0, -9.0 };
            startAutoMix (false, true, t[r - 11], false);
        }
        else if (r == 30)
        {
            chooser = std::make_unique<juce::FileChooser> (U ("Canci\xc3\xb3n de referencia"),
                          referenceFile.existsAsFile() ? referenceFile : juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                          "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (! f.existsAsFile()) return;
                referenceFile = f;
                setStatus (U ("Referencia: ") + f.getFileName() + U (". Ahora elige Mezcla + master igualando la referencia."));
            });
        }
        else if (r == 31) startAutoMix (true, true, -14.0, false, referenceFile);
        else if (r == 32) startAutoMix (false, true, -14.0, false, referenceFile);
        else if (r == 33) { referenceFile = juce::File(); setStatus (U ("Referencia quitada.")); }
        else if (r == 20)
        {
            engine.masterOn = ! engine.masterOn.load();
            setStatus (engine.masterOn.load() ? "Master activado." : "Master desactivado.");
        }
        else if (r == 21)
        {
            engine.masterOn = false;
            engine.masterMakeupDb = 0.0f;
            setStatus ("Master quitado.");
        }
    });
}

//==============================================================================
void TimeRuler::seek (const juce::MouseEvent& e)
{
    const double f = juce::jlimit (0.0, 1.0, (double) (e.x - left) / (double) juce::jmax (1, usable));
    if (onSeek) onSeek (viewStart + f * viewSeconds);
}

void TimeRuler::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRect (getLocalBounds());
    g.setColour (theme::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    if (viewSeconds <= 0.0 || usable <= 0)
        return;

    const double pxPerSec = (double) usable / viewSeconds;
    double step = 60.0;
    for (double s : { 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0 })
        if (s * pxPerSec >= 70.0) { step = s; break; }

    g.setFont (juce::FontOptions (12.0f));
    for (double s = std::floor (viewStart / step) * step; s <= viewStart + viewSeconds + 0.001; s += step)
    {
        const int x = left + (int) ((s - viewStart) * pxPerSec);
        if (x < left - 60 || x > left + usable) continue;
        g.setColour (theme::muted);
        g.drawVerticalLine (x, (float) getHeight() - 10.0f, (float) getHeight() - 1.0f);
        const int m = (int) (s / 60.0);
        g.drawText (step < 1.0 ? juce::String::formatted ("%d:%05.2f", m, s - m * 60.0) : juce::String::formatted ("%d:%02d", m, (int) (s - m * 60.0)),
                    x + 3, 0, 60, getHeight() - 8, juce::Justification::centredLeft);
        // marcas menores
        for (int k = 1; k < 5; ++k)
        {
            const int xm = x + (int) (k * step * pxPerSec / 5.0);
            if (xm < left + usable)
                g.drawVerticalLine (xm, (float) getHeight() - 5.0f, (float) getHeight() - 1.0f);
        }
    }

    // bucle / tramo de pinchado
    if (engine.hasLoopRange())
    {
        const double sr = juce::jmax (1.0, engine.getSampleRate());
        const double a = (double) engine.loopA.load() / sr, b = (double) engine.loopB.load() / sr;
        const int x1 = juce::jmax (left, left + (int) ((a - viewStart) * pxPerSec));
        const int x2 = juce::jmin (left + usable, left + (int) ((b - viewStart) * pxPerSec));
        if (x2 > x1)
        {
            const bool on = engine.loopOn.load() || engine.punchOn.load();
            const auto c = engine.punchOn.load() && ! engine.loopOn.load() ? juce::Colour (0xffd32f2f) : juce::Colour (0xff2e7d5b);
            g.setColour (on ? c.withAlpha (0.28f) : juce::Colour (0x22000000));
            g.fillRect (x1, 0, x2 - x1, getHeight() / 2);
            g.setColour (on ? c : theme::muted);
            g.fillRect (x1, 0, 2, getHeight() / 2);
            g.fillRect (x2 - 2, 0, 2, getHeight() / 2);
        }
    }

    const int px = left + (int) ((engine.getPositionSeconds() - viewStart) * pxPerSec);
    if (px >= left && px <= left + usable)
    {
        g.setColour (theme::strong);
        g.fillRect (px - 1, 0, 2, getHeight());
        juce::Path tri;
        tri.addTriangle ((float) px - 5.0f, 0.0f, (float) px + 5.0f, 0.0f, (float) px, 8.0f);
        g.fillPath (tri);
    }
}

void PluginScanner::run()
{
    const auto deadMans = engine.getPluginDataDir().getChildFile ("scan_dead.txt");
    for (auto* fmt : engine.pluginFormats.getFormats())
    {
        if (fmt->getName() != "VST3")
            continue;
        juce::PluginDirectoryScanner sc (engine.knownPlugins, *fmt, fmt->getDefaultLocationsToSearch(),
                                         true, deadMans);
        juce::String name;
        while (! threadShouldExit() && sc.scanNextFile (true, name))
            report ("Buscando plugins: " + name, false);
    }
    engine.saveKnownPlugins();
    report ({}, true);
}

//==============================================================================
MainComponent::MainComponent()
{
    logo   = juce::ImageFileFormat::loadFrom (BinaryData::pillo_png,  (size_t) BinaryData::pillo_pngSize);
    avatar = juce::ImageFileFormat::loadFrom (BinaryData::jhivi_png, (size_t) BinaryData::jhivi_pngSize);
    bubble.setAvatar (avatar);

    const auto err = engine.init();

    // Lista de canales con scroll
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    content.paintOver = [this] (juce::Graphics& g) { paintPlayhead (g); };
    addAndMakeVisible (viewport);
    addAndMakeVisible (ruler);
    ruler.onSeek = [this] (double sec) { engine.setPositionFraction (sec); };
    ruler.onWheel = [this] (double a, const juce::MouseWheelDetails& w, const juce::ModifierKeys& m)
    {
        if (m.isShiftDown() || w.deltaX != 0.0f) return handleWheel (a, w, m);
        setZoom (zoom * (w.deltaY > 0 ? 1.25 : 0.8), a);
        return true;
    };
    ruler.onFit = [this] { setZoom (1.0, 0.0); };
    addChildComponent (overview);
    overview.totalSeconds = [this] { return viewSeconds(); };
    overview.viewStart = [this] { return viewStart; };
    overview.viewSpan = [this] { return viewSeconds() / zoom; };
    overview.onMove = [this] (double start) { viewStart = start; clampView(); };
    overview.setTooltip (U ("Toda la canci\xc3\xb3n: haz clic o arrastra para ir a esa parte; la rueda del rat\xc3\xb3n te mueve a los lados"));
    viewport.onBarWheel = [this] (float dy) { zoomRows (dy); };
    vZoomBox.onZoom = [this] (float dy) { zoomRows (dy); };
    vZoomBox.setTooltip (U ("Zoom vertical: rueda del rat\xc3\xb3n aqu\xc3\xad (o arrastra arriba y abajo)"));
    addAndMakeVisible (vZoomBox);
    hBar.setAutoHide (false);
    hBar.addListener (this);
    addChildComponent (hBar);

    addTrackBtn.onClick = [this]
    {
        if (engine.addTrack())
        {
            syncStripCount();
            viewport.setViewPosition (0, content.getHeight());
            setStatus (U ("Canal agregado. Doble clic en su nombre para cambiarlo."));
        }
        else
            setStatus (U ("Ya tienes el m\xc3\xa1ximo de canales."));
    };
    content.addAndMakeVisible (addTrackBtn);
    addInstBtn.onClick = [this] { addInstrumentTrack(); };
    content.addAndMakeVisible (addInstBtn);
    syncStripCount();

    for (auto* b : { &rewindBtn, &playBtn, &stopBtn, &recBtn, &metroBtn, &audioBtn, &saveBtn, &openBtn,
                     &exportBtn, &pluginBtn, &songBtn, &cantaBtn, &midiBtn, &mixerBtn, &voicesBtn, &mixBtn, &selBtn, &delBtn, &silBtn, &undoBtn, &redoBtn, &editBtn, &newBtn, &updBtn, &saveNowBtn, &profileBtn, &viewBtn })
        addAndMakeVisible (b);

    rewindBtn.onClick = [this] { engine.rewind(); };
    playBtn.onClick   = [this] { engine.play(); };
    stopBtn.onClick   = [this] { engine.stop(); };
    recBtn.onClick    = [this] { toggleRecord(); };
    metroBtn.setClickingTogglesState (true);
    metroBtn.onClick  = [this] { engine.metronome = metroBtn.getToggleState(); };
    for (auto* b : { &loopBtn, &punchBtn }) b->setClickingTogglesState (true);
    loopBtn.setTooltip (U ("Repite un tramo. M\xc3\xa1rcalo con Shift+arrastrar en la regla del tiempo. Al grabar con bucle, cada vuelta es una toma."));
    punchBtn.setTooltip (U ("Pinchar: al grabar solo se graba dentro del tramo marcado en la regla."));
    auto ensureRange = [this]
    {
        if (engine.hasLoopRange()) return;
        if (selTrack >= 0 && selB > selA) engine.setLoop (selA, selB);       // el tramo seleccionado
        else
        {
            const double bar = 4.0 * 60.0 / juce::jmax (30.0, engine.bpm.load());
            const double a = engine.getPositionSeconds();
            engine.setLoop (a, a + 2.0 * bar);                                // 2 compases desde el cursor
        }
    };
    loopBtn.onClick = [this, ensureRange]
    {
        if (loopBtn.getToggleState()) ensureRange();
        engine.loopOn = loopBtn.getToggleState();
        ruler.repaint();
        setStatus (engine.loopOn.load() ? U ("Bucle activado. Graba y cada vuelta ser\xc3\xa1 una toma (clic derecho en el clip para elegirla).") : U ("Bucle desactivado."));
    };
    punchBtn.onClick = [this, ensureRange]
    {
        if (punchBtn.getToggleState()) ensureRange();
        engine.punchOn = punchBtn.getToggleState();
        ruler.repaint();
        setStatus (engine.punchOn.load() ? U ("Pinchar activado: solo se graba dentro del tramo marcado.") : U ("Pinchar desactivado."));
    };
    ruler.onLoopChanged = [this] { if (! engine.loopOn.load() && ! engine.punchOn.load()) { engine.loopOn = true; loopBtn.setToggleState (true, juce::dontSendNotification); } };
    exportBtn.onClick = [this] { exportMix(); };
    audioBtn.onClick  = [this] { showAudioSettings(); };
    pluginBtn.onClick = [this] { scanPlugins(); };
    songBtn.onClick   = [this] { openSongPanel(); };
    cantaBtn.onClick  = [this] { openCanta(); };
    midiBtn.onClick   = [this] { showMidiMenu(); };
    mixerBtn.onClick  = [this] { openMixer(); };
    voicesBtn.onClick = [this] { openVoices(); };
    updBtn.onClick    = [this] { showUpdateMenu(); };
    saveNowBtn.onClick = [this] { saveChangesNow(); };
    addChildComponent (profilePic);
    profileBtn.onClick = [this] { showProfileMenu(); };
    viewBtn.onClick = [this] { showViewMenu(); };
    viewBtn.setTooltip (U ("Vista: rejilla del tempo en los canales y su tama\xc3\xb1o"));
    loadViewSettings();
    applyToolbarColour();
    updateProfileButton();
    {
        juce::Component::SafePointer<MainComponent> sp (this);
        juce::Timer::callAfterDelay (7000, [sp] { if (sp != nullptr) sp->checkUpdates (false); });
    }
    mixBtn.onClick    = [this] { showMixMenu(); };
    saveBtn.onClick   = [this] { saveProject(); };
    openBtn.onClick   = [this] { openProject(); };
    recBtn.setClickingTogglesState (false);
    playBtn.setClickingTogglesState (false);

    selBtn.setClickingTogglesState (true);
    selBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff555555));
    selBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    applyToolbarColour();
    selBtn.setTooltip (U ("Activado: arrastra sobre una onda para seleccionar un tramo. Apagado: arrastrar mueve el audio"));
    selBtn.onClick = [this]
    {
        TrackStrip::selectMode = selBtn.getToggleState();
        setStatus (selBtn.getToggleState() ? U ("Seleccionar tramo activado: arrastra sobre una onda para marcar un tramo.")
                                           : U ("Seleccionar tramo apagado: arrastrar mueve el audio."));
    };
    delBtn.onClick = [this]
    {
        juce::int64 a, b;
        if (! selectionRange (a, b)) { setStatus (U ("Arrastra sobre una onda para seleccionar un tramo.")); return; }
        if (engine.deleteRange (selTrack, a, b)) { lastEdited = selTrack; setStatus (U ("Tramo borrado (puedes deshacerlo).")); }
        selTrack = -1;
        for (auto* s : strips) { s->setSelection (false, 0, 0); s->setSelectedTrack (false); }
    };
    silBtn.onClick = [this]
    {
        juce::int64 a, b;
        if (! selectionRange (a, b)) { setStatus (U ("Arrastra sobre una onda para seleccionar un tramo.")); return; }
        if (engine.silenceRange (selTrack, a, b)) { lastEdited = selTrack; setStatus (U ("Tramo silenciado (puedes deshacerlo).")); }
    };
    redoBtn.onClick = [this]
    {
        const int t = lastEdited >= 0 ? lastEdited : selTrack;
        if (t >= 0 && engine.redoAudio (t)) setStatus (U ("Edici\xc3\xb3n de audio rehecha."));
        else setStatus (U ("No hay nada que rehacer."));
    };
    editBtn.onClick = [this] { showEditMenu(); };
    newBtn.onClick = [this] { showTemplateMenu(); };
    undoBtn.onClick = [this]
    {
        if (lastEdited >= 0 && engine.undoAudio (lastEdited)) setStatus (U ("Edici\xc3\xb3n de audio deshecha."));
        else setStatus (U ("No hay ninguna edici\xc3\xb3n de audio que deshacer."));
    };

    timeLabel.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::bold)));
    timeLabel.setText ("00:00.0", juce::dontSendNotification);

    bpmCaption.setText ("BPM", juce::dontSendNotification);
    bpmCaption.setColour (juce::Label::textColourId, theme::muted);
    bpmLabel.setText ("120", juce::dontSendNotification);
    bpmLabel.setEditable (true);
    bpmLabel.setColour (juce::Label::outlineColourId, theme::line);
    bpmLabel.setJustificationType (juce::Justification::centred);
    bpmDownBtn.setTooltip ("Bajar BPM (Mayus: 5)");
    bpmUpBtn.setTooltip ("Subir BPM (Mayus: 5)");
    bpmDownBtn.onClick = [this] { nudgeBpm (-1); };
    bpmUpBtn.onClick   = [this] { nudgeBpm (+1); };
    addAndMakeVisible (bpmDownBtn);
    addAndMakeVisible (bpmUpBtn);
    bpmLabel.onTextChange = [this]
    {
        const int v = juce::jlimit (40, 300, bpmLabel.getText().getIntValue());
        engine.bpm = v;
        engine.panic = true;
        bpmLabel.setText (juce::String (v), juce::dontSendNotification);
    };

    inLabel.setText ("Entrada", juce::dontSendNotification);
    inLabel.setColour (juce::Label::textColourId, theme::muted);
    inGainSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    inGainSlider.setRange (-24.0, 12.0, 0.5);
    inGainSlider.setValue (0.0, juce::dontSendNotification);
    inGainSlider.setTextValueSuffix (" dB");
    inGainSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
    inGainSlider.setDoubleClickReturnValue (true, 0.0);
    inGainSlider.onValueChange = [this] { engine.inputGainDb = (float) inGainSlider.getValue(); };
    addAndMakeVisible (inLabel);
    addAndMakeVisible (inGainSlider);

    statusLabel.setColour (juce::Label::textColourId, theme::muted);
    setStatus (err.isEmpty() ? U ("Listo. Doble clic en Jhivi para hablar con \xc3\xa9l.") : "Audio: " + err);
    for (auto* l : { &timeLabel, &bpmCaption, &bpmLabel, &statusLabel })
        addAndMakeVisible (l);

    // Jhivi flotante y su ventana de dialogo
    addAndMakeVisible (bubble);
    addChildComponent (chat);
    chat.setSize (340, 440);
    chat.onSend  = [this] (const juce::String& t) { sendChat (t); };
    chat.onClose = [this] { if (engine.isDictating()) { engine.stopDictation(); chat.setMicState (0); } chat.setVisible (false); };
    chat.onMic   = [this] { toggleDictation(); };
    chat.addLine ("Jhivi", U ("\xc2\xa1Hola! Soy Jhivi, tu asistente. Prueba: \"haz una mezcla r\xc3\xa1pida\", \"sube la voz\", \"agrega un canal\" o \"graba\"."));
    bubble.onDoubleClick = [this] { toggleChat(); };
    bubble.onMoved = [this] (bool finished)
    {
        positionChat();
        if (finished) saveBubblePosition();
    };

    jhivi.onGenerate = [this] (const juce::String& style, double secs)
    {
        SongRequest r;
        r.style = style;
        r.duration = secs;
        if (! startGeneration (r, true))
            return juce::String::fromUTF8 ("Ya estoy generando otra canci\xc3\xb3n, espera a que termine.");
        return juce::String::fromUTF8 ("Voy. Estoy generando \"") + style
               + juce::String::fromUTF8 ("\" (" ) + juce::String ((int) secs)
               + juce::String::fromUTF8 (" s). Tarda unos minutos, m\xc3\xa1s la primera vez porque enciendo el servidor de IA. Cuando termine la pongo en un canal nuevo y te aviso.");
    };
    jhivi.onConvertVoice = [this] (int t)
    {
        if (! startVoiceConversion (t, true))
            return juce::String::fromUTF8 ("No puedo cambiar la voz ahora: el canal no tiene audio o hay otra tarea de IA en curso.");
        return juce::String::fromUTF8 ("Voy. Cambio la voz con la voz activa del m\xc3\xb3" "dulo de voces. Tarda unos minutos.");
    };
    jhivi.onHarmonies = [this] (int t, std::vector<int> semis)
    {
        if (! startHarmonies (t, std::move (semis)))
            return juce::String::fromUTF8 ("No puedo crear las armon\xc3\xad" "as: el canal no tiene audio, es un instrumento o no quedan canales.");
        return juce::String::fromUTF8 ("Voy. Creo las armon\xc3\xad" "as de \"") + engine.tracks[(size_t) t].name
               + juce::String::fromUTF8 ("\" en canales nuevos; en unos segundos aparecen en la playlist.");
    };
    jhivi.onOpenRoll = [this] (int t)
    {
        if (! engine.tracks[(size_t) t].isInstrument.load())
            return juce::String::fromUTF8 ("Ese canal es de audio. Usa FX > Audio a MIDI para sacarle las notas.");
        openRoll (t);
        return juce::String::fromUTF8 ("Abr\xc3\xad el piano roll de \"") + engine.tracks[(size_t) t].name + "\".";
    };
    jhivi.onToMidi = [this] (int t)
    {
        if (! startAudioToMidi (t, true))
            return juce::String::fromUTF8 ("Ese canal no tiene audio (o es un instrumento), as\xc3\xad que no puedo sacarle las notas.");
        return juce::String::fromUTF8 ("Voy. Saco las notas de \"") + engine.tracks[(size_t) t].name
               + juce::String::fromUTF8 ("\" y las abro en el piano roll.");
    };
    jhivi.onSeparate = [this] (int t)
    {
        if (! startSeparation (t, true))
            return juce::String::fromUTF8 ("No puedo separar ahora: ya hay una tarea de IA en curso o el canal no tiene audio.");
        return juce::String::fromUTF8 ("Voy. Separo \"") + engine.tracks[(size_t) t].name
               + juce::String::fromUTF8 ("\" en voz, bater\xc3\xad" "a, bajo y otros. Tarda uno o dos minutos; te aviso al terminar.");
    };
    jhivi.onAutoMix = [this] (bool mix, bool master, double target)
    {
        if (! startAutoMix (mix, master, target, true))
            return juce::String::fromUTF8 ("Ya estoy mezclando, espera un momento.");
        return juce::String::fromUTF8 (mix ? "Voy. Analizo cada canal, equilibro los niveles y luego masterizo" : "Voy. Masterizo")
               + juce::String (master ? juce::String::fromUTF8 (" a ") + juce::String ((int) target) + " LUFS" : juce::String())
               + juce::String::fromUTF8 (". Tarda un poco; te aviso al terminar.");
    };
    jhivi.onMelody = [this] (int rootPc, bool minor, int bars, bool withChords)
    {
        const int need = withChords ? 2 : 1;
        if (engine.getNumTracks() + need > Engine::maxTracks)
            return juce::String::fromUTF8 ("No me quedan canales libres para la melod\xc3\xad" "a. Borra alguno y vuelve a pedirmela.");
        const int seed = (int) (juce::Time::currentTimeMillis() & 0x7fffffff);
        auto addMidi = [this] (const juce::String& nm, std::vector<Note> notes)
        {
            if (! engine.addTrack()) return -1;
            const int t = engine.getNumTracks() - 1;
            engine.clearTrack (t);
            auto& tr = engine.tracks[(size_t) t];
            tr.name = nm; tr.armed = false; tr.solo = false; tr.mute = false;
            tr.isInstrument = true;
            engine.setNotes (t, std::move (notes));
            return t;
        };
        const int mt = addMidi (U ("Melod\xc3\xad" "a ") + dsptools::rootName (rootPc) + (minor ? " m" : ""), composer::melody (rootPc, minor, bars, seed));
        if (withChords) addMidi (U ("Acordes ") + dsptools::rootName (rootPc) + (minor ? " m" : ""), composer::chords (rootPc, minor, bars));
        syncStripCount();
        syncAll();
        if (mt >= 0) openRoll (mt);
        return U ("Hecho: melod\xc3\xad" "a en ") + dsptools::rootName (rootPc) + (minor ? " menor" : " mayor") + " (" + juce::String (bars)
               + U (" compases)") + (withChords ? U (" con sus acordes") : juce::String())
               + U (". Son canales MIDI: carga un instrumento en cada uno (FX > Cargar instrumento) para o\xc3\xadrlos. "
                    "P\xc3\xad" "deme otra si no te convence.");
    };
    jhivi.onLyrics = [this] (const juce::String& style, const juce::String& lyrics)
    {
        openSongPanel();
        if (songWin != nullptr) songWin->panel->setFields (style, lyrics);
        return U ("Puse la letra en el panel \"Generar canci\xc3\xb3n\". Rev\xc3\xadsala, ajusta el estilo y pulsa Generar. "
                  "Despu\xc3\xa9s puedes cambiar la voz con el bot\xc3\xb3n Voces.");
    };
    jhivi.onChanged     = [this] { syncAll(); };
    jhivi.onStartRecord = [this] { engine.startRecording(); syncAll(); };

    setSize (1200, 760);

    // posicion de Jhivi: la ultima guardada o abajo a la derecha
    bubble.setTopLeftPosition (getWidth() - bubble.getWidth() - 24, getHeight() - bubble.getHeight() - 24);
    const auto cfg = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                         .getChildFile ("PilloStudio").getChildFile ("ui.ini");
    if (cfg.existsAsFile())
    {
        auto parts = juce::StringArray::fromTokens (cfg.loadFileAsString().trim(), ",", "");
        if (parts.size() == 2)
            bubble.setTopLeftPosition (juce::jlimit (0, getWidth() - bubble.getWidth(), parts[0].getIntValue()),
                                       juce::jlimit (0, getHeight() - bubble.getHeight(), parts[1].getIntValue()));
    }

    noFocus (*this);
    startTimerHz (60);
}

MainComponent::~MainComponent()
{
    stopTimer();
    scanner.reset();
    rollWin.reset();
    songWin.reset();
    autoMixer.reset();
    voiceWin.reset();
    voiceStudio = nullptr;
    autoWin.reset();
    mixerWin.reset();
    pluginWindows.clear();
}

void MainComponent::scanPlugins()
{
    if (scanner != nullptr && scanner->isThreadRunning())
    {
        setStatus (U ("Ya estoy buscando plugins..."));
        return;
    }
    setStatus (U ("Buscando plugins VST3..."));
    juce::Component::SafePointer<MainComponent> sp (this);
    scanner = std::make_unique<PluginScanner> (engine, [sp] (juce::String msg, bool finished)
    {
        juce::MessageManager::callAsync ([sp, msg, finished]
        {
            if (sp == nullptr) return;
            if (finished)
            {
                int n = 0;
                for (auto& d : sp->engine.knownPlugins.getTypes())
                    if (! d.isInstrument) ++n;
                sp->setStatus (juce::String (n) + " efectos VST3 disponibles.");
            }
            else
                sp->setStatus (msg);
        });
    });
    scanner->startThread();
}

void MainComponent::closeWindowsFor (juce::AudioPluginInstance* p)
{
    for (int i = pluginWindows.size(); --i >= 0;)
        if (pluginWindows[i]->plugin == p)
            pluginWindows.remove (i);
}

void MainComponent::openEditor (int track, int slot)
{
    auto* p = engine.getInsert (track, slot);
    if (p == nullptr)
        return;
    for (auto* w : pluginWindows)
        if (w->plugin == p)
        {
            w->toFront (true);
            return;
        }
    auto* w = new PluginWindow (*p, engine.tracks[(size_t) track].name + " - " + p->getName(),
                                [this] (PluginWindow* closing)
    {
        juce::MessageManager::callAsync ([this, closing] { pluginWindows.removeObject (closing); });
    });
    pluginWindows.add (w);
}

void MainComponent::openInstrumentWindow (int track)
{
    auto* ip = engine.getInstrument (track);
    if (ip == nullptr)
        return;
    for (auto* w : pluginWindows)
        if (w->plugin == ip) { w->toFront (true); return; }
    pluginWindows.add (new PluginWindow (*ip, engine.tracks[(size_t) track].name + " - " + ip->getName(),
                                         [this] (PluginWindow* closing)
    {
        juce::MessageManager::callAsync ([this, closing] { pluginWindows.removeObject (closing); });
    }));
}

// Elige un efecto VST3 y lo pone en el primer hueco libre de la pista
void MainComponent::pickEffect (int track, juce::Component* anchor)
{
    auto types = engine.pluginTypes();
    juce::Array<juce::PluginDescription> fx;
    for (auto& d : types)
        if (! d.isInstrument)
            fx.add (d);

    if (fx.isEmpty())
    {
        setStatus (U ("No hay plugins en la lista. Pulsa \"Plugins VST3\" para buscarlos."));
        return;
    }
    int freeSlot = -1;
    for (int s = 0; s < Track::maxInserts && freeSlot < 0; ++s)
        if (engine.getInsert (track, s) == nullptr) freeSlot = s;
    if (freeSlot < 0)
    {
        setStatus (U ("Este canal ya tiene el m\xc3\xa1ximo de plugins."));
        return;
    }

    juce::PopupMenu menu;
    for (int k = 0; k < fx.size() && k < 900; ++k)
        menu.addItem (1 + k, fx[k].name + "  (" + fx[k].manufacturerName + ")");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this, track, fx, freeSlot] (int r)
    {
        if (r <= 0 || r > fx.size()) return;
        const auto& d = fx[r - 1];
        setStatus ("Cargando " + d.name + "...");
        const auto err = engine.setInsert (track, freeSlot, d);
        if (err.isNotEmpty()) { setStatus ("No pude cargar el plugin: " + err); return; }
        if (track < strips.size()) strips[track]->syncFromTrack();
        setStatus (d.name + " cargado en " + engine.tracks[(size_t) track].name + ".");
        openEditor (track, freeSlot);
    });
}

void MainComponent::openMixer()
{
    if (mixerWin == nullptr)
    {
        mixerWin = std::make_unique<MixerWindow>();
        mixerWin->init (engine);
        auto* p = mixerWin->panel;
        p->onTrackChanged   = [this] (int t) { if (t < strips.size()) strips[t]->syncFromTrack(); };
        p->onAddFx          = [this] (int t, juce::Component* a) { pickEffect (t, a); };
        p->onOpenInsert     = [this] (int t, int s) { openEditor (t, s); };
        p->onRemoveInsert   = [this] (int t, int s)
        {
            closeWindowsFor (engine.getInsert (t, s));
            engine.removeInsert (t, s);
            if (t < strips.size()) strips[t]->syncFromTrack();
            setStatus (U ("Plugin quitado."));
        };
        p->onOpenInstrument = [this] (int t) { openInstrumentWindow (t); };
        p->onOpenRoll       = [this] (int t) { openRoll (t); };
        p->onAutoMix        = [this] { startAutoMix (true, true, -14.0, false); };
        p->onTemplates      = [this] (juce::Component* c) { showMixTemplateMenu (c); };
        p->onNewBus         = [this] (int t, int sl) { createReverbBus (t, sl); };
    }
    mixerWin->setVisible (true);
    mixerWin->toFront (true);
}

// Crea un canal "Bus Reverb" con Pillo Reverb al 100 % y le envia el canal 'from'
void MainComponent::createReverbBus (int from, int slot)
{
    if (! engine.addTrack())
    {
        setStatus (U ("No caben m\xc3\xa1s canales."));
        return;
    }
    const int bus = engine.getNumTracks() - 1;
    int nBus = 1;
    for (int j = 0; j < bus; ++j) if (engine.tracks[(size_t) j].name.startsWith ("Bus Reverb")) ++nBus;
    engine.tracks[(size_t) bus].name = nBus == 1 ? juce::String ("Bus Reverb") : "Bus Reverb " + juce::String (nBus);
    for (auto& d : builtin::descriptions())
        if (d.fileOrIdentifier == "pillo:reverb")
        {
            if (engine.setInsert (bus, 0, d).isEmpty())
                if (auto* b = dynamic_cast<builtin::Base*> (engine.getInsert (bus, 0)))
                    b->setParam ("mix", 100.0f);              // en un bus la reverb va entera: el canal seco sigue sonando aparte
            break;
        }
    engine.setSend (from, slot, bus, -12.0f, false);
    syncStripCount();
    if (bus < strips.size()) strips[bus]->syncFromTrack();
    setStatus (U ("Bus de reverb creado: ") + engine.tracks[(size_t) from].name + U (" le env\xc3\xad" "a a -12 dB. Puedes enviarle m\xc3\xa1s canales."));
}

void MainComponent::openSongPanel()
{
    if (songWin == nullptr)
    {
        songWin = std::make_unique<SongWindow>();
        songWin->panel->onGenerate = [this] (const SongRequest& r) { startGeneration (r, false); };
        songWin->panel->onWriteLyrics = [this] (const juce::String& idea, bool instr, std::function<void (juce::String, juce::String, juce::String, juce::String)> cb)
        { writeSongWithJhivi (idea, instr, std::move (cb)); };
        songWin->panel->onAddToProject = [this] (const songui::SongItem& it)
        { addSongToProject (it.file, it.title + (it.version.isNotEmpty() ? " " + it.version : juce::String()), it.sep, it.voice, it.profile, false, it.voiceId); };
    }
    songWin->panel->setProfiles (listProfiles(), activeProfileName());
    {
        VoiceLibrary lib;                                   // voces entrenadas y de muestra del modulo de Voces
        juce::StringArray names, ids;
        for (auto& v : lib.voices)
        {
            names.add (v.name + (v.kind == "trained" ? U ("  (entrenada)") : juce::String()));
            ids.add (v.id);
        }
        songWin->panel->setVoices (names, ids);
    }
    songWin->setVisible (true);
    songWin->toFront (true);
}

bool MainComponent::startGeneration (const SongRequest& req, bool fromChat)
{
    if (songClient.isBusy())
    {
        setStatus (U ("Ya estoy generando una canci\xc3\xb3n. Espera a que termine."));
        if (songWin != nullptr) songWin->panel->setStatus (U ("Ya hay una generaci\xc3\xb3n en curso."));
        return false;
    }
    if (songWin != nullptr) songWin->panel->setBusy (true);
    setStatus ("Generando: " + req.style);

    juce::Component::SafePointer<MainComponent> sp (this);
    const auto trackName = req.title.isNotEmpty() ? req.title.substring (0, 24) : "IA: " + req.style.substring (0, 14);
    const bool toLibrary = ! fromChat && songWin != nullptr;     // desde la ventana: van a "Tus canciones"

    songClient.generate (req,
        [sp] (juce::String msg)
        {
            if (sp == nullptr) return;
            sp->setStatus (msg);
            if (sp->songWin != nullptr) sp->songWin->panel->setStatus (msg);
        },
        [sp, fromChat, trackName, toLibrary, req] (juce::Array<juce::File> files, juce::String err)
        {
            if (sp == nullptr) return;
            if (sp->songWin != nullptr) sp->songWin->panel->setBusy (false);
            if (err.isNotEmpty() || files.isEmpty())
            {
                const auto m = U ("No pude generar la canci\xc3\xb3n: ") + err;
                sp->setStatus (m);
                if (sp->songWin != nullptr) sp->songWin->panel->setStatus (m);
                if (fromChat) sp->chat.addLine ("Jhivi", m);
                return;
            }
            if (toLibrary && sp->songWin != nullptr)
            {
                sp->songWin->panel->addResults (req, files);
                const auto m = files.size() > 1 ? U ("Listo: 2 versiones nuevas en \"Tus canciones\". Esc\xc3\xbatalas y a\xc3\xb1" "ade la que m\xc3\xa1s te guste al proyecto.")
                                                : U ("Listo: canci\xc3\xb3n nueva en \"Tus canciones\".");
                sp->songWin->panel->setStatus (m);
                sp->setStatus (m);
                return;
            }
            sp->addSongToProject (files[0], trackName, req.autoSeparate, req.autoVoice, req.profile, fromChat, req.voiceId);
        });
    return true;
}

// Pone una cancion generada en un canal nuevo (y, si se pidio, separa y cambia la voz)
void MainComponent::addSongToProject (const juce::File& file, const juce::String& trackName, bool doSep, bool doVoice, const juce::String& profile, bool fromChat, const juce::String& voiceId)
{
    juce::Component::SafePointer<MainComponent> sp (this);
    auto finishMsg = [sp, fromChat] (const juce::String& m)
    {
        sp->setStatus (m);
        if (sp->songWin != nullptr) sp->songWin->panel->setStatus (m);
        if (fromChat) sp->chat.addLine ("Jhivi", m);
    };
    auto& eng = engine;
    if (! eng.addTrack())
    {
        finishMsg (U ("La canci\xc3\xb3n est\xc3\xa1 lista pero no quedan canales libres. Archivo: ") + file.getFullPathName());
        return;
    }
    const int t = eng.getNumTracks() - 1;
    eng.clearTrack (t);
    auto& tr = eng.tracks[(size_t) t];
    tr.name = trackName;
    tr.armed = false; tr.solo = false; tr.mute = false;
    const bool ok = eng.importFile (t, file);
    syncStripCount();
    if (t < strips.size()) strips[t]->syncFromTrack();
    finishMsg (ok ? U ("Listo, la canci\xc3\xb3n est\xc3\xa1 en el canal \"") + trackName + U ("\". Dale a Play.")
                  : U ("Se gener\xc3\xb3 pero no pude leer el archivo: ") + file.getFullPathName());
    if (ok && doSep)
        startSeparation (t, fromChat, [sp, doVoice, fromChat, profile, voiceId] (int vocalsTrack)
        {
            if (sp == nullptr || ! doVoice || vocalsTrack < 0) return;
            if (profile.isNotEmpty()) sp->applyProfile (profile, -1, true);      // deja activa la voz y las armonias del artista
            auto say = [sp, fromChat] (const juce::String& m) { sp->setStatus (m); if (fromChat) sp->chat.addLine ("Jhivi", m); };
            auto* vs = sp->ensureVoiceStudio();
            if (vs != nullptr && voiceId.isNotEmpty() && vs->library.find (voiceId) != nullptr)
            {
                vs->library.activeId = voiceId;          // la voz elegida en "+ Voz" pasa a ser la activa
                vs->library.save();
                vs->repaint();
            }
            if (vs == nullptr || ! vs->hasUsableVoice())
            {
                say (U ("Separ\xc3\xa9 las pistas, pero no hay una voz activa. Elige o crea una en el m\xc3\xb3" "dulo de Voces y pulsa CONVERTIR."));
                return;
            }
            if (vs->convertTrack (vocalsTrack))
            {
                sp->engine.tracks[(size_t) vocalsTrack].mute = true;      // se oye la voz nueva, no la original
                sp->syncAll();
                say (U ("Cambiando la voz... el canal nuevo aparecer\xc3\xa1 cuando termine."));
            }
        });
}

// Jhivi (modelo local) escribe titulo, estilo y letra a partir de una idea
void MainComponent::writeSongWithJhivi (const juce::String& idea, bool instrumental, std::function<void (juce::String, juce::String, juce::String, juce::String)> cb)
{
    if (llm.isBusy()) { cb ({}, {}, {}, U ("Jhivi est\xc3\xa1 ocupado, prueba en un momento")); return; }
    const juce::String system = U (
        "Eres Jhivi, compositor profesional de m\xc3\xbasica urbana y latina en espa\xc3\xb1ol. A partir de la idea del usuario creas una canci\xc3\xb3n completa.\n"
        "Responde SOLO con JSON: {\"title\": \"...\", \"style\": \"...\", \"lyrics\": \"...\"}\n"
        "- title: t\xc3\xadtulo corto y pegadizo en espa\xc3\xb1ol.\n"
        "- style: etiquetas de estilo EN INGL\xc3\x89S separadas por comas (g\xc3\xa9nero, subg\xc3\xa9nero, tempo en bpm, instrumentos, ambiente, tipo de voz). "
        "Ej: \"latin reggaeton, 95 bpm, dembow drums, piano, uplifting, male vocals\". M\xc3\xa1ximo 12 etiquetas.\n"
        "- lyrics: letra en espa\xc3\xb1ol con etiquetas de estructura en ingl\xc3\xa9s entre corchetes en l\xc3\xadneas propias: [Intro], [Verse], [Pre-Chorus], [Chorus], [Verse], [Chorus], [Bridge], [Chorus], [Outro]. "
        "Rima y m\xc3\xa9trica cuidadas, coro pegadizo que se repite igual, versos de 4 a 8 l\xc3\xadneas. Respeta el mensaje de la idea (si es cristiana, letra cristiana).");
    const juce::String user = (instrumental ? U ("Canci\xc3\xb3n INSTRUMENTAL (deja lyrics vac\xc3\xado). Idea: ") : U ("Idea: ")) + idea;
    llm.ask (system, user, [cb] (juce::String json, juce::String err)
    {
        if (err.isNotEmpty()) { cb ({}, {}, {}, err); return; }
        const auto v = juce::JSON::parse (json);
        auto title = v["title"].toString().trim(), style = v["style"].toString().trim(), lyrics = v["lyrics"].toString().trim();
        if (style.isEmpty() && lyrics.isEmpty()) { cb ({}, {}, {}, U ("la respuesta no se entendi\xc3\xb3")); return; }
        cb (title, style, lyrics.replace ("\\n", "\n"), {});
    });
}

// ---------------- Pillo Canta ----------------
int MainComponent::addWavChannel (const juce::String& name, const juce::File& wav)
{
    if (! engine.addTrack()) return -1;
    const int t = engine.getNumTracks() - 1;
    engine.clearTrack (t);
    auto& tr = engine.tracks[(size_t) t];
    tr.name = name;
    tr.armed = false; tr.solo = false; tr.mute = false;
    const bool ok = engine.importFile (t, wav);
    syncStripCount();
    syncAll();
    return ok ? t : -1;
}

juce::Array<float> MainComponent::projectPeaks (double perBeat)
{
    juce::Array<float> out;
    const double sr = engine.getSampleRate(), bpm = juce::jmax (30.0, engine.bpm.load());
    if (sr <= 0.0) return out;
    const double spp = sr * 60.0 / bpm / perBeat;          // muestras por pico
    for (int i = 0; i < engine.getNumTracks(); ++i)
    {
        auto& t = engine.tracks[(size_t) i];
        if (t.isInstrument.load()) continue;
        const juce::ScopedTryLock sl (t.lock);
        if (! sl.isLocked()) continue;
        const int len = juce::jmin (t.length.load(), t.clip.getNumSamples());
        if (len <= 0 || t.clip.getNumChannels() == 0) continue;
        const float* d = t.clip.getReadPointer (0);
        const int n = (int) std::ceil (len / spp);
        while (out.size() < n) out.add (0.0f);
        for (int k = 0; k < n; ++k)
        {
            const int a = (int) (k * spp), b = juce::jmin (len, (int) ((k + 1) * spp));
            const int step = juce::jmax (1, (b - a) / 48);
            float m = 0.0f;
            for (int j = a; j < b; j += step) m = juce::jmax (m, std::abs (d[j]));
            out.set (k, juce::jmax (out[k], m));
        }
    }
    float mx = 0.0f; for (auto v : out) mx = juce::jmax (mx, v);
    if (mx > 0.0f) for (auto& v : out) v /= mx;
    return out;
}

void MainComponent::openCanta()
{
    if (cantaWin == nullptr)
    {
        cantaWin = std::make_unique<canta::CantaWindow>();
        auto* p = cantaWin->panel;
        juce::Component::SafePointer<MainComponent> sp (this);
        p->onPlay = [sp] { if (sp != nullptr) sp->engine.play(); };
        p->onStop = [sp] { if (sp != nullptr) sp->engine.stop(); };
        p->onHome = [sp] { if (sp != nullptr) sp->engine.rewind(); };
        p->getSeconds = [sp] { return sp != nullptr ? sp->engine.getPositionSeconds() : 0.0; };
        p->getBpm = [sp] { return sp != nullptr ? sp->engine.bpm.load() : 95.0; };
        p->isPlaying = [sp] { return sp != nullptr && sp->engine.isPlaying(); };
        p->onSeek = [sp] (double secs) { if (sp != nullptr) sp->engine.setPositionFraction (juce::jmax (0.0, secs)); };
        p->onGenerate = [sp] (const juce::String& json, const canta::Settings& st) { if (sp != nullptr) sp->cantaGenerate (json, st); };
        p->onAudition = [sp] (int pitch) { if (sp != nullptr) sp->engine.auditionNote (pitch); };
        p->onNotesChanged = [sp] (const std::vector<canta::Note>&) { if (sp != nullptr) sp->pushCantaGuide(); };
        p->onDetectKey = [sp] { if (sp != nullptr) sp->detectProjectKey(); };
        p->onRefVoice = [sp] (juce::Component* c) { if (sp != nullptr) sp->cantaReference (c); };
        p->onWriteLyrics = [sp] (const juce::String& theme, int count, std::function<void (juce::String, juce::String)> cb)
        {
            if (sp == nullptr) return;
            if (sp->llm.isBusy()) { cb ({}, U ("Jhivi est\xc3\xa1 ocupado, prueba en un momento")); return; }
            const juce::String system = U (
                "Eres Jhivi, letrista de m\xc3\xbasica urbana y latina en espa\xc3\xb1ol. Escribe letra para una melod\xc3\xad" "a ya hecha.\n"
                "Responde SOLO con JSON: {\"lyrics\": \"...\"}\n"
                "- Exactamente el n\xc3\xbamero de s\xc3\xadlabas cantadas que se pide (una por nota).\n"
                "- Separa las s\xc3\xadlabas de una palabra con guion (gu\xc3\xad-a, no-che) y las palabras con espacios.\n"
                "- Sin etiquetas, sin saltos de l\xc3\xadnea, sin signos raros. Natural y cantable.");
            const juce::String user = U ("S\xc3\xadlabas: ") + juce::String (count) + U (". Tema: ") + (theme.isNotEmpty() ? theme : juce::String ("libre"));
            sp->llm.ask (system, user, [cb] (juce::String json, juce::String err)
            {
                if (err.isNotEmpty()) { cb ({}, err); return; }
                const auto text = juce::JSON::parse (json)["lyrics"].toString().trim();
                if (text.isEmpty()) cb ({}, U ("la respuesta no se entendi\xc3\xb3"));
                else cb (text, {});
            });
        };
    }
    {
        VoiceLibrary lib;
        juce::StringArray names, ids;
        for (auto& v : lib.voices)
        {
            if (v.kind == "training") continue;
            names.add (v.name + (v.kind == "trained" ? U ("  (entrenada)") : juce::String()));
            ids.add (v.id);
        }
        cantaWin->panel->setVoices (names, ids, lib.activeId);
    }
    cantaWin->panel->setInstrumental (projectPeaks (8.0), 8.0);
    pushCantaGuide();
    detectProjectKey();
    cantaWin->setVisible (true);
    cantaWin->toFront (true);
}

void MainComponent::cantaReference (juce::Component* target)
{
    juce::PopupMenu m, chans;
    m.addSectionHeader (U ("Voz de referencia: la paso a notas para Pillo Canta"));
    m.addItem (1, U ("Subir un archivo de voz (wav, mp3, flac)..."));
    std::vector<int> ids;
    for (int i = 0; i < engine.getNumTracks(); ++i)
    {
        auto& t = engine.tracks[(size_t) i];
        if (t.isInstrument.load() || t.length.load() <= 0) continue;
        chans.addItem (100 + i, t.name);
    }
    m.addSubMenu (U ("Usar un canal del proyecto"), chans, chans.getNumItems() > 0);
    m.addSeparator();
    m.addItem (2, U ("Sacar tambi\xc3\xa9n la letra (s\xc3\xadlabas en las notas)"), true, cantaRefLyrics);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this] (int r)
    {
        if (r == 2) { cantaRefLyrics = ! cantaRefLyrics; return; }
        if (r == 1)
        {
            chooser = std::make_unique<juce::FileChooser> (U ("Voz de referencia (mejor una voz limpia)"),
                          juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output"),
                          "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile()) cantaReferenceFrom (f, f.getFileNameWithoutExtension(), cantaRefLyrics, false);
            });
            return;
        }
        if (r >= 100)
        {
            const int t = r - 100;
            if (t >= engine.getNumTracks()) return;
            const auto wav = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output")
                                 .getChildFile ("canta_ref_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
            wav.getParentDirectory().createDirectory();
            if (! engine.saveTrackWav (t, wav)) { setStatus (U ("No pude preparar el audio de ese canal.")); return; }
            cantaReferenceFrom (wav, engine.tracks[(size_t) t].name, cantaRefLyrics, true);
        }
    });
}

void MainComponent::cantaReferenceFrom (const juce::File& wav, const juce::String& name, bool lyrics, bool tempFile)
{
    if (cantaWin == nullptr) return;
    auto* p = cantaWin->panel;
    if (songClient.isBusy()) { p->setStatus (U ("Espera: ya hay otra tarea de IA en marcha")); return; }
    // picos para dibujar la voz en su carril
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (wav)); rd != nullptr)
        {
            const double bpm = juce::jmax (30.0, engine.bpm.load()), perBeat = 8.0;
            const double spp = rd->sampleRate * 60.0 / bpm / perBeat;
            const int n = (int) std::ceil (rd->lengthInSamples / spp);
            juce::Array<float> pk;
            float mx = 0.0f;
            for (int k = 0; k < juce::jmin (n, 20000); ++k)
            {
                float lo = 0, hi = 0, lo2 = 0, hi2 = 0;
                rd->readMaxLevels ((juce::int64) (k * spp), (juce::int64) spp, lo, hi, lo2, hi2);
                const float v = juce::jmax (juce::jmax (std::abs (lo), std::abs (hi)), juce::jmax (std::abs (lo2), std::abs (hi2)));
                pk.add (v); mx = juce::jmax (mx, v);
            }
            if (mx > 0) for (auto& v : pk) v /= mx;
            p->setReference (name, pk, perBeat);
            // la voz de referencia tambien suena al reproducir (a la frecuencia del motor)
            const double esr = engine.getSampleRate() > 0 ? engine.getSampleRate() : rd->sampleRate;
            const int srcLen = (int) juce::jmin ((juce::int64) (rd->sampleRate * 600.0), rd->lengthInSamples);
            juce::AudioBuffer<float> src (2, juce::jmax (1, srcLen));
            rd->read (&src, 0, srcLen, 0, true, true);
            const double ratio = rd->sampleRate / esr;
            const int outLen = (int) (srcLen / ratio);
            juce::AudioBuffer<float> res (2, juce::jmax (1, outLen));
            for (int c = 0; c < 2; ++c)
            {
                juce::LagrangeInterpolator li;
                li.process (ratio, src.getReadPointer (c), res.getWritePointer (c), outLen);
            }
            engine.setGuideReference (std::move (res));
        }
    }
    juce::Component::SafePointer<MainComponent> sp (this);
    p->setBusy (true, U ("Empezando..."));
    songClient.melody (wav, engine.bpm.load(), lyrics,
        [sp] (juce::String m) { if (sp != nullptr && sp->cantaWin != nullptr) sp->cantaWin->panel->setBusy (true, m); },
        [sp, wav, tempFile] (juce::var reply, juce::String err)
        {
            if (tempFile) wav.deleteFile();
            if (sp == nullptr || sp->cantaWin == nullptr) return;
            auto* p = sp->cantaWin->panel;
            if (err.isNotEmpty())
            {
                p->setBusy (false, U ("No sali\xc3\xb3: ") + err.upToFirstOccurrenceOf ("\n", false, false));
                sp->showProblem ("Pillo Canta", err);
                return;
            }
            p->loadMelody (reply);
            const int n = reply["notes"].isArray() ? reply["notes"].getArray()->size() : 0;
            juce::String msg = juce::String (n) + U (" notas en el piano roll");
            if (reply["text"].toString().isNotEmpty()) msg << U (" con la letra");
            if (reply["note"].toString().isNotEmpty()) msg << ". " << reply["note"].toString();
            p->setBusy (false, msg + U (". Lo que hab\xc3\xad" "a antes est\xc3\xa1 en canta\\antes_de_referencia.json"));
            sp->detectProjectKey();
        });
}

void MainComponent::pushCantaGuide()
{
    if (cantaWin == nullptr) return;
    std::vector<Engine::GuideNote> g;
    for (auto& n : cantaWin->panel->notes) g.push_back ({ n.start, n.len, n.pitch });
    engine.setGuideNotes (std::move (g));
    std::vector<float> semis;
    for (float v : cantaWin->panel->curves.v[0]) semis.push_back (v * 2.0f);      // la curva de Tono va de -2 a +2 semitonos
    engine.setGuidePitchCurve (std::move (semis));
}

// Tonalidad del audio del proyecto: croma por FFT + perfiles de Krumhansl (mayor / menor)
void MainComponent::detectProjectKey()
{
    const double sr = engine.getSampleRate();
    if (sr <= 0.0 || cantaWin == nullptr) return;
    const int dec = juce::jmax (1, (int) std::round (sr / 11025.0));
    const double dsr = sr / dec;
    std::vector<float> mono;
    for (int i = 0; i < engine.getNumTracks(); ++i)
    {
        auto& t = engine.tracks[(size_t) i];
        if (t.isInstrument.load() || t.mute.load()) continue;
        const juce::ScopedLock sl (t.lock);
        const int len = juce::jmin (t.length.load(), t.clip.getNumSamples(), (int) (sr * 240.0));
        if (len <= 0 || t.clip.getNumChannels() == 0) continue;
        const int n = len / dec;
        if ((int) mono.size() < n) mono.resize ((size_t) n, 0.0f);
        const float* a = t.clip.getReadPointer (0);
        const float* b = t.clip.getNumChannels() > 1 ? t.clip.getReadPointer (1) : a;
        for (int k = 0; k < n; ++k)
        {
            float acc = 0.0f;
            for (int j = 0; j < dec; ++j) acc += a[k * dec + j] + b[k * dec + j];
            mono[(size_t) k] += acc / (2.0f * dec);
        }
    }
    juce::Component::SafePointer<MainComponent> sp (this);
    if (mono.size() < 8192) { cantaWin->panel->setDetectedKey (-1, false); return; }
    juce::Thread::launch ([sp, mono = std::move (mono), dsr]
    {
        constexpr int order = 13, N = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann);
        std::vector<float> buf ((size_t) N * 2);
        double chroma[12] = {};
        for (size_t start = 0; start + N <= mono.size(); start += N / 2)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            std::copy (mono.begin() + (long) start, mono.begin() + (long) start + N, buf.begin());
            win.multiplyWithWindowingTable (buf.data(), N);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int k = 1; k < N / 2; ++k)
            {
                const double hz = k * dsr / N;
                if (hz < 60.0 || hz > 2500.0) continue;
                const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
                const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
                chroma[pc] += std::log1p (buf[(size_t) k]);
            }
        }
        static const double maj[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double mnr[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        auto corr = [&] (const double* prof, int root)
        {
            double mx = 0, my = 0;
            for (int i = 0; i < 12; ++i) { mx += chroma[i]; my += prof[i]; }
            mx /= 12; my /= 12;
            double num = 0, dx = 0, dy = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double x = chroma[(i + root) % 12] - mx, y = prof[i] - my;
                num += x * y; dx += x * x; dy += y * y;
            }
            return num / std::sqrt (dx * dy + 1e-12);
        };
        int best = -1; bool bestMinor = false; double bestR = -2.0;
        for (int r = 0; r < 12; ++r)
        {
            const double a = corr (maj, r), b = corr (mnr, r);
            if (a > bestR) { bestR = a; best = r; bestMinor = false; }
            if (b > bestR) { bestR = b; best = r; bestMinor = true; }
        }
        juce::MessageManager::callAsync ([sp, best, bestMinor]
        {
            if (sp != nullptr && sp->cantaWin != nullptr) sp->cantaWin->panel->setDetectedKey (best, bestMinor);
        });
    });
}

void MainComponent::cantaGenerate (const juce::String& json, const canta::Settings& st)
{
    if (songClient.isBusy())
    {
        cantaWin->panel->setStatus (U ("Espera: ya hay otra tarea de IA en marcha"));
        return;
    }
    juce::Component::SafePointer<MainComponent> sp (this);
    auto status = [sp] (juce::String m)
    {
        if (sp == nullptr) return;
        sp->setStatus (m);
        if (sp->cantaWin != nullptr) sp->cantaWin->panel->setBusy (true, m);
    };
    auto fail = [sp] (const juce::String& err)
    {
        if (sp == nullptr) return;
        if (sp->cantaWin != nullptr) sp->cantaWin->panel->setBusy (false, U ("No sali\xc3\xb3: ") + err.upToFirstOccurrenceOf ("\n", false, false));
        sp->showProblem ("Pillo Canta", err + U ("\n\nDetalle en: %USERPROFILE%\\SongForge\\canta.log"));
    };
    auto done = [sp] (const juce::String& name, const juce::File& wav)
    {
        if (sp == nullptr) return;
        const int ch = sp->addWavChannel (name, wav);
        if (sp->cantaWin != nullptr)
            sp->cantaWin->panel->setBusy (false, ch >= 0 ? U ("Listo: canal \"") + name + "\"" : U ("Hecho, pero no pude crear el canal"));
        sp->setStatus (U ("Pillo Canta: canal \"") + name + "\"");
    };
    cantaWin->panel->setBusy (true, U ("Empezando..."));
    const auto voiceId = st.voiceId;
    songClient.sing (json, status, [sp, voiceId, status, fail, done] (juce::File guide, juce::String err)
    {
        if (sp == nullptr) return;
        if (err.isNotEmpty()) { fail (err); return; }
        VoiceLibrary lib;
        auto* v = voiceId.isNotEmpty() ? lib.find (voiceId) : nullptr;
        if (v == nullptr) { done (U ("Canta - gu\xc3\xad" "a"), guide); return; }
        SongClient::VoiceOptions opt;
        opt.f0 = true;
        opt.steps = juce::jlimit (10, 100, v->quality);
        if (v->kind == "trained") { opt.checkpoint = v->checkpoint; opt.config = v->config; }
        const auto name = "Canta - " + v->name.substring (0, 14);
        status (U ("Pasando la gu\xc3\xad" "a por la voz \"") + v->name + "\"...");
        sp->songClient.convertVoice (guide, juce::File (v->sample), opt, status,
            [done, fail, name] (juce::File out, juce::String e2)
            {
                if (e2.isNotEmpty()) fail (e2);
                else done (name, out);
            });
    });
}

void MainComponent::showProblem (const juce::String& title, const juce::String& msg)
{
    setStatus (msg.upToFirstOccurrenceOf ("\n", false, false));
    juce::NativeMessageBox::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon, title, msg), nullptr);
}

VoiceStudio* MainComponent::ensureVoiceStudio()
{
    if (voiceWin == nullptr)
    {
        VoiceStudio::Hooks h;
        juce::Component::SafePointer<MainComponent> sp (this);
        h.setStatus = [sp] (const juce::String& m) { if (sp != nullptr) sp->setStatus (m); };
        h.showProblem = [sp] (const juce::String& t, const juce::String& m) { if (sp != nullptr) sp->showProblem (t, m); };
        h.syncChannels = [sp] { if (sp != nullptr) sp->syncAll(); };
        h.addChannel = [sp] (const juce::String& name, const juce::File& wav) -> int
        {
            if (sp == nullptr) return -1;
            auto& eng = sp->engine;
            if (! eng.addTrack()) return -1;
            const int t = eng.getNumTracks() - 1;
            eng.clearTrack (t);
            auto& tr = eng.tracks[(size_t) t];
            tr.name = name;
            tr.armed = false; tr.solo = false; tr.mute = false;
            const bool ok = eng.importFile (t, wav);
            sp->syncStripCount();
            sp->syncAll();
            return ok ? t : -1;
        };
        voiceStudio = new VoiceStudio (engine, songClient, h);
        voiceWin = std::make_unique<VoiceWindow>();
        voiceWin->init (voiceStudio);
        voiceWin->setVisible (false);
    }
    return voiceStudio;
}

void MainComponent::openVoices()
{
    ensureVoiceStudio();
    voiceStudio->refreshTracks();
    voiceWin->setVisible (true);
    voiceWin->toFront (true);
}

bool MainComponent::startVoiceConversion (int track, bool fromChat)
{
    if (track < 0 || track >= engine.getNumTracks()) return false;
    auto& src = engine.tracks[(size_t) track];
    if (src.isInstrument.load() || src.length.load() <= 0) return false;
    if (songClient.isBusy()) return false;
    auto* vs = ensureVoiceStudio();
    if (! vs->hasUsableVoice())
    {
        openVoices();
        setStatus (U ("Primero elige o crea una voz en el m\xc3\xb3" "dulo de voces."));
        if (fromChat) chat.addLine ("Jhivi", U ("Abr\xc3\xad el m\xc3\xb3" "dulo de voces: elige o crea una voz y vuelve a pedirmelo."));
        return true;
    }
    return vs->convertTrack (track);
}

// Armonias: copia del canal subida/bajada N semitonos, cada una en un canal nuevo
bool MainComponent::startHarmonies (int track, std::vector<int> semis)
{
    if (track < 0 || track >= engine.getNumTracks() || semis.empty()) return false;
    auto& src = engine.tracks[(size_t) track];
    if (src.isInstrument.load() || src.length.load() <= 0) return false;
    juce::AudioBuffer<float> copy;
    int len = 0;
    if (! engine.getAudioCopy (track, copy, len) || len <= 0) return false;
    if (engine.getNumTracks() + (int) semis.size() > Engine::maxTracks) return false;
    const double sr = engine.getSampleRate();
    const auto baseName = src.name;
    const float gain = src.gainDb.load() - 4.0f, rev = src.reverb.load(), pan0 = src.pan.load();
    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output");
    dir.createDirectory();
    setStatus (U ("Creando armon\xc3\xad" "as de ") + baseName + "...");
    juce::Component::SafePointer<MainComponent> sp (this);
    juce::Thread::launch ([sp, copy = std::move (copy), len, sr, semis, baseName, gain, rev, pan0, dir]
    {
        const juce::int64 stamp = juce::Time::currentTimeMillis();
        std::vector<float> l ((size_t) len), r ((size_t) len);
        for (int i = 0; i < len; ++i)
        {
            l[(size_t) i] = copy.getSample (0, i);
            r[(size_t) i] = copy.getSample (copy.getNumChannels() > 1 ? 1 : 0, i);
        }
        int k = 0;
        for (int st : semis)
        {
            std::vector<float> ol, orr;
            dspcore::pitchShift (l, r, (double) st, ol, orr);
            juce::AudioBuffer<float> out (2, len);
            for (int i = 0; i < len; ++i) { out.setSample (0, i, ol[(size_t) i]); out.setSample (1, i, orr[(size_t) i]); }
            auto wav = dir.getChildFile ("pillo_arm_" + juce::String (stamp) + "_" + juce::String (k) + ".wav");
            bool wrote = false;
            {
                juce::WavAudioFormat fmt;
                std::unique_ptr<juce::FileOutputStream> os (wav.createOutputStream());
                if (os != nullptr)
                    if (std::unique_ptr<juce::AudioFormatWriter> w { fmt.createWriterFor (os.get(), sr, 2, 24, {}, 0) })
                    {
                        os.release();
                        wrote = w->writeFromAudioSampleBuffer (out, 0, len);
                    }
            }
            const float pan = juce::jlimit (-1.0f, 1.0f, pan0 + (k % 2 == 0 ? -0.3f : 0.3f));
            const auto label = baseName.substring (0, 12) + (st > 0 ? " +" : " ") + juce::String (st);
            juce::MessageManager::callAsync ([sp, wav, wrote, label, gain, rev, pan]
            {
                if (sp == nullptr) return;
                auto& eng = sp->engine;
                if (! wrote || ! eng.addTrack()) { sp->setStatus (U ("No pude crear una de las armon\xc3\xad" "as.")); return; }
                const int t = eng.getNumTracks() - 1;
                eng.clearTrack (t);
                auto& tr = eng.tracks[(size_t) t];
                tr.name = label;
                tr.armed = false; tr.solo = false; tr.mute = false;
                const bool ok = eng.importFile (t, wav);
                tr.gainDb = gain; tr.reverb = rev; tr.pan = pan;
                sp->syncStripCount();
                if (t < sp->strips.size()) sp->strips[t]->syncFromTrack();
                sp->setStatus (ok ? U ("Armon\xc3\xad" "a creada: ") + label : U ("No pude leer la armon\xc3\xad" "a de ") + label);
                if (ok) sp->chat.addLine ("Jhivi", U ("Listo: canal \"") + label + U ("\" creado (m\xc3\xa1s bajo y con paneo para que se note)."));
            });
            ++k;
        }
    });
    return true;
}

bool MainComponent::startAudioToMidi (int track, bool fromChat, int cloneMode)
{
    if (track < 0 || track >= engine.getNumTracks()) return false;
    auto& src = engine.tracks[(size_t) track];
    if (src.isInstrument.load() || src.length.load() <= 0) return false;

    juce::AudioBuffer<float> copy;
    int len = 0;
    {
        const juce::ScopedLock sl (src.lock);
        len = src.length.load();
        copy.makeCopyOf (src.clip);
    }
    const double sr = engine.getSampleRate(), bpm = engine.bpm.load();
    const auto baseName = src.name;
    setStatus (U ("Sacando las notas de ") + baseName + "...");
    juce::Component::SafePointer<MainComponent> sp (this);

    const int srcTrack = track;
    juce::Thread::launch ([sp, copy = std::move (copy), len, sr, bpm, baseName, fromChat, cloneMode, srcTrack]
    {
        auto notes = audio2midi::analyse (copy, len, sr, bpm, {});
        juce::MessageManager::callAsync ([sp, notes = std::move (notes), copy = std::move (copy), len, baseName, fromChat, cloneMode, srcTrack]() mutable
        {
            if (sp == nullptr) return;
            auto say = [sp, fromChat] (const juce::String& m)
            {
                sp->setStatus (m);
                if (fromChat) sp->chat.addLine ("Jhivi", m);
            };
            if (notes.empty())
            {
                say (juce::String::fromUTF8 ("No encontr\xc3\xa9 notas claras en \"") + baseName
                     + juce::String::fromUTF8 ("\". Funciona mejor con una sola voz o instrumento (voz, bajo, melod\xc3\xad" "a). Prueba antes con 'Separar en pistas'."));
                return;
            }
            auto& eng = sp->engine;
            if (! eng.addTrack())
            {
                say (U ("No quedan canales libres para el MIDI."));
                return;
            }
            const int t = eng.getNumTracks() - 1;
            eng.clearTrack (t);
            auto& tr = eng.tracks[(size_t) t];
            tr.name = baseName.substring (0, 18) + " - MIDI";
            tr.armed = false; tr.solo = false; tr.mute = false;
            tr.isInstrument = true;
            const int count = (int) notes.size();
            juce::String cloneErr;
            if (cloneMode >= 0)
            {
                cloneErr = eng.setupCloneInstrument (t, cloneMode, copy, len, notes);
                tr.name = baseName.substring (0, 14) + (cloneMode == 1 ? " - clon sampler" : " - clon bajo");
                if (cloneErr.isEmpty() && srcTrack >= 0 && srcTrack < eng.getNumTracks())
                    eng.tracks[(size_t) srcTrack].mute = true;      // se silencia el original para oir solo el clon
            }
            eng.setNotes (t, std::move (notes));
            sp->syncStripCount();
            sp->syncAll();
            sp->openRoll (t);
            if (cloneMode >= 0)
            {
                if (cloneErr.isNotEmpty()) { say (U ("Saqu\xc3\xa9 las notas, pero no pude cargar el instrumento: ") + cloneErr); return; }
                say (juce::String (count) + U (" notas copiadas en \"") + tr.name + U ("\". Silenci\xc3\xa9 el audio original. Edita las notas en el piano roll; "
                     "si quieres m\xc3\xa1s o menos brillo, abre el instrumento del canal (FX > Abrir instrumento)."));
                return;
            }
            say (juce::String (count) + juce::String::fromUTF8 (" notas en el canal \"") + tr.name
                 + juce::String::fromUTF8 ("\". Selecci\xc3\xb3nalas en el piano roll, copia (Ctrl+C) y pega (Ctrl+V) en otro instrumento. "
                                           "Para o\xc3\xadrlas: FX de ese canal > Cargar instrumento."));
        });
    });
    return true;
}

bool MainComponent::startSeparation (int track, bool fromChat, std::function<void (int)> onVocals, bool cleanVoice)
{
    if (track < 0 || track >= engine.getNumTracks()) return false;
    auto& src = engine.tracks[(size_t) track];
    if (src.isInstrument.load() || src.length.load() <= 0) return false;
    if (songClient.isBusy()) return false;

    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                         .getChildFile ("SongForge").getChildFile ("output");
    dir.createDirectory();
    const auto wav = dir.getChildFile ("pillo_sep_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
    if (! engine.saveTrackWav (track, wav))
    {
        setStatus (U ("No pude preparar el audio para separarlo."));
        return false;
    }
    setStatus ("Separando: " + src.name);
    juce::Component::SafePointer<MainComponent> sp (this);
    const auto baseName = src.name;

    songClient.separate (wav,
        [sp] (juce::String msg) { if (sp != nullptr) sp->setStatus (msg); },
        [sp, fromChat, baseName, wav, onVocals, cleanVoice] (std::map<juce::String, juce::File> files, juce::String err)
        {
            if (sp == nullptr) return;
            wav.deleteFile();
            auto say = [sp, fromChat] (const juce::String& m)
            {
                sp->setStatus (m);
                if (fromChat) sp->chat.addLine ("Jhivi", m);
            };
            if (err.isNotEmpty())
            {
                say ("No pude separar las pistas: " + err);
                sp->showProblem (U ("No pude separar las pistas"), err);
                return;
            }
            struct Item { const char* key; const char* label; };
            static const Item normal[] = { { "vocals", "voz" }, { "drums", "bater\xc3\xad" "a" }, { "bass", "bajo" }, { "other", "otros" } };
            static const Item clean[]  = { { "vocals", "voz limpia" }, { "backing", "coros" }, { "other", "instrumental" }, { "other", nullptr } };
            const Item* items = cleanVoice ? clean : normal;
            auto& eng = sp->engine;
            const auto shortName = baseName.substring (0, 14);
            int added = 0, vocalsTrack = -1;
            for (int k = 0; k < 4; ++k)
            {
                const auto& it = items[k];
                if (it.label == nullptr) continue;
                auto f = files.find (it.key);
                if (f == files.end()) continue;
                if (! eng.addTrack()) break;
                const int t = eng.getNumTracks() - 1;
                eng.clearTrack (t);
                auto& tr = eng.tracks[(size_t) t];
                tr.name = shortName + " - " + juce::String::fromUTF8 (it.label);
                tr.armed = false; tr.solo = false; tr.mute = false;
                if (eng.importFile (t, f->second)) { ++added; if (juce::String (it.key) == "vocals") vocalsTrack = t; }
            }
            sp->syncStripCount();
            sp->syncAll();
            if (cleanVoice && files.count ("vocals") > 0)
                say (added > 0 ? juce::String::fromUTF8 ("Voz limpia lista en el canal \"") + shortName + juce::String::fromUTF8 (" - voz limpia\" (sin instrumental, coros ni reverb). "
                                     "Para entrenar, el archivo est\xc3\xa1 en: ") + files["vocals"].getFullPathName()
                               : juce::String::fromUTF8 ("Se separ\xc3\xb3 la voz pero no quedaron canales libres. Archivo: ") + files["vocals"].getFullPathName());
            else
            say (added > 0 ? juce::String (added) + juce::String::fromUTF8 (" pistas nuevas creadas a partir de \"") + baseName
                                 + juce::String::fromUTF8 ("\" (voz, bater\xc3\xad" "a, bajo, otros). Silencia el original para o\xc3\xadrlas por separado.")
                           : juce::String::fromUTF8 ("Se separ\xc3\xb3 el audio pero no quedaron canales libres."));
            if (onVocals) onVocals (vocalsTrack);
        }, cleanVoice ? juce::String ("voz_limpia") : juce::String ("htdemucs"));
    return true;
}

void MainComponent::showUpdateMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Buscar actualizaciones ahora");
    m.addItem (2, "Configurar repositorio de GitHub...");
    m.addSeparator();
    m.addItem (3, U ("Versi\xc3\xb3n instalada: ") + PILLO_VERSION, false, false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&updBtn), [this] (int r)
    {
        if (r == 1) checkUpdates (true);
        else if (r == 2) promptRepo (false);
    });
}

void MainComponent::promptRepo (bool thenCheck)
{
    const auto cur = updater::load();
    auto* aw = new juce::AlertWindow ("Actualizaciones de Pillo Studio",
                                      U ("Escribe el repositorio de GitHub donde se publica Pillo (usuario/nombre). "
                                         "Solo si el repositorio es privado, a\xc3\xb1""ade tambi\xc3\xa9n un token de acceso."),
                                      juce::MessageBoxIconType::QuestionIcon, this);
    aw->addTextEditor ("repo", cur.repo, "Repositorio (usuario/nombre)");
    aw->addTextEditor ("token", cur.token, "Token (opcional)", true);
    aw->addButton ("Guardar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> sp (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, thenCheck] (int r)
    {
        if (sp == nullptr || r != 1) return;
        updater::Settings s;
        s.repo = updater::normaliseRepo (aw->getTextEditorContents ("repo"));
        s.token = aw->getTextEditorContents ("token").trim();
        if (s.repo.isEmpty())
        {
            sp->setStatus (U ("Ese repositorio no es v\xc3\xa1lido. Escribe algo como: usuario/SongForge"));
            return;
        }
        updater::save (s);
        sp->setStatus ("Repositorio guardado: " + s.repo);
        if (thenCheck) sp->checkUpdates (true);
    }), true);
}

void MainComponent::checkUpdates (bool manual)
{
    if (updating) return;
    const auto s = updater::load();
    if (s.repo.isEmpty())
    {
        if (manual) promptRepo (true);
        return;
    }
    if (manual) setStatus ("Buscando actualizaciones...");
    juce::Component::SafePointer<MainComponent> sp (this);
    updater::check (s, [sp, s, manual] (updater::Info info)
    {
        if (sp == nullptr) return;
        if (! info.ok)
        {
            if (manual) sp->showProblem ("Actualizaciones", info.error);
            return;
        }
        if (! info.newer)
        {
            if (manual) sp->setStatus (U ("Pillo Studio est\xc3\xa1 al d\xc3\xad" "a (versi\xc3\xb3n ") + PILLO_VERSION + ").");
            return;
        }
        sp->setStatus (U ("Hay una versi\xc3\xb3n nueva: ") + info.version);
        juce::NativeMessageBox::showAsync (
            juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                .withTitle ("Actualizar Pillo Studio")
                .withMessage (U ("Hay una versi\xc3\xb3n nueva de Pillo Studio: ") + info.version + U (" (tienes la ") + PILLO_VERSION
                              + U (").\n\nSe descargar\xc3\xa1 y se instalar\xc3\xa1; Pillo se cerrar\xc3\xa1 y volver\xc3\xa1 a abrirse. "
                                   "Guarda antes tu proyecto si no lo has hecho.\n\n\xc2\xbf" "Actualizar ahora?"))
                .withButton ("Actualizar ahora").withButton (U ("M\xc3\xa1s tarde")),
            juce::ModalCallbackFunction::create ([sp, s, info] (int r)
            {
                if (sp != nullptr && r == 0) sp->installUpdate (s, info);
            }));
    });
}

void MainComponent::installUpdate (updater::Settings s, updater::Info info)
{
    if (updating) return;
    updating = true;
    setStatus (U ("Descargando actualizaci\xc3\xb3n..."));
    juce::Component::SafePointer<MainComponent> sp (this);
    updater::download (s, info,
        [sp] (juce::String m) { if (sp != nullptr) sp->setStatus (m); },
        [sp] (juce::File f, juce::String err)
        {
            if (sp == nullptr) return;
            sp->updating = false;
            if (err.isNotEmpty())
            {
                sp->showProblem ("Actualizaciones", err);
                return;
            }
            sp->setStatus (U ("Instalando... Pillo se reiniciar\xc3\xa1."));
            if (juce::Process::openDocument (f.getFullPathName(), "/SILENT /CLOSEAPPLICATIONS /NORESTART"))
                juce::JUCEApplication::quit();
            else
                sp->showProblem ("Actualizaciones", U ("No pude abrir el instalador. Est\xc3\xa1 en: ") + f.getFullPathName());
        });
}

void MainComponent::openRoll (int track)
{
    if (rollWin != nullptr && rollWin->track == track)
    {
        rollWin->toFront (true);
        return;
    }
    rollWin = std::make_unique<PianoRollWindow> (engine, track, "Piano roll - " + engine.tracks[(size_t) track].name, logo,
                                                 [this] (PianoRollWindow*)
    {
        juce::MessageManager::callAsync ([this] { rollWin.reset(); });
    });
    rollWin->setMidiCallbacks ([this] { importMidiDialog(); }, [this] { exportMidi(); });
}

void MainComponent::addInstrumentTrack()
{
    auto types = engine.pluginTypes();
    juce::Array<juce::PluginDescription> insts;
    for (auto& d : types)
        if (d.isInstrument)
            insts.add (d);

    if (insts.isEmpty())
    {
        setStatus (U ("No hay instrumentos en la lista. Pulsa \"Plugins VST3\" para buscarlos."));
        return;
    }
    juce::PopupMenu menu;
    for (int k = 0; k < insts.size() && k < 900; ++k)
        menu.addItem (1 + k, insts[k].name + "  (" + insts[k].manufacturerName + ")");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addInstBtn), [this, insts] (int r)
    {
        if (r <= 0 || r > insts.size()) return;
        const auto& d = insts[r - 1];
        if (! engine.addTrack()) { setStatus (U ("Ya tienes el m\xc3\xa1ximo de canales.")); return; }
        const int t = engine.getNumTracks() - 1;
        engine.clearTrack (t);
        auto& tr = engine.tracks[(size_t) t];
        tr.name = d.name;
        tr.armed = false; tr.solo = false; tr.mute = false;
        setStatus ("Cargando " + d.name + "...");
        const auto err = engine.setInstrument (t, d);
        syncStripCount();
        if (t < strips.size()) strips[t]->syncFromTrack();
        if (err.isNotEmpty())
        {
            setStatus ("No pude cargar el instrumento: " + err);
            return;
        }
        setStatus (d.name + U (" listo. Teclas A-L / W-P tocan notas, Z/X cambian de octava. Doble clic en la pista = piano roll."));
        if (auto* ip = engine.getInstrument (t))
            pluginWindows.add (new PluginWindow (*ip, tr.name + " - " + ip->getName(), [this] (PluginWindow* closing)
            {
                juce::MessageManager::callAsync ([this, closing] { pluginWindows.removeObject (closing); });
            }));
    });
}

bool MainComponent::appFocused() const
{
    auto* peer = getPeer();
    if (peer != nullptr && peer->isFocused())
        return true;
    return rollWin != nullptr && rollWin->isActiveWindow();
}

// Teclado del ordenador como teclado de piano (se lee cada tick; no depende del foco de los controles)
void MainComponent::updateKeyboard()
{
    static const char keys[16] = { 'a','w','s','e','d','f','t','g','y','h','u','j','k','o','l','p' };
    auto* fc = juce::Component::getCurrentlyFocusedComponent();
    const auto mods = juce::ModifierKeys::currentModifiers;
    const bool allowed = appFocused() && dynamic_cast<juce::TextEditor*> (fc) == nullptr
                         && ! mods.isCommandDown() && ! mods.isAltDown();

    // destino: pista de instrumento armada, o si no, la primera
    int target = -1;
    for (int i = 0; i < engine.getNumTracks(); ++i)
        if (engine.tracks[(size_t) i].isInstrument.load() && engine.tracks[(size_t) i].armed.load()) { target = i; break; }
    if (target < 0)
        for (int i = 0; i < engine.getNumTracks(); ++i)
            if (engine.tracks[(size_t) i].isInstrument.load()) { target = i; break; }

    const bool zNow = allowed && juce::KeyPress::isKeyCurrentlyDown ('z');
    const bool xNow = allowed && juce::KeyPress::isKeyCurrentlyDown ('x');
    if (zNow && ! zDown) { octaveShift = juce::jmax (-3, octaveShift - 1); setStatus ("Octava: C" + juce::String (4 + octaveShift)); }
    if (xNow && ! xDown) { octaveShift = juce::jmin (3, octaveShift + 1);  setStatus ("Octava: C" + juce::String (4 + octaveShift)); }
    zDown = zNow; xDown = xNow;

    for (int i = 0; i < 16; ++i)
    {
        const bool down = allowed && target >= 0 && juce::KeyPress::isKeyCurrentlyDown ((int) keys[i]);
        if (down && ! keyHeld[i])
        {
            keyHeld[i] = true;
            keyTrack[i] = target;
            keyPitch[i] = juce::jlimit (0, 127, 60 + 12 * octaveShift + i);
            engine.noteOn (target, keyPitch[i]);
            if (engine.isRecording() && engine.tracks[(size_t) target].armed.load())
                engine.recordNoteOn (target, keyPitch[i]);
        }
        else if (! down && keyHeld[i])
        {
            keyHeld[i] = false;
            engine.noteOff (keyTrack[i], keyPitch[i]);
            engine.recordNoteOff (keyTrack[i], keyPitch[i]);
        }
    }
}

void MainComponent::showFxMenu (int track, juce::Component* anchor)
{
    juce::PopupMenu menu;
    {
        const int lat = engine.tracks[(size_t) track].pathLatency.load();
        if (lat > 0)
            menu.addSectionHeader (U ("Latencia de plugins: ") + juce::String (1000.0 * lat / juce::jmax (1.0, engine.getSampleRate()), 1)
                                   + U (" ms (compensada)"));
    }
    auto types = engine.pluginTypes();
    juce::Array<juce::PluginDescription> fx, insts;
    for (auto& d : types)
        (d.isInstrument ? insts : fx).add (d);

    if (auto* inst = engine.getInstrument (track))
    {
        juce::PopupMenu im;
        im.addItem (9001, U ("Abrir ventana del instrumento"));
        im.addItem (9002, "Abrir piano roll");
        im.addItem (9003, "Quitar instrumento");
        menu.addSubMenu ("Instrumento: " + inst->getName(), im);
        menu.addSeparator();
    }
    else if (engine.tracks[(size_t) track].isInstrument.load())
    {
        juce::PopupMenu im;
        im.addItem (9002, "Abrir piano roll");
        im.addSeparator();
        for (int k = 0; k < insts.size() && k < 900; ++k)
            im.addItem (30000 + k, insts[k].name + "  (" + insts[k].manufacturerName + ")");
        if (insts.isEmpty())
            im.addItem (-1, U ("(no hay instrumentos: pulsa Plugins VST3)"), false);
        menu.addSubMenu ("Cargar instrumento (solo MIDI)", im);
        menu.addSeparator();
    }
    for (int slot = 0; slot < Track::maxInserts; ++slot)
    {
        juce::PopupMenu sub;
        const auto head = "Efecto " + juce::String (slot + 1);
        if (auto* p = engine.getInsert (track, slot))
        {
            sub.addItem (100 * (slot + 1) + 1, U ("Abrir ventana"));
            sub.addItem (100 * (slot + 1) + 2, "Quitar");
            menu.addSubMenu (head + ": " + p->getName(), sub);
        }
        else
        {
            if (fx.isEmpty())
                sub.addItem (-1, U ("(no hay plugins: pulsa Plugins VST3)"), false);
            for (int k = 0; k < fx.size() && k < 900; ++k)
                sub.addItem (10000 + slot * 1000 + k, fx[k].name + "  (" + fx[k].manufacturerName + ")");
            menu.addSubMenu (head + ": vacio", sub);
        }
    }
    menu.addSeparator();
    {
        auto& tk = engine.tracks[(size_t) track];
        juce::PopupMenu tone;
        tone.addItem (9040, U ("Limpiar graves (filtro a 80 Hz)"), true, tk.hpfOn.load());
        const float cp = tk.comp.load();
        tone.addSeparator();
        tone.addItem (9050, "Compresor: apagado", true, cp < 0.01f);
        tone.addItem (9051, "Compresor: suave", true, cp > 0.2f && cp < 0.4f);
        tone.addItem (9052, "Compresor: medio", true, cp > 0.5f && cp < 0.7f);
        tone.addItem (9053, "Compresor: fuerte", true, cp > 0.8f);
        menu.addSubMenu (U ("Tono del canal (graves y compresor)"), tone);
        menu.addItem (9060, U ("Automatizaci\xc3\xb3n de volumen y pan..."));
        if (! tk.isInstrument.load())
        {
            menu.addItem (9070, U ("Afinar la voz (autotune)..."));
            menu.addItem (9071, U ("Ajustar el audio al tempo del proyecto..."));
        }
        menu.addSeparator();
    }
    if (! engine.tracks[(size_t) track].isInstrument.load())
    {
        menu.addItem (9030, U ("Cambiar la voz de este canal (voz activa)"));
        menu.addItem (9031, U ("Abrir el m\xc3\xb3" "dulo de voces..."));
    }
    if (! engine.tracks[(size_t) track].isInstrument.load())
    {
        menu.addItem (9041, U ("Guardar cadena de voz..."), engine.getNumTracks() > 0);
        menu.addItem (9042, U ("Abrir cadena de voz..."));
    }
    if (! engine.tracks[(size_t) track].isInstrument.load())
    {
        menu.addItem (9011, U ("Audio a MIDI (abrir notas en piano roll)"));
        menu.addItem (9012, U ("Clonar con Pillo Bass (misma melod\xc3\xad" "a, sonido propio)"));
        menu.addItem (9013, U ("Clonar con el sonido original (Sampler)"));
    }
    if (! engine.tracks[(size_t) track].isInstrument.load())
        menu.addItem (9010, U ("Separar en pistas (voz, bater\xc3\xad" "a, bajo, otros)"));
        menu.addItem (9017, U ("Separar voz limpia (para entrenar: sin instrumental, coros ni reverb)"));
    menu.addItem (1, U ("Buscar plugins VST3..."));
    if (engine.getNumTracks() > 1)
        menu.addItem (9020, U ("Borrar este canal..."));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor),
                        [this, track, fx, insts] (int r)
    {
        if (r == 0) return;
        if (r == 1) { scanPlugins(); return; }
        if (r == 9020) { deleteTrack (track); return; }
        if (r == 9040) { auto& tk = engine.tracks[(size_t) track]; tk.hpfOn = ! tk.hpfOn.load(); setStatus (tk.hpfOn.load() ? U ("Graves limpiados en este canal.") : U ("Filtro de graves quitado.")); return; }
        if (r >= 9050 && r <= 9053)
        {
            static const float v[] = { 0.0f, 0.3f, 0.6f, 0.9f };
            engine.tracks[(size_t) track].comp = v[r - 9050];
            setStatus (r == 9050 ? U ("Compresor apagado.") : U ("Compresor activado en este canal."));
            return;
        }
        if (r == 9060) { openAutomation (track); return; }
        if (r == 9070) { tuneTrack (track); return; }
        if (r == 9071) { fitTempoTrack (track); return; }
        if (r == 9031) { openVoices(); return; }
        if (r == 9041) { saveVoiceChain (track); return; }
        if (r == 9042) { openVoiceChain (track); return; }
        if (r == 9030)
        {
            if (! startVoiceConversion (track, false))
                setStatus (U ("No puedo: el canal no tiene audio o hay otra tarea de IA en curso."));
            return;
        }
        if (r == 9012 || r == 9013)
        {
            if (! startAudioToMidi (track, false, r == 9013 ? 1 : 0))
                setStatus (U ("No puedo: el canal no tiene audio."));
            return;
        }
        if (r == 9011)
        {
            if (! startAudioToMidi (track, false))
                setStatus (U ("No puedo: el canal no tiene audio."));
            return;
        }
        if (r >= 30000)
        {
            const int k = r - 30000;
            if (k >= insts.size()) return;
            setStatus ("Cargando " + insts[k].name + "...");
            const auto err = engine.setInstrument (track, insts[k]);
            if (err.isNotEmpty()) { setStatus ("No pude cargar el instrumento: " + err); return; }
            if (track < strips.size()) strips[track]->syncFromTrack();
            openInstrumentWindow (track);
            setStatus (insts[k].name + U (" cargado: ahora las notas suenan con \xc3\xa9l."));
            return;
        }
        if (r == 9017)
        {
            if (! startSeparation (track, false, {}, true))
                setStatus (U ("No puedo separar: el canal no tiene audio o hay otra tarea de IA en curso."));
            return;
        }
        if (r == 9010)
        {
            if (! startSeparation (track, false))
                setStatus (U ("No puedo separar: el canal no tiene audio o hay otra tarea de IA en curso."));
            return;
        }
        if (r == 9001) { openInstrumentWindow (track); return; }
        if (r == 9002) { openRoll (track); return; }
        if (r == 9003)
        {
            if (rollWin != nullptr && rollWin->track == track) rollWin.reset();
            closeWindowsFor (engine.getInstrument (track));
            engine.removeInstrument (track);
            engine.setNotes (track, {});
            if (track < strips.size()) strips[track]->syncFromTrack();
            setStatus (U ("Instrumento quitado: la pista vuelve a ser de audio."));
            return;
        }
        if (r >= 10000)
        {
            const int slot = (r - 10000) / 1000, k = (r - 10000) % 1000;
            if (k >= fx.size()) return;
            setStatus ("Cargando " + fx[k].name + "...");
            const auto err = engine.setInsert (track, slot, fx[k]);
            if (err.isNotEmpty()) { setStatus ("No pude cargar el plugin: " + err); return; }
            if (track < strips.size()) strips[track]->syncFromTrack();
            setStatus (fx[k].name + " cargado en " + engine.tracks[(size_t) track].name + ".");
            openEditor (track, slot);
            return;
        }
        const int slot = r / 100 - 1, what = r % 100;
        if (what == 1)
            openEditor (track, slot);
        else if (what == 2)
        {
            closeWindowsFor (engine.getInsert (track, slot));
            engine.removeInsert (track, slot);
            if (track < strips.size()) strips[track]->syncFromTrack();
            setStatus (U ("Efecto quitado."));
        }
    });
}

double MainComponent::viewSeconds() const
{
    return juce::jmax (30.0, std::ceil (engine.getLongestSeconds() / 10.0) * 10.0 + 10.0);
}

void MainComponent::clampView()
{
    const double full = viewSeconds();
    zoom = juce::jlimit (1.0, juce::jmax (1.0, full / 0.2), zoom);
    const double span = full / zoom;
    viewStart = juce::jlimit (0.0, juce::jmax (0.0, full - span), viewStart);
}

void MainComponent::setZoom (double z, double anchorSec)
{
    const double full = viewSeconds();
    const double oldSpan = full / zoom;
    const double rel = oldSpan > 0.0 ? juce::jlimit (0.0, 1.0, (anchorSec - viewStart) / oldSpan) : 0.5;
    zoom = z;
    clampView();
    const double newSpan = full / zoom;
    viewStart = anchorSec - rel * newSpan;
    clampView();
    for (auto* s : strips) s->setView (viewStart, newSpan);
    ruler.viewSeconds = newSpan;
    ruler.viewStart = viewStart;
    repaint();
}

bool MainComponent::handleWheel (double anchorSec, const juce::MouseWheelDetails& w, const juce::ModifierKeys& m)
{
    if (m.isCtrlDown() || m.isCommandDown())          // Ctrl + rueda: zoom hacia donde esta el raton
    {
        setZoom (zoom * (w.deltaY > 0 ? 1.25 : 0.8), anchorSec);
        return true;
    }
    if (m.isShiftDown() || w.deltaX != 0.0f)          // Shift + rueda: moverse a izquierda/derecha
    {
        const double span = viewSeconds() / zoom;
        const double d = (m.isShiftDown() ? w.deltaY : w.deltaX);
        viewStart -= d * span * 0.25;
        clampView();
        return true;
    }
    return false;                                     // rueda sola: baja y sube la lista de canales
}

bool MainComponent::selectionRange (juce::int64& a, juce::int64& b) const
{
    if (selTrack < 0 || selB <= selA)
        return false;
    a = (juce::int64) (selA * engine.getSampleRate());
    b = (juce::int64) (selB * engine.getSampleRate());
    return true;
}

void MainComponent::addStrip (int index)
{
    auto* s = strips.add (new TrackStrip (engine, index));
    s->onSeek   = [this] (double sec) { engine.setPositionFraction (sec); };
    s->onImport = [this] (int t) { importInto (t); };
    s->onFx     = [this] (int t, juce::Component* a) { showFxMenu (t, a); };
    s->onOpenRoll = [this] (int t) { openRoll (t); };
    s->onWheel = [this] (double a, const juce::MouseWheelDetails& w, const juce::ModifierKeys& m) { return handleWheel (a, w, m); };
    s->onSelect = [this] (int t, double a, double b)
    {
        if (b < 0.0) { selTrack = -1; }
        else         { selTrack = t; selA = a; selB = b; }
        for (int k = 0; k < strips.size(); ++k)
        {
            strips[k]->setSelection (k == selTrack, selA, selB);
            strips[k]->setSelectedTrack (k == selTrack);
        }
    };
    s->onShift = [this] (int t, double secs)
    {
        if (engine.tracks[(size_t) t].isInstrument.load())
        {
            const double beats = secs * engine.bpm.load() / 60.0;
            auto nv = engine.getNotes (t);
            double minStart = 1e9;
            for (auto& n : nv) minStart = juce::jmin (minStart, n.start);
            if (nv.empty()) return;
            const double d = juce::jmax (beats, -minStart);      // no pasar del inicio
            for (auto& n : nv) n.start += d;
            engine.setNotes (t, std::move (nv));
            lastEdited = t;
            setStatus (U ("Notas movidas ") + juce::String (d * 60.0 / engine.bpm.load(), 2) + " s en " + engine.tracks[(size_t) t].name + ".");
            return;
        }
        if (engine.shiftTrack (t, (juce::int64) (secs * engine.getSampleRate())))
        {
            lastEdited = t;
            setStatus (U ("Audio movido ") + juce::String (secs, 2) + " s en " + engine.tracks[(size_t) t].name + ".");
        }
    };
    s->onClipsChanged = [this] (int)
    {
        for (auto* st : strips) st->repaint();
        content.repaint();
    };
    s->trackAtScreen = [this] (juce::Point<int> sp) -> int
    {
        for (int k = 0; k < strips.size(); ++k)
            if (strips[k]->getScreenBounds().contains (sp)) return k;
        return -1;
    };
    s->onStatus = [this] (const juce::String& m) { setStatus (m); };
    content.addAndMakeVisible (s);
    noFocus (*s);
}

void MainComponent::syncStripCount()
{
    const int n = engine.getNumTracks();
    while (strips.size() < n)
        addStrip (strips.size());
    while (strips.size() > n)
        strips.removeLast();
    if (selTrack >= n)
        selTrack = -1;
    layoutTracks();
}

void MainComponent::layoutTracks()
{
    const int w = juce::jmax (400, viewport.getMaximumVisibleWidth());
    int y = 0;
    for (auto* s : strips)
    {
        s->setBounds (0, y, w, rowH);
        y += rowH;
    }
    addTrackBtn.setBounds (12, y + 8, 190, 36);
    addInstBtn.setBounds (212, y + 8, 230, 36);
    content.setSize (w, y + 60);
}

void MainComponent::zoomRows (float dy)
{
    const int old = rowH;
    rowH = juce::jlimit (60, 420, (int) std::round ((float) rowH * (dy > 0.0f ? 1.15f : 0.87f)));
    if (rowH == old) return;
    const double mid = (double) (viewport.getViewPositionY() + viewport.getMaximumVisibleHeight() / 2) / (double) juce::jmax (1, old);
    layoutTracks();
    viewport.setViewPosition (viewport.getViewPositionX(), juce::jmax (0, (int) (mid * rowH) - viewport.getMaximumVisibleHeight() / 2));
    repaint();
}

void MainComponent::syncAll()
{
    syncStripCount();
    for (auto* s : strips) s->syncFromTrack();
    bpmLabel.setText (juce::String (juce::roundToInt (engine.bpm.load())), juce::dontSendNotification);
    metroBtn.setToggleState (engine.metronome.load(), juce::dontSendNotification);
    inGainSlider.setValue (engine.inputGainDb.load(), juce::dontSendNotification);
    repaint();
}

namespace
{
    const char* brainPrompt =
        "Eres Jhivi, el asistente de un DAW (programa de produccion musical). Hablas espanol, breve y claro. "
        "Convierte la peticion del usuario en acciones sobre el DAW. Responde SOLO con un JSON asi: "
        "{\"say\": \"frase corta para el usuario\", \"actions\": [ ... ]}. Los canales se numeran desde 1 (mira el estado). "
        "Acciones disponibles (campo \"do\"):\n"
        "{\"do\":\"volume\",\"track\":1,\"db\":-3,\"relative\":true}  (relative=true suma/resta dB; false = valor absoluto, de -60 a 6)\n"
        "{\"do\":\"reverb\",\"track\":1,\"amount\":0.3}  (0 a 1)\n"
        "{\"do\":\"pan\",\"track\":1,\"pan\":-0.5}  (-1 izquierda, 0 centro, 1 derecha)\n"
        "{\"do\":\"mute\",\"track\":1,\"on\":true}   {\"do\":\"solo\",\"track\":1,\"on\":true}\n"
        "{\"do\":\"bpm\",\"value\":95}   {\"do\":\"metronome\",\"on\":true}\n"
        "{\"do\":\"transport\",\"value\":\"play|stop|rewind|record\",\"track\":1}\n"
        "{\"do\":\"new_track\"}   {\"do\":\"rename\",\"track\":1,\"name\":\"Voz\"}   {\"do\":\"undo\"}\n"
        "{\"do\":\"generate\",\"style\":\"hiphop 80s oscuro\",\"seconds\":60}  (crea una cancion con IA)\n"
        "{\"do\":\"separate\",\"track\":1}  (separa voz, bateria, bajo y otros)\n"
        "{\"do\":\"convert_voice\",\"track\":1}  (cambia la voz cantada de un canal por otra voz, pidiendo una muestra al usuario)\n"
        "{\"do\":\"harmonies\",\"track\":1,\"semitones\":[4,7]}  (CREA armonias: copias del canal a otro tono, cada una en un canal nuevo. Los numeros son SEMITONOS, no volumen)\n"
        "{\"do\":\"open_roll\",\"track\":1}  (abre el piano roll de un canal MIDI o de instrumento)\n"
        "{\"do\":\"to_midi\",\"track\":1}  (saca las notas de un canal de audio y las abre en el piano roll)\n"
        "{\"do\":\"auto_mix\",\"mix\":true,\"master\":true,\"target\":-14}  (mezcla y master automaticos)\n"
        "{\"do\":\"melody\",\"key\":\"la\",\"mode\":\"minor\",\"bars\":8}  (crea una melodia y acordes MIDI; key = do, re, mi, fa, sol, la, si; mode minor|major)\n"
        "{\"do\":\"lyrics\",\"style\":\"trap oscuro, 140 bpm\",\"text\":\"[verse]\\nlinea 1\\nlinea 2\\n[chorus]\\nlinea 3\"}  "
        "(escribe una letra COMPLETA en text, con etiquetas [verse] y [chorus], y la pone en el panel de Generar cancion)\n"
        "Reglas: usa solo canales que existan; si la peticion es una pregunta o consejo, responde en \"say\" y deja \"actions\" vacio; "
        "no inventes acciones; para 'mas fuerte/mas bajo' usa volume relative con +-3 dB (+-6 si dice mucho). "
        "Si no sabes a que canal se refiere, pregunta en \"say\" sin actions.";
}

namespace
{
    juce::String plainName (juce::String s)
    {
        s = s.toLowerCase();
        const char* from[] = { "\xc3\xa1", "\xc3\xa9", "\xc3\xad", "\xc3\xb3", "\xc3\xba", "\xc3\xbc", "\xc3\xb1" };
        const char* to[]   = { "a", "e", "i", "o", "u", "u", "n" };
        for (int i = 0; i < 7; ++i)
            s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
        s = s.replaceCharacter ('-', ' ').replaceCharacter ('_', ' ').replaceCharacter (',', ' ');
        while (s.contains ("  ")) s = s.replace ("  ", " ");
        return s.trim();
    }
}

void MainComponent::nudgeBpm (int delta)
{
    if (juce::ModifierKeys::currentModifiers.isShiftDown())
        delta *= 5;
    const int v = juce::jlimit (40, 300, juce::roundToInt (engine.bpm.load()) + delta);
    engine.bpm = v;
    engine.panic = true;
    bpmLabel.setText (juce::String (v), juce::dontSendNotification);
}


//==============================================================================
// Edicion de clips, plantillas, afinar y tempo, automatizacion
int MainComponent::editTargetTrack() const
{
    if (selTrack >= 0) return selTrack;
    if (lastEdited >= 0) return lastEdited;
    return -1;
}

void MainComponent::showEditMenu()
{
    juce::int64 a = 0, b = 0;
    const bool hasSel = selectionRange (a, b);
    const int target = editTargetTrack();
    juce::PopupMenu m;
    m.addItem (1, U ("Copiar el tramo seleccionado"), hasSel);
    m.addItem (2, U ("Cortar el tramo seleccionado"), hasSel);
    m.addItem (3, U ("Pegar en el cursor (en el canal elegido)"), engine.hasAudioClipboard() && target >= 0);
    m.addItem (4, U ("Duplicar el tramo (queda justo despu\xc3\xa9s)"), hasSel);
    m.addSeparator();
    m.addItem (10, "Subir 3 dB", hasSel);
    m.addItem (11, "Bajar 3 dB", hasSel);
    m.addItem (12, "Fundido de entrada", hasSel);
    m.addItem (13, "Fundido de salida", hasSel);
    m.addItem (14, U ("Invertir (al rev\xc3\xa9s)"), hasSel);
    m.addItem (15, "Normalizar el tramo (-1 dB)", hasSel);
    m.addSeparator();
    {
        juce::PopupMenu al;
        const bool canAlign = (hasSel || target >= 0);
        al.addItem (40, U ("A negras (1/4)"), canAlign);
        al.addItem (41, U ("A corcheas (1/8)"), canAlign);
        al.addItem (42, U ("A semicorcheas (1/16)"), canAlign);
        m.addSubMenu (U ("Poner la voz a tiempo (al tempo de la canci\xc3\xb3n)"), al, canAlign);
    }
    m.addSeparator();
    m.addItem (30, U ("Ruido 1: usar el tramo seleccionado como muestra (solo ruido)"), hasSel);
    m.addItem (31, engine.hasNoiseProfile() ? U ("Ruido 2: quitar el ruido del tramo seleccionado (o de todo el canal)")
                                            : U ("Ruido 2: quitar el ruido (primero haz el paso 1)"),
              engine.hasNoiseProfile() && (hasSel || target >= 0));
    m.addSeparator();
    m.addItem (20, U ("Rehacer"), target >= 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&editBtn), [this, a, b, target] (int r)
    {
        if (r == 0) return;
        if (r == 3)
        {
            const auto at = (juce::int64) (engine.getPositionSeconds() * engine.getSampleRate());
            if (engine.pasteAt (target, at)) { lastEdited = target; setStatus (U ("Pegado en el cursor (puedes deshacerlo).")); }
            return;
        }
        if (r == 20) { redoBtn.onClick(); return; }
        if (r >= 40 && r <= 42)
        {
            const int tr = selTrack >= 0 ? selTrack : target;
            if (tr < 0) return;
            juce::int64 from = a, to = b;
            if (selTrack < 0) { from = 0; to = engine.tracks[(size_t) tr].length.load(); }
            const double grid = r == 40 ? 1.0 : r == 41 ? 0.5 : 0.25;
            int moved = 0;
            if (engine.alignToTempo (tr, from, to, grid, moved))
            {
                lastEdited = tr;
                setStatus (U ("Voz a tiempo: mov\xc3\xad ") + juce::String (moved) + U (" entradas a la rejilla de ")
                           + juce::String (juce::roundToInt (engine.bpm.load())) + U (" BPM (puedes deshacerlo con Deshacer audio)."));
            }
            else
                setStatus (U ("No encontr\xc3\xa9 entradas de voz que mover (o ya est\xc3\xa1n a tiempo). Revisa que el BPM del proyecto sea el de la canci\xc3\xb3n."));
            return;
        }
        if (r == 30)
        {
            if (selTrack < 0) return;
            if (engine.captureNoiseProfile (selTrack, a, b))
                setStatus (U ("Muestra de ruido guardada. Ahora selecciona todo el audio (o nada, para todo el canal) y elige Edici\xc3\xb3n > Ruido 2."));
            else
                setStatus (U ("El tramo de ruido es muy corto: selecciona al menos medio segundo de silencio antes de que empiece el audio."));
            return;
        }
        if (r == 31)
        {
            int t = selTrack >= 0 ? selTrack : target;
            if (t < 0) return;
            juce::int64 from = a, to = b;
            if (selTrack < 0) { from = 0; to = engine.tracks[(size_t) t].length.load(); }
            setStatus (U ("Quitando el ruido..."));
            if (engine.denoiseRange (t, from, to))
            {
                lastEdited = t;
                setStatus (U ("Ruido quitado (puedes deshacerlo con Deshacer audio)."));
            }
            else
                setStatus (U ("No pude quitar el ruido de ese tramo."));
            return;
        }
        if (selTrack < 0) return;
        const int t = selTrack;
        bool ok = false;
        juce::String msg;
        switch (r)
        {
            case 1:  ok = engine.copyRange (t, a, b);  msg = U ("Tramo copiado. Usa Edici\xc3\xb3n > Pegar."); break;
            case 2:  ok = engine.cutRange (t, a, b);   msg = U ("Tramo cortado. Usa Edici\xc3\xb3n > Pegar."); break;
            case 4:  ok = engine.duplicateRange (t, a, b); msg = U ("Tramo duplicado."); break;
            case 10: ok = engine.gainRange (t, a, b, 3.0);  msg = U ("Tramo +3 dB."); break;
            case 11: ok = engine.gainRange (t, a, b, -3.0); msg = U ("Tramo -3 dB."); break;
            case 12: ok = engine.fadeRange (t, a, b, true);  msg = U ("Fundido de entrada aplicado."); break;
            case 13: ok = engine.fadeRange (t, a, b, false); msg = U ("Fundido de salida aplicado."); break;
            case 14: ok = engine.reverseRange (t, a, b); msg = U ("Tramo invertido."); break;
            case 15: ok = engine.normalizeRange (t, a, b, -1.0); msg = U ("Tramo normalizado."); break;
            default: break;
        }
        if (ok)
        {
            lastEdited = t;
            setStatus (msg);
            if (r == 2)
            {
                selTrack = -1;
                for (auto* st : strips) { st->setSelection (false, 0, 0); st->setSelectedTrack (false); }
            }
        }
        else
            setStatus (U ("No pude hacer eso con el tramo."));
    });
}

void MainComponent::applyTemplate (const juce::String& name, double bpm, const std::vector<TemplateTrack>& chans)
{
    rollWin.reset();
    autoWin.reset();
    pluginWindows.clear();
    mixerWin.reset();
    engine.newProject (chans, bpm);
    currentProject = juce::File();
    jhivi.clearUndo();
    selTrack = -1; lastEdited = -1;
    syncStripCount();
    syncAll();
    setStatus (U ("Proyecto nuevo: ") + name + ". " + U ("Graba o importa audio en cada canal."));
}

void MainComponent::showTemplateMenu()
{
    juce::PopupMenu m;
    m.addItem (1, U ("Proyecto vac\xc3\xado (4 canales)"));
    m.addSeparator();
    m.addItem (2, U ("Rap / Trap  (140 BPM): Beat, Voz, Dobles, Ad-libs"));
    m.addItem (3, U ("Pop  (100 BPM): Voz, Coros, Instrumental, Bajo"));
    m.addItem (4, U ("Reggaet\xc3\xb3n  (95 BPM): Beat, Voz, Coros, Melod\xc3\xad" "a (MIDI)"));
    m.addItem (5, U ("Lo-fi  (80 BPM): Bater\xc3\xad" "a, Bajo, Melod\xc3\xad" "a (MIDI), Voz"));
    m.addItem (6, U ("Grabar voz sobre un beat  (120 BPM)"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&newBtn), [this] (int r)
    {
        if (r == 0) return;
        const juce::uint32 pink = 0xffe0409a, blue = 0xff3d7be0, green = 0xff3fa66b, orange = 0xffe08a2e, purple = 0xff8a5cd0;
        juce::String name;
        double bpm = 120.0;
        std::vector<TemplateTrack> c;
        switch (r)
        {
            case 1: name = U ("vac\xc3\xado"); c = { { "Canal 1", 0, false }, { "Canal 2", 0, false }, { "Canal 3", 0, false }, { "Canal 4", 0, false } }; break;
            case 2: name = "Rap / Trap"; bpm = 140; c = { { "Beat", blue, false }, { "Voz", pink, false }, { "Dobles", purple, false }, { "Ad-libs", orange, false } }; break;
            case 3: name = "Pop"; bpm = 100; c = { { "Voz", pink, false }, { "Coros", purple, false }, { "Instrumental", blue, false }, { "Bajo", green, false } }; break;
            case 4: name = U ("Reggaet\xc3\xb3n"); bpm = 95; c = { { "Beat", blue, false }, { "Voz", pink, false }, { "Coros", purple, false }, { U ("Melod\xc3\xad" "a"), orange, true } }; break;
            case 5: name = "Lo-fi"; bpm = 80; c = { { U ("Bater\xc3\xad" "a"), blue, false }, { "Bajo", green, false }, { U ("Melod\xc3\xad" "a"), orange, true }, { "Voz", pink, false } }; break;
            case 6: name = "Voz sobre un beat"; c = { { "Beat", blue, false }, { "Voz", pink, false } }; break;
            default: return;
        }
        juce::Component::SafePointer<MainComponent> sp (this);
        juce::NativeMessageBox::showAsync (
            juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, U ("Proyecto nuevo"),
                                                          U ("Esto cierra el proyecto actual. Si no lo guardaste, se pierde. \xc2\xbf" "Continuar?"),
                                                          "Continuar", "Cancelar"),
            [sp, name, bpm, c] (int result)
            {
                if (sp == nullptr || result != 0) return;
                sp->applyTemplate (name, bpm, c);
            });
    });
}

void MainComponent::openAutomation (int track)
{
    if (track < 0 || track >= engine.getNumTracks()) return;
    juce::Component::SafePointer<MainComponent> sp (this);
    autoWin = std::make_unique<AutomationWindow> (engine, track, engine.tracks[(size_t) track].name, [sp] (AutomationWindow*)
    {
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) sp->autoWin.reset(); });
    });
}

void MainComponent::runAudioJob (const juce::String& busyText, int track,
                                 std::function<bool (const juce::AudioBuffer<float>&, int, juce::AudioBuffer<float>&, const std::function<bool()>&, juce::String&)> fn)
{
    if (job.busy())
    {
        setStatus (U ("Estoy terminando otra tarea de audio, espera un momento."));
        return;
    }
    auto in = std::make_shared<juce::AudioBuffer<float>>();
    int len = 0;
    if (! engine.getAudioCopy (track, *in, len))
    {
        setStatus (U ("Ese canal no tiene audio."));
        return;
    }
    engine.stop();
    setStatus (busyText);
    juce::Component::SafePointer<MainComponent> sp (this);
    job.launch ([sp, in, len, track, fn] (BackgroundJob& j)
    {
        auto out = std::make_shared<juce::AudioBuffer<float>>();
        juce::String report;
        const bool ok = fn (*in, len, *out, [&j] { return j.threadShouldExit(); }, report);
        if (j.threadShouldExit()) return;
        juce::MessageManager::callAsync ([sp, ok, out, track, report]
        {
            if (sp == nullptr) return;
            if (ok && out->getNumSamples() > 0 && track < sp->engine.getNumTracks()
                && sp->engine.replaceAudio (track, *out, out->getNumSamples()))
            {
                sp->lastEdited = track;
                sp->syncAll();
                sp->setStatus (U ("Listo. ") + report + U (" Puedes deshacerlo con Deshacer audio."));
            }
            else
                sp->setStatus (report.isNotEmpty() ? report : U ("No pude procesar ese audio."));
        });
    });
}

void MainComponent::tuneTrack (int track)
{
    if (track < 0 || track >= engine.getNumTracks() || engine.tracks[(size_t) track].length.load() <= 0)
    {
        setStatus (U ("Ese canal no tiene audio."));
        return;
    }
    auto* aw = new juce::AlertWindow (U ("Afinar la voz"),
                                      U ("Corrige las notas desafinadas. Funciona mejor con una voz sola (sin m\xc3\xbasica de fondo): "
                                         "si tienes una canci\xc3\xb3n completa, primero sep\xc3\xa1" "rala en pistas."),
                                      juce::MessageBoxIconType::NoIcon, this);
    juce::StringArray scales;
    scales.add (U ("Crom\xc3\xa1tica (cualquier nota, redondea a semitonos)"));
    for (int i = 0; i < 12; ++i) scales.add (dsptools::rootName (i) + " mayor");
    for (int i = 0; i < 12; ++i) scales.add (dsptools::rootName (i) + " menor");
    aw->addComboBox ("scale", scales, U ("Escala de la canci\xc3\xb3n:"));
    aw->addComboBox ("str", juce::StringArray (U ("Suave (50%)"), U ("Natural (80%)"), U ("Total (100%, efecto rob\xc3\xb3tico)")), "Fuerza:");
    if (auto* c = aw->getComboBoxComponent ("str")) c->setSelectedItemIndex (1, juce::dontSendNotification);
    aw->addButton ("Afinar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> sp (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, track] (int result)
    {
        if (sp == nullptr || result != 1) return;
        const int si = aw->getComboBoxComponent ("scale")->getSelectedItemIndex();
        const int sti = aw->getComboBoxComponent ("str")->getSelectedItemIndex();
        dsptools::TuneOptions o;
        if (si >= 1 && si <= 12) { o.rootPc = si - 1; o.minor = false; }
        else if (si >= 13) { o.rootPc = si - 13; o.minor = true; }
        o.strength = sti == 0 ? 0.5f : (sti == 1 ? 0.8f : 1.0f);
        const double sr = sp->engine.getSampleRate();
        sp->runAudioJob (U ("Afinando la voz... (puede tardar un poco)"), track,
                         [o, sr] (const juce::AudioBuffer<float>& in, int len, juce::AudioBuffer<float>& out,
                                  const std::function<bool()>& cancelled, juce::String& report)
                         {
                             return dsptools::autotune (in, len, sr, o, out, cancelled, report);
                         });
    }), true);
}

void MainComponent::fitTempoTrack (int track)
{
    if (track < 0 || track >= engine.getNumTracks() || engine.tracks[(size_t) track].length.load() <= 0)
    {
        setStatus (U ("Ese canal no tiene audio."));
        return;
    }
    juce::AudioBuffer<float> tmp;
    int len = 0;
    double detected = 0.0;
    if (engine.getAudioCopy (track, tmp, len))
        detected = dsptools::detectBpm (tmp, len, engine.getSampleRate());
    const double proj = engine.bpm.load();
    auto* aw = new juce::AlertWindow (U ("Ajustar al tempo"),
                                      U ("El proyecto est\xc3\xa1 a ") + juce::String (proj, 1) + U (" BPM. Escribe los BPM que tiene este audio y lo "
                                         "acelero o ralentizo sin cambiar el tono.")
                                      + (detected > 0.0 ? U ("\nTempo detectado (aproximado): ") + juce::String (detected, 1) + " BPM." : juce::String()),
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("bpm", detected > 0.0 ? juce::String (detected, 1) : juce::String(), "BPM del audio:");
    aw->addButton ("Ajustar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> sp (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, track, proj] (int result)
    {
        if (sp == nullptr || result != 1) return;
        const double orig = aw->getTextEditorContents ("bpm").getDoubleValue();
        if (orig < 40.0 || orig > 300.0) { sp->setStatus (U ("Escribe unos BPM entre 40 y 300.")); return; }
        const double ratio = orig / proj;          // 100 -> 120: dura menos
        if (std::abs (ratio - 1.0) < 0.003) { sp->setStatus (U ("Ya est\xc3\xa1 al mismo tempo.")); return; }
        if (ratio < 0.5 || ratio > 2.0) { sp->setStatus (U ("La diferencia de tempo es demasiado grande (m\xc3\xa1ximo el doble o la mitad).")); return; }
        sp->runAudioJob (U ("Ajustando el tempo..."), track,
                         [ratio, orig, proj] (const juce::AudioBuffer<float>& in, int len, juce::AudioBuffer<float>& out,
                                              const std::function<bool()>& cancelled, juce::String& report)
                         {
                             report = juce::String (orig, 1) + " a " + juce::String (proj, 1) + " BPM.";
                             return dsptools::timeStretch (in, len, ratio, out, cancelled);
                         });
    }), true);
}

void MainComponent::deleteTrack (int track)
{
    if (engine.getNumTracks() <= 1)
    {
        setStatus (U ("Tiene que quedar al menos un canal."));
        return;
    }
    if (track < 0 || track >= engine.getNumTracks()) return;
    const auto name = engine.tracks[(size_t) track].name;
    juce::Component::SafePointer<MainComponent> sp (this);
    juce::NativeMessageBox::showAsync (
        juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon,
                                                      U ("Borrar canal"),
                                                      U ("\xc2\xbf" "Borrar el canal \"") + name + U ("\"? No se puede deshacer."),
                                                      "Borrar", "Cancelar"),
        [sp, track, name] (int result)
        {
            if (sp == nullptr || result != 0) return;      // 0 = primer boton (Borrar)
            auto& eng = sp->engine;
            if (track >= eng.getNumTracks()) return;
            // cerrar todo lo que apunte a canales que van a moverse
            sp->rollWin.reset();
            for (int s = 0; s < Track::maxInserts; ++s)
                sp->closeWindowsFor (eng.getInsert (track, s));
            sp->closeWindowsFor (eng.getInstrument (track));
            eng.removeTrack (track);
            sp->jhivi.clearUndo();
            sp->syncStripCount();
            sp->syncAll();
            sp->setStatus (U ("Canal borrado: ") + name);
        });
}

// Dictado: hablas al microfono, Whisper (en tu PC) lo pasa a texto y se envia a Jhivi
void MainComponent::toggleDictation()
{
    if (dictBusy) return;
    if (engine.isDictating()) { finishDictation(); return; }
    if (engine.getSampleRate() <= 0.0)
    {
        chat.addLine ("Jhivi", U ("No tengo micr\xc3\xb3" "fono: elige la entrada en Audio..."));
        return;
    }
    dictBuf.clear();
    dictStartMs = juce::Time::getMillisecondCounterHiRes();
    engine.startDictation();
    chat.setMicState (1);
}

void MainComponent::finishDictation()
{
    engine.stopDictation();
    engine.readDictation (dictBuf);
    const double sr = engine.getSampleRate();
    if (dictBuf.size() < (size_t) (sr * 0.4))
    {
        chat.setMicState (0);
        chat.addLine ("Jhivi", U ("No te o\xc3\xad nada. Pulsa Mic y habla un poco m\xc3\xa1s."));
        return;
    }
    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output");
    dir.createDirectory();
    const auto wav = dir.getChildFile ("dictado_jhivi.wav");
    wav.deleteFile();
    {
        juce::AudioBuffer<float> b (1, (int) dictBuf.size());
        b.copyFrom (0, 0, dictBuf.data(), (int) dictBuf.size());
        const float pk = b.getMagnitude (0, b.getNumSamples());
        if (pk > 0.0001f && pk < 0.5f) b.applyGain (0.5f / pk);              // voz bajita: se sube para que se entienda mejor
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::OutputStream> os (wav.createOutputStream());
        if (os != nullptr)
            if (auto* w = fmt.createWriterFor (os.get(), sr, 1, 16, {}, 0))
            {
                os.release();
                std::unique_ptr<juce::AudioFormatWriter> writer (w);
                writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
    }
    dictBuf.clear();
    dictBusy = true;
    chat.setMicState (2);
    juce::Component::SafePointer<MainComponent> sp (this);
    songClient.transcribe (wav, U ("Jhivi, Pillo Studio, canal, voz, beat, coros, reverb, eco, compresor, ecualizador, mezcla, master, tempo, BPM, volumen, pan."),
        [sp] (juce::String m) { if (sp != nullptr) sp->setStatus (m); },
        [sp] (juce::String text, juce::String err)
        {
            if (sp == nullptr) return;
            sp->dictBusy = false;
            sp->chat.setMicState (0);
            if (err.isNotEmpty()) { sp->chat.addLine ("Jhivi", U ("No pude entenderte: ") + err); return; }
            if (text.isEmpty()) { sp->chat.addLine ("Jhivi", U ("No entend\xc3\xad nada. \xc2\xbfLo repites?")); return; }
            sp->sendChat (text);
        });
}

void MainComponent::sendChat (const juce::String& text)
{
    chat.addLine (U ("T\xc3\xba"), text);

    // Frases largas o con varias ordenes: directo al modelo (las reglas solo cogerian una parte)
    const int nWords = juce::StringArray::fromTokens (text.trim(), " ", "").size();
    const bool complex = nWords >= 8 || text.containsChar (',') || text.containsChar ('"')
                         || text.containsIgnoreCase (" y ") || text.containsIgnoreCase (" luego ")
                         || text.containsIgnoreCase (" despues ") || text.containsIgnoreCase (" tambien ");
    juce::String ruleReply;
    if (! (complex && ! llmBroken))
    {
        ruleReply = jhivi.handle (text);
        if (jhivi.lastUnderstood || llmBroken)
        {
            chat.addLine ("Jhivi", ruleReply);
            return;
        }
    }
    if (llm.isBusy())
    {
        chat.addLine ("Jhivi", U ("Sigo pensando en lo anterior, dame un momento."));
        return;
    }
    chat.addLine ("Jhivi", U ("Pensando... (la primera vez tarda m\xc3\xa1s porque carga el modelo)"));
    // Pista para el modelo: canales cuyo nombre aparece en la frase (y su version MIDI si habla de MIDI/notas)
    juce::String hint;
    {
        const auto q = plainName (text);
        const bool midiWords = q.contains ("midi") || q.contains ("notas") || q.contains ("piano roll");
        int best = 0;
        for (int i = 0; i < engine.getNumTracks(); ++i)
        {
            const auto nm = plainName (engine.tracks[(size_t) i].name);
            if (nm.length() >= 3 && q.contains (nm) && ! nm.endsWith (" midi"))
                best = juce::jmax (best, nm.length());
        }
        for (int i = 0; i < engine.getNumTracks(); ++i)
        {
            const auto raw = engine.tracks[(size_t) i].name;
            const auto nm = plainName (raw);
            const bool isMidiName = nm.endsWith (" midi");
            const bool direct = nm.length() >= 3 && q.contains (nm) && nm.length() == best && ! isMidiName;
            const bool midiTwin = midiWords && isMidiName && best > 0 && nm.startsWith (plainName (raw).substring (0, 0))
                                  && q.contains (nm.dropLastCharacters (5)) && nm.dropLastCharacters (5).length() == best;
            if (direct || midiTwin || (isMidiName && q.contains (nm)))
                hint << "El usuario menciona el canal " << (i + 1) << " (\"" << raw << "\"). ";
        }
        if (hint.isNotEmpty())
            hint = "\nIMPORTANTE: " + hint + "Usa EXACTAMENTE esos numeros de canal. Si pide algo del MIDI, usa el canal cuyo nombre termina en MIDI.";
    }
    const auto system = juce::String (brainPrompt) + "\nEstado actual:\n" + jhivi.describeState() + hint;
    juce::Component::SafePointer<MainComponent> sp (this);
    llm.ask (system, text, [sp, ruleReply, text] (juce::String json, juce::String err)
    {
        if (sp == nullptr) return;
        if (err.isNotEmpty())
        {
            sp->llmBroken = true;
            auto m = ruleReply.isEmpty() ? sp->jhivi.handle (text) : ruleReply;
            if (! sp->llmHintShown)
            {
                sp->llmHintShown = true;
                m += juce::String::fromUTF8 ("\n(Para que entienda frases libres necesito el cerebro local: ") + err + ")";
            }
            sp->chat.addLine ("Jhivi", m);
            return;
        }
        auto v = juce::JSON::parse (json);
        const auto say = v["say"].toString().trim();
        const auto done = sp->jhivi.applyActions (v["actions"]);
        juce::String out = say;
        if (done.isNotEmpty())
            out += (out.isNotEmpty() ? "\n" : "") + done;
        if (out.isEmpty())
            out = ruleReply.isEmpty() ? juce::String::fromUTF8 ("No he sabido qu\xc3\xa9 hacer con eso. \xc2\xbf" "Me lo dices de otra forma?") : ruleReply;
        sp->chat.addLine ("Jhivi", out);
    });
}

void MainComponent::positionChat()
{
    const auto b = bubble.getBounds();
    const int w = chat.getWidth(), h = chat.getHeight();
    int x = b.getX() - w - 8;
    if (x < 8)
        x = b.getRight() + 8;
    x = juce::jlimit (8, juce::jmax (8, getWidth() - w - 8), x);
    int y = juce::jlimit (8, juce::jmax (8, getHeight() - h - 8), b.getBottom() - h);
    chat.setTopLeftPosition (x, y);
}

void MainComponent::toggleChat()
{
    if (chat.isVisible())
    {
        chat.setVisible (false);
        return;
    }
    positionChat();
    chat.setVisible (true);
    chat.toFront (true);
    chat.focusInput();
    bubble.greet();
}

void MainComponent::saveBubblePosition()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PilloStudio");
    dir.createDirectory();
    dir.getChildFile ("ui.ini").replaceWithText (juce::String (bubble.getX()) + "," + juce::String (bubble.getY()));
}

void MainComponent::toggleRecord()
{
    if (engine.isRecording())
    {
        engine.stop();
        setStatus (U ("Grabaci\xc3\xb3n detenida."));
        return;
    }
    bool any = false;
    for (auto& t : engine.tracks) any = any || t.armed.load();
    if (! any)
    {
        // si hay un canal seleccionado (de audio) se graba en ese; si no, en el primero
        int target = 0;
        if (selTrack >= 0 && selTrack < engine.getNumTracks() && ! engine.tracks[(size_t) selTrack].isInstrument.load()) target = selTrack;
        engine.tracks[(size_t) target].armed = true;
        syncAll();
    }
    // aviso si la entrada parece ser "lo que suena en el PC" en vez del microfono
    {
        const auto in = engine.getDeviceManager().getAudioDeviceSetup().inputDeviceName.toLowerCase();
        if (in.contains ("mezcla") || in.contains ("stereo mix") || in.contains ("what u hear") || in.contains ("loopback") || in.contains ("cable output"))
        {
            setStatus (U ("La entrada de audio es \"") + engine.getDeviceManager().getAudioDeviceSetup().inputDeviceName
                       + U ("\": eso graba lo que suena en el PC. Elige tu micr\xc3\xb3" "fono en Audio..."));
            return;
        }
    }
    if (engine.startRecording())
    {
        juce::String armedNames;
        for (auto& t : engine.tracks) if (t.armed.load() && ! t.isInstrument.load()) armedNames += (armedNames.isEmpty() ? "" : ", ") + t.name;
        setStatus (U ("Grabando en: ") + armedNames + U (". Latencia compensada: ") + juce::String (juce::roundToInt (1000.0 * engine.getRecordLatencySamples() / juce::jmax (1.0, engine.getSampleRate()))) + " ms.");
    }
}

void MainComponent::importInto (int track)
{
    chooser = std::make_unique<juce::FileChooser> (U ("Elige un audio"), juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, track] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File())
            return;
        const bool ok = engine.importFile (track, f);
        setStatus (ok ? "Importado: " + f.getFileName() : U ("No pude leer ese archivo."));
        if (ok) offerDetectedTempo (track);
    });
}

void MainComponent::exportMix()
{
    chooser = std::make_unique<juce::FileChooser> ("Guardar mezcla",
                  juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("mezcla_pillo.wav"), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File())
            return;
        f = f.withFileExtension ("wav");
        setStatus (engine.exportMix (f) ? "Mezcla guardada: " + f.getFileName() : U ("No hay audio que exportar."));
    });
}

void MainComponent::saveProject()
{
    chooser = std::make_unique<juce::FileChooser> ("Guardar proyecto",
                  juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("mi_cancion.pillo"), "*.pillo");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File())
            return;
        f = f.withFileExtension ("pillo");
        const bool ok = engine.saveProject (f);
        if (ok) currentProject = f;
        setStatus (ok ? "Proyecto guardado: " + f.getFileName() : U ("No pude guardar el proyecto."));
    });
}

// Guarda los cambios en el proyecto actual sin preguntar (si aun no tiene archivo, pide el nombre)
void MainComponent::saveChangesNow()
{
    if (currentProject.getFullPathName().isEmpty())
    {
        saveProject();
        return;
    }
    setStatus (engine.saveProject (currentProject) ? U ("Cambios guardados en ") + currentProject.getFileName()
                                                   : U ("No pude guardar los cambios del proyecto."));
}

// Cadenas de voz: guardar y abrir los efectos de un canal (orden, ajustes y bypass) en un archivo .cadena
namespace
{
    juce::File chainsDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("cadenas");
        d.createDirectory();
        return d;
    }
}

void MainComponent::saveVoiceChain (int track)
{
    if (track < 0 || track >= engine.getNumTracks()) return;
    bool any = false;
    for (int s = 0; s < Track::maxInserts; ++s) if (engine.getInsert (track, s) != nullptr) any = true;
    if (! any) { setStatus (U ("Este canal no tiene efectos que guardar.")); return; }

    chooser = std::make_unique<juce::FileChooser> (U ("Guardar cadena de voz"),
                  chainsDir().getChildFile (juce::File::createLegalFileName (engine.tracks[(size_t) track].name) + ".cadena"), "*.cadena");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, track] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File() || track >= engine.getNumTracks()) return;
        f = f.withFileExtension ("cadena");
        auto& t = engine.tracks[(size_t) track];
        auto* root = new juce::DynamicObject();
        root->setProperty ("pilloCadena", 1);
        root->setProperty ("name", f.getFileNameWithoutExtension());
        juce::Array<juce::var> fx;
        juce::StringArray names;
        for (int s = 0; s < Track::maxInserts; ++s)
            if (auto* p = engine.getInsert (track, s))
            {
                auto* fo = new juce::DynamicObject();
                if (auto xml = p->getPluginDescription().createXml())
                    fo->setProperty ("desc", xml->toString());
                juce::MemoryBlock mb;
                p->getStateInformation (mb);
                fo->setProperty ("state", mb.toBase64Encoding());
                fo->setProperty ("slot", s);
                fo->setProperty ("bypass", t.insertBypass[s].load());
                fx.add (juce::var (fo));
                names.add (p->getName());
            }
        root->setProperty ("inserts", fx);
        const bool ok = f.replaceWithText (juce::JSON::toString (juce::var (root)));
        setStatus (ok ? U ("Cadena \"") + f.getFileNameWithoutExtension() + U ("\" guardada: ") + names.joinIntoString (" > ")
                      : U ("No pude guardar la cadena."));
    });
}

void MainComponent::openVoiceChain (int track)
{
    if (track < 0 || track >= engine.getNumTracks()) return;
    chooser = std::make_unique<juce::FileChooser> (U ("Abrir cadena de voz"), chainsDir(), "*.cadena");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, track] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile() || track >= engine.getNumTracks()) return;
        const auto root = juce::JSON::parse (f);
        auto* fx = root["inserts"].getArray();
        if (fx == nullptr) { setStatus (U ("Ese archivo no es una cadena de Pillo Studio.")); return; }

        auto& t = engine.tracks[(size_t) track];
        for (int s = 0; s < Track::maxInserts; ++s) engine.removeInsert (track, s);
        int n = 0, failed = 0;
        for (auto& fv : *fx)
        {
            juce::PluginDescription d;
            bool ok = false;
            if (auto xml = juce::XmlDocument::parse (fv.getProperty ("desc", {}).toString()))
                if (d.loadFromXml (*xml))
                {
                    juce::MemoryBlock mb;
                    mb.fromBase64Encoding (fv.getProperty ("state", {}).toString());
                    const int slot = juce::jlimit (0, Track::maxInserts - 1, (int) fv.getProperty ("slot", 0));
                    if (engine.setInsert (track, slot, d, &mb).isEmpty())
                    {
                        t.insertBypass[slot] = (bool) fv.getProperty ("bypass", false);
                        ok = true;
                    }
                }
            ok ? ++n : ++failed;
        }
        syncAll();
        juce::String msg = U ("Cadena \"") + f.getFileNameWithoutExtension() + U ("\" cargada en \"") + t.name + "\" (" + juce::String (n) + U (" efectos)");
        if (failed > 0) msg << U (". No encontr\xc3\xa9 ") << failed << U (" plugin(s): b\xc3\xbascalos con Buscar plugins VST3.");
        setStatus (msg + ".");
    });
}

// ---------------- Plantillas de mezcla (.mezcla): canales + master ----------------
namespace
{
    juce::File mixTemplatesDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("plantillas_mezcla");
        d.createDirectory();
        return d;
    }
}

void MainComponent::showMixTemplateMenu (juce::Component* target)
{
    juce::PopupMenu m;
    m.addItem (1, U ("Guardar plantilla de mezcla..."));
    m.addItem (2, U ("Abrir plantilla de mezcla..."));
    const auto files = mixTemplatesDir().findChildFiles (juce::File::findFiles, false, "*.mezcla");
    juce::Array<juce::File> list (files);
    std::sort (list.begin(), list.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    if (! list.isEmpty())
    {
        m.addSeparator();
        m.addSectionHeader ("Tus plantillas");
        for (int i = 0; i < juce::jmin (20, list.size()); ++i)
            m.addItem (100 + i, list[i].getFileNameWithoutExtension());
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, list] (int r)
    {
        if (r == 1) saveMixTemplate();
        else if (r == 2)
        {
            chooser = std::make_unique<juce::FileChooser> (U ("Abrir plantilla de mezcla"), mixTemplatesDir(), "*.mezcla");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) openMixTemplate (fc.getResult()); });
        }
        else if (r >= 100 && r - 100 < list.size()) openMixTemplate (list[r - 100]);
    });
}

void MainComponent::saveMixTemplate()
{
    auto* w = new juce::AlertWindow (U ("Guardar plantilla de mezcla"),
                                     U ("Nombre de la plantilla (guarda vol\xc3\xbamenes, panoramas, reverb, efectos de cada canal y el master):"),
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("nombre", currentProject.getFullPathName().isNotEmpty() ? currentProject.getFileNameWithoutExtension() : juce::String ("Mi mezcla"));
    w->addButton ("Guardar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> sp (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w] (int r)
    {
        if (sp == nullptr || r != 1) return;
        auto name = juce::File::createLegalFileName (w->getTextEditorContents ("nombre").trim());
        if (name.isEmpty()) name = "Mi mezcla";
        auto& eng = sp->engine;
        auto* root = new juce::DynamicObject();
        root->setProperty ("pilloMezcla", 1);
        root->setProperty ("name", name);
        juce::Array<juce::var> tracks;
        for (int i = 0; i < eng.getNumTracks(); ++i)
        {
            auto& t = eng.tracks[(size_t) i];
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", t.name);
            o->setProperty ("gainDb", t.gainDb.load()); o->setProperty ("pan", t.pan.load()); o->setProperty ("reverb", t.reverb.load());
            o->setProperty ("mute", t.mute.load()); o->setProperty ("hpf", t.hpfOn.load()); o->setProperty ("comp", t.comp.load());
            o->setProperty ("outTo", t.outTo.load()); o->setProperty ("colour", (juce::int64) t.colour.load());
            {
                juce::Array<juce::var> sa;
                for (int k = 0; k < Track::maxSends; ++k)
                {
                    auto* so = new juce::DynamicObject();
                    so->setProperty ("to", t.sendTo[k].load()); so->setProperty ("db", (double) t.sendDb[k].load()); so->setProperty ("pre", t.sendPre[k].load());
                    sa.add (juce::var (so));
                }
                o->setProperty ("sends", sa);
            }
            juce::Array<juce::var> fx;
            for (int s = 0; s < Track::maxInserts; ++s)
                if (auto* p = eng.getInsert (i, s))
                {
                    auto* fo = new juce::DynamicObject();
                    if (auto xml = p->getPluginDescription().createXml()) fo->setProperty ("desc", xml->toString());
                    juce::MemoryBlock mb; p->getStateInformation (mb);
                    fo->setProperty ("state", mb.toBase64Encoding());
                    fo->setProperty ("slot", s);
                    fo->setProperty ("bypass", t.insertBypass[s].load());
                    fx.add (juce::var (fo));
                }
            o->setProperty ("inserts", fx);
            tracks.add (juce::var (o));
        }
        root->setProperty ("tracks", tracks);
        auto* m = new juce::DynamicObject();
        m->setProperty ("on", eng.masterOn.load()); m->setProperty ("makeup", eng.masterMakeupDb.load());
        m->setProperty ("target", eng.masterTarget.load()); m->setProperty ("fader", eng.masterFaderDb.load());
        juce::Array<juce::var> eq; for (int b = 0; b < Engine::masterEqBands; ++b) eq.add (eng.masterEq[b].load());
        m->setProperty ("eq", eq);
        root->setProperty ("master", juce::var (m));
        const auto f = mixTemplatesDir().getChildFile (name + ".mezcla");
        const bool ok = f.replaceWithText (juce::JSON::toString (juce::var (root)));
        sp->setStatus (ok ? U ("Plantilla de mezcla \"") + name + U ("\" guardada (") + juce::String (eng.getNumTracks()) + U (" canales + master).")
                          : U ("No pude guardar la plantilla."));
    }), true);
}

void MainComponent::openMixTemplate (const juce::File& f)
{
    const auto root = juce::JSON::parse (f);
    auto* tracks = root["tracks"].getArray();
    if (tracks == nullptr) { setStatus (U ("Ese archivo no es una plantilla de mezcla de Pillo Studio.")); return; }
    const int n = engine.getNumTracks();
    // empareja por nombre de canal; los que no coinciden, por posicion
    std::vector<int> target ((size_t) tracks->size(), -1);
    std::vector<bool> used ((size_t) n, false);
    for (int k = 0; k < tracks->size(); ++k)
    {
        const auto nm = (*tracks)[k]["name"].toString().trim().toLowerCase();
        for (int i = 0; i < n; ++i)
            if (! used[(size_t) i] && engine.tracks[(size_t) i].name.trim().toLowerCase() == nm) { target[(size_t) k] = i; used[(size_t) i] = true; break; }
    }
    for (int k = 0; k < tracks->size(); ++k)
        if (target[(size_t) k] < 0 && k < n && ! used[(size_t) k]) { target[(size_t) k] = k; used[(size_t) k] = true; }

    int applied = 0, fxOk = 0, fxFail = 0;
    for (int k = 0; k < tracks->size(); ++k)
    {
        const int i = target[(size_t) k];
        if (i < 0) continue;
        const auto& o = (*tracks)[k];
        auto& t = engine.tracks[(size_t) i];
        t.gainDb = (float) (double) o.getProperty ("gainDb", 0.0); t.pan = (float) (double) o.getProperty ("pan", 0.0);
        t.reverb = (float) (double) o.getProperty ("reverb", 0.0); t.mute = (bool) o.getProperty ("mute", false);
        t.hpfOn = (bool) o.getProperty ("hpf", false); t.comp = (float) (double) o.getProperty ("comp", 0.0);
        const int out = (int) o.getProperty ("outTo", -1);
        if (out >= -1 && out < n) engine.setRoute (i, out);
        if (auto* sa = o.getProperty ("sends", {}).getArray())
            for (int k = 0; k < Track::maxSends && k < sa->size(); ++k)
            {
                const auto& sv = sa->getReference (k);
                const int to = (int) sv.getProperty ("to", -1);
                engine.setSend (i, k, to < n ? to : -1, (float) (double) sv.getProperty ("db", -12.0), (bool) sv.getProperty ("pre", false));
            }
        for (int s = 0; s < Track::maxInserts; ++s) { closeWindowsFor (engine.getInsert (i, s)); engine.removeInsert (i, s); }
        if (auto* fx = o["inserts"].getArray())
            for (auto& fv : *fx)
            {
                juce::PluginDescription d;
                bool ok = false;
                if (auto xml = juce::XmlDocument::parse (fv.getProperty ("desc", {}).toString()))
                    if (d.loadFromXml (*xml))
                    {
                        juce::MemoryBlock mb;
                        mb.fromBase64Encoding (fv.getProperty ("state", {}).toString());
                        const int slot = juce::jlimit (0, Track::maxInserts - 1, (int) fv.getProperty ("slot", 0));
                        if (engine.setInsert (i, slot, d, &mb).isEmpty()) { t.insertBypass[slot] = (bool) fv.getProperty ("bypass", false); ok = true; }
                    }
                ok ? ++fxOk : ++fxFail;
            }
        ++applied;
    }
    const auto m = root["master"];
    if (m.isObject())
    {
        engine.masterOn = (bool) m.getProperty ("on", false);
        engine.masterMakeupDb = (float) (double) m.getProperty ("makeup", 0.0);
        engine.masterTarget = (float) (double) m.getProperty ("target", -14.0);
        engine.masterFaderDb = (float) (double) m.getProperty ("fader", 0.0);
        if (auto* eq = m["eq"].getArray())
            for (int b = 0; b < juce::jmin (Engine::masterEqBands, eq->size()); ++b) engine.masterEq[b] = (float) (double) (*eq)[b];
    }
    syncAll();
    juce::String msg = U ("Plantilla \"") + f.getFileNameWithoutExtension() + U ("\" aplicada a ") + juce::String (applied) + U (" canales y al master (")
                     + juce::String (fxOk) + U (" efectos)");
    if (tracks->size() > n) msg << U (". La plantilla tiene ") << tracks->size() << U (" canales y el proyecto ") << n << U (": los que sobran no se aplicaron");
    if (fxFail > 0) msg << U (". No encontr\xc3\xa9 ") << fxFail << U (" plugin(s): b\xc3\xbascalos con Buscar plugins VST3");
    setStatus (msg + ".");
}

void MainComponent::openProject()
{
    chooser = std::make_unique<juce::FileChooser> ("Abrir proyecto",
                  juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.pillo");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File())
            return;
        pluginWindows.clear();
        rollWin.reset();
        const bool ok = engine.loadProject (f);
        if (ok) currentProject = f;
        selTrack = -1;
        syncAll();
        setStatus (ok ? "Proyecto abierto: " + f.getFileName() : U ("No pude abrir ese proyecto."));
    });
}

void MainComponent::showAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (engine.getDeviceManager(), 0, 2, 0, 2, false, false, true, false);
    selector->setSize (520, 420);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (selector);
    o.dialogTitle = U ("Dispositivos de audio (elige ASIO en \"Tipo\" para menos latencia)");
    o.componentToCentreAround = this;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::timerCallback()
{
    // nombres de los canales para elegir el "canal que manda" en Pillo Hueco
    {
        juce::StringArray nm;
        for (int i = 0; i < engine.getNumTracks(); ++i) nm.add (engine.tracks[(size_t) i].name);
        if (nm != builtin::sideChain().names) builtin::sideChain().names = nm;
    }
    // Pillo Canta: la melodia guia solo suena con su ventana abierta
    {
        const bool open = cantaWin != nullptr && cantaWin->isVisible() && ! cantaWin->isMinimised();
        engine.guideOn = open && cantaWin->panel->guideWanted();
        engine.cantaMuteProject = open && cantaWin->panel->projectMuted();
        engine.guideRefOn = open && cantaWin->panel->referenceWanted();
    }
    // nombre del proyecto en la barra de titulo de la ventana
    {
        const auto title = juce::String ("Pillo Studio  -  ")
                         + (currentProject.getFullPathName().isNotEmpty() ? currentProject.getFileNameWithoutExtension()
                                                                          : U ("Proyecto nuevo (sin guardar)"));
        if (auto* top = getTopLevelComponent(); top != nullptr && top != this && top->getName() != title)
            top->setName (title);
        if (title != projectTitle) { projectTitle = title; repaint (projectTitleArea); }
    }
    if (engine.isDictating())
    {
        engine.readDictation (dictBuf);
        if (juce::Time::getMillisecondCounterHiRes() - dictStartMs > 30000.0) finishDictation();   // maximo 30 s por orden
    }
    bubble.setWorking ((autoMixer != nullptr && autoMixer->isThreadRunning()) || songClient.isBusy() || llm.isBusy() || job.busy());
    // las ventanas auxiliares pertenecen a la ventana principal (ver NativeOwner)
    if (! ownerSet && getPeer() != nullptr && getTopLevelComponent() != nullptr)
    {
        pillo::setOwnerWindow (getTopLevelComponent());
        ownerSet = true;
    }
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey);
        auto* fc = juce::Component::getCurrentlyFocusedComponent();
        if (down && ! spaceWasDown && appFocused()
            && dynamic_cast<juce::TextEditor*> (fc) == nullptr)
        {
            if (engine.isPlaying() || engine.isRecording()) engine.stop();
            else engine.play();
        }
        spaceWasDown = down;
    }
    if (++syncTick % 6 == 0)                 // el mixer puede haber cambiado nombres, colores o controles
        for (auto* s : strips) s->syncFromTrack();
    updateKeyboard();
    if (wasRecording && ! engine.isRecording())
        engine.closeOpenNotes();
    wasRecording = engine.isRecording();

    const double t = engine.getPositionSeconds();
    const int mins = (int) (t / 60.0);
    timeLabel.setText (juce::String::formatted ("%02d:%04.1f", mins, t - mins * 60.0), juce::dontSendNotification);

    recBtn.setToggleState (engine.isRecording(), juce::dontSendNotification);
    playBtn.setToggleState (engine.isPlaying() && ! engine.isRecording(), juce::dontSendNotification);

    if (engine.inputPeak.load() >= 0.99f)
        clipHold = 45;
    else if (clipHold > 0)
        --clipHold;

    {
        const double full = viewSeconds();
        if (zoom > 1.0 && engine.isPlaying() && ! engine.isRecording() && ! hBar.isMouseButtonDown())
        {
            const double span = full / zoom, pos = engine.getPositionSeconds();
            if (pos > viewStart + span || pos < viewStart)
                viewStart = pos - 0.05 * span;
        }
        clampView();
        const double span = full / zoom;
        for (auto* s : strips) s->setView (viewStart, span);
        ruler.viewSeconds = span;
        ruler.viewStart = viewStart;
        hBar.setVisible (zoom > 1.001);
        if (zoom > 1.001)
        {
            hBar.setRangeLimits (0.0, full);
            hBar.setCurrentRange (viewStart, span, juce::dontSendNotification);
        }
    }
    ruler.repaint();
    content.repaint();
    repaint (meterArea);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);

    if (logo.isValid())
        g.drawImageWithin (logo, 12, 6, 118, 116, juce::RectanglePlacement::centred);

    if (! projectTitleArea.isEmpty())
    {
        const bool saved = currentProject.getFullPathName().isNotEmpty();
        const auto name = saved ? currentProject.getFileNameWithoutExtension() : U ("Nuevo (sin guardar)");
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.setColour (saved ? theme::text : juce::Colour (0xffc0392b));
        g.drawText (U ("Proyecto: ") + name, projectTitleArea, juce::Justification::centredRight, true);
    }

    // Medidor de entrada
    g.setColour (theme::panelDk);
    g.fillRoundedRectangle (meterArea.toFloat(), 4.0f);
    const float db = juce::Decibels::gainToDecibels (engine.inputPeak.load(), -60.0f);
    const float level = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f));
    g.setColour (clipHold > 0 ? theme::strong : juce::Colour (0xff6a6a6a));
    g.fillRoundedRectangle (meterArea.toFloat().withWidth (juce::jmax (2.0f, meterArea.getWidth() * level)), 4.0f);
    g.setColour (theme::line);
    g.drawRoundedRectangle (meterArea.toFloat(), 4.0f, 1.0f);
    if (clipHold > 0)
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("SATURADO", meterArea, juce::Justification::centred);
    }
}

void MainComponent::paintPlayhead (juce::Graphics& g)
{
    if (strips.isEmpty())
        return;
    auto* first = strips.getFirst();
    auto* last = strips.getLast();
    const auto w = first->waveBounds();
    const int x = first->getX() + w.getX() + (int) (w.getWidth() * ((engine.getPositionSeconds() - viewStart) / (viewSeconds() / zoom)));
    if (x >= first->getX() + w.getX() && x <= first->getX() + w.getRight())
    {
        g.setColour (theme::strong);
        g.drawVerticalLine (x, (float) first->getY() + 4.0f, (float) last->getBottom() - 4.0f);
    }
}

void MainComponent::paintOverChildren (juce::Graphics&) {}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    // Cabecera
    area.removeFromTop (6);
    auto top = area.removeFromTop (124);
    top.removeFromLeft (140);

    auto row = top.removeFromTop (38);
    rewindBtn.setBounds (row.removeFromLeft (44).reduced (2));
    playBtn.setBounds   (row.removeFromLeft (70).reduced (2));
    stopBtn.setBounds   (row.removeFromLeft (70).reduced (2));
    recBtn.setBounds    (row.removeFromLeft (70).reduced (2));
    loopBtn.setBounds   (row.removeFromLeft (62).reduced (2));
    punchBtn.setBounds  (row.removeFromLeft (70).reduced (2));
    row.removeFromLeft (8);
    timeLabel.setBounds (row.removeFromLeft (116));
    bpmCaption.setBounds (row.removeFromLeft (36));
    bpmLabel.setBounds (row.removeFromLeft (52).reduced (0, 6));
    bpmDownBtn.setBounds (row.removeFromLeft (28).reduced (1, 6));
    bpmUpBtn.setBounds   (row.removeFromLeft (28).reduced (1, 6));
    row.removeFromLeft (10);
    metroBtn.setBounds (row.removeFromLeft (100).reduced (2));
    midiBtn.setBounds  (row.removeFromLeft (70).reduced (2));
    mixerBtn.setBounds (row.removeFromLeft (80).reduced (2));
    voicesBtn.setBounds (row.removeFromLeft (76).reduced (2));
    updBtn.setBounds (row.removeFromLeft (90).reduced (2));
    saveNowBtn.setBounds (row.removeFromLeft (140).reduced (2));
    if (profilePic.isVisible()) profilePic.setBounds (row.removeFromLeft (row.getHeight()).reduced (1));
    profileBtn.setBounds (row.removeFromLeft (170).reduced (2));
    viewBtn.setBounds (row.removeFromLeft (80).reduced (2));

    auto row2 = top.removeFromTop (36);
    {   // la fila se encoge para que quepan TODOS los botones (antes los ultimos, como Mezcla, se salian de la ventana)
        struct Item { juce::Component* c; int w; int gapAfter; };
        const Item items[] = { { &newBtn, 70, 0 }, { &audioBtn, 80, 0 }, { &saveBtn, 76, 0 }, { &openBtn, 70, 0 }, { &exportBtn, 124, 8 },
                               { &selBtn, 140, 0 }, { &delBtn, 100, 0 }, { &silBtn, 116, 0 }, { &undoBtn, 110, 0 }, { &redoBtn, 110, 0 },
                               { &editBtn, 84, 8 }, { &pluginBtn, 112, 0 }, { &songBtn, 132, 0 }, { &cantaBtn, 104, 0 }, { &mixBtn, 140, 0 } };
        int total = 0;
        for (auto& it : items) total += it.w + it.gapAfter;
        const float f = juce::jlimit (0.6f, 1.0f, (float) row2.getWidth() / (float) total);
        for (auto& it : items)
        {
            it.c->setBounds (row2.removeFromLeft ((int) ((float) it.w * f)).reduced (2));
            row2.removeFromLeft ((int) ((float) it.gapAfter * f));
        }
    }

    auto row3 = top.removeFromTop (34);
    inLabel.setBounds (row3.removeFromLeft (62));
    inGainSlider.setBounds (row3.removeFromLeft (230));
    row3.removeFromLeft (8);
    meterArea = row3.removeFromLeft (200).reduced (0, 8);
    row3.removeFromLeft (10);
    projectTitleArea = row3.removeFromRight (juce::jmin (320, row3.getWidth() / 3)).reduced (6, 0);
    statusLabel.setBounds (row3);

    // Pistas (ocupan todo el ancho)
    area.reduce (10, 0);
    overview.setVisible (showOverview);
    if (showOverview)
        overview.setBounds (area.removeFromTop (overviewH).withTrimmedRight (20));
    {
        auto rr = area.removeFromTop (24);
        vZoomBox.setBounds (rr.removeFromRight (20).reduced (0, 2));
        ruler.setBounds (rr);
    }
    hBar.setBounds (area.removeFromBottom (14).withTrimmedLeft (kHeaderW));
    viewport.setBounds (area);
    layoutTracks();
    ruler.left = viewport.getX() + kHeaderW - ruler.getX();
    ruler.usable = juce::jmax (1, viewport.getMaximumVisibleWidth() - kHeaderW - 4);
    overview.left = viewport.getX() + kHeaderW - overview.getX();
    overview.usable = ruler.usable;

    // Jhivi flotante: siempre dentro de la ventana
    bubble.setTopLeftPosition (juce::jlimit (0, juce::jmax (0, getWidth() - bubble.getWidth()), bubble.getX()),
                               juce::jlimit (0, juce::jmax (0, getHeight() - bubble.getHeight()), bubble.getY()));
    bubble.toFront (false);
    positionChat();
    chat.toFront (false);
}
