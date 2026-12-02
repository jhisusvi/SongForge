#include "VoiceStudio.h"
#include "AudioSlicer.h"

static juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

VoiceStudio::VoiceStudio (Engine& e, SongClient& sc, Hooks h) : engine (e), client (sc), hooks (std::move (h))
{
    title.setText (T ("M\xc3\xb3" "dulo de voces"), juce::dontSendNotification);
    title.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    addAndMakeVisible (title);

    hint.setText (T ("1) Elige o crea una voz   2) Elige el canal con la voz a cambiar   3) Convertir.\n"
                     "Funciona mejor con una voz sola y limpia (usa antes 'Separar en pistas')."),
                  juce::dontSendNotification);
    hint.setColour (juce::Label::textColourId, theme::muted);
    hint.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (hint);

    voiceList.setRowHeight (46);
    voiceList.setColour (juce::ListBox::backgroundColourId, theme::panel);
    addAndMakeVisible (voiceList);
    for (auto* b : { &newSampleBtn, &trainBtn, &deleteBtn, &stopTrainBtn, &convertBtn })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    stopTrainBtn.setVisible (false);

    srcLabel.setText ("Canal con la voz a cambiar:", juce::dontSendNotification);
    addAndMakeVisible (srcLabel);
    addAndMakeVisible (srcBox);

    pitchLabel.setText ("Transponer (semitonos):", juce::dontSendNotification);
    qualityLabel.setText (T ("Calidad (m\xc3\xa1s = mejor y m\xc3\xa1s lento):"), juce::dontSendNotification);
    addAndMakeVisible (pitchLabel);
    addAndMakeVisible (qualityLabel);
    pitchSlider.setRange (-12, 12, 1);
    pitchSlider.setValue (0);
    pitchSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    pitchSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 22);
    qualitySlider.setRange (10, 60, 5);
    qualitySlider.setValue (30);
    qualitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    qualitySlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 22);
    for (auto* s : { &pitchSlider, &qualitySlider }) { s->setWantsKeyboardFocus (false); addAndMakeVisible (s); }
    singToggle.setToggleState (true, juce::dontSendNotification);
    singToggle.setButtonText (T ("Voz cantada (sigue la melod\xc3\xad" "a)"));
    harmToggle.setButtonText (T ("Crear armon\xc3\xad" "as (+4 y +7 semitonos)"));
    for (auto* b : { &singToggle, &harmToggle }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }

    logBox.setMultiLine (true);
    logBox.setReadOnly (true);
    logBox.setScrollbarsShown (true);
    logBox.setColour (juce::TextEditor::backgroundColourId, theme::waveBg);
    logBox.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (logBox);

    newSampleBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Elige una muestra limpia de la voz (10 a 30 s, sin m\xc3\xbasica)"), juce::File(),
                                                       "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != juce::File())
                addSampleVoice (f, f.getFileNameWithoutExtension());
        });
    };
    trainBtn.onClick = [this] { startTrainDialog(); };
    deleteBtn.onClick = [this]
    {
        const int row = voiceList.getSelectedRow();
        if (row < 0 || row >= library.voices.size()) return;
        const auto id = library.voices[row].id, name = library.voices[row].name;
        juce::Component::SafePointer<VoiceStudio> sp (this);
        juce::NativeMessageBox::showAsync (
            juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, T ("Borrar voz"),
                                                          T ("\xc2\xbf" "Borrar la voz \"") + name + T ("\"?"), "Borrar", "Cancelar"),
            [sp, id] (int result)
            {
                if (sp == nullptr || result != 0) return;     // 0 = primer boton
                sp->library.remove (id);
                sp->voiceList.updateContent();
                sp->voiceList.repaint();
            });
    };
    stopTrainBtn.onClick = [this] { client.stopTraining(); log ("Parando el entrenamiento..."); };
    convertBtn.onClick = [this]
    {
        const int idx = srcBox.getSelectedItemIndex();
        if (idx < 0 || idx >= srcTracks.size())
        {
            hooks.showProblem (T ("Cambiar voz"), T ("No hay ning\xc3\xban canal con audio. Importa o graba una voz primero."));
            return;
        }
        convertTrack (srcTracks[idx]);
    };

    log (T ("Listo. Crea una voz con '+ Voz con una muestra' (inmediato) o '+ Entrenar una voz' (m\xc3\xa1s parecida, tarda)."));
    refreshTracks();
    voiceList.updateContent();
    if (! library.voices.isEmpty())
    {
        int sel = 0;
        for (int i = 0; i < library.voices.size(); ++i) if (library.voices[i].id == library.activeId) sel = i;
        voiceList.selectRow (sel);
    }
    startTimer (4000);
}

void VoiceStudio::log (const juce::String& line)
{
    logBox.moveCaretToEnd();
    logBox.insertTextAtCaret (line + "\n");
}

void VoiceStudio::refreshTracks()
{
    const auto keep = srcBox.getSelectedItemIndex() >= 0 && srcBox.getSelectedItemIndex() < srcTracks.size()
                          ? srcTracks[srcBox.getSelectedItemIndex()] : -1;
    srcBox.clear (juce::dontSendNotification);
    srcTracks.clear();
    int sel = 0;
    for (int i = 0; i < engine.getNumTracks(); ++i)
    {
        auto& t = engine.tracks[(size_t) i];
        if (t.isInstrument.load() || t.length.load() <= 0) continue;
        srcTracks.add (i);
        srcBox.addItem (juce::String (i + 1) + ". " + t.name, srcTracks.size());
        if (i == keep) sel = srcTracks.size() - 1;
    }
    if (! srcTracks.isEmpty())
        srcBox.setSelectedItemIndex (sel, juce::dontSendNotification);
}

bool VoiceStudio::hasUsableVoice()
{
    auto* v = library.active();
    return v != nullptr && v->kind != "training" && juce::File (v->sample).existsAsFile();
}

void VoiceStudio::addSampleVoice (const juce::File& sample, const juce::String& name)
{
    auto& v = library.add (name.substring (0, 30), "sample");
    const auto id = v.id;
    const auto dest = VoiceLibrary::folder().getChildFile (id).getChildFile ("sample" + sample.getFileExtension());
    dest.getParentDirectory().createDirectory();
    sample.copyFileTo (dest);
    v.sample = dest.getFullPathName();
    library.activeId = id;
    library.save();
    voiceList.updateContent();
    voiceList.selectRow (library.voices.size() - 1);
    log (T ("Voz creada: ") + v.name);
    hooks.setStatus (T ("Voz creada: ") + v.name);
}

//==============================================================================
bool VoiceStudio::convertTrack (int track)
{
    if (converting || client.isBusy())
    {
        hooks.showProblem (T ("Cambiar voz"), T ("Ya hay una tarea de IA en curso. Espera a que termine."));
        return false;
    }
    if (! hasUsableVoice())
    {
        hooks.showProblem (T ("Cambiar voz"), T ("Primero elige o crea una voz en la lista de la izquierda."));
        return false;
    }
    if (track < 0 || track >= engine.getNumTracks() || engine.tracks[(size_t) track].length.load() <= 0)
    {
        hooks.showProblem (T ("Cambiar voz"), T ("Ese canal no tiene audio."));
        return false;
    }
    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output");
    dir.createDirectory();
    const auto wav = dir.getChildFile ("pillo_vc_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
    if (! engine.saveTrackWav (track, wav))
    {
        hooks.showProblem (T ("Cambiar voz"), T ("No pude preparar el audio del canal."));
        return false;
    }
    auto* v = library.active();
    const int shift = (int) pitchSlider.getValue();
    std::vector<int> shifts { shift };
    if (harmToggle.getToggleState())
    {
        shifts.push_back (shift + 4);
        shifts.push_back (shift + 7);
    }
    const bool f0 = v->kind == "trained" ? v->singing : singToggle.getToggleState();
    converting = true;
    log (T ("Convirtiendo \"") + engine.tracks[(size_t) track].name + T ("\" a la voz \"") + v->name + "\"...");
    runConversion (wav, engine.tracks[(size_t) track].name, v->id, shifts, 0, (int) qualitySlider.getValue(), f0);
    return true;
}

void VoiceStudio::runConversion (const juce::File& tempSrc, const juce::String& baseName, juce::String voiceId,
                                 std::vector<int> shifts, size_t index, int steps, bool f0)
{
    auto* v = library.find (voiceId);
    if (v == nullptr)
    {
        converting = false;
        tempSrc.deleteFile();
        return;
    }
    SongClient::VoiceOptions opt;
    opt.semitones = shifts[index];
    opt.steps = steps;
    opt.f0 = f0;
    if (v->kind == "trained")
    {
        opt.checkpoint = v->checkpoint;
        opt.config = v->config;
    }
    const auto voiceName = v->name;
    juce::Component::SafePointer<VoiceStudio> sp (this);
    client.convertVoice (tempSrc, juce::File (v->sample), opt,
        [sp] (juce::String msg) { if (sp != nullptr) { sp->log (msg); sp->hooks.setStatus (msg); } },
        [sp, tempSrc, baseName, voiceId, shifts, index, steps, f0, voiceName] (juce::File out, juce::String err)
        {
            if (sp == nullptr) return;
            if (err.isNotEmpty())
            {
                sp->converting = false;
                tempSrc.deleteFile();
                sp->log ("ERROR: " + err);
                sp->hooks.showProblem (T ("No pude cambiar la voz"), err + T ("\n\nDetalle en: ") + "%USERPROFILE%\\SongForge\\convert.log");
                return;
            }
            juce::String suffix;
            if (index > 0)
                suffix = T (" arm ") + juce::String (shifts[index] > 0 ? "+" : "") + juce::String (shifts[index]);
            const auto chName = baseName.substring (0, 12) + " - " + voiceName.substring (0, 12) + suffix;
            const int ch = sp->hooks.addChannel ? sp->hooks.addChannel (chName, out) : -1;
            sp->log (ch >= 0 ? T ("Listo: canal \"") + chName + "\"" : T ("Convertido, pero no pude crear el canal. Archivo: ") + out.getFullPathName());
            sp->refreshTracks();
            if (index + 1 < shifts.size())
                sp->runConversion (tempSrc, baseName, voiceId, shifts, index + 1, steps, f0);
            else
            {
                sp->converting = false;
                tempSrc.deleteFile();
                sp->hooks.setStatus (T ("Cambio de voz terminado."));
            }
        });
}

//==============================================================================
void VoiceStudio::startTrainDialog()
{
    refreshTracks();
    auto* aw = new juce::AlertWindow (T ("Entrenar una voz"),
                                      T ("Necesito audio limpio de la voz: de 1 a 5 minutos ya funciona; m\xc3\xa1s es mejor. "
                                         "Sin m\xc3\xbasica de fondo ni efectos.\nTarda de 30 a 90 minutos y usa la tarjeta gr\xc3\xa1" "fica: "
                                         "no cierres Pillo Studio mientras entrena."),
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", "", "Nombre de la voz:");
    juce::StringArray sources;
    sources.add (T ("Archivos de audio (los elijo ahora)"));
    sources.add (T ("Una carpeta con audios"));
    for (int i = 0; i < srcTracks.size(); ++i)
        sources.add ("Canal: " + engine.tracks[(size_t) srcTracks[i]].name);
    aw->addComboBox ("src", sources, "Datos para entrenar:");
    aw->addComboBox ("kind", juce::StringArray (T ("Voz cantada"), "Voz hablada"), "Tipo de voz:");
    aw->addTextEditor ("steps", "1000", T ("Pasos de entrenamiento (1000 recomendado):"));
    aw->addButton ("Entrenar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    if (auto* c = aw->getComboBoxComponent ("src")) c->setSelectedItemIndex (srcTracks.isEmpty() ? 0 : 2, juce::dontSendNotification);

    juce::Component::SafePointer<VoiceStudio> sp (this);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw] (int result)
    {
        if (sp == nullptr || result != 1) return;
        auto name = aw->getTextEditorContents ("name").trim();
        if (name.isEmpty()) name = "Mi voz";
        const int steps = juce::jlimit (200, 20000, aw->getTextEditorContents ("steps").getIntValue() > 0
                                                       ? aw->getTextEditorContents ("steps").getIntValue() : 1000);
        const bool singing = aw->getComboBoxComponent ("kind")->getSelectedItemIndex() == 0;
        const int srcIdx = aw->getComboBoxComponent ("src")->getSelectedItemIndex();

        if (srcIdx >= 2)
        {
            const int track = sp->srcTracks[srcIdx - 2];
            const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("output");
            dir.createDirectory();
            const auto wav = dir.getChildFile ("pillo_train_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
            if (! sp->engine.saveTrackWav (track, wav))
            {
                sp->hooks.showProblem (T ("Entrenar"), T ("No pude preparar el audio del canal."));
                return;
            }
            sp->trainFrom (name, { wav }, steps, singing, true);
            return;
        }
        const bool folderMode = srcIdx == 1;
        sp->chooser = std::make_unique<juce::FileChooser> (folderMode ? T ("Carpeta con los audios de la voz") : T ("Audios de la voz"),
                                                           juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
        const int flags = folderMode ? (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories)
                                     : (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                        | juce::FileBrowserComponent::canSelectMultipleItems);
        sp->chooser->launchAsync (flags, [sp, name, steps, singing, folderMode] (const juce::FileChooser& fc)
        {
            if (sp == nullptr) return;
            std::vector<juce::File> files;
            for (auto& r : fc.getResults())
            {
                if (folderMode)
                {
                    for (auto& f : r.findChildFiles (juce::File::findFiles, true, "*.wav;*.mp3;*.flac;*.aiff;*.ogg"))
                        files.push_back (f);
                }
                else
                    files.push_back (r);
            }
            if (files.empty())
            {
                sp->log (T ("Entrenamiento cancelado: no se eligi\xc3\xb3 audio."));
                return;
            }
            sp->trainFrom (name, files, steps, singing, false);
        });
    }), true);
}

void VoiceStudio::trainFrom (const juce::String& voiceName, std::vector<juce::File> files, int steps, bool singing, bool tempFiles)
{
    auto& v = library.add (voiceName.substring (0, 30), "training");
    const auto id = v.id;
    v.singing = singing;
    library.activeId = id;
    library.save();
    voiceList.updateContent();
    voiceList.selectRow (library.voices.size() - 1);
    log (T ("Preparando los audios de \"") + voiceName + T ("\" (cortando en clips)..."));
    hooks.setStatus (T ("Preparando los audios para entrenar..."));

    juce::Component::SafePointer<VoiceStudio> sp (this);
    juce::Thread::launch ([sp, id, files, steps, singing, tempFiles]
    {
        const auto base = VoiceLibrary::folder().getChildFile (id);
        const auto dataset = base.getChildFile ("dataset");
        dataset.createDirectory();
        int counter = 0, clips = 0;
        double seconds = 0.0;
        for (auto& f : files)
            clips += slicer::sliceFile (f, dataset, counter, seconds);
        if (tempFiles)
            for (auto& f : files) f.deleteFile();

        // muestra de referencia: un clip largo (hasta 15 s)
        juce::File best;
        juce::int64 bestLen = 0;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (auto& c : dataset.findChildFiles (juce::File::findFiles, false, "*.wav"))
            if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (c)); r != nullptr && r->lengthInSamples > bestLen)
            {
                bestLen = r->lengthInSamples;
                best = c;
            }
        juce::File sample = base.getChildFile ("sample.wav");
        if (best.existsAsFile())
            best.copyFileTo (sample);

        juce::MessageManager::callAsync ([sp, id, clips, seconds, steps, singing, sample]
        {
            if (sp == nullptr) return;
            auto* v = sp->library.find (id);
            if (v == nullptr) return;
            if (clips == 0)
            {
                sp->library.remove (id);
                sp->voiceList.updateContent();
                sp->hooks.showProblem (T ("Entrenar"), T ("No encontr\xc3\xa9 audio con voz en esos archivos (o son muy cortos/silenciosos)."));
                return;
            }
            v->sample = sample.getFullPathName();
            sp->library.save();
            sp->log (juce::String (clips) + " clips, " + juce::String (juce::roundToInt (seconds)) + T (" s de voz. Empezando el entrenamiento..."));
            if (seconds < 45.0)
                sp->log (T ("Aviso: hay poco audio (menos de 1 min). Funciona, pero el parecido ser\xc3\xa1 menor."));
            sp->client.startTraining (id, VoiceLibrary::folder().getChildFile (id).getChildFile ("dataset"), steps, singing,
                [sp] (juce::String m) { if (sp != nullptr) sp->log (m); },
                [sp, id] (juce::String err)
                {
                    if (sp == nullptr) return;
                    if (err.isNotEmpty())
                    {
                        if (auto* vv = sp->library.find (id))
                        {
                            vv->kind = "sample";          // sigue sirviendo como voz de muestra
                            sp->library.save();
                        }
                        sp->voiceList.repaint();
                        sp->log ("ERROR: " + err);
                        sp->hooks.showProblem (T ("No pude empezar el entrenamiento"), err);
                        return;
                    }
                    sp->log (T ("Entrenando... puedes seguir usando Pillo Studio. Te aviso al terminar."));
                    sp->stopTrainBtn.setVisible (true);
                    sp->resized();
                });
        });
    });
}

void VoiceStudio::pollTraining()
{
    bool any = false;
    for (auto& v : library.voices) if (v.kind == "training") any = true;
    stopTrainBtn.setVisible (any);
    if (! any || statusBusy) return;
    statusBusy = true;
    juce::Component::SafePointer<VoiceStudio> sp (this);
    client.trainStatus ([sp] (juce::var s)
    {
        if (sp == nullptr) return;
        sp->statusBusy = false;
        if (! s.isObject()) return;                    // el servidor aun no responde
        const auto name = s["name"].toString();
        const bool running = (bool) s["running"];
        auto* v = sp->library.find (name);
        if (v == nullptr || v->kind != "training")
        {
            // entrenamiento que ya no existe en el servidor (reinicio): la voz sigue valiendo como muestra
            for (auto& x : sp->library.voices)
                if (x.kind == "training" && ! running)
                {
                    x.kind = "sample";
                    sp->library.save();
                    sp->log (T ("El entrenamiento de \"") + x.name + T ("\" se perdi\xc3\xb3 (se cerr\xc3\xb3 el servidor). Queda como voz de muestra."));
                }
            sp->voiceList.repaint();
            return;
        }
        if (running)
        {
            const auto lines = juce::StringArray::fromLines (s["log"].toString());
            sp->hooks.setStatus (T ("Entrenando \"") + v->name + "\": " + juce::String ((int) s["seconds"] / 60) + " min. "
                                 + (lines.isEmpty() ? juce::String() : lines[lines.size() - 1].substring (0, 90)));
            return;
        }
        // termino
        const auto ckpt = s["checkpoint"].toString(), cfg = s["config"].toString();
        if (ckpt.isNotEmpty() && cfg.isNotEmpty())
        {
            v->kind = "trained";
            v->checkpoint = ckpt;
            v->config = cfg;
            sp->library.save();
            sp->voiceList.repaint();
            sp->log (T ("Voz entrenada: ") + v->name);
            sp->hooks.showProblem (T ("Voz lista"), T ("Termin\xc3\xb3 el entrenamiento de \"") + v->name + T ("\". Ya puedes usarla en CONVERTIR."));
        }
        else
        {
            v->kind = "sample";
            sp->library.save();
            sp->voiceList.repaint();
            sp->log (T ("El entrenamiento fall\xc3\xb3. Detalle en %USERPROFILE%\\SongForge\\train_") + v->id + ".log\n" + s["log"].toString());
            sp->hooks.showProblem (T ("Entrenamiento fallido"),
                                   T ("No se cre\xc3\xb3 el modelo. La voz sigue disponible como voz de muestra.\n\n") + s["log"].toString());
        }
        sp->stopTrainBtn.setVisible (false);
        sp->resized();
    });
}

//==============================================================================
void VoiceStudio::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= library.voices.size()) return;
    auto& v = library.voices.getReference (row);
    g.setColour (selected ? juce::Colour (0xff3a3a3a) : (row % 2 ? theme::panel : theme::bg));
    g.fillRect (0, 0, w, h);
    const auto fg = selected ? juce::Colours::white : theme::text;
    g.setColour (fg);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (v.name, 12, 4, w - 60, 22, juce::Justification::centredLeft);
    g.setColour (selected ? juce::Colours::white.withAlpha (0.8f) : theme::muted);
    g.setFont (juce::FontOptions (12.5f));
    const juce::String kind = v.kind == "trained" ? T ("Entrenada (modelo propio)")
                              : v.kind == "training" ? T ("Entrenando...") : T ("Muestra de voz");
    g.drawText (kind, 12, 25, w - 60, 16, juce::Justification::centredLeft);
    if (v.id == library.activeId)
        g.drawText (T ("\xe2\x98\x85"), w - 36, 4, 26, 22, juce::Justification::centred);
}

void VoiceStudio::selectedRowsChanged (int row)
{
    if (row >= 0 && row < library.voices.size())
    {
        library.activeId = library.voices[row].id;
        library.save();
        voiceList.repaint();
    }
}

void VoiceStudio::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    g.setColour (theme::line);
    g.drawVerticalLine (310, 70.0f, (float) getHeight() - 12.0f);
    g.setColour (theme::muted);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("MIS VOCES", 16, 74, 200, 18, juce::Justification::centredLeft);
    g.drawText ("CONVERTIR", 330, 74, 200, 18, juce::Justification::centredLeft);
}

void VoiceStudio::resized()
{
    auto r = getLocalBounds().reduced (14);
    title.setBounds (r.removeFromTop (30));
    hint.setBounds (r.removeFromTop (38));
    r.removeFromTop (22);

    auto left = r.removeFromLeft (284);
    r.removeFromLeft (28);
    deleteBtn.setBounds (left.removeFromBottom (30).reduced (0, 2));
    stopTrainBtn.setBounds (left.removeFromBottom (30).reduced (0, 2));
    trainBtn.setBounds (left.removeFromBottom (32).reduced (0, 2));
    newSampleBtn.setBounds (left.removeFromBottom (32).reduced (0, 2));
    voiceList.setBounds (left.reduced (0, 2));

    srcLabel.setBounds (r.removeFromTop (22));
    srcBox.setBounds (r.removeFromTop (30));
    r.removeFromTop (10);
    pitchLabel.setBounds (r.removeFromTop (22));
    pitchSlider.setBounds (r.removeFromTop (26));
    r.removeFromTop (6);
    qualityLabel.setBounds (r.removeFromTop (22));
    qualitySlider.setBounds (r.removeFromTop (26));
    r.removeFromTop (6);
    singToggle.setBounds (r.removeFromTop (26));
    harmToggle.setBounds (r.removeFromTop (26));
    r.removeFromTop (8);
    convertBtn.setBounds (r.removeFromTop (44));
    r.removeFromTop (10);
    logBox.setBounds (r);
}
