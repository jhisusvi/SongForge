#include "PluginProcessor.h"
#include "PluginEditor.h"

SongForgeProcessor::SongForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    formats.registerBasicFormats();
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
