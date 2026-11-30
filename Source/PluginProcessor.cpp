#include "PluginProcessor.h"
#include "PluginEditor.h"

SongForgeProcessor::SongForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    formats.registerBasicFormats();
}

namespace
{
    bool serverAlive (int timeoutMs)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (timeoutMs);
        if (auto s = juce::URL ("http://127.0.0.1:8765/health").createInputStream (opts))
            return s->readEntireStreamAsString().contains ("ok");
        return false;
    }

    void postEmpty (const char* path, int timeoutMs)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                        .withConnectionTimeoutMs (timeoutMs);
        auto s = juce::URL (juce::String ("http://127.0.0.1:8765") + path).withPOSTData ("{}").createInputStream (opts);
        if (s != nullptr)
            s->readEntireStreamAsString();
    }

    juce::String readConfig (const juce::String& key)
    {
        auto cfg = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                       .getChildFile ("SongForge").getChildFile ("config.ini");
        for (auto& line : juce::StringArray::fromLines (cfg.loadFileAsString()))
            if (line.startsWith (key + "="))
                return line.fromFirstOccurrenceOf ("=", false, false).trim();
        return {};
    }
}

SongForgeProcessor::~SongForgeProcessor()
{
    // Avisamos al servidor: cuando no queda ningun plugin abierto, se apaga solo (junto a ACE-Step).
    if (server->helloSent.exchange (false))
        postEmpty ("/bye", 1500);
}

void SongForgeProcessor::ensureServer()
{
    int expected = 0;
    if (! server->phase.compare_exchange_strong (expected, 1))
    {
        if (server->phase.load() != 3)   // ya iniciando o listo
            return;
        server->phase = 1;               // fallo anterior: reintentar
    }

    auto st = server;
    auto setMsg = [st] (const juce::String& m) { const juce::ScopedLock sl (st->lock); st->message = m; };
    setMsg ("Iniciando el servidor de IA...");

    juce::Thread::launch ([st, setMsg]
    {
        if (! serverAlive (1000))
        {
            const auto dir = readConfig ("server_dir");
            const auto bat = juce::File (dir).getChildFile ("Arrancar_Servidor.bat");

            if (dir.isEmpty() || ! bat.existsAsFile())
            {
                setMsg ("Falta configurar: ejecuta Instalar_Autoarranque.bat (o enciende el servidor a mano).");
                st->phase = 3;
                return;
            }

            juce::ChildProcess process;
            // Sin ventana. Las comillas dobles extra son necesarias para rutas con espacios.
            process.start ("cmd.exe /c \"\"" + bat.getFullPathName() + "\"\"", 0);

            bool up = false;
            for (int i = 0; i < 90 && ! up; ++i)
            {
                juce::Thread::sleep (1000);
                up = serverAlive (1000);
            }

            if (! up)
            {
                setMsg ("El servidor no arranco. Revisa ~/SongForge/server.log");
                st->phase = 3;
                return;
            }
        }

        postEmpty ("/hello", 2000);
        st->helloSent = true;
        setMsg ("Servidor listo. ACE-Step puede tardar un poco mas en encenderse.");
        st->phase = 2;
    });
}

void SongForgeProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
}

bool SongForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SongForgeProcessor::loadAudioFile (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return;

    const int numIn = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> src ((int) juce::jmax (1u, reader->numChannels), numIn);
    reader->read (&src, 0, numIn, 0, true, true);

    // Remuestreo a la frecuencia del host (ACE-Step genera a 48 kHz)
    const double ratio  = reader->sampleRate / currentSampleRate;
    const int numOut    = (int) ((double) numIn / ratio);
    juce::AudioBuffer<float> dst (2, numOut);

    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interpolator;
        interpolator.process (ratio,
                              src.getReadPointer (juce::jmin (ch, src.getNumChannels() - 1)),
                              dst.getWritePointer (ch),
                              numOut);
    }

    const juce::ScopedLock sl (clipLock);
    clip.makeCopyOf (dst);
    readPos = 0;
    playing = false;
}

void SongForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    if (! playing.load())
        return;

    const juce::ScopedTryLock sl (clipLock);
    if (! sl.isLocked())
        return;

    const int available = clip.getNumSamples() - readPos;
    if (available <= 0)
    {
        playing = false;
        return;
    }

    const int toCopy = juce::jmin (buffer.getNumSamples(), available);
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, clip, juce::jmin (ch, clip.getNumChannels() - 1), readPos, toCopy);

    readPos += toCopy;
}

juce::AudioProcessorEditor* SongForgeProcessor::createEditor()
{
    return new SongForgeEditor (*this);
}

void SongForgeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream out (destData, false);
    out.writeString (style);
    out.writeString (lyrics);
    out.writeDouble (duration);
    out.writeString (exclude);
    out.writeString (other);
    out.writeBool (autoDuration);
    out.writeInt (vocalGender);
    out.writeBool (maxMode);
    out.writeDouble (weirdness);
    out.writeDouble (styleInfluence);
}

void SongForgeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    juce::MemoryInputStream in (data, (size_t) sizeInBytes, false);
    style    = in.readString();
    lyrics   = in.readString();
    duration = in.readDouble();

    // Proyectos guardados con la version anterior no traen las opciones nuevas
    if (! in.isExhausted())
    {
        exclude        = in.readString();
        other          = in.readString();
        autoDuration   = in.readBool();
        vocalGender    = in.readInt();
        maxMode        = in.readBool();
        weirdness      = in.readDouble();
        styleInfluence = in.readDouble();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SongForgeProcessor();
}
