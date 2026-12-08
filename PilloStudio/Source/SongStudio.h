#pragma once
// Ventana "Generar cancion": estudio de canciones con IA al estilo de las apps de canciones (modo Sencillo y Personalizado).
//   Sencillo:      describes la cancion en una frase y Jhivi escribe titulo, estilo y letra; luego se generan 2 versiones.
//   Personalizado: tu letra (o "Escribir con Jhivi"), estilo con etiquetas rapidas, titulo y "Mas opciones"
//                  (excluir estilos, voz, rareza, influencia del estilo, duracion, calidad, artista, separar, nube).
//   Derecha:       "Tus canciones" con todo lo generado (se guarda): escuchar o anadir al proyecto.
#include <juce_gui_extra/juce_gui_extra.h>
#include "SongClient.h"

namespace songui
{
    inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
    const juce::Colour bg (0xff101014), panel (0xff17171d), field (0xff1f1f27), line (0xff2c2c36),
                       text (0xffeceaf2), muted (0xff8d8a99), accentA (0xffff7a45), accentB (0xffe84a9a);

    struct LnF : public juce::LookAndFeel_V4
    {
        LnF()
        {
            setColour (juce::TextEditor::backgroundColourId, field);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::outlineColourId, line);
            setColour (juce::TextEditor::focusedOutlineColourId, accentA.withAlpha (0.7f));
            setColour (juce::TextEditor::highlightColourId, accentA.withAlpha (0.35f));
            setColour (juce::CaretComponent::caretColourId, text);
            setColour (juce::Label::textColourId, text);
            setColour (juce::ComboBox::backgroundColourId, field);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::arrowColourId, muted);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accentA.withAlpha (0.3f));
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, accentA);
            setColour (juce::ToggleButton::tickDisabledColourId, muted);
            setColour (juce::Slider::thumbColourId, accentA);
            setColour (juce::Slider::trackColourId, accentA.withAlpha (0.6f));
            setColour (juce::Slider::backgroundColourId, line);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::ScrollBar::thumbColourId, line);
            setColour (juce::TextButton::buttonColourId, field);
            setColour (juce::TextButton::buttonOnColourId, accentA.withAlpha (0.25f));
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, text);
        }
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
            const float rad = juce::jmin (r.getHeight() * 0.5f, 16.0f);
            if (b.getProperties().getWithDefault ("big", false))
            {
                juce::ColourGradient gr (accentA, r.getX(), r.getY(), accentB, r.getRight(), r.getBottom(), false);
                g.setGradientFill (gr);
                g.setOpacity (b.isEnabled() ? (down ? 0.85f : over ? 1.0f : 0.94f) : 0.35f);
                g.fillRoundedRectangle (r, rad);
                g.setOpacity (1.0f);
                return;
            }
            const bool on = b.getToggleState();
            g.setColour (on ? accentA.withAlpha (0.22f) : (over ? juce::Colour (0xff292933) : field));
            g.fillRoundedRectangle (r, rad);
            g.setColour (on ? accentA : line);
            g.drawRoundedRectangle (r, rad, on ? 1.5f : 1.0f);
        }
        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            const bool big = b.getProperties().getWithDefault ("big", false);
            g.setColour (big ? juce::Colours::white : (b.getToggleState() ? accentA : text));
            g.setFont (juce::FontOptions (big ? 17.0f : 13.0f, juce::Font::bold));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
        }
    };

    // etiqueta de estilo que se anade con un clic
    struct Chip : public juce::Component
    {
        juce::String label;
        std::function<void()> onClick;
        bool over = false;
        explicit Chip (const juce::String& t) : label (t) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        int wanted() const { return juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (12.5f), label) + 26; }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (over ? juce::Colour (0xff2b2b36) : field);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (line);
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
            g.setColour (over ? text : muted);
            g.setFont (juce::FontOptions (12.5f));
            g.drawText ("+ " + label, getLocalBounds(), juce::Justification::centred);
        }
        void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition()) && onClick) onClick(); }
    };

    struct SongItem
    {
        juce::String title, style, version, profile, voiceId;
        juce::File file;
        double seconds = 0.0;
        bool sep = false, voice = false;
        juce::int64 when = 0;
    };

    inline juce::File libraryFile()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output");
        d.createDirectory();
        return d.getChildFile ("biblioteca_canciones.json");
    }
    inline juce::String fmtTime (double s) { const int t = juce::roundToInt (s); return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); }
    inline juce::Colour coverColour (const juce::String& s, int k)
    {
        const auto h = (juce::uint32) s.hashCode();
        return juce::Colour::fromHSV ((float) ((h >> (k * 8)) & 0xff) / 255.0f, 0.65f, 0.85f, 1.0f);
    }
}

// Una cancion de la lista de la derecha
class SongRow : public juce::Component
{
public:
    SongRow (const songui::SongItem& it) : item (it)
    {
        using namespace songui;
        playBtn.setButtonText (U ("Escuchar"));
        addBtn.setButtonText (U ("+ Al proyecto"));
        playBtn.onClick = [this] { if (item.file.existsAsFile()) item.file.startAsProcess(); };
        addBtn.onClick = [this] { if (onAdd) onAdd (item); };
        addAndMakeVisible (playBtn);
        addAndMakeVisible (addBtn);
    }
    std::function<void (const songui::SongItem&)> onAdd;
    void paint (juce::Graphics& g) override
    {
        using namespace songui;
        const auto r = getLocalBounds().toFloat().reduced (2.0f, 3.0f);
        g.setColour (panel.brighter (0.04f));
        g.fillRoundedRectangle (r, 10.0f);
        // portada
        const auto cover = juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 8.0f, r.getHeight() - 16.0f, r.getHeight() - 16.0f);
        g.setGradientFill (juce::ColourGradient (coverColour (item.title, 0), cover.getX(), cover.getY(), coverColour (item.title + item.version, 1), cover.getRight(), cover.getBottom(), false));
        g.fillRoundedRectangle (cover, 8.0f);
        juce::Path tri;
        const float cx = cover.getCentreX(), cy = cover.getCentreY();
        tri.addTriangle (cx - 6.0f, cy - 9.0f, cx - 6.0f, cy + 9.0f, cx + 10.0f, cy);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillPath (tri);
        const int tx = (int) cover.getRight() + 12;
        g.setColour (text);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (item.title + (item.version.isNotEmpty() ? "  (" + item.version + ")" : ""), tx, (int) r.getY() + 10, getWidth() - tx - 230, 20, juce::Justification::centredLeft, true);
        g.setColour (muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (item.style, tx, (int) r.getY() + 32, getWidth() - tx - 230, 16, juce::Justification::centredLeft, true);
        g.drawText (fmtTime (item.seconds) + "   " + juce::Time (item.when).toString (true, true, false), tx, (int) r.getY() + 50, 220, 14, juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 0);
        auto right = r.removeFromRight (210);
        addBtn.setBounds (right.removeFromRight (110).withSizeKeepingCentre (110, 32));
        right.removeFromRight (8);
        playBtn.setBounds (right.removeFromRight (90).withSizeKeepingCentre (90, 32));
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (item.file.existsAsFile()) item.file.startAsProcess(); }
    songui::SongItem item;
private:
    juce::TextButton playBtn, addBtn;
};

// ---------------------------------------------------------------------------
// Piezas del panel izquierdo (al estilo de la app de canciones)

// Opciones en fila; clic en la elegida otra vez = ninguna (si se permite)
class SegChoice : public juce::Component
{
public:
    SegChoice (juce::StringArray opts, int def, bool allowNone = false) : options (std::move (opts)), index (def), none (allowNone) {}
    std::function<void()> onChange;
    int get() const { return index; }
    void set (int i) { index = i; repaint(); }
    void paint (juce::Graphics& g) override
    {
        using namespace songui;
        const float w = (float) getWidth() / (float) options.size();
        for (int i = 0; i < options.size(); ++i)
        {
            const auto r = juce::Rectangle<float> ((float) i * w, 0.0f, w, (float) getHeight()).reduced (2.0f, 3.0f);
            if (i == index) { g.setColour (juce::Colour (0xff34343f)); g.fillRoundedRectangle (r, 7.0f); }
            g.setColour (i == index ? text : muted);
            g.setFont (juce::FontOptions (13.0f, i == index ? juce::Font::bold : juce::Font::plain));
            g.drawText (options[i], r.toNearestInt(), juce::Justification::centred);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = juce::jlimit (0, options.size() - 1, (int) ((float) e.x / ((float) getWidth() / (float) options.size())));
        index = (i == index && none) ? -1 : i;
        repaint();
        if (onChange) onChange();
    }
private:
    juce::StringArray options;
    int index;
    bool none;
};

// Deslizador con rayitas y un tirador rosa, con el valor a la derecha
class TickSlider : public juce::Component
{
public:
    TickSlider (float def, std::function<juce::String (float)> fmtFn = {}) : value (def), fmt (std::move (fmtFn)) { setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }
    float value;
    void paint (juce::Graphics& g) override
    {
        using namespace songui;
        auto r = getLocalBounds().toFloat();
        auto txt = r.removeFromRight (70.0f);
        const int n = 13;
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getX() + 6.0f + (r.getWidth() - 12.0f) * (float) i / (float) (n - 1);
            g.setColour (juce::Colour (0xff4a4a56));
            g.fillRect (x - 0.75f, r.getCentreY() - (i % 3 == 0 ? 10.0f : 7.0f), 1.5f, i % 3 == 0 ? 20.0f : 14.0f);
        }
        const float tx = r.getX() + 6.0f + (r.getWidth() - 12.0f) * value / 100.0f;
        g.setColour (accentB);
        g.fillRoundedRectangle (tx - 5.0f, r.getCentreY() - 13.0f, 10.0f, 26.0f, 5.0f);
        g.setColour (text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (fmt ? fmt (value) : juce::String (juce::roundToInt (value)) + "%", txt.toNearestInt(), juce::Justification::centredRight);
    }
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float w = (float) getWidth() - 70.0f - 12.0f;
        value = juce::jlimit (0.0f, 100.0f, std::round (((float) e.x - 6.0f) / w * 100.0f));
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { value = 50.0f; repaint(); }
private:
    std::function<juce::String (float)> fmt;
};

// Boton redondo con una papelera dibujada
class TrashButton : public juce::Button
{
public:
    TrashButton() : juce::Button ("borrar") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    bool round = false;
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        using namespace songui;
        const auto r = getLocalBounds().toFloat();
        if (round) { g.setColour (over ? juce::Colour (0xff2e2e38) : field); g.fillEllipse (r.reduced (1.0f)); }
        const float cx = r.getCentreX(), cy = r.getCentreY();
        g.setColour (over ? songui::text : songui::muted.brighter (0.3f));
        g.fillRoundedRectangle (cx - 5.0f, cy - 3.0f, 10.0f, 10.0f, 1.5f);
        g.fillRect (cx - 6.5f, cy - 6.0f, 13.0f, 2.0f);
        g.fillRect (cx - 2.0f, cy - 8.0f, 4.0f, 2.0f);
    }
};

class SongPanel : public juce::Component
{
public:
    std::function<void (const SongRequest&)> onGenerate;
    // Jhivi escribe titulo, estilo y letra a partir de una idea. cb: titulo, estilo, letra, error
    std::function<void (const juce::String& idea, bool instrumental, std::function<void (juce::String, juce::String, juce::String, juce::String)> cb)> onWriteLyrics;
    std::function<void (const songui::SongItem&)> onAddToProject;

    SongPanel()
    {
        using namespace songui;
        setLookAndFeel (&lnf);
        addAndMakeVisible (modeTabs);
        modeTabs.onChange = [this] { isCustom = modeTabs.get() == 1; layoutForm(); };
        engineBox.addItemList ({ U ("En mi PC"), U ("En la nube") }, 1);
        engineBox.setSelectedId (1, juce::dontSendNotification);
        engineBox.setTooltip (U ("D\xc3\xb3nde se genera: con tu tarjeta o en la nube (Modal, m\xc3\xa1s r\xc3\xa1pido; se configura con Instalar_Nube.bat)"));
        addAndMakeVisible (engineBox);

        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&form, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (6);
        form.panel = this;

        // fila de + Audio / + Voz / + Inspo
        audioBtn.setButtonText ("+  Audio");
        voiceBtn.setButtonText ("+  Voz");
        inspoBtn.setButtonText ("+  Inspo");
        audioBtn.setTooltip (U ("Una canci\xc3\xb3n o audio de referencia: la IA toma su estilo y su sonido"));
        voiceBtn.setTooltip (U ("Una voz de tus artistas: al terminar separa la canci\xc3\xb3n y cambia la voz por esa"));
        inspoBtn.setTooltip (U ("Ideas de estilo para empezar"));
        audioBtn.onClick = [this] { pickAudio(); };
        voiceBtn.onClick = [this] { pickVoice(); };
        inspoBtn.onClick = [this] { pickInspo(); };
        for (auto* b : { &audioBtn, &voiceBtn, &inspoBtn }) { b->getProperties().set ("flat", true); form.addAndMakeVisible (b); }
        audioChip.onClick = [this] { refAudio = juce::File(); layoutForm(); };
        voiceChip.onClick = [this] { artist.clear(); voiceId.clear(); sepSeg.set (0); voiceSeg.set (0); layoutForm(); };
        form.addChildComponent (audioChip);
        form.addChildComponent (voiceChip);

        // secciones plegables
        for (int s = 0; s < 3; ++s)
        {
            auto* t = trash.add (new TrashButton());
            t->onClick = [this, s] { clearSection (s); };
            form.addAndMakeVisible (t);
        }

        auto prep = [this] (juce::TextEditor& e, bool multi, const juce::String& hint)
        {
            e.setMultiLine (multi, true);
            e.setReturnKeyStartsNewLine (multi);
            e.setFont (juce::FontOptions (14.0f));
            e.setTextToShowWhenEmpty (hint, muted);
            e.setIndents (10, 8);
            e.onTextChange = [this] { form.repaint(); };
            form.addChildComponent (e);
        };
        prep (descBox, true, U ("Describe la canci\xc3\xb3n: un reggaet\xc3\xb3n cristiano alegre sobre la esperanza, voz de mujer, para bailar..."));
        prep (lyricsBox, true, U ("[Intro]\n[Verse]\nEscribe tu letra aqu\xc3\xad...\n\n[Chorus]\n..."));
        prep (styleBox, true, U ("Ej: reggaet\xc3\xb3n, 95 bpm, piano, voz masculina, alegre"));
        prep (excludeBox, false, U ("Excluir estilos"));
        prep (titleBox, false, U ("T\xc3\xadtulo de la canci\xc3\xb3n (opcional)"));
        titleBox.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        titleBox.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        excludeBox.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);

        instrToggle.setButtonText ("Instrumental");
        instrToggle.onClick = [this] { lyricsBox.setEnabled (! instrToggle.getToggleState()); form.repaint(); };
        form.addChildComponent (instrToggle);
        writeBtn.setButtonText (U ("\xe2\x9c\xa8 Escribir con Jhivi"));
        writeBtn.onClick = [this] { writeLyrics(); };
        form.addChildComponent (writeBtn);

        static const char* ideas[] = { "reggaeton cristiano alegre", "balada de amor con piano", "trap latino oscuro", "bachata romantica", "worship emotivo" };
        for (auto* i : ideas)
        {
            auto* c = ideaChips.add (new Chip (U (i)));
            c->onClick = [this, c] { descBox.setText (c->label + ", "); descBox.grabKeyboardFocus(); descBox.moveCaretToEnd(); };
            form.addChildComponent (c);
        }
        for (auto* t : tagList())
        {
            auto* c = tagChips.add (new Chip (U (t)));
            c->onClick = [this, c] { addStyle (c->label); };
            form.addChildComponent (c);
        }

        // Mas opciones
        for (auto* c : std::initializer_list<juce::Component*> { &genderSeg, &durSeg, &maxSeg, &weird, &infl, &variety, &sepSeg, &voiceSeg, &durSlider })
            form.addChildComponent (c);
        durSeg.onChange = [this] { layoutForm(); };
        genderSeg.onChange = [this] { form.repaint(); };
        durSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        durSlider.setRange (30.0, 300.0, 5.0);
        durSlider.setValue (180.0, juce::dontSendNotification);
        durSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
        durSlider.textFromValueFunction = [] (double v) { return songui::fmtTime (v); };
        durSlider.updateText();

        titleIcon.setText (U ("\xe2\x99\xaa"), juce::dontSendNotification);
        titleIcon.setColour (juce::Label::textColourId, muted);
        titleIcon.setFont (juce::FontOptions (18.0f));
        form.addAndMakeVisible (titleIcon);
        form.addAndMakeVisible (titleBox);

        clearAll.round = true;
        clearAll.setTooltip (U ("Vaciar todo"));
        clearAll.onClick = [this] { for (int s = 0; s < 3; ++s) clearSection (s); titleBox.clear(); descBox.clear(); refAudio = juce::File(); artist.clear(); voiceId.clear(); layoutForm(); };
        addAndMakeVisible (clearAll);
        createBtn.setButtonText (U ("\xe2\x99\xab  Crear"));
        createBtn.getProperties().set ("big", true);
        createBtn.onClick = [this] { create(); };
        addAndMakeVisible (createBtn);

        status.setColour (juce::Label::textColourId, muted);
        status.setFont (juce::FontOptions (12.5f));
        status.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (status);

        listView.setViewedComponent (&list, false);
        listView.setScrollBarsShown (true, false);
        listView.setScrollBarThickness (8);
        addAndMakeVisible (listView);
        loadLibrary();
        modeTabs.set (1);
        layoutForm();
    }
    ~SongPanel() override { setLookAndFeel (nullptr); }

    // ---- lo que usa MainComponent ----
    void setStatus (const juce::String& s) { status.setText (s, juce::dontSendNotification); }
    void setBusy (bool b) { busy = b; createBtn.setEnabled (! b); createBtn.setButtonText (b ? songui::U ("Creando...") : songui::U ("\xe2\x99\xab  Crear")); }
    void setFields (const juce::String& style, const juce::String& lyrics)
    {
        if (style.isNotEmpty()) styleBox.setText (style);
        lyricsBox.setText (lyrics);
        isCustom = true; modeTabs.set (1); open[0] = open[1] = true;
        layoutForm();
    }
    void setProfiles (const juce::StringArray& names, const juce::String& active) { profiles = names; activeProfile = active; }
    // voces del modulo de Voces (nombre para mostrar e id)
    void setVoices (const juce::StringArray& names, const juce::StringArray& ids) { voiceNames = names; voiceIds = ids; }
    void addResults (const SongRequest& r, const juce::Array<juce::File>& files)
    {
        static const char* letters[] = { "A", "B", "C", "D" };
        for (int k = files.size() - 1; k >= 0; --k)
        {
            songui::SongItem it;
            it.title = r.title.isNotEmpty() ? r.title : songui::U ("Canci\xc3\xb3n sin t\xc3\xadtulo");
            it.style = r.style.isNotEmpty() ? r.style : r.sampleQuery;
            it.file = files[k]; it.version = files.size() > 1 ? letters[juce::jmin (k, 3)] : "";
            it.sep = r.autoSeparate; it.voice = r.autoVoice; it.profile = r.profile; it.voiceId = r.voiceId;
            it.when = juce::Time::currentTimeMillis();
            it.seconds = lengthOf (files[k]);
            items.insert (0, it);
        }
        saveLibrary();
        rebuildList();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace songui;
        g.fillAll (bg);
        g.setColour (panel);
        g.fillRoundedRectangle (leftR.toFloat(), 14.0f);
        g.fillRoundedRectangle (rightR.toFloat(), 14.0f);
        // fondo de las pestanas Sencillo / Avanzado
        g.setColour (field);
        g.fillRoundedRectangle (modeTabs.getBounds().toFloat(), 10.0f);
        g.setColour (text);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (U ("Tus canciones"), rightR.getX() + 18, rightR.getY() + 12, 300, 26, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String (items.size()) + (items.size() == 1 ? U (" canci\xc3\xb3n") : U (" canciones")), rightR.getRight() - 160, rightR.getY() + 14, 142, 22, juce::Justification::centredRight);
        if (items.isEmpty())
        {
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (U ("Aqu\xc3\xad aparecer\xc3\xa1n tus canciones. Cada vez que creas, salen 2 versiones."), listView.getBounds(), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        leftR = r.removeFromLeft (juce::jmin (440, r.getWidth() / 2));
        r.removeFromLeft (14);
        rightR = r;
        auto l = leftR.reduced (12);
        auto top = l.removeFromTop (38);
        modeTabs.setBounds (top.removeFromLeft (190));
        engineBox.setBounds (top.removeFromRight (130).reduced (0, 3));
        l.removeFromTop (10);
        status.setBounds (l.removeFromBottom (20));
        auto bottom = l.removeFromBottom (50);
        clearAll.setBounds (bottom.removeFromLeft (48).withSizeKeepingCentre (46, 46));
        bottom.removeFromLeft (12);
        createBtn.setBounds (bottom);
        l.removeFromBottom (10);
        viewport.setBounds (l);
        layoutForm();
        listView.setBounds (rightR.reduced (12).withTrimmedTop (40));
        rebuildList();
    }

private:
    // contenedor del formulario: pinta las tarjetas de cada seccion
    struct Form : public juce::Component
    {
        SongPanel* panel = nullptr;
        void paint (juce::Graphics& g) override { if (panel) panel->paintForm (g); }
        void mouseUp (const juce::MouseEvent& e) override { if (panel) panel->formClick (e.getPosition()); }
    };
    struct Card { juce::Rectangle<int> r, head; int section = -1; };

    static std::vector<const char*> tagList()
    {
        return { "reggaeton", "trap latino", "pop latino", "balada", "bachata", "dembow", "worship", "cristiano", "R&B", "afrobeat",
                 "90 bpm", "piano", "guitarra", "808", "voz masculina", "voz femenina", "alegre", "emotivo", "oscuro", "para bailar" };
    }
    void addStyle (const juce::String& t)
    {
        auto cur = styleBox.getText().trim();
        if (cur.containsIgnoreCase (t)) return;
        styleBox.setText (cur.isEmpty() ? t : cur + ", " + t);
        form.repaint();
    }
    void clearSection (int s)
    {
        if (s == 0) { lyricsBox.clear(); instrToggle.setToggleState (false, juce::dontSendNotification); lyricsBox.setEnabled (true); }
        if (s == 1) styleBox.clear();
        if (s == 2) { excludeBox.clear(); genderSeg.set (-1); durSeg.set (1); maxSeg.set (1); weird.value = 50; infl.value = 50; variety.value = 50; sepSeg.set (0); voiceSeg.set (0); }
        layoutForm();
    }

    juce::String summary (int s) const
    {
        juce::String t;
        if (s == 0) t = instrToggle.getToggleState() ? juce::String ("Instrumental") : lyricsBox.getText().replace ("\n", " / ");
        if (s == 1) t = styleBox.getText();
        if (s == 2)
        {
            if (excludeBox.getText().isNotEmpty()) t << "Excluir \"" << excludeBox.getText() << "\"  ";
            if (genderSeg.get() >= 0) t << (genderSeg.get() == 0 ? "Hombre  " : "Mujer  ");
            if (maxSeg.get() == 1) t << "Modo Max  ";
        }
        return t.trim();
    }

    void paintForm (juce::Graphics& g)
    {
        using namespace songui;
        for (auto& c : cards)
        {
            g.setColour (field.darker (0.15f));
            g.fillRoundedRectangle (c.r.toFloat(), 14.0f);
            if (c.section < 0) continue;
            static const char* names[3] = { "Letra", "Estilos", nullptr };
            const juce::String name = c.section == 2 ? U ("M\xc3\xa1s opciones") : juce::String (names[c.section]);
            // flecha
            juce::Path chev;
            const float cx = (float) c.head.getX() + 22.0f, cy = (float) c.head.getY() + 26.0f;
            if (open[c.section]) { chev.startNewSubPath (cx - 5.0f, cy - 3.0f); chev.lineTo (cx, cy + 3.0f); chev.lineTo (cx + 5.0f, cy - 3.0f); }
            else { chev.startNewSubPath (cx - 2.5f, cy - 6.0f); chev.lineTo (cx + 3.5f, cy); chev.lineTo (cx - 2.5f, cy + 6.0f); }
            g.setColour (text);
            g.strokePath (chev, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto sum = summary (c.section);
            g.setFont (juce::FontOptions (15.5f, juce::Font::bold));
            if (! open[c.section] && sum.isNotEmpty())
            {
                g.drawText (name, c.head.getX() + 40, c.head.getY() + 10, c.head.getWidth() - 90, 20, juce::Justification::centredLeft);
                g.setColour (muted);
                g.setFont (juce::FontOptions (12.5f));
                g.drawText (sum, c.head.getX() + 40, c.head.getY() + 30, c.head.getWidth() - 90, 16, juce::Justification::centredLeft, true);
            }
            else
                g.drawText (name, c.head.getX() + 40, c.head.getY(), c.head.getWidth() - 90, c.head.getHeight(), juce::Justification::centredLeft);
        }
        // etiquetas de las filas de Mas opciones
        g.setFont (juce::FontOptions (14.0f));
        for (auto& lb : rowLabels)
        {
            g.setColour (text);
            g.drawText (lb.first, lb.second, juce::Justification::centredLeft);
        }
        // separador entre titulo y lo de abajo
        g.setColour (line);
        if (! titleLine.isEmpty()) g.drawHorizontalLine (titleLine.getY(), (float) titleLine.getX(), (float) titleLine.getRight());
    }

    void formClick (juce::Point<int> p)
    {
        for (auto& c : cards)
            if (c.section >= 0 && c.head.contains (p))
            {
                open[c.section] = ! open[c.section];
                layoutForm();
                return;
            }
    }

    void layoutForm()
    {
        using namespace songui;
        const int w = juce::jmax (240, viewport.getWidth() - 10);
        cards.clear();
        rowLabels.clear();
        titleLine = {};
        for (auto* c : std::initializer_list<juce::Component*> { &descBox, &lyricsBox, &styleBox, &excludeBox, &instrToggle, &writeBtn, &genderSeg, &durSeg, &durSlider,
                                                                 &maxSeg, &weird, &infl, &variety, &sepSeg, &voiceSeg, &audioChip, &voiceChip })
            c->setVisible (false);
        for (auto* c : ideaChips) c->setVisible (false);
        for (auto* c : tagChips) c->setVisible (false);
        for (auto* t : trash) t->setVisible (false);

        int y = 0;
        auto chipsFlow = [&] (juce::OwnedArray<songui::Chip>& chips, int x0, int wMax)
        {
            int x = x0;
            for (auto* c : chips)
            {
                const int cw = c->wanted();
                if (x + cw > x0 + wMax) { x = x0; y += 32; }
                c->setVisible (true);
                c->setBounds (x, y, cw, 28);
                x += cw + 6;
            }
            y += 34;
        };

        // + Audio / + Voz / + Inspo
        {
            const int bw = w / 3;
            audioBtn.setBounds (0, y, bw - 2, 46);
            voiceBtn.setBounds (bw + 1, y, bw - 2, 46);
            inspoBtn.setBounds (2 * bw + 2, y, w - 2 * bw - 2, 46);
            y += 54;
            int x = 0;
            if (refAudio.existsAsFile())
            {
                audioChip.label = U ("Audio: ") + refAudio.getFileNameWithoutExtension() + U ("  \xe2\x9c\x95");
                audioChip.setVisible (true); audioChip.setBounds (x, y, juce::jmin (w, audioChip.wanted()), 28); x += audioChip.getWidth() + 6;
            }
            if (artist.isNotEmpty())
            {
                voiceChip.label = U ("Voz: ") + artist + U ("  \xe2\x9c\x95");
                voiceChip.setVisible (true); voiceChip.setBounds (x, y, juce::jmin (w - x, voiceChip.wanted()), 28);
            }
            if (refAudio.existsAsFile() || artist.isNotEmpty()) y += 36;
        }

        if (! isCustom)
        {
            const int top = y;
            y += 12;
            descBox.setVisible (true); descBox.setBounds (12, y, w - 24, 170); y += 178;
            chipsFlow (ideaChips, 12, w - 24);
            instrToggle.setVisible (true); instrToggle.setBounds (12, y, 160, 26); y += 34;
            cards.push_back ({ { 0, top, w, y - top }, {}, -1 });
            y += 10;
        }
        else
        {
            for (int s = 0; s < 3; ++s)
            {
                const int top = y;
                const bool hasSum = ! open[s] && summary (s).isNotEmpty();
                const int headH = hasSum ? 58 : 52;
                Card c { {}, { 0, top, w, headH }, s };
                trash[s]->setVisible (true);
                trash[s]->setBounds (w - 44, top + headH / 2 - 15, 30, 30);
                y += headH;
                if (open[s])
                {
                    if (s == 0)
                    {
                        lyricsBox.setVisible (true); lyricsBox.setBounds (12, y, w - 24, 230); y += 238;
                        instrToggle.setVisible (true); instrToggle.setBounds (14, y, 150, 28);
                        writeBtn.setVisible (true); writeBtn.setBounds (w - 12 - 170, y - 1, 170, 30);
                        y += 40;
                    }
                    else if (s == 1)
                    {
                        styleBox.setVisible (true); styleBox.setBounds (12, y, w - 24, 72); y += 80;
                        chipsFlow (tagChips, 12, w - 24);
                        y += 4;
                    }
                    else
                    {
                        auto row = [&] (const juce::String& label, juce::Component* right, int rw, int h = 44)
                        {
                            const auto rr = juce::Rectangle<int> (12, y, w - 24, h);
                            cards.push_back ({ rr, {}, -1 });
                            rowLabels.push_back ({ label, rr.reduced (14, 0).withWidth (180) });
                            if (right) { right->setVisible (true); right->setBounds (rr.getRight() - rw - 8, y + (h - 32) / 2, rw, 32); }
                            y += h + 6;
                        };
                        // excluir: un campo en su propia fila
                        {
                            const auto rr = juce::Rectangle<int> (12, y, w - 24, 44);
                            cards.push_back ({ rr, {}, -1 });
                            excludeBox.setVisible (true); excludeBox.setBounds (rr.reduced (6, 5));
                            y += 50;
                        }
                        row ("Voz", &genderSeg, 150);
                        row (U ("Duraci\xc3\xb3n"), &durSeg, 170);
                        if (durSeg.get() == 0) { durSlider.setVisible (true); durSlider.setBounds (26, y - 4, w - 52, 26); y += 28; }
                        row ("Modo Max", &maxSeg, 110);
                        row ("Rareza", &weird, w - 24 - 140);
                        row ("Influencia del estilo", &infl, w - 24 - 170);
                        row ("Variedad", &variety, w - 24 - 140);
                        row (U ("Separar en pistas"), &sepSeg, 110);
                        row ("Cambiar la voz", &voiceSeg, 110);
                        y += 4;
                    }
                }
                c.r = { 0, top, w, y - top };
                cards.insert (cards.begin(), c);   // las tarjetas grandes se pintan primero
                y += 10;
            }
        }
        // titulo
        {
            const int top = y;
            titleIcon.setBounds (14, y + 8, 24, 30);
            titleBox.setBounds (40, y + 6, w - 52, 34);
            y += 48;
            cards.push_back ({ { 0, top, w, y - top }, {}, -1 });
            y += 10;
        }
        form.setSize (w, y + 6);
        form.repaint();
    }

    void pickAudio()
    {
        chooser = std::make_unique<juce::FileChooser> (songui::U ("Audio de referencia"), juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.ogg;*.m4a");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) { refAudio = fc.getResult(); layoutForm(); setStatus (songui::U ("La IA tomar\xc3\xa1 el estilo y el sonido de ") + refAudio.getFileName() + "."); }
        });
    }
    void pickVoice()
    {
        juce::PopupMenu m;
        m.addSectionHeader (songui::U ("Tus voces (mÃ³" "dulo de Voces)"));
        if (voiceNames.isEmpty()) m.addItem (-1, songui::U ("(aÃºn no tienes voces: crÃ©" "alas en Voces)"), false);
        for (int i = 0; i < voiceNames.size(); ++i) m.addItem (100 + i, voiceNames[i], true, voiceIds[i] == voiceId);
        if (! profiles.isEmpty())
        {
            m.addSeparator();
            m.addSectionHeader (songui::U ("Artistas (voz + armonÃ­" "as del perfil)"));
            for (int i = 0; i < profiles.size(); ++i) m.addItem (1000 + i, profiles[i], true, voiceId.isEmpty() && profiles[i] == artist);
        }
        if (artist.isNotEmpty()) { m.addSeparator(); m.addItem (1, songui::U ("Quitar la voz")); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&voiceBtn), [this] (int r)
        {
            if (r <= 0) return;
            if (r == 1) { artist.clear(); voiceId.clear(); sepSeg.set (0); voiceSeg.set (0); layoutForm(); return; }
            if (r >= 1000) { artist = profiles[r - 1000]; voiceId.clear(); }
            else { artist = voiceNames[r - 100]; voiceId = voiceIds[r - 100]; }
            sepSeg.set (1); voiceSeg.set (1);
            setStatus (songui::U ("Al terminar se separarÃ¡ la voz y se cambiarÃ¡ por ") + artist + ".");
            layoutForm();
        });
    }
    void pickInspo()
    {
        static const char* insp[] = { "reggaeton cristiano, 95 bpm, dembow, piano, voz masculina, alegre",
                                      "worship emotivo, piano y cuerdas, voz femenina, crescendo",
                                      "trap latino oscuro, 808, 140 bpm, voz masculina con autotune",
                                      "bachata romantica, guitarra requinto, bongo, voz masculina",
                                      "pop latino bailable, 105 bpm, guitarra, voz femenina brillante",
                                      "balada acustica, guitarra, voz suave, intima" };
        juce::PopupMenu m;
        for (int i = 0; i < 6; ++i) m.addItem (1 + i, songui::U (insp[i]));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&inspoBtn), [this] (int r)
        {
            if (r <= 0) return;
            const char* insp2[] = { "reggaeton cristiano, 95 bpm, dembow, piano, voz masculina, alegre",
                                    "worship emotivo, piano y cuerdas, voz femenina, crescendo",
                                    "trap latino oscuro, 808, 140 bpm, voz masculina con autotune",
                                    "bachata romantica, guitarra requinto, bongo, voz masculina",
                                    "pop latino bailable, 105 bpm, guitarra, voz femenina brillante",
                                    "balada acustica, guitarra, voz suave, intima" };
            if (isCustom) { styleBox.setText (songui::U (insp2[r - 1])); open[1] = true; }
            else descBox.setText (songui::U (insp2[r - 1]));
            layoutForm();
        });
    }

    void rebuildList()
    {
        rows.clear();
        const int w = juce::jmax (200, listView.getWidth() - 12);
        int y = 0;
        for (auto& it : items)
        {
            auto* row = rows.add (new SongRow (it));
            row->onAdd = [this] (const songui::SongItem& s) { if (onAddToProject) onAddToProject (s); };
            row->setBounds (0, y, w, 84);
            list.addAndMakeVisible (row);
            y += 88;
        }
        list.setSize (w, juce::jmax (10, y));
        repaint();
    }

    void writeLyrics()
    {
        if (! onWriteLyrics) return;
        auto idea = styleBox.getText().trim();
        if (titleBox.getText().trim().isNotEmpty()) idea = titleBox.getText().trim() + ". " + idea;
        if (lyricsBox.getText().trim().isNotEmpty()) idea << songui::U (". Idea de la letra: ") << lyricsBox.getText().trim().substring (0, 400);
        if (idea.isEmpty()) { setStatus (songui::U ("Escribe primero un estilo o un t\xc3\xadtulo para que Jhivi sepa de qu\xc3\xa9 va.")); return; }
        writeBtn.setEnabled (false);
        setStatus (songui::U ("Jhivi est\xc3\xa1 escribiendo la letra..."));
        juce::Component::SafePointer<SongPanel> sp (this);
        onWriteLyrics (idea, false, [sp] (juce::String title, juce::String style, juce::String lyrics, juce::String err)
        {
            if (sp == nullptr) return;
            sp->writeBtn.setEnabled (true);
            if (err.isNotEmpty()) { sp->setStatus (songui::U ("Jhivi no pudo escribir: ") + err); return; }
            sp->lyricsBox.setText (lyrics);
            if (sp->titleBox.getText().trim().isEmpty()) sp->titleBox.setText (title);
            if (sp->styleBox.getText().trim().isEmpty()) sp->styleBox.setText (style);
            sp->setStatus (songui::U ("Letra lista. Rev\xc3\xadsala y pulsa Crear."));
            sp->layoutForm();
        });
    }

    SongRequest common() const
    {
        SongRequest r;
        r.title = titleBox.getText().trim();
        r.versions = 2;
        r.cloud = engineBox.getSelectedId() == 2;
        r.referenceAudio = refAudio.existsAsFile() ? refAudio.getFullPathName() : juce::String();
        r.autoSeparate = sepSeg.get() == 1;
        r.autoVoice = voiceSeg.get() == 1;
        if (voiceId.isNotEmpty()) r.voiceId = voiceId;
        else if (artist.isNotEmpty()) r.profile = artist;
        return r;
    }

    void create()
    {
        if (busy || ! onGenerate) return;
        if (isCustom)
        {
            auto r = common();
            r.style = styleBox.getText().trim();
            r.instrumental = instrToggle.getToggleState();
            r.lyrics = r.instrumental ? juce::String() : lyricsBox.getText();
            r.exclude = excludeBox.getText().trim();
            r.vocal = genderSeg.get() < 0 ? 0 : genderSeg.get() + 1;
            r.autoDuration = durSeg.get() == 1;
            r.duration = durSlider.getValue();
            r.maxMode = maxSeg.get() == 1;
            r.weirdness = weird.value; r.styleInfluence = infl.value; r.variety = variety.value;
            if (r.style.isEmpty() && r.referenceAudio.isEmpty()) { setStatus (songui::U ("Abre Estilos y escribe uno (o pulsa las etiquetas).")); open[1] = true; layoutForm(); return; }
            onGenerate (r);
            return;
        }
        // Sencillo: la propia IA de canciones escribe titulo, estilo y letra a partir de la descripcion
        const auto idea = descBox.getText().trim();
        if (idea.isEmpty()) { setStatus (songui::U ("Describe la canci\xc3\xb3n que quieres.")); return; }
        auto r = common();
        r.sampleQuery = idea + (instrToggle.getToggleState() ? ", instrumental" : "");
        r.instrumental = instrToggle.getToggleState();
        r.maxMode = true; r.autoDuration = true;
        if (r.title.isEmpty()) r.title = idea.upToFirstOccurrenceOf (",", false, false).substring (0, 40);
        onGenerate (r);
    }

    static double lengthOf (const juce::File& f)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (auto rd = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (f)))
            return rd->sampleRate > 0 ? (double) rd->lengthInSamples / rd->sampleRate : 0.0;
        return 0.0;
    }
    void loadLibrary()
    {
        items.clear();
        const auto v = juce::JSON::parse (songui::libraryFile());
        if (auto* arr = v.getArray())
            for (auto& o : *arr)
            {
                songui::SongItem it;
                it.title = o["title"].toString(); it.style = o["style"].toString(); it.version = o["version"].toString();
                it.profile = o["profile"].toString(); it.voiceId = o["voiceId"].toString(); it.file = juce::File (o["file"].toString());
                it.seconds = (double) o["seconds"]; it.sep = (bool) o["sep"]; it.voice = (bool) o["voice"];
                it.when = (juce::int64) o["when"];
                if (it.file.existsAsFile()) items.add (it);
            }
    }
    void saveLibrary()
    {
        juce::Array<juce::var> arr;
        for (auto& it : items)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("title", it.title); o->setProperty ("style", it.style); o->setProperty ("version", it.version);
            o->setProperty ("profile", it.profile); o->setProperty ("voiceId", it.voiceId); o->setProperty ("file", it.file.getFullPathName());
            o->setProperty ("seconds", it.seconds); o->setProperty ("sep", it.sep); o->setProperty ("voice", it.voice);
            o->setProperty ("when", it.when);
            arr.add (juce::var (o));
        }
        songui::libraryFile().replaceWithText (juce::JSON::toString (juce::var (arr)));
    }

    songui::LnF lnf;
    SegChoice modeTabs { { "Sencillo", "Avanzado" }, 1 };
    juce::ComboBox engineBox;
    juce::TextButton audioBtn, voiceBtn, inspoBtn, writeBtn, createBtn;
    songui::Chip audioChip { "" }, voiceChip { "" };
    juce::OwnedArray<TrashButton> trash;
    TrashButton clearAll;
    juce::Viewport viewport, listView;
    Form form;
    juce::Component list;
    juce::Label titleIcon, status;
    juce::TextEditor descBox, lyricsBox, styleBox, excludeBox, titleBox;
    juce::ToggleButton instrToggle;
    SegChoice genderSeg { { "Hombre", "Mujer" }, -1, true }, durSeg { { "Personalizada", "Auto" }, 1 }, maxSeg { { "Off", "On" }, 1 },
              sepSeg { { "Off", "On" }, 0 }, voiceSeg { { "Off", "On" }, 0 };
    TickSlider weird { 50.0f }, infl { 50.0f },
               variety { 50.0f, [] (float v) { return v < 34.0f ? juce::String ("Baja") : v > 66.0f ? juce::String ("Alta") : juce::String ("Normal"); } };
    juce::Slider durSlider;
    juce::OwnedArray<songui::Chip> ideaChips, tagChips;
    juce::OwnedArray<SongRow> rows;
    juce::Array<songui::SongItem> items;
    std::vector<Card> cards;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> rowLabels;
    juce::Rectangle<int> leftR, rightR, titleLine;
    juce::File refAudio;
    juce::String artist, activeProfile, voiceId;
    juce::StringArray profiles, voiceNames, voiceIds;
    std::unique_ptr<juce::FileChooser> chooser;
    bool isCustom = true, busy = false, open[3] { false, false, false };
};
