#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

// Corta audios largos en clips de 6-15 s por los silencios (formato que pide el entrenamiento)
// y descarta silencios. Escribe WAV mono de 16 bits. Devuelve cuantos clips creo.
namespace slicer
{
    inline int sliceFile (const juce::File& audio, const juce::File& outDir, int& counter, double& totalSeconds)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (audio));
        if (reader == nullptr || reader->lengthInSamples < 1000)
            return 0;

        const double sr = reader->sampleRate;
        const int n = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (sr * 3600.0));
        juce::AudioBuffer<float> buf ((int) reader->numChannels, n);
        reader->read (&buf, 0, n, 0, true, true);
        std::vector<float> mono ((size_t) n, 0.0f);
        for (int c = 0; c < buf.getNumChannels(); ++c)
        {
            const float* p = buf.getReadPointer (c);
            for (int i = 0; i < n; ++i) mono[(size_t) i] += p[i] / (float) buf.getNumChannels();
        }

        // energia cada 50 ms
        const int win = std::max (1, (int) (sr * 0.05));
        const int nWin = n / win;
        std::vector<float> env ((size_t) std::max (1, nWin), 0.0f);
        for (int w = 0; w < nWin; ++w)
        {
            double e = 0.0;
            for (int i = 0; i < win; ++i) { const float v = mono[(size_t) (w * win + i)]; e += (double) v * v; }
            env[(size_t) w] = (float) std::sqrt (e / win);
        }

        outDir.createDirectory();
        juce::WavAudioFormat wav;
        int made = 0;
        const int minW = (int) (6.0 / 0.05), maxW = (int) (15.0 / 0.05);
        int start = 0;
        while (start < nWin)
        {
            int end = std::min (nWin, start + maxW);
            if (nWin - start > maxW)
            {
                // el hueco mas silencioso entre 6 y 15 s
                int best = end; float bestE = 1.0e9f;
                for (int w = start + minW; w < end; ++w)
                    if (env[(size_t) w] < bestE) { bestE = env[(size_t) w]; best = w; }
                end = best;
            }
            const int s0 = start * win, s1 = end * win;
            double e = 0.0;
            for (int i = s0; i < s1; ++i) e += (double) mono[(size_t) i] * mono[(size_t) i];
            const double rms = std::sqrt (e / std::max (1, s1 - s0));
            if ((s1 - s0) > sr * 1.5 && rms > 0.003)           // > 1,5 s y no es silencio
            {
                const auto file = outDir.getChildFile ("clip_" + juce::String (++counter).paddedLeft ('0', 4) + ".wav");
                if (auto out = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                {
                    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out.get(), sr, 1, 16, {}, 0));
                    if (writer != nullptr)
                    {
                        out.release();
                        const float* ch[1] = { mono.data() + s0 };
                        writer->writeFromFloatArrays (ch, 1, s1 - s0);
                        ++made;
                        totalSeconds += (s1 - s0) / sr;
                    }
                }
            }
            start = end;
            if (end >= nWin) break;
        }
        return made;
    }
}
