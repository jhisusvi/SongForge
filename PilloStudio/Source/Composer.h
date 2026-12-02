#pragma once
#include "Engine.h"
#include <cmath>
#include <cstring>
#include <algorithm>

// Compositor sencillo: melodia y acordes en una tonalidad (4/4, tiempos en negras).
namespace composer
{
    inline int scalePitch (int tonic, bool minor, int degree)
    {
        static const int maj[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int mnr[7] = { 0, 2, 3, 5, 7, 8, 10 };
        const int oct = (int) std::floor ((double) degree / 7.0);
        const int d = ((degree % 7) + 7) % 7;
        return tonic + (minor ? mnr[d] : maj[d]) + 12 * oct;
    }

    inline std::vector<int> progression (bool minor)
    {
        return minor ? std::vector<int> { 0, 5, 2, 6 }      // i - VI - III - VII
                     : std::vector<int> { 0, 4, 5, 3 };     // I - V - vi - IV
    }

    inline int tonicFor (int rootPc)
    {
        int t = 60 + (((rootPc % 12) + 12) % 12);
        if (t > 66) t -= 12;
        return t + 12;             // melodia alrededor de Do5
    }

    inline std::vector<Note> chords (int rootPc, bool minor, int bars)
    {
        std::vector<Note> out;
        const auto prog = progression (minor);
        const int tonic = tonicFor (rootPc) - 24;
        for (int b = 0; b < bars; ++b)
        {
            const int d = prog[(size_t) (b % 4)];
            for (int k = 0; k < 3; ++k)
            {
                Note n;
                n.start = b * 4.0; n.len = 3.9; n.vel = 78;
                n.pitch = juce::jlimit (0, 127, scalePitch (tonic, minor, d + 2 * k));
                out.push_back (n);
            }
        }
        return out;
    }

    inline std::vector<Note> melody (int rootPc, bool minor, int bars, int seed)
    {
        std::vector<Note> out;
        juce::Random rnd (seed);
        const int tonic = tonicFor (rootPc);
        const auto prog = progression (minor);

        // patrones rítmicos (suman 4 tiempos)
        static const std::vector<std::vector<double>> patterns = {
            { 1.0, 0.5, 0.5, 1.0, 1.0 }, { 1.5, 0.5, 1.0, 1.0 }, { 0.5, 0.5, 1.0, 2.0 }, { 1.0, 1.0, 2.0 },
            { 0.5, 0.5, 0.5, 0.5, 2.0 }, { 2.0, 1.0, 0.5, 0.5 }, { 1.0, 0.5, 0.5, 0.5, 0.5, 1.0 }
        };
        const auto& patA = patterns[(size_t) rnd.nextInt ((int) patterns.size())];
        const auto& patB = patterns[(size_t) rnd.nextInt ((int) patterns.size())];

        int prev = prog[0] + 4;        // grado de partida (quinta de la tonica)
        for (int b = 0; b < bars; ++b)
        {
            const int chord = prog[(size_t) (b % 4)];
            const bool lastBar = (b == bars - 1);
            const auto& pat = (b % 4 == 2) ? patB : patA;
            double t = b * 4.0;

            if (lastBar)
            {
                Note n; n.start = t; n.len = 3.8; n.vel = 96; n.pitch = juce::jlimit (0, 127, scalePitch (tonic, minor, 0));
                out.push_back (n);
                break;
            }
            for (size_t i = 0; i < pat.size(); ++i)
            {
                const double beatInBar = t - b * 4.0;
                const bool strong = std::abs (beatInBar - std::round (beatInBar)) < 1.0e-6 && (int) std::round (beatInBar) % 2 == 0;
                int deg;
                if (strong)
                {
                    // nota del acorde mas cercana a la anterior
                    int best = chord, bestD = 1000;
                    for (int oct = -1; oct <= 1; ++oct)
                        for (int k = 0; k < 3; ++k)
                        {
                            const int cand = chord + 2 * k + 7 * oct;
                            if (std::abs (cand - prev) < bestD && cand >= -3 && cand <= 9) { bestD = std::abs (cand - prev); best = cand; }
                        }
                    deg = best;
                }
                else
                {
                    const int step = rnd.nextInt (3) - 1;               // -1, 0, 1
                    deg = prev + (step == 0 ? (rnd.nextBool() ? 1 : -1) : step);
                }
                deg = juce::jlimit (-3, 9, deg);
                Note n;
                n.start = t; n.len = juce::jmax (0.25, pat[i] * 0.92);
                n.vel = juce::jlimit (60, 120, (strong ? 98 : 84) + rnd.nextInt (9) - 4);
                n.pitch = juce::jlimit (0, 127, scalePitch (tonic, minor, deg));
                out.push_back (n);
                prev = deg;
                t += pat[i];
            }
        }
        return out;
    }

    // Do=0 ... Si=11 a partir del nombre en espanol (sin acentos, en minusculas): "do", "re", "sol", "la#"
    inline int parseRoot (const juce::String& word)
    {
        static const struct { const char* n; int pc; } names[] = {
            { "do", 0 }, { "re", 2 }, { "mi", 4 }, { "fa", 5 }, { "sol", 7 }, { "la", 9 }, { "si", 11 } };
        for (auto& e : names)
            if (word.startsWith (e.n) && (word.length() == (int) std::strlen (e.n)
                                          || word.substring ((int) std::strlen (e.n)) == "#"
                                          || word.substring ((int) std::strlen (e.n)) == "b"))
            {
                int pc = e.pc;
                if (word.endsWithChar ('#')) pc += 1;
                if (word.endsWithChar ('b')) pc -= 1;
                return (pc + 12) % 12;
            }
        return -1;
    }
}
