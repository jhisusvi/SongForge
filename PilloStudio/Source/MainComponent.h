#pragma once
#include <map>
#include "Engine.h"
#include "Jhivi.h"
#include "SongClient.h"
#include "LlmClient.h"
#include "VoiceStudio.h"
#include "NativeOwner.h"
#include "ToolsUi.h"
#include "DspTools.h"
#include "Updater.h"
#include "BuiltIn.h"

// Una fila de pista: nombre, armar (R), silenciar (M), importar (+), volumen, reverb y forma de onda.
// Raton sobre la onda: los clips se arrastran (mover, tambien a otro canal), sus bordes recortan y las esquinas de
// arriba hacen fundidos; clic derecho = menu del clip. Ctrl+arrastrar = seleccionar tramo, Shift+arrastrar = mover todo.
class TrackStrip : public juce::Component
{
public:
    TrackStrip (Engine& e, int index);
    // Vista: rejilla del tempo en los canales (menu Vista)
    static inline bool gridOn = true, gridStrong = false;
    static inline double gridFixed = 0.0;          // 0 = automatica segun el zoom; si no, pulsos por linea (4 = compas, 1 = negra, 0.5 = corchea...)

    void syncFromTrack();
    void setView (double start, double seconds) { if (start != viewStart || seconds != viewSeconds) { viewStart = start; viewSeconds = seconds; repaint(); } }
    std::function<bool (double anchorSec, const juce::MouseWheelDetails&, const juce::ModifierKeys&)> onWheel;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (onWheel && onWheel (xToSeconds (e.x), w, e.mods)) return;
        juce::Component::mouseWheelMove (e, w);
    }
    void setSelection (bool active, double a, double b) { selActive = active; selA = a; selB = b; repaint(); }
    void setSelectedTrack (bool s) { isSelected = s; repaint(); }
    juce::Rectangle<int> waveBounds() const;

    std::function<void (double seconds)> onSeek;
    std::function<void (int track, double a, double b)> onSelect;   // b < 0: quitar seleccion
    std::function<void (int track, double deltaSeconds)> onShift;
    std::function<void (int)> onImport;
    std::function<void (int track, juce::Component* anchor)> onFx;
    std::function<void (int track)> onOpenRoll;
    std::function<void (int track)> onClipsChanged;                  // redibujar canales tras editar clips
    std::function<int (juce::Point<int> screenPos)> trackAtScreen;   // canal bajo el raton (-1 = ninguno)
    std::function<void (const juce::String&)> onStatus;
    static inline int selClipTrack = -1, selClipIdx = -1;            // clip seleccionado (uno en todo el proyecto)

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    double xToSeconds (int x) const;

    Engine& engine;
    int idx;
    double viewSeconds = 30.0, viewStart = 0.0;

    juce::Label nameLabel, volLabel, revLabel, panLabel;
    juce::ToggleButton armBtn { "R" }, muteBtn { "M" }, soloBtn { "S" };
    juce::TextButton importBtn { "+" }, colourBtn { "C" }, fxBtn { "FX" };
    juce::Slider volSlider, revSlider, panSlider;

    bool selActive = false, isSelected = false;
    double selA = 0.0, selB = 0.0;
    bool dragging = false, shifting = false, selecting = false;
public:
    static inline bool selectMode = false;      // boton "Seleccionar tramo": arrastrar selecciona en vez de mover
private:
    int dragStartX = 0, shiftPx = 0;

    // clips
    enum ClipDrag { cdNone, cdMove, cdTrimL, cdTrimR, cdFadeIn, cdFadeOut };
    std::vector<Track::Region> regs;
    int regsRev = -1;
    ClipDrag clipDrag = cdNone;
    int clipIdx = -1, clipDx = 0;
    bool clipMoved = false, clipOutside = false;
    void refreshRegions();
    int hitClip (juce::Point<int> p, ClipDrag& mode) const;
    int secToX (double sec) const;
    double snapSec (double sec, bool off) const;
    juce::Rectangle<int> clipBox (const Track::Region& r) const;
    void clipMenu (int index, double atSec);
    void clipsChanged (int otherTrack = -1);
    double sr() const { return juce::jmax (1.0, engine.getSampleRate()); }

    juce::Array<float> peaks;
    int cachedLen = -1, cachedW = -1, cachedRev = -1;
    double cachedView = -1.0, cachedStart = -1.0;
    void rebuildPeaks (int width);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackStrip)
};

// Contenedor de las pistas (dentro de un Viewport). Dibuja el cursor de reproduccion por encima.
// Linea de tiempo: marcas en segundos; clic o arrastre para moverse a cualquier punto.
// Ventana con la interfaz de un plugin VST3
class PluginWindow : public juce::DocumentWindow
{
public:
    // Contenedor que agranda o achica la placa de un plugin de Pillo para llenar la ventana (sin deformarla)
    class ScaledHolder : public juce::Component
    {
    public:
        explicit ScaledHolder (juce::AudioProcessorEditor* e) : ed (e), baseW (juce::jmax (1, e->getWidth())), baseH (juce::jmax (1, e->getHeight()))
        {
            addAndMakeVisible (ed.get());
            setSize (baseW, baseH);
        }
        ~ScaledHolder() override { ed = nullptr; }
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff101216)); }
        void resized() override
        {
            const float sc = juce::jmin ((float) getWidth() / (float) baseW, (float) getHeight() / (float) baseH);
            const float ox = ((float) getWidth() - baseW * sc) * 0.5f, oy = ((float) getHeight() - baseH * sc) * 0.5f;
            ed->setBounds (0, 0, baseW, baseH);
            ed->setTransform (juce::AffineTransform::scale (sc).translated (ox, oy));
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        const int baseW, baseH;
    };

    PluginWindow (juce::AudioPluginInstance& p, const juce::String& title, std::function<void (PluginWindow*)> onCloseFn)
        : juce::DocumentWindow (title, juce::Colour (0xffe8e8e8), juce::DocumentWindow::allButtons),
          plugin (&p), onClose (std::move (onCloseFn))
    {
        juce::AudioProcessorEditor* ed = p.hasEditor() ? p.createEditorIfNeeded() : nullptr;
        if (ed == nullptr)
            ed = new juce::GenericAudioProcessorEditor (p);
        setUsingNativeTitleBar (true);
        const bool pillo = p.getPluginDescription().pluginFormatName == builtin::formatName();
        if (pillo && ! ed->isResizable())
        {
            // Placas de Pillo: se pueden maximizar y estirar; la placa se escala sin deformarse
            holder = new ScaledHolder (ed);
            setContentOwned (holder, true);
            setResizable (true, false);
            setResizeLimits (holder->baseW / 2, holder->baseH / 2, holder->baseW * 3, holder->baseH * 3);
        }
        else
        {
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
            if (! ed->isResizable())
                setTitleBarButtonsRequired (juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton, false);
        }
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        pillo::attachToOwner (*this);
    }
    ~PluginWindow() override { clearContentComponent(); }   // borra el editor (o el contenedor con el editor)
    void closeButtonPressed() override { if (onClose) onClose (this); }
    juce::AudioPluginInstance* plugin;
private:
    ScaledHolder* holder = nullptr;
    std::function<void (PluginWindow*)> onClose;
};

// Piano roll. Clic en vacio = nota nueva (arrastra para alargarla); Shift+arrastrar en vacio = seleccionar varias;
// arrastrar nota = mover (todas las seleccionadas); borde derecho = duracion; clic derecho = borrar.
// Carril inferior = velocidad (arrastra la barra). Ctrl+A/C/X/V/D, Supr, flechas, Ctrl+Z.
class PianoRoll : public juce::Component, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    PianoRoll (Engine& e, int trackIndex);
    ~PianoRoll() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    // Herramientas (las usa la barra superior). Sin seleccion actuan sobre TODAS las notas.
    bool anySelected() const { for (auto& n : notes) if (n.selected) return true; return false; }
    void selectAll() { for (auto& n : notes) n.selected = true; }
    void copyNotes (bool cut) { copySelected (cut); }
    void pasteAtCursor() { paste (juce::jmax (0.0, snap (engine.getPositionSeconds() * engine.bpm.load() / 60.0))); }
    void duplicateNotes() { duplicateSelected(); }
    void deleteNotes() { deleteSelected(); }
    void undoLast();
    void quantizeNotes (double step);
    void transposeNotes (int semitones);
    void legatoNotes();
    void humanizeNotes();
    void reverseNotes();
    void sendToTrack (int dst, bool move);
    double viewStartBeat() const { return scrollX / beatW; }
    double viewBeats() const { return (double) juce::jmax (1, getWidth() - barH - keyW) / beatW; }
    double allBeats() const { return totalBeats(); }
    void setViewStartBeat (double b) { scrollX = b * beatW; clampScroll(); updateBars(); repaint(); }
    const std::vector<Note>& noteList() const { return notes; }
    void zoomVertical (double factor);
    void zoomHorizontal (double factor, double anchorX);
    enum class Tool { draw, paint, erase, slice, mute, select, zoom };
    void setTool (Tool t) { tool = t; repaint(); }
    Tool getTool() const { return tool; }
    void setSnapOn (bool b) { snapOn = b; }
    bool isSnapOn() const { return snapOn; }
    void setStampChord (int c) { stampChord = c; }
    int getStampChord() const { return stampChord; }
    void setGrid (double step) { gridStep = step; repaint(); }
    double getGrid() const { return gridStep; }

private:
    enum class Mode { none, move, resize, keyAudition, seek, marquee, velEdit, painting, erasing };

    static constexpr int keyW = 56, rulerH = 24, barH = 14, velH = 70;
    int rowH = 16;

    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void updateBars();
    void clampScroll();
    void pushUndo();
    void commit();
    void selectNone();
    void deleteSelected();
    void copySelected (bool cut);
    void paste (double atBeat);
    void duplicateSelected();
    void nudgeSelected (double dBeat, int dPitch);
    double totalBeats() const;
    int gridBottom() const { return getHeight() - barH - velH; }
    double beatToX (double b) const { return keyW + b * beatW - scrollX; }
    double xToBeat (double x) const { return (x - keyW + scrollX) / beatW; }
    int pitchToY (int p) const { return rulerH + (127 - p) * rowH - (int) scrollY; }
    int yToPitch (int y) const { return juce::jlimit (0, 127, 127 - (int) std::floor ((double) (y - rulerH + scrollY) / rowH)); }
    juce::Rectangle<float> noteRect (const Note& n) const;
    int hitTest (juce::Point<int> p) const;
    int velHit (juce::Point<int> p) const;
    static inline double gridStep = 0.25;
    static inline bool snapOn = true;
    static inline int stampChord = 0;
    static inline Tool tool = Tool::draw;
    static double snap (double b) { return snapOn ? std::floor (b / gridStep + 0.5) * gridStep : b; }
    static double snapDown (double b) { return snapOn ? std::floor (b / gridStep + 1.0e-9) * gridStep : b; }
    void paintAt (const juce::MouseEvent& e);
    int velFromY (int y) const;

    Engine& engine;
    int track;
    std::vector<Note> notes, orig;
    std::vector<std::vector<Note>> undoStack;
    static inline std::vector<Note> clipboard;
    int version = -1, auditioned = -1;
    Mode mode = Mode::none;
    double lastLen = 1.0, beatW = 48.0, scrollX = 0.0, scrollY = 0.0, downBeat = 0.0;
    int downPitch = 0, hitIndex = -1;
    juce::Point<int> downPos;
    juce::Rectangle<int> marquee;
    bool firstLayout = true;
    juce::ScrollBar hBar { false }, vBar { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
};

// ---------------------------------------------------------------- Mixer
// Un canal del mixer: mismo nombre y color que en la playlist, insertos de plugins (+), pan, reverb, R/M/S, fader y medidor.
class MixerStrip : public juce::Component
{
public:
    MixerStrip (Engine& e, int index);
    void refresh();                         // lee el estado del motor (nombre, color, controles, insertos, medidor)
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    static constexpr int stripW = 128, bandH = 10, nameH = 26, instH = 30, rowH = 19, maxRows = 16;

    std::function<void (int track)> onTrackChanged;                 // nombre o color cambiado aqui
    std::function<void (int track, juce::Component*)> onAddFx;
    std::function<void (int track, int slot)> onOpenInsert, onRemoveInsert;
    std::function<void (int track)> onOpenInstrument, onOpenRoll;
    std::function<void (int track, int sendSlot)> onNewBus;          // crear un bus de reverb y enviarle este canal

private:
    Engine& engine;
    int idx;
    juce::Label nameLabel, panLabel, revLabel, instLabel;
    juce::Slider panKnob, revKnob, fader;
    juce::TextButton armBtn { "R" }, muteBtn { "M" }, soloBtn { "S" }, addFxBtn { "+" }, instBtn, rollBtn { "PR" }, routeBtn, sendBtn;
    juce::OwnedArray<juce::TextButton> insertBtns, bypassBtns, removeBtns;
    juce::Array<int> insertSlots;
    juce::String signature;
    float dispL = 0.0f, dispR = 0.0f;
    juce::Rectangle<int> meterArea;

    void rebuildInserts();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerStrip)
};

class MasterStrip : public juce::Component
{
public:
    explicit MasterStrip (Engine& e);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onAutoMix;
    std::function<void (juce::Component*)> onTemplates;     // guardar / abrir plantilla de mezcla

private:
    Engine& engine;
    juce::Slider fader;
    juce::TextButton onBtn { "Master ON" }, autoBtn { "Auto mezcla" }, tplBtn { "Plantillas" };
    juce::Label title, target;
    float dispL = 0.0f, dispR = 0.0f;
    juce::Rectangle<int> meterArea;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterStrip)
};

class MixerPanel : public juce::Component, private juce::Timer
{
public:
    explicit MixerPanel (Engine& e);
    ~MixerPanel() override { stopTimer(); }
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xffdedede)); }

    std::function<void (int track)> onTrackChanged;
    std::function<void (int track, juce::Component*)> onAddFx;
    std::function<void (int track, int slot)> onOpenInsert, onRemoveInsert;
    std::function<void (int track)> onOpenInstrument, onOpenRoll;
    std::function<void()> onAutoMix;
    std::function<void (juce::Component*)> onTemplates;
    std::function<void (int track, int slot)> onNewBus;

private:
    void timerCallback() override;
    void rebuild();

    Engine& engine;
    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<MixerStrip> strips;
    MasterStrip master;
    int builtCount = -1;
};

class MixerWindow : public juce::DocumentWindow
{
public:
    MixerWindow() : juce::DocumentWindow ("Mixer", juce::Colour (0xffe8e8e8), juce::DocumentWindow::allButtons) {}
    void init (Engine& e)
    {
        panel = new MixerPanel (e);
        setUsingNativeTitleBar (true);
        setContentOwned (panel, true);
        setResizable (true, false);
        setResizeLimits (420, 560, 3000, 1600);
        centreWithSize (1100, 700);
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
    MixerPanel* panel = nullptr;
};

// Mezcla y master automaticos (analiza cada pista offline, equilibra y calibra el master a un LUFS objetivo)
class AutoMixer : public juce::Thread
{
public:
    AutoMixer (Engine& e, bool doMix, bool doMaster, double target, std::function<void (juce::String, bool)> cb)
        : juce::Thread ("automix"), engine (e), mix (doMix), master (doMaster), targetLufs (target), report (std::move (cb)) {}
    ~AutoMixer() override { stopThread (60000); }
    void run() override;
    void setReference (const juce::File& f) { reference = f; }   // cancion terminada que sirve de modelo para el master
private:
    juce::File reference;
    Engine& engine;
    bool mix, master;
    double targetLufs;
    std::function<void (juce::String, bool)> report;
};

// Piano roll + barra de herramientas
// Boton con icono dibujado (herramientas del piano roll, como en FL Studio)
class IconButton : public juce::Button
{
public:
    enum class Icon { wrench, magnet, stamp, draw, paint, erase, slice, mute, select, zoom, undo };
    IconButton (Icon i, const juce::String& tip) : juce::Button (tip), icon (i) { setTooltip (tip); setWantsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    Icon icon;
};

// Cuadro con todas las notas (vista general) encima de la linea de tiempo
class NoteOverview : public juce::Component, private juce::Timer
{
public:
    explicit NoteOverview (PianoRoll& r) : roll (r) { startTimerHz (12); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { move (e); }
    void mouseDrag (const juce::MouseEvent& e) override { move (e); }
private:
    void timerCallback() override { repaint(); }
    void move (const juce::MouseEvent& e);
    PianoRoll& roll;
};

class PianoRollHost : public juce::Component
{
public:
    PianoRollHost (Engine& e, int trackIndex);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xffe8e8e8)); }
    juce::Component& getToolRow() { return toolRow; }
    std::function<void()> importMidiFn, exportMidiFn;
private:
    juce::Component toolRow;
    void showToolsMenu();
    void sendMenu (bool move);
    void addIcon (IconButton::Icon icon, const juce::String& tip, std::function<void()> fn, bool toggle = false, bool radio = false);
    Engine& engine;
    int track;
    PianoRoll roll;
    NoteOverview overview { roll };
    juce::OwnedArray<IconButton> icons;
    static constexpr int overviewH = 30;
};

class PianoRollWindow : public juce::DocumentWindow
{
public:
    PianoRollWindow (Engine& e, int trackIndex, const juce::String& title, const juce::Image& icon, std::function<void (PianoRollWindow*)> onCloseFn)
        : juce::DocumentWindow (title, juce::Colour (0xffe8e8e8), juce::DocumentWindow::allButtons),
          track (trackIndex), onClose (std::move (onCloseFn))
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (36);
        setTitleBarTextCentred (false);              // logo y titulo a la izquierda
        if (icon.isValid()) setIcon (icon);
        host = new PianoRollHost (e, trackIndex);
        setContentOwned (host, true);
        addAndMakeVisible (host->getToolRow());      // las herramientas van en la misma fila del titulo
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (juce::Font (juce::FontOptions (36.0f * 0.65f)), title, 0.0f, 0.0f);
            toolsX = 44 + (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth()) + 24;
        }
        setResizable (true, false);
        setResizeLimits (860, 360, 3000, 2000);
        centreWithSize (1000, 600);
        setVisible (true);
        pillo::attachToOwner (*this);
        resized();
    }
    void closeButtonPressed() override { if (onClose) onClose (this); }
    void resized() override
    {
        juce::DocumentWindow::resized();
        if (host != nullptr)
            host->getToolRow().setBounds (toolsX, 3, host->getToolRow().getWidth(), getTitleBarHeight() - 6);
    }
    // doble clic en el logo: importar / exportar el MIDI de este piano roll
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.getPosition().x < 44 && e.getPosition().y < getTitleBarHeight())
        {
            juce::PopupMenu m;
            m.addItem (1, "Importar MIDI a este piano roll...");
            m.addItem (2, "Exportar el MIDI de este piano roll...");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (getScreenX() + 6, getScreenY() + 30, 1, 1)),
                             [this] (int r) { if (r == 1 && onImportMidi) onImportMidi(); else if (r == 2 && onExportMidi) onExportMidi(); });
            return;
        }
        juce::DocumentWindow::mouseDoubleClick (e);
    }
    int track;
    std::function<void()> onImportMidi, onExportMidi;
    void setMidiCallbacks (std::function<void()> imp, std::function<void()> exp)
    {
        onImportMidi = imp; onExportMidi = exp;
        if (host != nullptr) { host->importMidiFn = std::move (imp); host->exportMidiFn = std::move (exp); }
    }
private:
    PianoRollHost* host = nullptr;
    int toolsX = 240;
    std::function<void (PianoRollWindow*)> onClose;
};

#include "SongStudio.h"
#include "CantaStudio.h"

class SongWindow : public juce::DocumentWindow
{
public:
    SongWindow() : juce::DocumentWindow (juce::String::fromUTF8 ("Generar canci\xc3\xb3n con IA"), juce::Colour (0xff101014), juce::DocumentWindow::allButtons)
    {
        panel = new SongPanel();
        setUsingNativeTitleBar (true);
        setContentOwned (panel, true);
        setResizable (true, false);
        setResizeLimits (820, 560, 1800, 1400);
        centreWithSize (1080, 760);
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }    // se conserva el texto
    SongPanel* panel = nullptr;
};

// Busca plugins VST3 en segundo plano
class PluginScanner : public juce::Thread
{
public:
    PluginScanner (Engine& e, std::function<void (juce::String, bool)> cb) : juce::Thread ("scan"), engine (e), report (std::move (cb)) {}
    ~PluginScanner() override { stopThread (15000); }
    void run() override;
private:
    Engine& engine;
    std::function<void (juce::String, bool)> report;
};

class TimeRuler : public juce::Component
{
public:
    TimeRuler (Engine& e) : engine (e) {}
    double viewSeconds = 30.0, viewStart = 0.0;
    std::function<void()> onFit;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onFit) onFit(); }
    std::function<bool (double anchorSec, const juce::MouseWheelDetails&, const juce::ModifierKeys&)> onWheel;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const double f = juce::jlimit (0.0, 1.0, (double) (e.x - left) / (double) juce::jmax (1, usable));
        if (onWheel && onWheel (viewStart + f * viewSeconds, w, e.mods)) return;
        juce::Component::mouseWheelMove (e, w);
    }
    int left = 0, usable = 100;       // zona (en px de este componente) que corresponde a las ondas
    std::function<void (double)> onSeek;
    void paint (juce::Graphics&) override;
    // clic = mover el cursor; Shift+arrastrar o clic derecho y arrastrar = marcar el bucle
    void mouseDown (const juce::MouseEvent& e) override
    {
        loopDrag = e.mods.isShiftDown() || e.mods.isPopupMenu();
        if (loopDrag) { loopFrom = secAt (e.x); return; }
        seek (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! loopDrag) { seek (e); return; }
        engine.setLoop (loopFrom, secAt (e.x));
        if (onLoopChanged) onLoopChanged();
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { loopDrag = false; }
    std::function<void()> onLoopChanged;
private:
    void seek (const juce::MouseEvent& e);
    double secAt (int x) const { return viewStart + juce::jlimit (0.0, 1.0, (double) (x - left) / (double) juce::jmax (1, usable)) * viewSeconds; }
    bool loopDrag = false;
    double loopFrom = 0.0;
    Engine& engine;
};

// Vista general de toda la cancion encima de la linea de tiempo (se activa en Vista).
// Muestra todos los canales en pequeno y un recuadro con la parte que se ve; rueda = moverse a los lados.
class SongOverview : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit SongOverview (Engine& e) : engine (e) { startTimerHz (10); }
    std::function<double()> totalSeconds, viewStart, viewSpan;
    std::function<void (double newStart)> onMove;
    int left = 0, usable = 100;       // zona alineada con las ondas de los canales
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { move (e); }
    void mouseDrag (const juce::MouseEvent& e) override { move (e); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override;
private:
    void timerCallback() override;
    void move (const juce::MouseEvent& e);
    void rebuild();
    Engine& engine;
    std::vector<std::vector<float>> lanes;
    std::vector<int> lenKey;
    int widthKey = -1;
    double totalKey = -1.0;
};

class TrackArea : public juce::Component
{
public:
    std::function<void (juce::Graphics&)> paintOver;
    void paintOverChildren (juce::Graphics& g) override { if (paintOver) paintOver (g); }
};

// Jhivi flotante: se arrastra a cualquier sitio; doble clic abre o cierra el dialogo.
class JhiviBubble : public juce::Component, private juce::Timer
{
public:
    JhiviBubble();
    juce::Image avatar;
    void setAvatar (const juce::Image& img);       // prepara tambien la capa del microfono para animarlo
    void greet() { greetLeft = 2.2; }              // saluda (al abrir el chat)
    void setWorking (bool w) { working = w; }      // mientras hace una tarea
    std::function<void()> onDoubleClick;
    std::function<void (bool finished)> onMoved;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::ComponentDragger dragger;
    juce::ComponentBoundsConstrainer constrainer;
    juce::Image micLayer;
    juce::Random rnd;
    bool working = false;
    double t = 0.0, lastT = 0.0, nextBlink = 2.0, nextSing = 5.0;
    double blinkLeft = 0.0, greetLeft = 0.0, singLeft = 0.0;
};

// Ventana de dialogo con Jhivi
class ChatPanel : public juce::Component
{
public:
    ChatPanel();
    std::function<void (const juce::String&)> onSend;
    std::function<void()> onClose;
    std::function<void()> onMic;                    // boton Mic: empezar / terminar de hablar
    void setMicState (int st);                       // 0 normal, 1 escuchando, 2 entendiendo
    void addLine (const juce::String& who, const juce::String& text);
    void focusInput() { input.grabKeyboardFocus(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Label title;
    juce::TextButton closeBtn { "X" }, sendBtn { "Enviar" }, micBtn { "Mic" };
    juce::TextEditor log, input;
};

// Cuadrito de zoom vertical (arriba a la derecha de la playlist): rueda encima o arrastrar arriba/abajo
class VZoomBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    VZoomBox() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    std::function<void (float)> onZoom;                 // >0 acerca, <0 aleja
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xfff2f3f4)); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colour (0xffb8bcc0)); g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (juce::Colour (0xff4a4f55));
        const float cx = r.getCentreX(), cy = r.getCentreY();
        g.drawEllipse (cx - 4.5f, cy - 5.0f, 8.0f, 8.0f, 1.4f);                       // lupa
        g.drawLine (cx + 1.5f, cy + 1.5f, cx + 5.0f, cy + 5.5f, 1.8f);
        juce::Path up, dn;                                                                   // flechitas arriba y abajo
        up.addTriangle (cx - 2.5f, r.getY() + 5.0f, cx + 2.5f, r.getY() + 5.0f, cx, r.getY() + 1.5f);
        dn.addTriangle (cx - 2.5f, r.getBottom() - 5.0f, cx + 2.5f, r.getBottom() - 5.0f, cx, r.getBottom() - 1.5f);
        g.fillPath (up); g.fillPath (dn);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { if (onZoom) onZoom (w.deltaY); }
    void mouseDown (const juce::MouseEvent&) override { lastY = 0; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int dy = e.getDistanceFromDragStartY();
        if (std::abs (dy - lastY) >= 8) { if (onZoom) onZoom ((float) (lastY - dy)); lastY = dy; }
    }
private:
    int lastY = 0;
};

// Viewport cuya barra vertical, al girar la rueda encima, hace zoom vertical (alto de los canales) en vez de desplazar
class ZoomViewport : public juce::Viewport
{
public:
    std::function<void (float)> onBarWheel;
    ZoomViewport() { recreateScrollbars(); }
    juce::ScrollBar* createScrollBarComponent (bool vertical) override
    {
        struct Bar : juce::ScrollBar
        {
            Bar (ZoomViewport& o) : juce::ScrollBar (true), owner (o) {}
            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
            {
                if (owner.onBarWheel) owner.onBarWheel (w.deltaY);
            }
            ZoomViewport& owner;
        };
        if (vertical) return new Bar (*this);
        return juce::Viewport::createScrollBarComponent (false);
    }
};

class MainComponent : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int x, int y) override;
public:
    void openPaths (const juce::StringArray& paths) { filesDropped (paths, 0, 0); }
private:

private:
    void timerCallback() override;
    int midiTargetTrack() const;
    void importMidi (const juce::File& f);
    void exportMidi();
    void showMidiMenu();
    void importMidiDialog();
    void showMixMenu();
    void showViewMenu();
    void loadViewSettings();
    void saveViewSettings();
    void applyToolbarColour();
    std::vector<juce::TextButton*> toolbarButtons();
    std::map<juce::String, juce::uint32> btnColours;     // color propio de cada boton (por su texto)
    juce::uint32 toolbarColour = 0;          // 0 = colores de siempre (grises)
    void openMixer();
    void pickEffect (int track, juce::Component* anchor);
    void createReverbBus (int fromTrack, int sendSlot);
    void openInstrumentWindow (int track);
    bool startAutoMix (bool mix, bool master, double target, bool fromChat, const juce::File& reference = {});
    juce::File referenceFile;
    void importAudioAsTrack (const juce::File& f);
    void offerDetectedTempo (int track);
    void toggleRecord();
    void importInto (int track);
    void exportMix();
    void saveProject();
    void saveChangesNow();
    void saveVoiceChain (int track);     // guarda los efectos del canal en un archivo .cadena
    void openVoiceChain (int track);     // carga un archivo .cadena en el canal
    juce::File currentProject;
    juce::String projectTitle;
    juce::Rectangle<int> projectTitleArea;      // nombre del proyecto (arriba a la derecha)
    void openProject();
    void showAudioSettings();
    void sendChat (const juce::String& text);
    void syncAll();
    void syncStripCount();
    void addStrip (int index);
    void layoutTracks();
    void paintPlayhead (juce::Graphics&);
    void positionChat();
    void toggleChat();
    void saveBubblePosition();
    void showFxMenu (int track, juce::Component* anchor);
    void openEditor (int track, int slot);
    void closeWindowsFor (juce::AudioPluginInstance* p);
    void scanPlugins();
    bool startGeneration (const SongRequest& req, bool fromChat);
    void addSongToProject (const juce::File& file, const juce::String& trackName, bool doSep, bool doVoice, const juce::String& profile, bool fromChat, const juce::String& voiceId = {});
    void writeSongWithJhivi (const juce::String& idea, bool instrumental, std::function<void (juce::String, juce::String, juce::String, juce::String)> cb);
    bool startSeparation (int track, bool fromChat, std::function<void (int)> onVocals = {}, bool cleanVoice = false);
    bool startAudioToMidi (int track, bool fromChat, int cloneMode = -1);
    bool startHarmonies (int track, std::vector<int> semis);
    bool startVoiceConversion (int track, bool fromChat);
    void openVoices();
    VoiceStudio* ensureVoiceStudio();
    void showUpdateMenu();
    void checkUpdates (bool manual);
    void promptRepo (bool thenCheck);
    void installUpdate (updater::Settings s, updater::Info info);
    bool updating = false;
    void showProblem (const juce::String& title, const juce::String& msg);
    std::unique_ptr<VoiceWindow> voiceWin;
    bool ownerSet = false;
    VoiceStudio* voiceStudio = nullptr;
    void openSongPanel();
    void showMixTemplateMenu (juce::Component* target);         // plantillas del mixer
    void saveMixTemplate();
    void openMixTemplate (const juce::File& f);
    void openCanta();                                                   // Pillo Canta (cantante virtual)
    void cantaGenerate (const juce::String& json, const canta::Settings& st);
    int addWavChannel (const juce::String& name, const juce::File& wav);
    juce::Array<float> projectPeaks (double perBeat);
    void detectProjectKey();                                            // tonalidad del audio del proyecto (para Pillo Canta)
    void pushCantaGuide();
    void cantaReference (juce::Component* target);                     // voz de referencia -> notas + letra
    void cantaReferenceFrom (const juce::File& wav, const juce::String& name, bool lyrics, bool tempFile);
    bool cantaRefLyrics = true;
    std::unique_ptr<canta::CantaWindow> cantaWin;
    void addInstrumentTrack();
    void openRoll (int track);
    void updateKeyboard();
    bool appFocused() const;
    bool spaceWasDown = false, wasRecording = false;
    int syncTick = 0;
    bool keyHeld[16] = {};
    int keyTrack[16] = {}, keyPitch[16] = {};
    int octaveShift = 0;
    bool zDown = false, xDown = false;
    void setStatus (const juce::String& s) { statusLabel.setText (s, juce::dontSendNotification); }
    double viewSeconds() const;
    double zoom = 1.0, viewStart = 0.0;
    void setZoom (double z, double anchorSec);
    void clampView();
    void scrollBarMoved (juce::ScrollBar*, double newStart) override { viewStart = newStart; clampView(); }
    bool handleWheel (double anchorSec, const juce::MouseWheelDetails& w, const juce::ModifierKeys& m);
    VZoomBox vZoomBox;
    int rowH = 140;                       // alto de cada canal (zoom vertical con la rueda sobre la barra de la derecha)
    void zoomRows (float deltaY);
    juce::ScrollBar hBar { false };
    bool selectionRange (juce::int64& a, juce::int64& b) const;

    Engine engine;
    Jhivi jhivi { engine };

    juce::Image logo, avatar;
    juce::OwnedArray<TrackStrip> strips;

    juce::TextButton rewindBtn { "|<" }, playBtn { "Play" }, stopBtn { "Stop" }, recBtn { "Rec" };
    juce::TextButton loopBtn { "Bucle" }, punchBtn { "Pinchar" };
    juce::TextButton metroBtn { "Metronomo" }, updBtn { "Actualizar" }, saveNowBtn { "Guardar cambios" }, profileBtn { "Perfiles" }, viewBtn { "Vista" };
    juce::ImageComponent profilePic;
    juce::String activeProfileName() const;
    void showProfileMenu();
    void updateProfileButton();
    juce::StringArray listProfiles() const;
    bool saveProfile (const juce::String& name, int track);
    bool applyProfile (const juce::String& name, int track, bool voiceOnly);
    juce::TextButton audioBtn { "Audio..." }, saveBtn { "Guardar" }, openBtn { "Abrir" }, exportBtn { "Exportar mezcla" };
    juce::TextButton midiBtn { "MIDI" }, mixerBtn { "Mixer" }, voicesBtn { "Voces" }, mixBtn { "Mezcla / Master" }, pluginBtn { "Plugins VST3" }, songBtn { juce::String::fromUTF8 ("Generar canci\xc3\xb3n") }, cantaBtn { "Pillo Canta" };
    juce::TextButton selBtn { "Seleccionar tramo" }, delBtn { "Borrar tramo" }, silBtn { "Silenciar tramo" }, undoBtn { "Deshacer audio" };
    juce::TextButton redoBtn { "Rehacer audio" }, editBtn { juce::String::fromUTF8 ("Edici\xc3\xb3n") }, newBtn { "Nuevo" };
    void showEditMenu();
    void showTemplateMenu();
    void applyTemplate (const juce::String& name, double bpm, const std::vector<TemplateTrack>& chans);
    void tuneTrack (int track);
    void fitTempoTrack (int track);
    void openAutomation (int track);
    int editTargetTrack() const;
    void runAudioJob (const juce::String& busyText, int track, std::function<bool (const juce::AudioBuffer<float>&, int, juce::AudioBuffer<float>&, const std::function<bool()>&, juce::String&)> fn);
    juce::Label timeLabel, bpmCaption, bpmLabel, statusLabel, inLabel;
    juce::TextButton bpmDownBtn { "-" }, bpmUpBtn { "+" };
    void nudgeBpm (int delta);
    void deleteTrack (int track);
    juce::Slider inGainSlider;

    TimeRuler ruler { engine };
    SongOverview overview { engine };
    bool showOverview = true;
    static constexpr int overviewH = 46;
    ZoomViewport viewport;
    TrackArea content;
    juce::TextButton addTrackBtn { "+ Agregar canal" }, addInstBtn { "+ Agregar instrumento" };
    JhiviBubble bubble;
    ChatPanel chat;
    std::vector<float> dictBuf;                      // lo que dices al microfono para Jhivi
    bool dictBusy = false;
    double dictStartMs = 0.0;
    void toggleDictation();
    void finishDictation();
    juce::OwnedArray<PluginWindow> pluginWindows;   // se destruyen antes que el motor
    std::unique_ptr<PluginScanner> scanner;
    std::unique_ptr<PianoRollWindow> rollWin;
    std::unique_ptr<AutoMixer> autoMixer;
    std::unique_ptr<MixerWindow> mixerWin;
    SongClient songClient;
    LlmClient llm;
    bool llmHintShown = false, llmBroken = false;
    std::unique_ptr<SongWindow> songWin;

    std::unique_ptr<AutomationWindow> autoWin;
    BackgroundJob job;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> meterArea;

    int selTrack = -1, lastEdited = -1;
    double selA = 0.0, selB = 0.0;
    int clipHold = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
