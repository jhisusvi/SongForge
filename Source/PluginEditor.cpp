#include "PluginEditor.h"

static const char* kServerUrl = "http://127.0.0.1:8765/generate";

SongForgeEditor::SongForgeEditor (SongForgeProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    styleLabel.setText ("Estilo (ej: pop latino, 90 bpm, guitarra acustica)", juce::dontSendNotification);
    lyricsLabel.setText ("Letra (usa [verse], [chorus], [bridge]...)", juce::dontSendNotification);
    durLabel.setText ("Duracion (s)", juce::dontSendNotification);
    status.setText ("Listo. Enciende el servidor local antes de generar.", juce::dontSendNotification);

    styleBox.setText (proc.style);
    lyricsBox.setMultiLine (true, true);
    lyricsBox.setReturnKeyStartsNewLine (true);
    lyricsBox.setText (proc.lyrics);

    durSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    durSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    durSlider.setRange (10.0, 240.0, 5.0);
    durSlider.setValue (proc.duration);

    generateBtn.onClick = [this] { generate(); };
    playBtn.onClick     = [this] { proc.play(); };
    stopBtn.onClick     = [this] { proc.stop(); };
    drag.getFile        = [this] { return proc.lastFile; };

    for (juce::Component* c : { (juce::Component*) &styleLabel, (juce::Component*) &lyricsLabel,
                                (juce::Component*) &durLabel,   (juce::Component*) &status,
                                (juce::Component*) &styleBox,   (juce::Component*) &lyricsBox,
                                (juce::Component*) &durSlider,  (juce::Component*) &generateBtn,
                                (juce::Component*) &playBtn,    (juce::Component*) &stopBtn,
                                (juce::Component*) &drag })
        addAndMakeVisible (c);

    setSize (560, 560);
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

void SongForgeEditor::generate()
{
    proc.style    = styleBox.getText();
    proc.lyrics   = lyricsBox.getText();
    proc.duration = durSlider.getValue();

    generateBtn.setEnabled (false);
    status.setText ("Generando... (puede tardar un rato)", juce::dontSendNotification);

    const juce::String style  = proc.style;
    const juce::String lyrics = proc.lyrics;
    const double duration     = proc.duration;

    juce::Component::SafePointer<SongForgeEditor> safe (this);
    SongForgeProcessor* p = &proc; // el procesador vive mientras el plugin esta cargado

    // La llamada de red va en un hilo aparte: nunca en el hilo de audio ni en el de la interfaz.
    juce::Thread::launch ([safe, p, style, lyrics, duration]
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("style", style);
        obj->setProperty ("lyrics", lyrics);
        obj->setProperty ("duration", duration);
        const juce::String body = juce::JSON::toString (juce::var (obj));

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
                safe->status.setText (message, juce::dontSendNotification);
                safe->generateBtn.setEnabled (true);
            }
        });
    });
}
