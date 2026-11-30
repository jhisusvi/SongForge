#include "MainComponent.h"
#include "Theme.h"
#include <BinaryData.h>

namespace
{
    juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
    const int kHeaderW = 330;
}

//==============================================================================
TrackStrip::TrackStrip (Engine& e, int index) : engine (e), idx (index)
{
    auto& t = engine.tracks[(size_t) idx];

    nameLabel.setText (t.name, juce::dontSendNotification);
    nameLabel.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    volLabel.setText ("Vol", juce::dontSendNotification);
    revLabel.setText ("Rev", juce::dontSendNotification);
    for (auto* l : { &volLabel, &revLabel })
        l->setColour (juce::Label::textColourId, theme::muted);

    armBtn.onClick = [this] { engine.tracks[(size_t) idx].armed = armBtn.getToggleState(); repaint(); };
    muteBtn.onClick = [this] { engine.tracks[(size_t) idx].mute = muteBtn.getToggleState(); };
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

    for (juce::Component* c : { (juce::Component*) &nameLabel, (juce::Component*) &volLabel, (juce::Component*) &revLabel,
                                (juce::Component*) &armBtn, (juce::Component*) &muteBtn, (juce::Component*) &importBtn,
                                (juce::Component*) &volSlider, (juce::Component*) &revSlider })
        addAndMakeVisible (c);

    syncFromTrack();
}

void TrackStrip::syncFromTrack()
{
    auto& t = engine.tracks[(size_t) idx];
    volSlider.setValue (t.gainDb.load(), juce::dontSendNotification);
    revSlider.setValue (t.reverb.load(), juce::dontSendNotification);
    muteBtn.setToggleState (t.mute.load(), juce::dontSendNotification);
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
    nameLabel.setBounds (top.removeFromLeft (120));
    importBtn.setBounds (top.removeFromRight (30));
    top.removeFromRight (4);
    muteBtn.setBounds (top.removeFromRight (44));
    armBtn.setBounds (top.removeFromRight (44));

    auto v = r.removeFromTop (30);
    volLabel.setBounds (v.removeFromLeft (34));
    volSlider.setBounds (v);
    auto rv = r.removeFromTop (30);
    revLabel.setBounds (rv.removeFromLeft (34));
    revSlider.setBounds (rv);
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

    g.setColour (t.mute.load() ? theme::muted.withAlpha (0.6f) : theme::wave);
    const float midY = (float) w.getCentreY();
    const float half = (float) w.getHeight() * 0.45f;
    for (int x = 0; x < peaks.size() && x < w.getWidth(); ++x)
    {
        const float h = peaks[x] * half;
        if (h > 0.5f)
            g.drawVerticalLine (w.getX() + x, midY - h, midY + h);
    }

    g.setColour (t.armed.load() ? theme::strong : theme::line);
    g.drawRoundedRectangle (w.toFloat(), 6.0f, t.armed.load() ? 2.0f : 1.0f);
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
MainComponent::MainComponent()
{
    logo   = juce::ImageFileFormat::loadFrom (BinaryData::pillo_png,  (size_t) BinaryData::pillo_pngSize);
    avatar = juce::ImageFileFormat::loadFrom (BinaryData::jhivi_png, (size_t) BinaryData::jhivi_pngSize);

    const auto err = engine.init();

    for (int i = 0; i < Engine::numTracks; ++i)
    {
        auto* s = strips.add (new TrackStrip (engine, i));
        s->onSeek   = [this] (double sec) { engine.setPositionFraction (sec); };
        s->onImport = [this] (int t) { importInto (t); };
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
        addAndMakeVisible (s);
    }

    for (auto* b : { &rewindBtn, &playBtn, &stopBtn, &recBtn, &metroBtn, &audioBtn, &saveBtn, &openBtn,
                     &exportBtn, &delBtn, &silBtn, &undoBtn, &sendBtn })
        addAndMakeVisible (b);

    rewindBtn.onClick = [this] { engine.rewind(); };
    playBtn.onClick   = [this] { engine.play(); };
    stopBtn.onClick   = [this] { engine.stop(); };
    recBtn.onClick    = [this] { toggleRecord(); };
    metroBtn.setClickingTogglesState (true);
    metroBtn.onClick  = [this] { engine.metronome = metroBtn.getToggleState(); };
    exportBtn.onClick = [this] { exportMix(); };
    audioBtn.onClick  = [this] { showAudioSettings(); };
    saveBtn.onClick   = [this] { saveProject(); };
    openBtn.onClick   = [this] { openProject(); };
    sendBtn.onClick   = [this] { sendChat(); };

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
    setStatus (err.isEmpty() ? juce::String ("Listo.") : "Audio: " + err);
    for (auto* l : { &timeLabel, &bpmCaption, &bpmLabel, &statusLabel })
        addAndMakeVisible (l);

    jhiviTitle.setText ("Jhivi", juce::dontSendNotification);
    jhiviTitle.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
    addAndMakeVisible (jhiviTitle);

    for (auto* e : { &chatLog, &chatInput })
        addAndMakeVisible (e);
    chatLog.setMultiLine (true, true);
    chatLog.setReadOnly (true);
    chatLog.setScrollbarsShown (true);
    chatInput.setTextToShowWhenEmpty (U ("Escribe una orden... (ej: sube la voz)"), theme::muted);
    chatInput.onReturnKey = [this] { sendChat(); };

    jhivi.onChanged     = [this] { syncAll(); };
    jhivi.onStartRecord = [this] { engine.startRecording(); syncAll(); };

    addChat ("Jhivi", U ("\xc2\xa1Hola! Soy Jhivi, tu asistente. Prueba: \"haz una mezcla r\xc3\xa1pida\", \"sube la voz\" o \"graba\"."));

    setSize (1200, 740);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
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

void MainComponent::syncAll()
{
    for (auto* s : strips) s->syncFromTrack();
    bpmLabel.setText (juce::String (juce::roundToInt (engine.bpm.load())), juce::dontSendNotification);
    metroBtn.setToggleState (engine.metronome.load(), juce::dontSendNotification);
    inGainSlider.setValue (engine.inputGainDb.load(), juce::dontSendNotification);
    repaint();
}

void MainComponent::addChat (const juce::String& who, const juce::String& text)
{
    chatLog.moveCaretToEnd();
    chatLog.insertTextAtCaret (who + ": " + text + "\n\n");
    chatLog.moveCaretToEnd();
}

void MainComponent::sendChat()
{
    const auto text = chatInput.getText().trim();
    if (text.isEmpty())
        return;
    chatInput.clear();
    addChat (U ("T\xc3\xba"), text);
    addChat ("Jhivi", jhivi.handle (text));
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
        engine.tracks[0].armed = true;   // por defecto, la pista de voz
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
        const bool ok = engine.loadProject (f);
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
    const double t = engine.getPositionSeconds();
    const int mins = (int) (t / 60.0);
    timeLabel.setText (juce::String::formatted ("%02d:%04.1f", mins, t - mins * 60.0), juce::dontSendNotification);

    recBtn.setToggleState (engine.isRecording(), juce::dontSendNotification);
    playBtn.setToggleState (engine.isPlaying() && ! engine.isRecording(), juce::dontSendNotification);
    recBtn.setClickingTogglesState (false);
    playBtn.setClickingTogglesState (false);

    if (engine.inputPeak.load() >= 0.99f)
        clipHold = 45;
    else if (clipHold > 0)
        --clipHold;

    const double view = viewSeconds();
    for (auto* s : strips) s->setViewSeconds (view);
    repaint (tracksArea);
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

    // Panel de Jhivi
    const auto panel = getLocalBounds().removeFromRight (340).reduced (10);
    g.setColour (theme::panel);
    g.fillRoundedRectangle (panel.toFloat(), 10.0f);
    if (avatar.isValid())
        g.drawImageWithin (avatar, panel.getX() + 10, panel.getY() + 8, 100, 140, juce::RectanglePlacement::centred);
}

void MainComponent::paintOverChildren (juce::Graphics& g)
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

void MainComponent::resized()
{
    auto area = getLocalBounds();
    auto right = area.removeFromRight (340).reduced (10);

    // Panel Jhivi
    auto head = right.removeFromTop (150);
    head.removeFromLeft (120);
    jhiviTitle.setBounds (head.removeFromTop (40));
    auto bottom = right.removeFromBottom (36);
    sendBtn.setBounds (bottom.removeFromRight (70));
    bottom.removeFromRight (6);
    chatInput.setBounds (bottom);
    right.removeFromBottom (6);
    chatLog.setBounds (right.reduced (0, 4));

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

    auto row3 = top.removeFromTop (34);
    inLabel.setBounds (row3.removeFromLeft (62));
    inGainSlider.setBounds (row3.removeFromLeft (230));
    row3.removeFromLeft (8);
    meterArea = row3.removeFromLeft (200).reduced (0, 8);
    row3.removeFromLeft (10);
    statusLabel.setBounds (row3);

    // Pistas
    area.reduce (10, 0);
    tracksArea = area;
    const int h = juce::jmin (140, area.getHeight() / Engine::numTracks);
    for (auto* s : strips)
        s->setBounds (area.removeFromTop (h));
}
