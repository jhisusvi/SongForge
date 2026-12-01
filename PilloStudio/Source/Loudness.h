#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

// Medidor de sonoridad (LUFS integrado, ITU-R BS.1770 con puertas) y pico.
class LoudnessMeter
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        stepLen = (int) (sr * 0.1);
        const double pi = 3.14159265358979323846;
        {   // etapa 1: estante de agudos
            const double G = 3.999843853973347, Q = 0.7071752369554196, fc = 1681.9744509555319;
            const double K = std::tan (pi * fc / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& f : s1)
            {
                f.b0 = (Vh + Vb * K / Q + K * K) / a0; f.b1 = 2.0 * (K * K - Vh) / a0; f.b2 = (Vh - Vb * K / Q + K * K) / a0;
                f.a1 = 2.0 * (K * K - 1.0) / a0;        f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        {   // etapa 2: paso alto
            const double Q = 0.5003270373253953, fc = 38.13547087613982;
            const double K = std::tan (pi * fc / sr);
            const double a0 = 1.0 + K / Q + K * K;
            for (auto& f : s2)
            {
                f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0;
                f.a1 = 2.0 * (K * K - 1.0) / a0; f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
        steps.clear();
        acc = 0.0; count = 0; peak = 0.0f;
    }

    void process (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            peak = std::max (peak, std::max (std::abs (l[i]), std::abs (r[i])));
            const double yl = s2[0].run (s1[0].run (l[i]));
            const double yr = s2[1].run (s1[1].run (r[i]));
            acc += yl * yl + yr * yr;
            if (++count >= stepLen)
            {
                steps.push_back (acc / (double) stepLen);
                acc = 0.0; count = 0;
            }
        }
    }

    // LUFS integrado; -100 si no hay audio
    double integrated() const
    {
        std::vector<double> win;
        for (size_t i = 0; i + 4 <= steps.size(); ++i)
            win.push_back ((steps[i] + steps[i + 1] + steps[i + 2] + steps[i + 3]) / 4.0);
        auto lufs = [] (double ms) { return -0.691 + 10.0 * std::log10 (ms); };

        double sum = 0.0; int cnt = 0;
        for (double w : win) if (w > 0.0 && lufs (w) > -70.0) { sum += w; ++cnt; }
        if (cnt == 0) return -100.0;
        const double gate = lufs (sum / cnt) - 10.0;
        double sum2 = 0.0; int cnt2 = 0;
        for (double w : win) if (w > 0.0 && lufs (w) > gate) { sum2 += w; ++cnt2; }
        return cnt2 == 0 ? -100.0 : lufs (sum2 / cnt2);
    }

    float peak = 0.0f;

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    Biquad s1[2], s2[2];
    double sr = 48000.0, acc = 0.0;
    int stepLen = 4800, count = 0;
    std::vector<double> steps;
};
