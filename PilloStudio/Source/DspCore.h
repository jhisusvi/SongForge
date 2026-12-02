#pragma once
// Algoritmos de audio sin dependencias (solo la libreria estandar):
// estirar el tiempo (WSOLA), cambiar el tono, y detectar el tempo.
#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>
#include <cstddef>

namespace dspcore
{
    constexpr double kPi = 3.14159265358979323846;
    using Cancel = std::function<bool()>;

    // Estira o encoge el tiempo sin cambiar el tono. ratio = largoSalida / largoEntrada.
    // La estereo comparte el mismo punto de corte (se busca sobre la suma) para no desfasar canales.
    inline void stretch (const std::vector<float>& inL, const std::vector<float>& inR, double ratio,
                         std::vector<float>& outL, std::vector<float>& outR, const Cancel& cancelled = {})
    {
        const int inLen = (int) inL.size();
        const int outLen = std::max (1, (int) std::lround ((double) inLen * ratio));
        outL.assign ((size_t) outLen, 0.0f);
        outR.assign ((size_t) outLen, 0.0f);
        if (inLen < 64)
            return;

        const int N = 2048, Hs = N / 2, tol = 512, D = 4;
        const double Ha = (double) Hs / ratio;
        std::vector<float> win ((size_t) N);
        for (int i = 0; i < N; ++i)
            win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0 * kPi * i / N);

        const int dLen = inLen / D;
        std::vector<float> mono ((size_t) dLen + 1, 0.0f);
        for (int i = 0; i < dLen; ++i)
        {
            float s = 0.0f;
            for (int k = 0; k < D; ++k)
                s += inL[(size_t) (i * D + k)] + inR[(size_t) (i * D + k)];
            mono[(size_t) i] = s / (2.0f * D);
        }
        const int Nd = N / D;
        const int maxStart = std::max (0, inLen - N);

        auto sample = [] (const std::vector<float>& v, long idx) -> float
        {
            return (idx >= 0 && idx < (long) v.size()) ? v[(size_t) idx] : 0.0f;
        };

        const int frames = outLen / Hs + 2;
        int prevPos = 0;
        for (int k = 0; k < frames; ++k)
        {
            if ((k & 255) == 0 && cancelled && cancelled())
                return;
            int pos = 0;
            if (k > 0)
            {
                const int nominal = (int) std::lround ((double) k * Ha);
                const int lo = std::max (0, nominal - tol), hi = std::min (maxStart, nominal + tol);
                const int natural = std::min (maxStart, prevPos + Hs);
                pos = std::clamp (nominal, 0, maxStart);
                if (hi > lo)
                {
                    double best = -1.0e30;
                    const int td = natural / D;
                    for (int c = lo; c <= hi; c += D)
                    {
                        const int cd = c / D;
                        double dot = 0.0, en = 1.0e-9;
                        for (int j = 0; j < Nd; ++j)
                        {
                            const float a = sample (mono, cd + j), b = sample (mono, td + j);
                            dot += (double) a * b;
                            en += (double) a * a;
                        }
                        const double score = dot / std::sqrt (en);
                        if (score > best) { best = score; pos = c; }
                    }
                }
            }
            const long outPos = (long) k * Hs;
            for (int i = 0; i < N; ++i)
            {
                const long o = outPos + i;
                if (o >= outLen) break;
                const long ip = (long) pos + i;
                if (ip >= inLen) break;
                outL[(size_t) o] += win[(size_t) i] * inL[(size_t) ip];
                outR[(size_t) o] += win[(size_t) i] * inR[(size_t) ip];
            }
            prevPos = pos;
        }
    }

    inline float hermite (const std::vector<float>& v, double x)
    {
        const long i = (long) std::floor (x);
        const float f = (float) (x - (double) i);
        auto at = [&] (long k) { return (k >= 0 && k < (long) v.size()) ? v[(size_t) k] : 0.0f; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c0 = y1, c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    // Cambia el tono 'semitones' sin cambiar la duracion (estirar + remuestrear). Devuelve el mismo largo.
    inline void pitchShift (const std::vector<float>& inL, const std::vector<float>& inR, double semitones,
                            std::vector<float>& outL, std::vector<float>& outR, const Cancel& cancelled = {})
    {
        const int n = (int) inL.size();
        const double f = std::pow (2.0, semitones / 12.0);
        std::vector<float> sl, sr;
        stretch (inL, inR, f, sl, sr, cancelled);
        outL.assign ((size_t) n, 0.0f);
        outR.assign ((size_t) n, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const double x = (double) i * f;
            outL[(size_t) i] = hermite (sl, x);
            outR[(size_t) i] = hermite (sr, x);
        }
    }

    // Tempo aproximado (BPM) por autocorrelacion de los golpes. 0 si no se puede.
    inline double detectBpm (const std::vector<float>& mono, double sampleRate)
    {
        const int hop = std::max (1, (int) (sampleRate * 0.005));          // 5 ms
        const int frames = (int) mono.size() / hop;
        if (frames < 400)
            return 0.0;
        std::vector<float> env ((size_t) frames, 0.0f);
        for (int f = 0; f < frames; ++f)
        {
            double e = 0.0;
            for (int i = 0; i < hop; ++i) { const float v = mono[(size_t) (f * hop + i)]; e += (double) v * v; }
            env[(size_t) f] = (float) std::log (1.0 + 100.0 * std::sqrt (e / hop) * 10.0);
        }
        std::vector<float> flux ((size_t) frames, 0.0f);
        for (int f = 1; f < frames; ++f)
            flux[(size_t) f] = std::max (0.0f, env[(size_t) f] - env[(size_t) f - 1]);
        double mean = 0.0;
        for (float v : flux) mean += v;
        mean /= frames;
        for (auto& v : flux) v -= (float) mean;

        const double fps = sampleRate / hop;
        const int minLag = (int) (fps * 60.0 / 200.0), maxLag = (int) (fps * 60.0 / 60.0);
        std::vector<double> ac ((size_t) maxLag + 2, 0.0);
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double s = 0.0;
            for (int f = lag; f < frames; ++f)
                s += (double) flux[(size_t) f] * flux[(size_t) (f - lag)];
            ac[(size_t) lag] = s / (double) (frames - lag);
        }
        int best = -1; double bestScore = 0.0;
        for (int lag = minLag + 1; lag < maxLag; ++lag)
        {
            if (! (ac[(size_t) lag] > ac[(size_t) lag - 1] && ac[(size_t) lag] >= ac[(size_t) lag + 1]))
                continue;
            const double bpm = 60.0 * fps / lag;
            // preferencia suave por 80-160 BPM
            const double w = (bpm >= 80.0 && bpm <= 160.0) ? 1.0 : 0.75;
            const double sc = ac[(size_t) lag] * w;
            if (sc > bestScore) { bestScore = sc; best = lag; }
        }
        if (best < 0)
            return 0.0;
        double lag = best;
        const double a = ac[(size_t) best - 1], b = ac[(size_t) best], c = ac[(size_t) best + 1];
        const double den = a - 2.0 * b + c;
        if (std::abs (den) > 1.0e-12)
            lag += 0.5 * (a - c) / den;
        return 60.0 * fps / lag;
    }
}
