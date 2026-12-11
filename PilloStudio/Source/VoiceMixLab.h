#pragma once
// Voces mixtas (laboratorio): una muestra de la cancion convertida con hasta 4 voces y mezclada en tiempo real,
// con porcentaje por botones y ajustes de color por voz (graves, medios, agudos, brillo, textura, saturacion,
// aire, ancho, panorama). Tono y formante se aplican al preparar la voz.
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"
#include "Engine.h"
#include <array>
#include <memory>

namespace mixlab
{
inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
inline juce::String upper (const juce::String& t)
{
    return t.toUpperCase().replace (U ("\xc3\xa1"), U ("\xc3\x81")).replace (U ("\xc3\xa9"), U ("\xc3\x89")).replace (U ("\xc3\xad"), U ("\xc3\x8d"))
                          .replace (U ("\xc3\xb3"), U ("\xc3\x93")).replace (U ("\xc3\xba"), U ("\xc3\x9a")).replace (U ("\xc3\xb1"), U ("\xc3\x91"));
}

inline const juce::Colour slotColours[4] = { juce::Colour (0xffff6b6b), juce::Colour (0xff5fc9ff),
                                             juce::Colour (0xff4fd1a5), juce::Colour (0xffffb84d) };

// Ajustes de una voz de la mezcla
struct Slot
{
    juce::String voiceId;
    int percent = 0;                 // 0..100
    bool solo = false, mute = false;
    float lows = 0, mids = 0, highs = 0;          // dB -12..12
    float bright = 0, texture = 0, satur = 0;     // 0..100 (brillo -50..50)
    float air = 0, width = 0, pan = 0;            // aire 0..100, ancho 0..100, pan -100..100
    int semis = 0;                   // tono (al preparar)
    float formant = 0;               // -50..50 (al preparar)
    int state = 0;                   // 0 sin preparar, 1 preparando, 2 lista
    float progress = 0;

    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("voice", voiceId); o->setProperty ("percent", percent);
        o->setProperty ("solo", solo); o->setProperty ("mute", mute);
        o->setProperty ("lows", lows); o->setProperty ("mids", mids); o->setProperty ("highs", highs);
        o->setProperty ("bright", bright); o->setProperty ("texture", texture); o->setProperty ("satur", satur);
        o->setProperty ("air", air); o->setProperty ("width", width); o->setProperty ("pan", pan);
        o->setProperty ("semis", semis); o->setProperty ("formant", formant);
        return juce::var (o);
    }
    void fromVar (const juce::var& v)
    {
        voiceId = v["voice"].toString(); percent = (int) v["percent"];
        solo = (bool) v["solo"]; mute = (bool) v["mute"];
        lows = (float) (double) v["lows"]; mids = (float) (double) v["mids"]; highs = (float) (double) v["highs"];
        bright = (float) (double) v["bright"]; texture = (float) (double) v["texture"]; satur = (float) (double) v["satur"];
        air = (float) (double) v["air"]; width = (float) (double) v["width"]; pan = (float) (double) v["pan"];
        semis = (int) v["semis"]; formant = (float) (double) v["formant"];
    }
    bool sameConversion (const Slot& o) const { return voiceId == o.voiceId && semis == o.semis && std::abs (formant - o.formant) < 0.5f; }
};

// Volumen de cada voz segun el reparto (los porcentajes se reparten sobre el total)
inline std::array<float, 4> shareGains (const Slot* s)
{
    bool anySolo = false;
    for (int i = 0; i < 4; ++i) anySolo = anySolo || s[i].solo;
    std::array<float, 4> g {};
    float total = 0.0f;
    for (int i = 0; i < 4; ++i)
        if (! s[i].mute && (! anySolo || s[i].solo)) total += (float) s[i].percent;
    if (total <= 0.0f) return g;
    for (int i = 0; i < 4; ++i)
        if (! s[i].mute && (! anySolo || s[i].solo)) g[(size_t) i] = (float) s[i].percent / total;
    return g;
}

//==============================================================================
// Filtro de 2 polos (formulas RBJ), sin reservar memoria: se puede recalcular en el hilo de audio
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float p (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0); }
    void shelf (bool high, double sr, double f, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = juce::MathConstants<double>::twoPi * f / sr;
        const double c = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
        if (high) set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                       (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
        else      set (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                       (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void peak (double sr, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = juce::MathConstants<double>::twoPi * f / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void highpass (double sr, double f)
    {
        const double w = juce::MathConstants<double>::twoPi * f / sr, al = std::sin (w) / (2.0 * 0.7071), c = std::cos (w);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void lowpass (double sr, double f)
    {
        const double w = juce::MathConstants<double>::twoPi * f / sr, al = std::sin (w) / (2.0 * 0.7071), c = std::cos (w);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
};

// Cadena de color de una voz: EQ de 3 bandas + brillo, textura (excitador rasposo), saturacion,
// aire (soplo que sigue a la voz), ancho (voz abierta) y panorama.
class VoiceFx
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        dl.assign ((size_t) juce::jmax (64, (int) (sr * 0.03)), 0.0f);
        wp = 0;
        for (auto* b : { &lo, &mi, &hi, &br, &texHp, &airHp, &airLp }) b->reset();
        texHp.highpass (sr, 2500.0);
        airHp.highpass (sr, 5000.0);
        airLp.lowpass (sr, 13000.0);
        env = 0; last = Slot(); last.lows = 99; gainNow = -1.0f;
    }
    void set (const Slot& s)
    {
        if (s.lows != last.lows) lo.shelf (false, sr, 220.0, s.lows);
        if (s.mids != last.mids) mi.peak (sr, 1100.0, 0.8, s.mids);
        if (s.highs != last.highs) hi.shelf (true, sr, 4200.0, s.highs);
        if (s.bright != last.bright) br.shelf (true, sr, 10000.0, s.bright / 50.0 * 9.0);
        last = s;
    }
    // Suma la voz (mono) a L/R con el volumen 'gain'
    void process (const float* in, int n, float* L, float* R, float gain)
    {
        if (gainNow < 0.0f) gainNow = gain;
        const float tex = last.texture / 100.0f, sat = last.satur / 100.0f, air = last.air / 100.0f;
        const float wid = last.width / 100.0f;
        const float pn = juce::jlimit (-1.0f, 1.0f, last.pan / 100.0f);
        const float ang = (pn + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float gl = std::cos (ang) * 1.41421f, gr = std::sin (ang) * 1.41421f;
        const float drive = 1.0f + sat * 6.0f, texDrive = 1.0f + tex * 10.0f;
        const float envK = (float) (1.0 - std::exp (-1.0 / (0.012 * sr)));
        const int dlen = (int) dl.size(), dsamp = juce::jmin (dlen - 1, (int) (0.011 * sr));
        const float step = (gain - gainNow) / (float) juce::jmax (1, n);
        for (int i = 0; i < n; ++i)
        {
            float x = in[i];
            x = br.p (hi.p (mi.p (lo.p (x))));
            if (tex > 0.0f)
            {
                const float h = texHp.p (x);
                x += std::tanh (h * texDrive) * tex * 0.30f;
            }
            if (sat > 0.0f)
                x = (1.0f - sat * 0.7f) * x + sat * 0.7f * std::tanh (x * drive) / drive * 1.6f;
            env += (std::abs (x) - env) * envK;
            if (air > 0.0f)
            {
                rng = rng * 1664525u + 1013904223u;
                const float noise = (float) (int) (rng >> 8) / 8388608.0f - 1.0f;
                x += airLp.p (airHp.p (noise)) * env * air * 1.4f;
            }
            gainNow += step;
            x *= gainNow;
            dl[(size_t) wp] = x;
            int rp = wp - dsamp; if (rp < 0) rp += dlen;
            const float side = dl[(size_t) rp] * wid * 0.6f;
            if (++wp >= dlen) wp = 0;
            L[i] += (x + side) * gl;
            R[i] += (x - side) * gr;
        }
        gainNow = gain;
    }
private:
    double sr = 48000.0;
    Biquad lo, mi, hi, br, texHp, airHp, airLp;
    std::vector<float> dl;
    int wp = 0;
    float env = 0, gainNow = -1.0f;
    juce::uint32 rng = 22222u;
    Slot last;
};

// Limitador suave de la salida
inline void softLimit (float* L, float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        auto lim = [] (float v) { const float a = std::abs (v); return a <= 0.8f ? v : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), v); };
        L[i] = lim (L[i]); R[i] = lim (R[i]);
    }
}

// Mezcla completa fuera de tiempo real (para crear el canal). voices[i] = voz convertida (mono) o vacia.
inline juce::AudioBuffer<float> renderMix (const std::array<juce::AudioBuffer<float>, 4>& voices, const Slot* slots, double sr)
{
    int len = 0;
    for (auto& v : voices) len = juce::jmax (len, v.getNumSamples());
    juce::AudioBuffer<float> out (2, juce::jmax (1, len));
    out.clear();
    const auto g = shareGains (slots);
    for (int i = 0; i < 4; ++i)
    {
        if (g[(size_t) i] <= 0.0f || voices[(size_t) i].getNumSamples() == 0) continue;
        VoiceFx fx;
        fx.prepare (sr);
        fx.set (slots[i]);
        const int n = voices[(size_t) i].getNumSamples();
        for (int pos = 0; pos < n; pos += 4096)
        {
            const int m = juce::jmin (4096, n - pos);
            fx.process (voices[(size_t) i].getReadPointer (0, pos), m, out.getWritePointer (0, pos), out.getWritePointer (1, pos), g[(size_t) i]);
        }
    }
    softLimit (out.getWritePointer (0), out.getWritePointer (1), out.getNumSamples());
    return out;
}

// Lee un audio como mono a la frecuencia pedida
inline bool loadMono (const juce::File& f, double sr, juce::AudioBuffer<float>& dest, double maxSeconds = 0.0)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples <= 0) return false;
    juce::int64 n = r->lengthInSamples;
    if (maxSeconds > 0.0) n = std::min<juce::int64> (n, (juce::int64) (maxSeconds * r->sampleRate));
    juce::AudioBuffer<float> raw ((int) r->numChannels, (int) n);
    r->read (&raw, 0, (int) n, 0, true, true);
    std::vector<float> mono ((size_t) n + 8, 0.0f);
    for (int c = 0; c < raw.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (mono.data(), raw.getReadPointer (c), 1.0f / (float) raw.getNumChannels(), (int) n);
    const double ratio = r->sampleRate / sr;
    const int outN = (int) ((double) n / ratio);
    dest.setSize (1, juce::jmax (1, outN));
    juce::LagrangeInterpolator li;
    li.process (ratio, mono.data(), dest.getWritePointer (0), outN);
    return true;
}

//==============================================================================
// Reproductor en directo: muestra original o mezcla de las voces preparadas, en bucle
class Player : public Engine::PreviewRenderer
{
public:
    Slot params[4];                       // lo escribe la interfaz bajo 'lock'
    std::atomic<bool> playing { false }, loop { true }, original { false };
    std::atomic<double> posSec { 0.0 };

    bool exclusive() const override { return true; }
    void setSource (juce::AudioBuffer<float>&& mono)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        src = std::move (mono);
        pos = 0;
    }
    void setVoice (int i, juce::AudioBuffer<float>&& mono)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        voices[(size_t) i] = std::move (mono);
        fresh[(size_t) i] = true;
    }
    void clearVoice (int i) { setVoice (i, juce::AudioBuffer<float>()); }
    void setParams (const Slot* s) { const juce::SpinLock::ScopedLockType sl (lock); for (int i = 0; i < 4; ++i) params[i] = s[i]; }
    void seek (double sec) { const juce::SpinLock::ScopedLockType sl (lock); pos = (int) juce::jmax (0.0, sec * curSr); }
    double lengthSeconds() const { return (double) src.getNumSamples() / curSr; }
    const juce::AudioBuffer<float>& voice (int i) const { return voices[(size_t) i]; }
    const juce::AudioBuffer<float>& source() const { return src; }

    void render (float* L, float* R, int n, double sampleRate) override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (sampleRate != curSr || ! prepared) { curSr = sampleRate; for (auto& f : fx) f.prepare (sampleRate); prepared = true; }
        if (! playing.load() || src.getNumSamples() == 0) return;
        const auto g = shareGains (params);
        for (int i = 0; i < 4; ++i)
        {
            if (fresh[(size_t) i]) { fx[(size_t) i].prepare (curSr); fresh[(size_t) i] = false; }
            fx[(size_t) i].set (params[i]);
        }
        int done = 0;
        const int total = src.getNumSamples();
        while (done < n)
        {
            if (pos >= total)
            {
                if (! loop.load()) { playing = false; pos = 0; break; }
                pos = 0;
            }
            const int m = juce::jmin (n - done, total - pos);
            if (original.load())
            {
                juce::FloatVectorOperations::addWithMultiply (L + done, src.getReadPointer (0, pos), 0.8f, m);
                juce::FloatVectorOperations::addWithMultiply (R + done, src.getReadPointer (0, pos), 0.8f, m);
            }
            else
                for (int i = 0; i < 4; ++i)
                {
                    auto& v = voices[(size_t) i];
                    if (g[(size_t) i] <= 0.0f || v.getNumSamples() <= pos) continue;
                    const int mm = juce::jmin (m, v.getNumSamples() - pos);
                    fx[(size_t) i].process (v.getReadPointer (0, pos), mm, L + done, R + done, g[(size_t) i]);
                }
            pos += m;
            done += m;
        }
        softLimit (L, R, n);
        posSec = (double) pos / curSr;
    }
private:
    juce::SpinLock lock;
    juce::AudioBuffer<float> src;
    std::array<juce::AudioBuffer<float>, 4> voices;
    std::array<VoiceFx, 4> fx;
    std::array<bool, 4> fresh {};
    int pos = 0;
    double curSr = 48000.0;
    bool prepared = false;
};

//==============================================================================
struct KnobLnF : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto accent = juce::Colour ((juce::uint32) (int) s.getProperties().getWithDefault ("accent", (int) 0xff444444));
        const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const float size = (float) juce::jmin (w, h);
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
        const float tr = size * 0.5f - 3.0f;
        const float ang = a0 + pos * (a1 - a0), mid = (a0 + a1) * 0.5f;
        juce::Path t;
        t.addCentredArc (cx, cy, tr, tr, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0xff3b3f46));
        g.strokePath (t, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path v;
        if (bipolar) v.addCentredArc (cx, cy, tr, tr, 0.0f, juce::jmin (mid, ang), juce::jmax (mid, ang), true);
        else         v.addCentredArc (cx, cy, tr, tr, 0.0f, a0, ang, true);
        g.setColour (accent);
        g.strokePath (v, juce::PathStrokeType (3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float br = tr - 6.0f;
        g.setColour (juce::Colour (0x66000000));
        g.fillEllipse (cx - br + 1.0f, cy - br + 2.5f, br * 2.0f, br * 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5d64), cx - br * 0.6f, cy - br,
                                                 juce::Colour (0xff1b1d21), cx + br * 0.6f, cy + br, false));
        g.fillEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f);
        g.setColour (juce::Colour (0xff0b0c0e));
        g.drawEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f, 1.3f);
        g.setColour (juce::Colour (0x22ffffff));
        g.drawEllipse (cx - br + 2.5f, cy - br + 2.5f, br * 2.0f - 5.0f, br * 2.0f - 5.0f, 1.0f);
        juce::Path p;
        p.addRoundedRectangle (-1.5f, -br + 3.0f, 3.0f, br * 0.42f, 1.4f);
        g.setColour (accent.brighter (0.3f));
        g.fillPath (p, juce::AffineTransform::rotation (ang).translated (cx, cy));
    }
};

// Perilla pequena con nombre arriba y valor abajo
class Knob : public juce::Component
{
public:
    Knob (const juce::String& name, double lo, double hi, double def, juce::Colour accent, std::function<juce::String (double)> fmt)
        : label (name), format (std::move (fmt))
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (lo, hi, 0.0);
        s.setValue (def, juce::dontSendNotification);
        s.setDoubleClickReturnValue (true, def);
        s.getProperties().set ("accent", (int) accent.getARGB());
        s.getProperties().set ("bipolar", lo < 0.0 && hi > 0.0);
        s.onValueChange = [this] { repaint(); if (onChange) onChange (s.getValue()); };
        addAndMakeVisible (s);
    }
    juce::Slider s;
    std::function<void (double)> onChange;
    void resized() override { s.setBounds (getLocalBounds().withTrimmedTop (14).withTrimmedBottom (14)); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xffc9d1d9));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (upper (label), getLocalBounds().removeFromTop (14), juce::Justification::centred);
        g.setColour (juce::Colour (0xff7f8b96));
        g.setFont (juce::FontOptions (10.5f));
        g.drawText (format ? format (s.getValue()) : juce::String (s.getValue(), 1), getLocalBounds().removeFromBottom (14), juce::Justification::centred);
    }
private:
    juce::String label;
    std::function<juce::String (double)> format;
};

// Boton redondeado pequeno (porcentaje, S, M)
class Chip : public juce::Button
{
public:
    Chip (const juce::String& t, juce::Colour on) : juce::Button (t), onCol (on) {}
    bool lit = false;
    juce::Colour onCol;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (lit ? onCol : (over ? juce::Colour (0xff2c323a) : juce::Colour (0xff22272e)));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (lit ? onCol.brighter (0.2f) : juce::Colour (0xff39414b));
        g.drawRoundedRectangle (r, 6.0f, down ? 1.8f : 1.0f);
        g.setColour (lit ? juce::Colour (0xff101216) : juce::Colour (0xffc9d1d9));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }
};

//==============================================================================
// Tarjeta de una voz
class SlotCard : public juce::Component
{
public:
    SlotCard (int index, Slot& st, const juce::StringArray& voiceNames, const juce::StringArray& voiceIdList)
        : lows (U ("Graves"), -12, 12, 0, slotColours[index], dbFmt),
          mids (U ("Medios"), -12, 12, 0, slotColours[index], dbFmt), highs (U ("Agudos"), -12, 12, 0, slotColours[index], dbFmt),
          bright (U ("Brillo"),  -50, 50, 0, slotColours[index], sgnFmt), texture (U ("Textura"), 0, 100, 0, slotColours[index], pctFmt), satur (U ("Saturaci\xc3\xb3n"), 0, 100, 0, slotColours[index], pctFmt),
          air    (U ("Aire"),      0, 100, 0, slotColours[index], pctFmt), width (U ("Ancho"), 0, 100, 0, slotColours[index], pctFmt), pan (U ("Panorama"), -100, 100, 0, slotColours[index], panFmt),
          semis  (U ("Tono"),    -12, 12, 0, slotColours[index], stFmt), formant (U ("Formante"), -50, 50, 0, slotColours[index], fmFmt),
          idx (index), slot (st), col (slotColours[index])
    {
        voice.addItem (U ("(ninguna)"), 1);
        for (int i = 0; i < voiceNames.size(); ++i) voice.addItem (voiceNames[i], i + 2);
        voiceIds = voiceIdList;
        voice.setSelectedId (juce::jmax (1, voiceIds.indexOf (slot.voiceId) + 2), juce::dontSendNotification);
        voice.onChange = [this]
        {
            const int id = voice.getSelectedId();
            slot.voiceId = id >= 2 ? voiceIds[id - 2] : juce::String();
            slot.state = 0;
            if (onVoiceChanged) onVoiceChanged();
            refresh();
            if (onChange) onChange();
        };
        addAndMakeVisible (voice);
        prepBtn.setButtonText (U ("Preparar"));
        prepBtn.onClick = [this] { if (onPrepare) onPrepare(); };
        addAndMakeVisible (prepBtn);
        bind (lows, slot.lows); bind (mids, slot.mids); bind (highs, slot.highs);
        bind (bright, slot.bright); bind (texture, slot.texture); bind (satur, slot.satur);
        bind (air, slot.air); bind (width, slot.width); bind (pan, slot.pan); bind (formant, slot.formant, true);
        semis.s.setValue (slot.semis, juce::dontSendNotification);
        semis.onChange = [this] (double v) { slot.semis = (int) std::round (v); if (slot.state == 2) slot.state = 3; refresh(); if (onChange) onChange(); };
        const int steps[5] = { 0, 25, 50, 75, 100 };
        for (int i = 0; i < 5; ++i)
        {
            auto* b = pctBtns.add (new Chip (juce::String (steps[i]), col));
            b->onClick = [this, v = steps[i]] { setPercent (v); };
            addAndMakeVisible (b);
        }
        minusBtn.onClick = [this] { setPercent (slot.percent - 5); };
        plusBtn.onClick  = [this] { setPercent (slot.percent + 5); };
        soloBtn.onClick  = [this] { slot.solo = ! slot.solo; refresh(); if (onChange) onChange(); };
        muteBtn.onClick  = [this] { slot.mute = ! slot.mute; refresh(); if (onChange) onChange(); };
        for (auto* b : { &minusBtn, &plusBtn, &soloBtn, &muteBtn }) addAndMakeVisible (b);
        for (auto* k : liveKnobs()) { k->s.setLookAndFeel (&lnf); addAndMakeVisible (k); }
        for (auto* k : { &semis, &formant }) { k->s.setLookAndFeel (&lnf); addAndMakeVisible (k); }
        semis.s.setRange (-12, 12, 1);
        refresh();
    }
    ~SlotCard() override { for (auto* k : liveKnobs()) k->s.setLookAndFeel (nullptr); semis.s.setLookAndFeel (nullptr); formant.s.setLookAndFeel (nullptr); }

    std::function<void()> onChange, onPrepare, onVoiceChanged;
    juce::ComboBox voice;
    juce::TextButton prepBtn;
    Knob lows, mids, highs, bright, texture, satur, air, width, pan, semis, formant;

    void setPercent (int p) { slot.percent = juce::jlimit (0, 100, p); refresh(); if (onChange) onChange(); }
    void refresh()
    {
        const int steps[5] = { 0, 25, 50, 75, 100 };
        for (int i = 0; i < 5; ++i) { pctBtns[i]->lit = slot.percent == steps[i]; pctBtns[i]->repaint(); }
        soloBtn.lit = slot.solo; muteBtn.lit = slot.mute;
        soloBtn.repaint(); muteBtn.repaint();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (juce::Colour (0x55000000));
        g.fillRoundedRectangle (r.translated (0, 3), 10.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff232830), 0, r.getY(), juce::Colour (0xff181b20), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (juce::Colour (0xff2f363f));
        g.drawRoundedRectangle (r, 10.0f, 1.0f);
        g.setColour (col);
        g.fillRoundedRectangle (r.withHeight (5.0f), 2.5f);

        g.setColour (col);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (U ("VOZ ") + juce::String (idx + 1), 14, 12, 80, 16, juce::Justification::centredLeft);
        // estado
        juce::String st = slot.state == 2 ? U ("Lista") : slot.state == 1 ? U ("Preparando...") : slot.state == 3 ? U ("Vuelve a preparar") : U ("Sin preparar");
        const auto dot = slot.state == 2 ? juce::Colour (0xff4fd1a5) : slot.state == 1 ? juce::Colour (0xffffb84d) : slot.state == 3 ? juce::Colour (0xffff6b6b) : juce::Colour (0xff59616b);
        g.setColour (dot);
        g.fillEllipse ((float) getWidth() - 112.0f, 16.0f, 8.0f, 8.0f);
        g.setColour (juce::Colour (0xff8fa3b0));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (st, getWidth() - 100, 12, 88, 16, juce::Justification::centredLeft);

        // porcentaje grande
        g.setColour (juce::Colour (0xff101216));
        g.fillRoundedRectangle (pctArea.toFloat().reduced (30.0f, 2.0f), 6.0f);
        g.setColour (slot.mute ? juce::Colour (0xff59616b) : col);
        g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
        g.drawText (juce::String (slot.percent) + " %", pctArea, juce::Justification::centred);
        if (slot.state == 1)
        {
            auto bar = prepBar.toFloat();
            g.setColour (juce::Colour (0xff101216)); g.fillRoundedRectangle (bar, 2.0f);
            const float w = bar.getWidth() * 0.3f, x = bar.getX() + (bar.getWidth() - w) * (0.5f + 0.5f * std::sin (slot.progress * 6.2832f));
            g.setColour (col); g.fillRoundedRectangle (juce::Rectangle<float> (x, bar.getY(), w, bar.getHeight()), 2.0f);
        }

        // separadores de seccion
        g.setColour (juce::Colour (0xff8fa3b0));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (U ("COLOR (EN DIRECTO)"), liveHead, juce::Justification::centredLeft);
        g.drawText (U ("AL PREPARAR"), prepHead, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff2f363f));
        g.drawHorizontalLine (liveHead.getBottom(), (float) liveHead.getX(), (float) liveHead.getRight());
        g.drawHorizontalLine (prepHead.getBottom(), (float) prepHead.getX(), (float) prepHead.getRight());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        r.removeFromTop (22);
        auto row = r.removeFromTop (28);
        prepBtn.setBounds (row.removeFromRight (84));
        row.removeFromRight (6);
        voice.setBounds (row);
        r.removeFromTop (6);
        prepBar = r.removeFromTop (4);
        pctArea = r.removeFromTop (40);
        row = r.removeFromTop (28);
        const int w = row.getWidth() / 5;
        for (int i = 0; i < 5; ++i) pctBtns[i]->setBounds (row.removeFromLeft (w).reduced (2, 0));
        r.removeFromTop (5);
        row = r.removeFromTop (26);
        const int q = row.getWidth() / 4;
        minusBtn.setBounds (row.removeFromLeft (q).reduced (2, 0));
        plusBtn.setBounds (row.removeFromLeft (q).reduced (2, 0));
        soloBtn.setBounds (row.removeFromLeft (q).reduced (2, 0));
        muteBtn.setBounds (row.reduced (2, 0));
        r.removeFromTop (10);
        liveHead = r.removeFromTop (16);
        r.removeFromTop (4);
        auto ks = liveKnobs();
        const int kh = 72;
        for (int line = 0; line < 3; ++line)
        {
            row = r.removeFromTop (kh);
            const int kw = row.getWidth() / 3;
            for (int c = 0; c < 3; ++c) ks[line * 3 + c]->setBounds (row.removeFromLeft (kw));
        }
        r.removeFromTop (8);
        prepHead = r.removeFromTop (16);
        r.removeFromTop (4);
        row = r.removeFromTop (kh);
        const int kw = row.getWidth() / 3;
        semis.setBounds (row.removeFromLeft (kw));
        formant.setBounds (row.removeFromLeft (kw));
    }

private:
    int idx;
    Slot& slot;
    juce::Colour col;
    KnobLnF lnf;
    juce::OwnedArray<Chip> pctBtns;
    Chip minusBtn { U ("\xe2\x88\x92" "5"), juce::Colour (0xff555a5e) }, plusBtn { U ("+5"), juce::Colour (0xff555a5e) },
         soloBtn { U ("S"), juce::Colour (0xffd69a2d) }, muteBtn { U ("M"), juce::Colour (0xff7a7f84) };
    juce::Rectangle<int> pctArea, prepBar, liveHead, prepHead;

    juce::StringArray voiceIds;
    void bind (Knob& k, float& field, bool needsPrep = false)
    {
        k.s.setValue (field, juce::dontSendNotification);
        k.onChange = [this, &field, needsPrep] (double v)
        {
            field = (float) v;
            if (needsPrep && slot.state == 2) { slot.state = 3; refresh(); }
            if (onChange) onChange();
        };
    }
    std::array<Knob*, 9> liveKnobs() { return { &lows, &mids, &highs, &bright, &texture, &satur, &air, &width, &pan }; }

    static juce::String dbFmt (double v)  { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; }
    static juce::String sgnFmt (double v) { return (v > 0.5 ? "+" : "") + juce::String ((int) std::round (v)); }
    static juce::String pctFmt (double v) { return juce::String ((int) std::round (v)) + " %"; }
    static juce::String stFmt (double v)  { const int i = (int) std::round (v); return (i > 0 ? "+" : "") + juce::String (i) + " st"; }
    static juce::String fmFmt (double v)  { const int i = (int) std::round (v); return i == 0 ? U ("Normal") : i > 0 ? U ("Juvenil ") + juce::String (i) : U ("Madura ") + juce::String (-i); }
    static juce::String panFmt (double v) { const int i = (int) std::round (v); return i == 0 ? U ("Centro") : i < 0 ? "I " + juce::String (-i) : "D " + juce::String (i); }
};

//==============================================================================
// Muestra de la cancion: forma de onda con cursor
class SampleView : public juce::Component
{
public:
    juce::Array<float> peaks;
    double seconds = 0.0, playPos = -1.0;
    std::function<void (double)> onSeek;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff101216));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colour (0xff2b333d));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        if (peaks.isEmpty())
        {
            g.setColour (juce::Colour (0xff7f8b96));
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (U ("Carga una muestra de la canci\xc3\xb3n (10 a 30 segundos de la voz)"), getLocalBounds(), juce::Justification::centred);
            return;
        }
        const float mid = r.getCentreY(), hh = r.getHeight() * 0.42f;
        g.setColour (juce::Colour (0xff3fd5c7));
        for (int x = 0; x < getWidth(); ++x)
        {
            const float p = peaks[juce::jlimit (0, peaks.size() - 1, x * peaks.size() / juce::jmax (1, getWidth()))];
            g.drawVerticalLine (x, mid - p * hh, mid + p * hh);
        }
        if (playPos >= 0.0 && seconds > 0.0)
        {
            const float px = (float) (playPos / seconds) * r.getWidth();
            g.setColour (juce::Colours::white);
            g.fillRect (px - 1.0f, 0.0f, 2.0f, r.getHeight());
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { if (seconds > 0.0 && onSeek) onSeek (seconds * e.x / juce::jmax (1, getWidth())); }
};

//==============================================================================
struct DarkLnF : public juce::LookAndFeel_V4
{
    DarkLnF()
    {
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff262b33));
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3fd5c7));
        setColour (juce::TextButton::textColourOffId, juce::Colour (0xffd5dde5));
        setColour (juce::TextButton::textColourOnId, juce::Colour (0xff101216));
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff101216));
        setColour (juce::ComboBox::textColourId, juce::Colour (0xffe8edf2));
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff39414b));
        setColour (juce::ComboBox::arrowColourId, juce::Colour (0xff8fa3b0));
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1c2229));
        setColour (juce::PopupMenu::textColourId, juce::Colour (0xffe8edf2));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3fd5c7));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff101216));
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101216));
        setColour (juce::TextEditor::textColourId, juce::Colour (0xffe8edf2));
        setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff39414b));
        setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xff3fd5c7));
        setColour (juce::Label::textColourId, juce::Colour (0xffc9d1d9));
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? findColour (juce::TextButton::buttonOnColourId) : bg;
        if (over) c = c.brighter (0.12f);
        if (down) c = c.darker (0.15f);
        g.setColour (c); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colour (0xff39414b)); g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }
};

//==============================================================================
class MixLabPanel : public juce::Component, private juce::Timer
{
public:
    MixLabPanel (const juce::StringArray& voiceNames, const juce::StringArray& voiceIds, const Slot* initial = nullptr)
    {
        setLookAndFeel (&dark);
        if (initial != nullptr) for (int i = 0; i < 4; ++i) { slots[i] = initial[i]; slots[i].state = 0; }
        for (int i = 0; i < 4; ++i)
        {
            auto* c = cards.add (new SlotCard (i, slots[i], voiceNames, voiceIds));
            c->onChange = [this] { pushParams(); repaint(); };
            c->onPrepare = [this, i] { if (onPrepare) onPrepare (i); };
            c->onVoiceChanged = [this, i] { player.clearVoice (i); };
            addAndMakeVisible (c);
        }
        loadBtn.onClick = [this] { if (onLoadFile) onLoadFile(); };
        trackBox.onChange = [this] { if (trackBox.getSelectedId() > 0 && onPickTrack) onPickTrack (trackBox.getSelectedId() - 1); };
        playBtn.onClick = [this] { if (player.source().getNumSamples() > 0) player.playing = true; };
        stopBtn.onClick = [this] { player.playing = false; player.seek (0.0); };
        loopBtn.onClick = [this] { player.loop = loopBtn.getToggleState(); };
        origBtn.onClick = [this] { player.original = origBtn.getToggleState(); };
        saveVoiceBtn.onClick = [this] { if (onSaveVoice) onSaveVoice(); };
        channelBtn.onClick = [this] { if (onCreateChannel) onCreateChannel(); };
        closeBtn.onClick = [this] { if (onClose) onClose(); };
        view.onSeek = [this] (double sec) { player.seek (sec); };
        pushParams();
        startTimerHz (30);
        loadBtn.setButtonText (U ("Cargar archivo..."));
        trackBox.setTextWhenNothingSelected (U ("o usar un canal del proyecto"));
        playBtn.setButtonText (U ("\xe2\x96\xb6  Escuchar"));
        stopBtn.setButtonText (U ("\xe2\x96\xa0"));
        loopBtn.setButtonText (U ("Bucle"));
        loopBtn.setClickingTogglesState (true);
        loopBtn.setToggleState (true, juce::dontSendNotification);
        origBtn.setButtonText (U ("Original"));
        origBtn.setClickingTogglesState (true);
        nameLabel.setText (U ("Nombre de la voz:"), juce::dontSendNotification);
        nameEd.setText (U ("Voz mixta"));
        saveVoiceBtn.setButtonText (U ("Guardar como voz"));
        channelBtn.setButtonText (U ("Crear canal con la mezcla"));
        closeBtn.setButtonText (U ("Cerrar"));
        for (auto* c : std::initializer_list<juce::Component*> { &loadBtn, &trackBox, &playBtn, &stopBtn, &loopBtn, &origBtn, &view,
                                                                 &nameLabel, &nameEd, &saveVoiceBtn, &channelBtn, &closeBtn })
            addAndMakeVisible (c);
        for (auto* b : { &playBtn, &channelBtn })
        {
            b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3fd5c7));
            b->setColour (juce::TextButton::textColourOffId, juce::Colour (0xff101216));
        }
    }

    ~MixLabPanel() override { stopTimer(); setLookAndFeel (nullptr); }
    Player player;
    std::function<void()> onLoadFile, onSaveVoice, onCreateChannel, onClose;
    std::function<void (int)> onPickTrack, onPrepare;
    void pushParams() { player.setParams (slots); }
    void setTracks (const juce::StringArray& names) { trackBox.clear (juce::dontSendNotification); for (int i = 0; i < names.size(); ++i) trackBox.addItem (names[i], i + 1); }
    void refreshCards() { for (auto* c : cards) c->refresh(); repaint(); }
    DarkLnF dark;
    Slot slots[4];
    juce::OwnedArray<SlotCard> cards;
    SampleView view;
    juce::TextButton loadBtn, playBtn, stopBtn, loopBtn, origBtn, saveVoiceBtn, channelBtn, closeBtn;
    juce::ComboBox trackBox;
    juce::Label nameLabel;
    juce::TextEditor nameEd;
    juce::String sampleName;

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1e24), 0, 0, juce::Colour (0xff111317), 0, (float) getHeight(), false));
        g.fillAll();
        g.setColour (juce::Colour (0xffe8edf2));
        g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        g.drawText (U ("VOCES MIXTAS"), 18, 12, 300, 26, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff7f8b96));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (U ("Prepara cada voz con la muestra y mezcla en directo: porcentaje, color y textura de cada una."),
                    200, 12, getWidth() - 220, 26, juce::Justification::centredLeft);
        if (sampleName.isNotEmpty())
        {
            g.setFont (juce::FontOptions (11.5f));
            g.drawText (U ("Muestra: ") + sampleName, sampleInfo, juce::Justification::centredLeft);
        }
        // barra de reparto: cuanto pesa cada voz
        const auto gains = shareGains (slots);
        int total = 0;
        for (auto gg : gains) if (gg > 0.0f) ++total;
        auto bar = shareBar.toFloat();
        g.setColour (juce::Colour (0xff101216));
        g.fillRoundedRectangle (bar, 4.0f);
        if (total > 0)
        {
            float x = bar.getX();
            for (int i = 0; i < 4; ++i)
            {
                if (gains[(size_t) i] <= 0.0f) continue;
                const float w = bar.getWidth() * gains[(size_t) i];
                g.setColour (slotColours[i]);
                g.fillRect (x, bar.getY(), w, bar.getHeight());
                x += w;
            }
        }
        g.setColour (juce::Colour (0xff8fa3b0));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (U ("REPARTO DE LA MEZCLA"), shareBar.translated (0, -15).withHeight (14), juce::Justification::centredLeft);
        if (total == 0)
        {
            g.setColour (juce::Colour (0xff7f8b96));
            g.setFont (juce::FontOptions (10.5f));
            g.drawText (U ("Elige voces y dales porcentaje"), shareBar.translated (0, -15).withHeight (14), juce::Justification::centredRight);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        r.removeFromTop (32);
        auto row = r.removeFromTop (30);
        loadBtn.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (8);
        trackBox.setBounds (row.removeFromLeft (230));
        row.removeFromLeft (12);
        closeBtn.setVisible (true);
        origBtn.setBounds (row.removeFromRight (90));
        row.removeFromRight (6);
        loopBtn.setBounds (row.removeFromRight (70));
        row.removeFromRight (6);
        stopBtn.setBounds (row.removeFromRight (40));
        row.removeFromRight (6);
        playBtn.setBounds (row.removeFromRight (120));
        sampleInfo = row;
        r.removeFromTop (8);
        view.setBounds (r.removeFromTop (64));
        r.removeFromTop (22);
        shareBar = r.removeFromTop (10);
        r.removeFromTop (12);
        auto bottom = r.removeFromBottom (34);
        r.removeFromBottom (12);
        const int cw = (r.getWidth() - 3 * 12) / 4;
        for (int i = 0; i < 4; ++i)
        {
            cards[i]->setBounds (r.removeFromLeft (cw));
            r.removeFromLeft (12);
        }
        nameLabel.setBounds (bottom.removeFromLeft (124));
        nameEd.setBounds (bottom.removeFromLeft (220).reduced (0, 2));
        closeBtn.setBounds (bottom.removeFromRight (100));
        bottom.removeFromRight (8);
        channelBtn.setBounds (bottom.removeFromRight (210));
        bottom.removeFromRight (8);
        saveVoiceBtn.setBounds (bottom.removeFromRight (160));
    }

private:
    juce::Rectangle<int> sampleInfo, shareBar;
    void timerCallback() override
    {
        bool busy = false;
        for (int i = 0; i < 4; ++i) if (slots[i].state == 1) { slots[i].progress += 0.012f; busy = true; cards[i]->repaint(); }
        const double p = player.playing.load() ? player.posSec.load() : -1.0;
        if (p != view.playPos) { view.playPos = p; view.repaint(); }
        playBtn.setButtonText (player.playing.load() ? U ("\xe2\x96\xb6  Sonando") : U ("\xe2\x96\xb6  Escuchar"));
        juce::ignoreUnused (busy);
    }
};
} // namespace mixlab
