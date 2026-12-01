#include "MainComponent.h"
#include "Theme.h"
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
    importBtn.onClick = [this] { if (onImport) onImport (idx); };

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
    nameLabel.setText (t.name, juce::dontSendNotification);
    volSlider.setValue (t.gainDb.load(), juce::dontSendNotification);
    revSlider.setValue (t.reverb.load(), juce::dontSendNotification);
    panSlider.setValue (t.pan.load(), juce::dontSendNotification);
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
    return f * viewSeconds;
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
        const float* d = t.clip.getReadPointer (0);
        const int limit = juce::jmin (len, t.clip.getNumSamples());
        for (int x = 0; x < width; ++x)
        {
            const int a = (int) (x * perPixel);
            const int b = juce::jmin (limit, (int) ((x + 1) * perPixel));
            if (a >= limit) break;
            const int step = juce::jmax (1, (b - a) / 24);
            float m = 0.0f;
            for (int i = a; i < b; i += step)
                m = juce::jmax (m, std::abs (d[i]));
            peaks.set (x, m);
        }
    }
    cachedLen = len;
    cachedW = width;
    cachedView = viewSeconds;
}

void TrackStrip::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f);

    const auto w = waveBounds();
    g.setColour (theme::waveBg);
    g.fillRoundedRectangle (w.toFloat(), 6.0f);

    const auto& t = engine.tracks[(size_t) idx];
    const int len = t.length.load();
    if (len != cachedLen || w.getWidth() != cachedW || viewSeconds != cachedView)
        rebuildPeaks (w.getWidth());

    // seleccion
    if (selActive && viewSeconds > 0.0)
    {
        const int x1 = w.getX() + (int) (w.getWidth() * (selA / viewSeconds));
        const int x2 = w.getX() + (int) (w.getWidth() * (selB / viewSeconds));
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
    for (int x = 0; x < peaks.size() && x < w.getWidth(); ++x)
    {
        const float h = peaks[x] * half;
        if (h > 0.5f)
            g.drawVerticalLine (w.getX() + x, midY - h, midY + h);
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
        g.drawText (U ("mover ") + juce::String (secs, 2) + " s", w.reduced (8, 4), juce::Justification::topRight);
    }
}

void TrackStrip::mouseDown (const juce::MouseEvent& e)
{
    dragging = waveBounds().contains (e.getPosition());
    if (! dragging)
        return;
    dragStartX = e.x;
    shifting = e.mods.isShiftDown();
    selecting = false;
    shiftPx = 0;
}

void TrackStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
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

void TrackStrip::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    dragging = false;

    if (shifting)
    {
        const double secs = viewSeconds * (double) (e.x - dragStartX) / (double) juce::jmax (1, waveBounds().getWidth());
        shiftPx = 0;
        if (std::abs (e.x - dragStartX) > 2 && onShift)
            onShift (idx, secs);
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
    setSize (100, 140);
    constrainer.setMinimumOnscreenAmounts (0xffffff, 0xffffff, 0xffffff, 0xffffff);   // siempre dentro de la ventana
}

void JhiviBubble::paint (juce::Graphics& g)
{
    if (avatar.isValid())
        g.drawImageWithin (avatar, 0, 0, getWidth(), getHeight(), juce::RectanglePlacement::centred);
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
    input.setTextToShowWhenEmpty (U ("Escribe una orden... (ej: sube la voz)"), theme::muted);

    log.setMultiLine (true, true);
    log.setReadOnly (true);
    log.setScrollbarsShown (true);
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
    input.setBounds (bottom);
    r.removeFromBottom (6);
    log.setBounds (r);
}

//==============================================================================
void TimeRuler::seek (const juce::MouseEvent& e)
{
    const double f = juce::jlimit (0.0, 1.0, (double) (e.x - left) / (double) juce::jmax (1, usable));
    if (onSeek) onSeek (f * viewSeconds);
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
    for (double s : { 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0 })
        if (s * pxPerSec >= 70.0) { step = s; break; }

    g.setFont (juce::FontOptions (12.0f));
    for (double s = 0.0; s <= viewSeconds + 0.001; s += step)
    {
        const int x = left + (int) (s * pxPerSec);
        g.setColour (theme::muted);
        g.drawVerticalLine (x, (float) getHeight() - 10.0f, (float) getHeight() - 1.0f);
        const int m = (int) (s / 60.0);
        g.drawText (juce::String::formatted ("%d:%02d", m, (int) (s - m * 60.0)), x + 3, 0, 50, getHeight() - 8,
                    juce::Justification::centredLeft);
        // marcas menores
        for (int k = 1; k < 5; ++k)
        {
            const int xm = x + (int) (k * step * pxPerSec / 5.0);
            if (xm < left + usable)
                g.drawVerticalLine (xm, (float) getHeight() - 5.0f, (float) getHeight() - 1.0f);
        }
    }

    const int px = left + (int) (engine.getPositionSeconds() * pxPerSec);
    if (px >= left && px <= left + usable)
    {
        g.setColour (theme::strong);
        g.fillRect (px - 1, 0, 2, getHeight());
        juce::Path tri;
        tri.addTriangle ((float) px - 5.0f, 0.0f, (float) px + 5.0f, 0.0f, (float) px, 8.0f);
        g.fillPath (tri);
    }
}

//==============================================================================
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
    bubble.avatar = avatar;

    const auto err = engine.init();

    // Lista de canales con scroll
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    content.paintOver = [this] (juce::Graphics& g) { paintPlayhead (g); };
    addAndMakeVisible (viewport);
    addAndMakeVisible (ruler);
    ruler.onSeek = [this] (double sec) { engine.setPositionFraction (sec); };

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
    syncStripCount();

    for (auto* b : { &rewindBtn, &playBtn, &stopBtn, &recBtn, &metroBtn, &audioBtn, &saveBtn, &openBtn,
                     &exportBtn, &pluginBtn, &delBtn, &silBtn, &undoBtn })
        addAndMakeVisible (b);

    rewindBtn.onClick = [this] { engine.rewind(); };
    playBtn.onClick   = [this] { engine.play(); };
    stopBtn.onClick   = [this] { engine.stop(); };
    recBtn.onClick    = [this] { toggleRecord(); };
    metroBtn.setClickingTogglesState (true);
    metroBtn.onClick  = [this] { engine.metronome = metroBtn.getToggleState(); };
    exportBtn.onClick = [this] { exportMix(); };
    audioBtn.onClick  = [this] { showAudioSettings(); };
    pluginBtn.onClick = [this] { scanPlugins(); };
    saveBtn.onClick   = [this] { saveProject(); };
    openBtn.onClick   = [this] { openProject(); };
    recBtn.setClickingTogglesState (false);
    playBtn.setClickingTogglesState (false);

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
    bpmLabel.onTextChange = [this]
    {
        const int v = juce::jlimit (40, 300, bpmLabel.getText().getIntValue());
        engine.bpm = v;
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
    chat.onClose = [this] { chat.setVisible (false); };
    chat.addLine ("Jhivi", U ("\xc2\xa1Hola! Soy Jhivi, tu asistente. Prueba: \"haz una mezcla r\xc3\xa1pida\", \"sube la voz\", \"agrega un canal\" o \"graba\"."));
    bubble.onDoubleClick = [this] { toggleChat(); };
    bubble.onMoved = [this] (bool finished)
    {
        positionChat();
        if (finished) saveBubblePosition();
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
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    scanner.reset();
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
                sp->setStatus (juce::String (n) + " efectos VST3 disponibles (los instrumentos llegaran en la fase 2b).");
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

void MainComponent::showFxMenu (int track, juce::Component* anchor)
{
    juce::PopupMenu menu;
    auto types = engine.knownPlugins.getTypes();
    juce::Array<juce::PluginDescription> fx;
    for (auto& d : types)
        if (! d.isInstrument)
            fx.add (d);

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
    menu.addItem (1, U ("Buscar plugins VST3..."));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor),
                        [this, track, fx] (int r)
    {
        if (r == 0) return;
        if (r == 1) { scanPlugins(); return; }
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
        if (engine.shiftTrack (t, (juce::int64) (secs * engine.getSampleRate())))
        {
            lastEdited = t;
            setStatus (U ("Audio movido ") + juce::String (secs, 2) + " s en " + engine.tracks[(size_t) t].name + ".");
        }
    };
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
    const int rowH = 140;
    const int w = juce::jmax (400, viewport.getMaximumVisibleWidth());
    int y = 0;
    for (auto* s : strips)
    {
        s->setBounds (0, y, w, rowH);
        y += rowH;
    }
    addTrackBtn.setBounds (12, y + 8, 190, 36);
    content.setSize (w, y + 60);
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

void MainComponent::sendChat (const juce::String& text)
{
    chat.addLine (U ("T\xc3\xba"), text);
    chat.addLine ("Jhivi", jhivi.handle (text));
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
        engine.tracks[0].armed = true;   // por defecto, la primera pista
        syncAll();
    }
    if (engine.startRecording())
        setStatus (U ("Grabando... usa auriculares para evitar eco."));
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
        setStatus (engine.importFile (track, f) ? "Importado: " + f.getFileName() : U ("No pude leer ese archivo."));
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
        setStatus (engine.saveProject (f) ? "Proyecto guardado: " + f.getFileName() : U ("No pude guardar el proyecto."));
    });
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
        const bool ok = engine.loadProject (f);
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
    o.dialogTitle = "Dispositivos de audio";
    o.componentToCentreAround = this;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::timerCallback()
{
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey);
        auto* peer = getPeer();
        auto* fc = juce::Component::getCurrentlyFocusedComponent();
        if (down && ! spaceWasDown && peer != nullptr && peer->isFocused()
            && dynamic_cast<juce::TextEditor*> (fc) == nullptr)
        {
            if (engine.isPlaying() || engine.isRecording()) engine.stop();
            else engine.play();
        }
        spaceWasDown = down;
    }
    const double t = engine.getPositionSeconds();
    const int mins = (int) (t / 60.0);
    timeLabel.setText (juce::String::formatted ("%02d:%04.1f", mins, t - mins * 60.0), juce::dontSendNotification);

    recBtn.setToggleState (engine.isRecording(), juce::dontSendNotification);
    playBtn.setToggleState (engine.isPlaying() && ! engine.isRecording(), juce::dontSendNotification);

    if (engine.inputPeak.load() >= 0.99f)
        clipHold = 45;
    else if (clipHold > 0)
        --clipHold;

    const double view = viewSeconds();
    for (auto* s : strips) s->setViewSeconds (view);
    ruler.viewSeconds = view;
    ruler.repaint();
    content.repaint();
    repaint (meterArea);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);

    if (logo.isValid())
        g.drawImageWithin (logo, 12, 6, 118, 116, juce::RectanglePlacement::centred);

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
    const int x = first->getX() + w.getX() + (int) (w.getWidth() * (engine.getPositionSeconds() / viewSeconds()));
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
    row.removeFromLeft (14);
    timeLabel.setBounds (row.removeFromLeft (130));
    bpmCaption.setBounds (row.removeFromLeft (36));
    bpmLabel.setBounds (row.removeFromLeft (52).reduced (0, 6));
    row.removeFromLeft (10);
    metroBtn.setBounds (row.removeFromLeft (100).reduced (2));

    auto row2 = top.removeFromTop (36);
    audioBtn.setBounds  (row2.removeFromLeft (80).reduced (2));
    saveBtn.setBounds   (row2.removeFromLeft (76).reduced (2));
    openBtn.setBounds   (row2.removeFromLeft (70).reduced (2));
    exportBtn.setBounds (row2.removeFromLeft (130).reduced (2));
    row2.removeFromLeft (10);
    delBtn.setBounds    (row2.removeFromLeft (106).reduced (2));
    silBtn.setBounds    (row2.removeFromLeft (124).reduced (2));
    undoBtn.setBounds   (row2.removeFromLeft (118).reduced (2));
    row2.removeFromLeft (10);
    pluginBtn.setBounds (row2.removeFromLeft (120).reduced (2));

    auto row3 = top.removeFromTop (34);
    inLabel.setBounds (row3.removeFromLeft (62));
    inGainSlider.setBounds (row3.removeFromLeft (230));
    row3.removeFromLeft (8);
    meterArea = row3.removeFromLeft (200).reduced (0, 8);
    row3.removeFromLeft (10);
    statusLabel.setBounds (row3);

    // Pistas (ocupan todo el ancho)
    area.reduce (10, 0);
    ruler.setBounds (area.removeFromTop (24));
    viewport.setBounds (area);
    layoutTracks();
    ruler.left = viewport.getX() + kHeaderW - ruler.getX();
    ruler.usable = juce::jmax (1, viewport.getMaximumVisibleWidth() - kHeaderW - 4);

    // Jhivi flotante: siempre dentro de la ventana
    bubble.setTopLeftPosition (juce::jlimit (0, juce::jmax (0, getWidth() - bubble.getWidth()), bubble.getX()),
                               juce::jlimit (0, juce::jmax (0, getHeight() - bubble.getHeight()), bubble.getY()));
    bubble.toFront (false);
    positionChat();
    chat.toFront (false);
}
