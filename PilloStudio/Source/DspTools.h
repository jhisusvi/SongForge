#pragma once
#include "Engine.h"
#include "AudioToMidi.h"
#include "DspCore.h"
#include <cstring>
#include <algorithm>

// Herramientas de audio sobre buffers de JUCE: afinar voz, ajustar al tempo, detectar tempo.
namespace dsptools
{
    struct TuneOptions
    {
        int rootPc = -1;          // -1 = cromatica; 0..11 = tonica (Do=0)
        bool minor = false;
        float strength = 1.0f;    // 0..1
    };

    inline juce::String rootName (int pc)
    {
        static const char* names[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
        return names[juce::jlimit (0, 11, pc)];
    }

    inline void toVectors (const juce::AudioBuffer<float>& b, int from, int n, std::vector<float>& l, std::vector<float>& r)
    {
        l.assign (b.getReadPointer (0) + from, b.getReadPointer (0) + from + n);
        r.assign (b.getReadPointer (1) + from, b.getReadPointer (1) + from + n);
    }

    // Afina nota por nota: cada nota detectada se mueve al grado mas cercano de la escala.
    inline bool autotune (const juce::AudioBuffer<float>& in, int len, double sr, const TuneOptions& opt,
                          juce::AudioBuffer<float>& out, const std::function<bool()>& cancelled, juce::String& report)
    {
        std::vector<float> fm; double frameSec = 0.0;
        audio2midi::analyse (in, len, sr, 120.0, cancelled, &fm, &frameSec);
        if (cancelled && cancelled()) return false;
        if (fm.empty() || frameSec <= 0.0)
        {
            report = juce::String::fromUTF8 ("No encontr\xc3\xa9 una voz clara para afinar. Funciona mejor con una voz sola (usa la separaci\xc3\xb3n de pistas).");
            return false;
        }
        out.setSize (2, len);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, 0, in, ch, 0, len);

        static const bool major[12] = { 1,0,1,0,1,1,0,1,0,1,0,1 };
        static const bool minorS[12] = { 1,0,1,1,0,1,0,1,1,0,1,0 };
        auto allowed = [&] (int note)
        {
            if (opt.rootPc < 0) return true;
            const int d = ((note - opt.rootPc) % 12 + 12) % 12;
            return opt.minor ? minorS[d] : major[d];
        };

        const int hopSamples = juce::jmax (1, (int) std::lround (frameSec * sr));
        const int pad = (int) (0.02 * sr);
        const int frames = (int) fm.size();
        int fixed = 0, total = 0;
        double sumAbs = 0.0;

        int f = 0;
        while (f < frames)
        {
            if (fm[(size_t) f] < 0) { ++f; continue; }
            int f0 = f; double sum = 0.0; int cnt = 0;
            while (f < frames && fm[(size_t) f] >= 0 && (cnt < 3 || std::abs ((double) fm[(size_t) f] - sum / cnt) < 0.8))
            {
                sum += fm[(size_t) f]; ++cnt; ++f;
            }
            const int f1 = f;
            if (cnt < 5)
                continue;
            ++total;
            const double meanM = sum / cnt;
            int target = (int) std::lround (meanM);
            double bestD = 1.0e9;
            for (int c = (int) std::floor (meanM) - 2; c <= (int) std::ceil (meanM) + 2; ++c)
                if (allowed (c) && std::abs (c - meanM) < bestD) { bestD = std::abs (c - meanM); target = c; }
            const double shift = ((double) target - meanM) * opt.strength;
            if (std::abs (shift) < 0.06 || std::abs (shift) > 1.6)
                continue;

            const int s0 = juce::jlimit (0, len - 1, f0 * hopSamples);
            const int s1 = juce::jlimit (s0 + 1, len, f1 * hopSamples + hopSamples);
            const int a = juce::jmax (0, s0 - pad), b = juce::jmin (len, s1 + pad);
            std::vector<float> l, r, ol, orr;
            toVectors (in, a, b - a, l, r);
            dspcore::pitchShift (l, r, shift, ol, orr);
            const int xf = juce::jmax (1, juce::jmin ((int) (0.015 * sr), (s1 - s0) / 4));
            for (int i = s0; i < s1; ++i)
            {
                const float w = juce::jmin (1.0f, (float) (i - s0) / (float) xf, (float) (s1 - i) / (float) xf);
                const int k = i - a;
                out.setSample (0, i, in.getSample (0, i) * (1.0f - w) + ol[(size_t) k] * w);
                out.setSample (1, i, in.getSample (1, i) * (1.0f - w) + orr[(size_t) k] * w);
            }
            ++fixed;
            sumAbs += std::abs (shift);
            if (cancelled && cancelled()) return false;
        }
        report = juce::String (fixed) + " de " + juce::String (total) + " notas corregidas"
                 + (fixed > 0 ? " (ajuste medio " + juce::String (sumAbs / fixed * 100.0, 0) + " cents)" : "");
        return fixed > 0;
    }

    // Cambia la duracion del audio (sin cambiar el tono) multiplicandola por 'ratio'.
    inline bool timeStretch (const juce::AudioBuffer<float>& in, int len, double ratio, juce::AudioBuffer<float>& out,
                             const std::function<bool()>& cancelled)
    {
        std::vector<float> l, r, ol, orr;
        toVectors (in, 0, len, l, r);
        dspcore::stretch (l, r, ratio, ol, orr, cancelled);
        if (cancelled && cancelled()) return false;
        const int n = (int) ol.size();
        out.setSize (2, n);
        std::memcpy (out.getWritePointer (0), ol.data(), sizeof (float) * (size_t) n);
        std::memcpy (out.getWritePointer (1), orr.data(), sizeof (float) * (size_t) n);
        return true;
    }

    inline double detectBpm (const juce::AudioBuffer<float>& in, int len, double sr)
    {
        std::vector<float> mono ((size_t) len);
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] = 0.5f * (in.getSample (0, i) + in.getSample (1, i));
        return dspcore::detectBpm (mono, sr);
    }
}
