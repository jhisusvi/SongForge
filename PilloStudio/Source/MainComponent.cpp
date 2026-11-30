#include "MainComponent.h"
#include <BinaryData.h>

namespace
{
    juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

    const juce::Colour kBg      (0xff15171c);
    const juce::Colour kPanel   (0xff1f222a);
    const juce::Colour kAccent  (0xfff2a33a);
    const juce::Colour kText    (0xffe8eaee);
    const juce::Colour kMuted   (0xff8b909c);
    const juce::Colour kRecRed  (0xffe5484d);
    const int kHeaderW = 330;
}

//==============================================================================
TrackStrip::TrackStrip (Engine& e, int index) : engine (e), idx (index)
{
    auto& t = engine.tracks[(size_t) idx];

    nameLabel.setText (t.name, juce::dontSendNotification);
    nameLabel.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    nameLabel.setColour (juce::Label::textColourId, kText);
    volLabel.setText ("Vol", juce::dontSendNotification);
    revLabel.setText ("Rev", juce::dontSendNotification);
    for (auto* l : { &volLabel, &revLabel })
        l->setColour (juce::Label::textColourId, kMuted);

    armBtn.setColour (juce::ToggleButton::tickColourId, kRecRed);
    armBtn.setTooltip ("Armar para grabar");
    armBtn.onClick = [this] { engine.tracks[(size_t) idx].armed = armBtn.getToggleState(); };
    muteBtn.onClick = [this] { engine.tracks[(size_t) idx].mute = muteBtn.getToggleState(); };
    importBtn.setTooltip ("Importar audio a esta pista");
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
}

void TrackStrip::paint (juce::Graphics& g)
{
    g.setColour (kPanel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 8.0f);

    auto w = waveBounds();
    g.setColour (juce::Colour (0xff101216));
    g.fillRoundedRectangle (w.toFloat(), 6.0f);

    const int len = engine.tracks[(size_t) idx].length.load();
    if (len != cachedLen || w.getWidth() != cachedW)
        rebuildPeaks (w.getWidth());

    const auto& t = engine.tracks[(size_t) idx];
    g.setColour (t.mute.load() ? kMuted : kAccent);
    const float midY = (float) w.getCentreY();
    const float half = (float) w.getHeight() * 0.45f;
    for (int x = 0; x < peaks.size() && x < w.getWidth(); ++x)
    {
        const float h = peaks[x] * half;
        if (h > 0.5f)
            g.drawVerticalLine (w.getX() + x, midY - h, midY + h);
    }
    if (t.armed.load())
    {
        g.setColour (kRecRed);
        g.drawRoundedRectangle (w.toFloat(), 6.0f, 1.5f);
    }
}

void TrackStrip::mouseDown (const juce::MouseEvent& e)
{
    auto w = waveBounds();
    if (w.contains (e.getPosition()) && onSeek)
        onSeek (viewSeconds * (double) (e.x - w.getX()) / (double) w.getWidth());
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
        addAndMakeVisible (s);
    }

    for (auto* b : { &rewindBtn, &playBtn, &stopBtn, &recBtn, &exportBtn, &audioBtn, &sendBtn })
        addAndMakeVisible (b);

    rewindBtn.onClick = [this] { engine.rewind(); };
    playBtn.onClick   = [this] { engine.play(); };
    stopBtn.onClick   = [this] { engine.stop(); };
    recBtn.onClick    = [this] { toggleRecord(); };
    exportBtn.onClick = [this] { exportMix(); };
    audioBtn.onClick  = [this] { showAudioSettings(); };
    sendBtn.onClick   = [this] { sendChat(); };

    timeLabel.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::bold)));
    timeLabel.setColour (juce::Label::textColourId, kText);
    timeLabel.setText ("00:00.0", juce::dontSendNotification);

    bpmCaption.setText ("BPM", juce::dontSendNotification);
    bpmCaption.setColour (juce::Label::textColourId, kMuted);
    bpmLabel.setText ("120", juce::dontSendNotification);
    bpmLabel.setEditable (true);
    bpmLabel.setColour (juce::Label::textColourId, kText);
    bpmLabel.setColour (juce::Label::outlineColourId, kMuted);
    bpmLabel.onTextChange = [this]
    {
        const int v = juce::jlimit (40, 300, bpmLabel.getText().getIntValue());
        engine.bpm = v;
        bpmLabel.setText (juce::String (v), juce::dontSendNotification);
    };

    statusLabel.setColour (juce::Label::textColourId, kMuted);
    statusLabel.setText (err.isEmpty() ? "Listo." : "Audio: " + err, juce::dontSendNotification);

    jhiviTitle.setText ("Jhivi", juce::dontSendNotification);
    jhiviTitle.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    jhiviTitle.setColour (juce::Label::textColourId, kAccent);

    for (auto* e : { &chatLog, &chatInput })
    {
        e->setColour (juce::TextEditor::backgroundColourId, kPanel);
        e->setColour (juce::TextEditor::textColourId, kText);
        e->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (e);
    }
    chatLog.setMultiLine (true, true);
    chatLog.setReadOnly (true);
    chatLog.setScrollbarsShown (true);
    chatInput.setTextToShowWhenEmpty ("Escribe una orden... (ej: sube la voz)", kMuted);
    chatInput.onReturnKey = [this] { sendChat(); };
    addAndMakeVisible (jhiviTitle);

    jhivi.onChanged     = [this] { syncAll(); };
    jhivi.onStartRecord = [this] { engine.startRecording(); syncAll(); };

    addChat ("Jhivi", U("\xc2\xa1Hola! Soy Jhivi, tu asistente. Prueba: \"haz una mezcla r\xc3\xa1pida\", \"sube la voz\" o \"graba\"."));

    setSize (1180, 700);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
}

void MainComponent::syncAll()
{
    for (auto* s : strips) s->syncFromTrack();
    bpmLabel.setText (juce::String (juce::roundToInt (engine.bpm.load())), juce::dontSendNotification);
    repaint();
}

void MainComponent::addChat (const juce::String& who, const juce::String& text)
{
    chatLog.moveCaretToEnd();
    chatLog.setColour (juce::TextEditor::textColourId, kText);
    chatLog.insertTextAtCaret (who + ": " + text + "\n\n");
    chatLog.moveCaretToEnd();
}

void MainComponent::sendChat()
{
    const auto text = chatInput.getText().trim();
    if (text.isEmpty())
        return;
    chatInput.clear();
    addChat (U("T\xc3\xba"), text);
    addChat ("Jhivi", jhivi.handle (text));
}

void MainComponent::toggleRecord()
{
    if (engine.isRecording())
    {
        engine.stop();
        statusLabel.setText (U("Grabaci\xc3\xb3n detenida."), juce::dontSendNotification);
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
        statusLabel.setText ("Grabando... usa auriculares para evitar eco.", juce::dontSendNotification);
}

void MainComponent::importInto (int track)
{
    chooser = std::make_unique<juce::FileChooser> ("Elige un audio", juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, track] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File())
            return;
        statusLabel.setText (engine.importFile (track, f) ? "Importado: " + f.getFileName()
                                                          : "No pude leer ese archivo.",
                             juce::dontSendNotification);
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
        statusLabel.setText (engine.exportMix (f) ? "Mezcla guardada: " + f.getFileName()
                                                  : "No hay audio que exportar.",
                             juce::dontSendNotification);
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

    recBtn.setColour (juce::TextButton::buttonColourId, engine.isRecording() ? kRecRed : juce::Colour (0xff3a3f4b));
    playBtn.setColour (juce::TextButton::buttonColourId, (engine.isPlaying() && ! engine.isRecording()) ? juce::Colour (0xff2e8b57) : juce::Colour (0xff3a3f4b));

    const double view = juce::jmax (30.0, std::ceil (engine.getLongestSeconds() / 10.0) * 10.0 + 10.0);
    for (auto* s : strips) s->setViewSeconds (view);
    repaint (tracksArea);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    if (logo.isValid())
        g.drawImageWithin (logo, 12, 8, 90, 78, juce::RectanglePlacement::centred);
    g.setColour (kText);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("Pillo Studio", 110, 14, 220, 34, juce::Justification::centredLeft);
    g.setColour (kMuted);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Fase 1", 110, 48, 220, 20, juce::Justification::centredLeft);

    // Panel de Jhivi
    const auto panel = getLocalBounds().removeFromRight (340).reduced (10);
    g.setColour (kPanel);
    g.fillRoundedRectangle (panel.toFloat(), 10.0f);
    if (avatar.isValid())
        g.drawImageWithin (avatar, panel.getX() + 10, panel.getY() + 10, 92, 122, juce::RectanglePlacement::centred);
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    if (strips.isEmpty())
        return;
    auto* first = strips.getFirst();
    auto* last = strips.getLast();
    const auto w = first->waveBounds();
    const double view = juce::jmax (30.0, std::ceil (engine.getLongestSeconds() / 10.0) * 10.0 + 10.0);
    const int x = first->getX() + w.getX() + (int) (w.getWidth() * (engine.getPositionSeconds() / view));
    if (x >= first->getX() + w.getX() && x <= first->getX() + w.getRight())
    {
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.drawVerticalLine (x, (float) first->getY() + 4.0f, (float) last->getBottom() - 4.0f);
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    auto right = area.removeFromRight (340).reduced (10);

    // Panel Jhivi
    auto head = right.removeFromTop (140);
    head.removeFromLeft (112);
    jhiviTitle.setBounds (head.removeFromTop (40));
    auto bottom = right.removeFromBottom (36);
    sendBtn.setBounds (bottom.removeFromRight (70));
    bottom.removeFromRight (6);
    chatInput.setBounds (bottom);
    right.removeFromBottom (6);
    chatLog.setBounds (right.reduced (0, 4));

    // Barra superior
    area.removeFromTop (8);
    auto top = area.removeFromTop (86);
    top.removeFromLeft (340);
    auto row = top.removeFromTop (40);
    rewindBtn.setBounds (row.removeFromLeft (44).reduced (2));
    playBtn.setBounds   (row.removeFromLeft (70).reduced (2));
    stopBtn.setBounds   (row.removeFromLeft (70).reduced (2));
    recBtn.setBounds    (row.removeFromLeft (70).reduced (2));
    row.removeFromLeft (14);
    timeLabel.setBounds (row.removeFromLeft (130));
    bpmCaption.setBounds (row.removeFromLeft (36));
    bpmLabel.setBounds (row.removeFromLeft (52).reduced (0, 6));
    auto row2 = top.removeFromTop (34);
    audioBtn.setBounds (row2.removeFromLeft (90).reduced (2));
    exportBtn.setBounds (row2.removeFromLeft (140).reduced (2));
    statusLabel.setBounds (row2.removeFromLeft (360));

    // Pistas
    area.reduce (10, 0);
    tracksArea = area;
    const int h = juce::jmin (140, area.getHeight() / Engine::numTracks);
    for (auto* s : strips)
        s->setBounds (area.removeFromTop (h));
}
