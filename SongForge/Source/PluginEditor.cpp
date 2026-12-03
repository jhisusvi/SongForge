#include "PluginEditor.h"

static const char* kServerUrl = "http://127.0.0.1:8765/generate";

SongForgeEditor::SongForgeEditor (SongForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    // ---- Parte principal ----
    styleLabel.setText ("Estilo (ej: pop latino, 90 bpm, guitarra acustica)", juce::dontSendNotification);
    lyricsLabel.setText ("Letra (usa [verse], [chorus], [bridge]...)", juce::dontSendNotification);
    durLabel.setText ("Duracion (s)", juce::dontSendNotification);
    status.setText ("Iniciando el servidor de IA...", juce::dontSendNotification);

    styleBox.setText (proc.style);
    lyricsBox.setMultiLine (true, true);
    lyricsBox.setReturnKeyStartsNewLine (true);
    lyricsBox.setText (proc.lyrics);

    durSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    durSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    durSlider.setRange (10.0, 240.0, 5.0);
    durSlider.setValue (proc.duration);

    // ---- Panel "Mas opciones" ----
    exclLabel.setText ("Excluir estilos (experimental)", juce::dontSendNotification);
    otherLabel.setText ("Otras opciones (texto extra)", juce::dontSendNotification);
    voiceLabel.setText ("Voz", juce::dontSendNotification);
    autoDurLabel.setText ("Duracion", juce::dontSendNotification);
    maxLabel.setText ("Max Mode", juce::dontSendNotification);
    weirdLabel.setText ("Rareza (con Max Mode)", juce::dontSendNotification);
    infLabel.setText ("Influencia estilo (Max Mode)", juce::dontSendNotification);

    exclBox.setText (proc.exclude);
    otherBox.setText (proc.other);

    voiceBox.addItem ("Auto", 1);
    voiceBox.addItem ("Hombre", 2);
    voiceBox.addItem ("Mujer", 3);
    voiceBox.setSelectedId (juce::jlimit (0, 2, proc.vocalGender) + 1, juce::dontSendNotification);

    autoDurToggle.setToggleState (proc.autoDuration, juce::dontSendNotification);
    durSlider.setEnabled (! proc.autoDuration);
    autoDurToggle.onClick = [this] { durSlider.setEnabled (! autoDurToggle.getToggleState()); };

    maxToggle.setToggleState (proc.maxMode, juce::dontSendNotification);

    for (auto* s : { &weirdSlider, &infSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
        s->setRange (0.0, 100.0, 1.0);
    }
    weirdSlider.setValue (proc.weirdness);
    infSlider.setValue (proc.styleInfluence);

    // ---- Botones ----
    proc.ensureServer();      // enciende solo el servidor local (sin ventanas)
    startTimer (500);
    generateBtn.onClick = [this] { generate(); };
    playBtn.onClick     = [this] { proc.play(); };
    stopBtn.onClick     = [this] { proc.stop(); };
    drag.getFile        = [this] { return proc.lastFile; };

    moreBtn.onClick = [this]
    {
        optionsOpen = ! optionsOpen;
        moreBtn.setButtonText (optionsOpen ? "Menos opciones  ^" : "Mas opciones  v");
        updateOptionsVisibility();
        setSize (560, optionsOpen ? expandedHeight : collapsedHeight);
    };

    for (juce::Component* c : { (juce::Component*) &styleLabel, (juce::Component*) &lyricsLabel,
                                (juce::Component*) &durLabel,   (juce::Component*) &status,
                                (juce::Component*) &styleBox,   (juce::Component*) &lyricsBox,
                                (juce::Component*) &durSlider,  (juce::Component*) &generateBtn,
                                (juce::Component*) &playBtn,    (juce::Component*) &stopBtn,
                                (juce::Component*) &moreBtn,    (juce::Component*) &drag,
                                (juce::Component*) &exclLabel,  (juce::Component*) &otherLabel,
                                (juce::Component*) &voiceLabel, (juce::Component*) &autoDurLabel,
                                (juce::Component*) &maxLabel,   (juce::Component*) &weirdLabel,
                                (juce::Component*) &infLabel,   (juce::Component*) &exclBox,
                                (juce::Component*) &otherBox,   (juce::Component*) &voiceBox,
                                (juce::Component*) &autoDurToggle, (juce::Component*) &maxToggle,
                                (juce::Component*) &weirdSlider,   (juce::Component*) &infSlider })
        addAndMakeVisible (c);

    updateOptionsVisibility();
    setSize (560, collapsedHeight);
}

void SongForgeEditor::updateOptionsVisibility()
{
    for (juce::Component* c : { (juce::Component*) &exclLabel,  (juce::Component*) &otherLabel,
                                (juce::Component*) &voiceLabel, (juce::Component*) &autoDurLabel,
                                (juce::Component*) &maxLabel,   (juce::Component*) &weirdLabel,
                                (juce::Component*) &infLabel,   (juce::Component*) &exclBox,
                                (juce::Component*) &otherBox,   (juce::Component*) &voiceBox,
                                (juce::Component*) &autoDurToggle, (juce::Component*) &maxToggle,
                                (juce::Component*) &weirdSlider,   (juce::Component*) &infSlider })
        c->setVisible (optionsOpen);
}

void SongForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1d23));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f));
    g.drawText ("SongForge", 14, 8, 300, 26, juce::Justification::centredLeft);
}

void SongForgeEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    r.removeFromTop (30); // titulo

    styleLabel.setBounds (r.removeFromTop (20));
    styleBox.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);

    auto durRow = r.removeFromTop (26);
    durLabel.setBounds (durRow.removeFromLeft (100));
    durSlider.setBounds (durRow);
    r.removeFromTop (8);

    moreBtn.setBounds (r.removeFromTop (28).removeFromLeft (170));
    r.removeFromTop (6);

    if (optionsOpen)
    {
        auto panel = r.removeFromTop (panelHeight);
        auto row = [&panel] (juce::Label& label, juce::Component& comp)
        {
            auto line = panel.removeFromTop (26);
            label.setBounds (line.removeFromLeft (180));
            comp.setBounds (line);
            panel.removeFromTop (6);
        };
        row (exclLabel, exclBox);
        row (otherLabel, otherBox);
        row (voiceLabel, voiceBox);
        row (autoDurLabel, autoDurToggle);
        row (maxLabel, maxToggle);
        row (weirdLabel, weirdSlider);
        row (infLabel, infSlider);
        r.removeFromTop (6);
    }

    lyricsLabel.setBounds (r.removeFromTop (20));

    drag.setBounds (r.removeFromBottom (36));
    r.removeFromBottom (8);
    status.setBounds (r.removeFromBottom (22));
    r.removeFromBottom (6);

    auto buttons = r.removeFromBottom (32);
    const int w = buttons.getWidth() / 3;
    generateBtn.setBounds (buttons.removeFromLeft (w).reduced (2));
    playBtn.setBounds (buttons.removeFromLeft (w).reduced (2));
    stopBtn.setBounds (buttons.reduced (2));
    r.removeFromBottom (8);

    lyricsBox.setBounds (r);
}

juce::String SongForgeEditor::buildRequestBody()
{
    // Se guardan en el procesador para que queden en el proyecto de FL Studio
    proc.style          = styleBox.getText();
    proc.lyrics         = lyricsBox.getText();
    proc.exclude        = exclBox.getText();
    proc.other          = otherBox.getText();
    proc.duration       = durSlider.getValue();
    proc.autoDuration   = autoDurToggle.getToggleState();
    proc.vocalGender    = juce::jmax (0, voiceBox.getSelectedId() - 1);
    proc.maxMode        = maxToggle.getToggleState();
    proc.weirdness      = weirdSlider.getValue();
    proc.styleInfluence = infSlider.getValue();

    static const char* genders[] = { "auto", "male", "female" };

    auto* obj = new juce::DynamicObject();
    obj->setProperty ("style", proc.style);
    obj->setProperty ("lyrics", proc.lyrics);
    obj->setProperty ("exclude", proc.exclude);
    obj->setProperty ("other", proc.other);
    obj->setProperty ("duration", proc.duration);
    obj->setProperty ("auto_duration", proc.autoDuration);
    obj->setProperty ("vocal_gender", juce::String (genders[juce::jlimit (0, 2, proc.vocalGender)]));
    obj->setProperty ("max_mode", proc.maxMode);
    obj->setProperty ("weirdness", proc.weirdness);
    obj->setProperty ("style_influence", proc.styleInfluence);

    return juce::JSON::toString (juce::var (obj));
}

void SongForgeEditor::timerCallback()
{
    const int phase = proc.getServerPhase();
    if (phase == lastPhase || generating)
        return;
    lastPhase = phase;
    status.setText (proc.getServerMessage(), juce::dontSendNotification);
}

void SongForgeEditor::generate()
{
    if (proc.getServerPhase() != 2)
    {
        proc.ensureServer();
        lastPhase = -1;
        status.setText ("El servidor aun esta iniciando. Espera unos segundos y pulsa Generar otra vez.", juce::dontSendNotification);
        return;
    }

    const juce::String body = buildRequestBody();
    generating = true;

    generateBtn.setEnabled (false);
    status.setText ("Generando... (puede tardar un rato)", juce::dontSendNotification);

    juce::Component::SafePointer<SongForgeEditor> safe (this);
    SongForgeProcessor* p = &proc; // el procesador vive mientras el plugin esta cargado

    // La llamada de red va en un hilo aparte: nunca en el hilo de audio ni en el de la interfaz.
    juce::Thread::launch ([safe, p, body]
    {
        juce::URL url = juce::URL (kServerUrl).withPOSTData (body);
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                           .withExtraHeaders ("Content-Type: application/json")
                           .withConnectionTimeoutMs (15 * 60 * 1000);

        juce::String message;
        juce::File result;

        if (auto stream = url.createInputStream (options))
        {
            auto reply = juce::JSON::parse (stream->readEntireStreamAsString());
            const juce::String path = reply["path"].toString();

            if (path.isNotEmpty())
            {
                result = juce::File (path);
                p->loadAudioFile (result);
                message = "Listo: " + result.getFileName();
            }
            else
            {
                message = "Error del servidor: " + reply["detail"].toString();
            }
        }
        else
        {
            message = "Sin conexion con el servidor. Esta encendido?";
        }

        juce::MessageManager::callAsync ([safe, p, message, result]
        {
            if (result.existsAsFile())
                p->lastFile = result;

            if (safe != nullptr)
            {
                safe->generating = false;
                safe->status.setText (message, juce::dontSendNotification);
                safe->generateBtn.setEnabled (true);
            }
        });
    });
}
