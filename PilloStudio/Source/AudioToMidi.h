#pragma once
#include "Engine.h"
#include <cmath>
#include <algorithm>

// Audio -> notas MIDI (una sola voz a la vez: ideal para voz, bajo y melodias).
// Detector de tono YIN sobre el audio a ~12 kHz, y luego se agrupan los tonos en notas.
namespace audio2midi
{
    inline std::vector<Note> analyse (const juce::AudioBuffer<float>& clip, int length, double sampleRate, double bpm,
                                      const std::function<bool()>& cancelled,
                                      std::vector<float>* frameMidiOut = nullptr, double* frameSecOut = nullptr)
    {
        std::vector<Note> out;
        if (length < 4096 || clip.getNumChannels() < 1)
            return out;

        // mono y reduccion a ~12 kHz (media de grupos de muestras)
        const int factor = std::max (1, (int) std::lround (sampleRate / 12000.0));
        const double sr = sampleRate / factor;
        const int n = length / factor;
        std::vector<float> x ((size_t) n);
        const float* l = clip.getReadPointer (0);
        const float* r = clip.getNumChannels() > 1 ? clip.getReadPointer (1) : l;
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int k = 0; k < factor; ++k)
                s += l[i * factor + k] + r[i * factor + k];
            x[(size_t) i] = s / (2.0f * (float) factor);
        }

        const int W = 512, hop = 256;
        const int minLag = std::max (2, (int) (sr / 1100.0));
        const int maxLag = std::min (W - 1, (int) (sr / 38.0));
        if (n < W + maxLag + 2)
            return out;

        float peak = 0.0f;
        for (float v : x) peak = std::max (peak, std::abs (v));
        if (peak < 1.0e-4f)
            return out;
        const float gate = peak * 0.03f;

        const int frames = (n - W - maxLag) / hop;
        std::vector<float> midi ((size_t) frames, -1.0f), level ((size_t) frames, 0.0f);
        std::vector<float> d ((size_t) maxLag + 2), cm ((size_t) maxLag + 2);

        for (int f = 0; f < frames; ++f)
        {
            if ((f & 255) == 0 && cancelled && cancelled())
                return {};
            const float* p = x.data() + (size_t) f * hop;
            double e = 0.0;
            for (int i = 0; i < W; ++i) e += (double) p[i] * p[i];
            const float rms = (float) std::sqrt (e / W);
            level[(size_t) f] = rms;
            if (rms < gate)
                continue;

            // YIN: diferencia, normalizacion acumulada, primer minimo bajo el umbral
            d[0] = 1.0f;
            for (int tau = 1; tau <= maxLag; ++tau)
            {
                double s = 0.0;
                for (int i = 0; i < W; ++i)
                {
                    const double df = (double) p[i] - p[i + tau];
                    s += df * df;
                }
                d[(size_t) tau] = (float) s;
            }
            cm[0] = 1.0f;
            double run = 0.0;
            for (int tau = 1; tau <= maxLag; ++tau)
            {
                run += d[(size_t) tau];
                cm[(size_t) tau] = run > 1.0e-12 ? (float) (d[(size_t) tau] * tau / run) : 1.0f;
            }
            int best = -1;
            for (int tau = minLag; tau < maxLag; ++tau)
                if (cm[(size_t) tau] < 0.18f)
                {
                    while (tau + 1 < maxLag && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                    best = tau;
                    break;
                }
            if (best < 0)
                continue;
            double tauF = best;
            if (best > 1 && best < maxLag - 1)
            {
                const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
                const double den = a - 2.0 * b + c;
                if (std::abs (den) > 1.0e-9)
                    tauF = best + 0.5 * (a - c) / den;
            }
            const double hz = sr / tauF;
            if (hz >= 38.0 && hz <= 1200.0)
                midi[(size_t) f] = (float) (69.0 + 12.0 * std::log2 (hz / 440.0));
        }

        // mediana de 5 para quitar saltos sueltos
        std::vector<float> sm = midi;
        for (int f = 2; f < frames - 2; ++f)
        {
            float v[5]; int c = 0;
            for (int k = -2; k <= 2; ++k)
                if (midi[(size_t) (f + k)] > 0) v[c++] = midi[(size_t) (f + k)];
            if (midi[(size_t) f] > 0 && c >= 3)
            {
                std::sort (v, v + c);
                sm[(size_t) f] = v[c / 2];
            }
            else if (c < 3)
                sm[(size_t) f] = -1.0f;
        }

        // agrupar en notas
        const double frameSec = (double) hop * factor / sampleRate;
        if (frameMidiOut != nullptr) *frameMidiOut = sm;
        if (frameSecOut != nullptr) *frameSecOut = frameSec;
        const double beatsPerSec = bpm / 60.0;
        float maxLevel = 0.0f;
        for (float v : level) maxLevel = std::max (maxLevel, v);

        struct Raw { int pitch; int f0, f1; float lvl; };
        std::vector<Raw> raws;
        int curPitch = -1, f0 = 0; float lvlSum = 0.0f; int lvlN = 0; double centre = 0.0;
        auto close = [&] (int endFrame)
        {
            if (curPitch >= 0 && endFrame > f0)
                raws.push_back ({ curPitch, f0, endFrame, lvlN > 0 ? lvlSum / (float) lvlN : 0.0f });
            curPitch = -1;
        };
        for (int f = 0; f < frames; ++f)
        {
            const float m = sm[(size_t) f];
            if (m < 0)
            {
                close (f);
                continue;
            }
            if (curPitch >= 0 && std::abs ((double) m - centre) < 0.75)
            {
                lvlSum += level[(size_t) f]; ++lvlN;
                continue;
            }
            close (f);
            curPitch = (int) std::lround (m);
            centre = curPitch;
            f0 = f; lvlSum = level[(size_t) f]; lvlN = 1;
        }
        close (frames);

        // unir huecos cortos del mismo tono y descartar notas muy cortas
        std::vector<Raw> merged;
        for (auto& rr : raws)
        {
            if (! merged.empty() && merged.back().pitch == rr.pitch && rr.f0 - merged.back().f1 <= 3)
            {
                merged.back().f1 = rr.f1;
                merged.back().lvl = std::max (merged.back().lvl, rr.lvl);
            }
            else
                merged.push_back (rr);
        }
        for (auto& rr : merged)
        {
            if ((rr.f1 - rr.f0) * frameSec < 0.07)
                continue;
            Note nt;
            nt.start = rr.f0 * frameSec * beatsPerSec;
            nt.len   = std::max (0.05, (rr.f1 - rr.f0) * frameSec * beatsPerSec);
            nt.pitch = juce::jlimit (0, 127, rr.pitch);
            nt.vel   = juce::jlimit (30, 127, (int) (45.0f + 82.0f * std::sqrt (rr.lvl / std::max (1.0e-6f, maxLevel))));
            out.push_back (nt);
        }
        return out;
    }
}
