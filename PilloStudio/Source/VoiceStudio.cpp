#include "VoiceStudio.h"
#include "AudioSlicer.h"

static juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }

VoiceStudio::~VoiceStudio()
{
    stopTimer();
    mixWindow = nullptr;
}

bool VoiceStudio::slotsFromRecipe (const juce::File& f, mixlab::Slot* s)
{
    const auto v = juce::JSON::parse (f);
    auto* arr = v["voices"].getArray();
    if (arr == nullptr) return false;
    for (int i = 0; i < 4 && i < arr->size(); ++i) s[i].fromVar (arr->getReference (i));
    return true;
}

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
    for (auto* b : { &newSampleBtn, &trainBtn, &deleteBtn, &stopTrainBtn, &convertBtn, &testBtn, &exportBtn, &importBtn, &addSamplesBtn })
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
    qualitySlider.setRange (10, 100, 5);
    qualitySlider.setValue (50);
    qualitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    qualitySlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 22);
    for (auto* s : { &pitchSlider, &qualitySlider }) { s->setWantsKeyboardFocus (false); addAndMakeVisible (s); }
    singToggle.setToggleState (true, juce::dontSendNotification);
    singToggle.setButtonText (T ("Voz cantada (sigue la melod\xc3\xad" "a)"));
    harmToggle.setButtonText (T ("Crear armon\xc3\xad" "as (+4 y +7 semitonos)"));
    for (auto* b : { &singToggle, &harmToggle }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
    harmToggle.setVisible (false);
    harmToggle.setToggleState (false, juce::dontSendNotification);
    for (auto* b : { &mixBtn, &ttsBtn, &harmBtn, &saveBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
    mixBtn.onClick = [this] { openMixDialog(); };
    ttsBtn.onClick = [this] { openTtsDialog(); };
    harmBtn.onClick = [this] { openHarmonyDialog(); };
    saveBtn.onClick = [this] { saveChanges(); };

    logBox.setMultiLine (true);
    logBox.setReadOnly (true);
    logBox.setScrollbarsShown (true);
    logBox.setColour (juce::TextEditor::backgroundColourId, theme::waveBg);
    logBox.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (logBox);

    newSampleBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Elige una o varias muestras limpias de la voz (sin m\xc3\xbasica)"), juce::File(),
                                                       "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
        {
            const auto res = fc.getResults();
            if (res.isEmpty()) return;
            if (res.size() == 1)
                addSampleVoice (res[0], res[0].getFileNameWithoutExtension());
            else
                addSampleVoiceFiles (res, res[0].getFileNameWithoutExtension());
        });
    };
    addSamplesBtn.onClick = [this]
    {
        const int row = voiceList.getSelectedRow();
        if (row < 0 || row >= library.voices.size() || library.voices[row].kind == "training")
        {
            hooks.showProblem (T ("Muestras"), T ("Elige primero una voz de la lista."));
            return;
        }
        const auto id = library.voices[row].id;
        chooser = std::make_unique<juce::FileChooser> (T ("Elige m\xc3\xa1s muestras de esta voz"), juce::File(), "*.wav;*.mp3;*.flac;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this, id] (const juce::FileChooser& fc)
        {
            auto* v = library.find (id);
            const auto res = fc.getResults();
            if (v == nullptr || res.isEmpty()) return;
            juce::Array<juce::File> all;
            if (juce::File (v->sample).existsAsFile()) all.add (juce::File (v->sample));
            all.addArray (res);
            const auto dest = VoiceLibrary::folder().getChildFile (id).getChildFile ("reference_" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
            if (buildReference (all, dest))
            {
                v->sample = dest.getFullPathName();
                library.save();
                log (T ("Muestras a\xc3\xb1" "adidas a \"") + v->name + T ("\": ahora usa ") + juce::String (all.size()) + " audios de referencia.");
            }
            else
                hooks.showProblem (T ("Muestras"), T ("No pude leer esos audios."));
        });
    };
    testBtn.onClick = [this]
    {
        const int idx = srcBox.getSelectedItemIndex();
        if (idx < 0 || idx >= srcTracks.size())
        {
            hooks.showProblem (T ("Probar voz"), T ("No hay ning\xc3\xban canal con audio."));
            return;
        }
        convertTrack (srcTracks[idx], 10.0);
    };
    exportBtn.onClick = [this] { exportVoice(); };
    importBtn.onClick = [this] { importVoice(); };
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
bool VoiceStudio::convertTrack (int track, double maxSeconds)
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
    if (! engine.saveTrackWav (track, wav, maxSeconds))
    {
        hooks.showProblem (T ("Cambiar voz"), T ("No pude preparar el audio del canal."));
        return false;
    }
    auto* v = library.active();
    if (v->kind == "mix")
    {
        // voz mixta guardada: se convierte con cada voz de la receta y se mezclan con sus ajustes
        mixlab::Slot rs[4];
        if (! slotsFromRecipe (juce::File (v->sample), rs))
        {
            wav.deleteFile();
            hooks.showProblem (T ("Cambiar voz"), T ("No pude leer la receta de esa voz mixta."));
            return false;
        }
        std::array<mixlab::Slot, 4> arr;
        for (int i = 0; i < 4; ++i) arr[(size_t) i] = rs[i];
        log (T ("Convirtiendo \"") + engine.tracks[(size_t) track].name + T ("\" con la voz mixta \"") + v->name + "\"...");
        convertMixRecipe (wav, arr, (maxSeconds > 0.0 ? juce::String ("Prueba") : engine.tracks[(size_t) track].name.substring (0, 12)) + " - " + v->name.substring (0, 12));
        return true;
    }
    const int shift = (int) pitchSlider.getValue();
    std::vector<int> shifts { shift };
    if (harmToggle.getToggleState() && maxSeconds <= 0.0)
    {
        shifts.push_back (shift + 4);
        shifts.push_back (shift + 7);
    }
    const bool f0 = v->kind == "trained" ? v->singing : singToggle.getToggleState();
    converting = true;
    log (T ("Convirtiendo \"") + engine.tracks[(size_t) track].name + T ("\" a la voz \"") + v->name + "\"...");
    runConversion (wav, maxSeconds > 0.0 ? juce::String ("Prueba") : engine.tracks[(size_t) track].name, v->id, shifts, 0, (int) qualitySlider.getValue(), f0);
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
                sp->harmApply.clear();
                tempSrc.deleteFile();
                sp->log ("ERROR: " + err);
                sp->hooks.showProblem (T ("No pude cambiar la voz"), err + T ("\n\nDetalle en: ") + "%USERPROFILE%\\SongForge\\convert.log");
                return;
            }
            juce::String suffix;
            const bool harmMode = ! sp->harmApply.empty();
            if (index > 0 || harmMode)
                suffix = T (" arm ") + juce::String (shifts[index] > 0 ? "+" : "") + juce::String (shifts[index]);
            const auto chName = baseName.substring (0, 12) + " - " + voiceName.substring (0, 12) + suffix;
            const int ch = sp->hooks.addChannel ? sp->hooks.addChannel (chName, out) : -1;
            if (harmMode && ch >= 0 && ch < sp->engine.getNumTracks() && index < sp->harmApply.size())
            {
                auto& tr = sp->engine.tracks[(size_t) ch];
                tr.gainDb = sp->harmApply[index].gainDb;
                tr.pan = sp->harmApply[index].pan;
                if (sp->hooks.syncChannels) sp->hooks.syncChannels();
            }
            sp->log (ch >= 0 ? T ("Listo: canal \"") + chName + "\"" : T ("Convertido, pero no pude crear el canal. Archivo: ") + out.getFullPathName());
            sp->refreshTracks();
            if (index + 1 < shifts.size())
                sp->runConversion (tempSrc, baseName, voiceId, shifts, index + 1, steps, f0);
            else
            {
                sp->converting = false;
                sp->harmApply.clear();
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
    aw->addComboBox ("where", juce::StringArray (T ("En mi PC (tarjeta gr\xc3\xa1" "fica)"), T ("En la nube (Modal, m\xc3\xa1s r\xc3\xa1pido)")), T ("D\xc3\xb3nde entrenar:"));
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
        sp->trainCloud = aw->getComboBoxComponent ("where")->getSelectedItemIndex() == 1;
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
                    sp->log (sp->trainCloud ? T ("Entrenando en la nube... (sube los audios, entrena y descarga el modelo). Puedes seguir usando Pillo Studio.")
                                            : T ("Entrenando... puedes seguir usando Pillo Studio. Te aviso al terminar."));
                    sp->stopTrainBtn.setVisible (true);
                    sp->resized();
                }, sp->trainCloud);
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
            sp->trainFrac = (double) s["progress"];
            sp->trainStep = (int) s["step"];
            sp->trainSteps = (int) s["steps"];
            const juce::String pct = sp->trainFrac >= 0.0
                ? juce::String (juce::roundToInt (sp->trainFrac * 100.0)) + "% (" + juce::String (sp->trainStep) + "/" + juce::String (sp->trainSteps) + ") - "
                : juce::String();
            sp->hooks.setStatus (T ("Entrenando \"") + v->name + "\": " + pct + juce::String ((int) s["seconds"] / 60) + " min. "
                                 + (lines.isEmpty() ? juce::String() : lines[lines.size() - 1].substring (0, 90)));
            sp->voiceList.repaint();
            return;
        }
        sp->trainFrac = -1.0;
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
// Varias muestras -> una sola referencia; exportar / importar voces
bool VoiceStudio::buildReference (const juce::Array<juce::File>& files, const juce::File& dest)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    const double outRate = 44100.0;
    const double totalCap = 28.0;
    const double per = juce::jmax (4.0, totalCap / juce::jmax (1, files.size()));
    std::vector<float> out;
    for (auto& f : files)
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->sampleRate <= 0.0 || r->lengthInSamples < 2000) continue;
        const int n = (int) std::min<long long> ((long long) r->lengthInSamples, (long long) (per * r->sampleRate));
        juce::AudioBuffer<float> b ((int) juce::jmax (1u, r->numChannels), n);
        r->read (&b, 0, n, 0, true, true);
        std::vector<float> mono ((size_t) n, 0.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i) mono[(size_t) i] += b.getSample (ch, i) / (float) b.getNumChannels();
        const double ratio = r->sampleRate / outRate;
        const int outN = (int) (n / ratio);
        std::vector<float> res ((size_t) juce::jmax (1, outN), 0.0f);
        juce::LagrangeInterpolator li;
        li.process (ratio, mono.data(), res.data(), outN);
        out.insert (out.end(), res.begin(), res.end());
        out.insert (out.end(), (size_t) (0.15 * outRate), 0.0f);
    }
    if (out.size() < 4000)
        return false;
    dest.getParentDirectory().createDirectory();
    dest.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (dest), outRate, 1, 16, {}, 0));
    if (w == nullptr) return false;
    const float* chans[1] = { out.data() };
    return w->writeFromFloatArrays (chans, 1, (int) out.size());
}

void VoiceStudio::addSampleVoiceFiles (const juce::Array<juce::File>& files, const juce::String& name)
{
    auto& v = library.add (name.substring (0, 30), "sample");
    const auto id = v.id;
    const auto dest = VoiceLibrary::folder().getChildFile (id).getChildFile ("reference.wav");
    if (! buildReference (files, dest))
    {
        library.remove (id);
        voiceList.updateContent();
        hooks.showProblem (T ("Voz con muestras"), T ("No pude leer esos audios."));
        return;
    }
    library.find (id)->sample = dest.getFullPathName();
    library.activeId = id;
    library.save();
    voiceList.updateContent();
    voiceList.selectRow (library.voices.size() - 1);
    log (T ("Voz creada con ") + juce::String (files.size()) + T (" muestras: ") + name);
    hooks.setStatus (T ("Voz creada: ") + name);
}

void VoiceStudio::exportVoice()
{
    const int row = voiceList.getSelectedRow();
    if (row < 0 || row >= library.voices.size() || library.voices[row].kind == "training")
    {
        hooks.showProblem (T ("Exportar voz"), T ("Elige una voz lista (no una que se est\xc3\xa1 entrenando)."));
        return;
    }
    const auto v = library.voices[row];
    const auto safe = juce::File::createLegalFileName (v.name);
    chooser = std::make_unique<juce::FileChooser> (T ("Guardar la voz como..."),
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (safe + ".pillovoz"),
                                                   "*.pillovoz");
    juce::Component::SafePointer<VoiceStudio> sp (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [sp, v] (const juce::FileChooser& fc)
    {
        if (sp == nullptr || fc.getResult() == juce::File()) return;
        const auto dest = fc.getResult().withFileExtension ("pillovoz");
        sp->log (T ("Exportando \"") + v.name + T ("\"... (puede tardar si el modelo es grande)"));
        juce::Thread::launch ([sp, v, dest]
        {
            auto* mo = new juce::DynamicObject();
            mo->setProperty ("name", v.name);
            mo->setProperty ("kind", v.kind);
            mo->setProperty ("singing", v.singing);
            auto* fo = new juce::DynamicObject();
            struct Item { const char* key; juce::String path; const char* prefix; };
            const Item items[] = { { "sample", v.sample, "sample_" }, { "checkpoint", v.checkpoint, "ckpt_" }, { "config", v.config, "cfg_" } };
            for (auto& it : items)
                if (juce::File (it.path).existsAsFile())
                    fo->setProperty (it.key, juce::String (it.prefix) + juce::File (it.path).getFileName());
            mo->setProperty ("files", juce::var (fo));
            const auto manifest = juce::File::createTempFile ("json");
            manifest.replaceWithText (juce::JSON::toString (juce::var (mo)));

            juce::ZipFile::Builder builder;
            builder.addFile (manifest, 5, "voice.json");
            for (auto& it : items)
                if (juce::File (it.path).existsAsFile())
                    builder.addFile (juce::File (it.path), 1, juce::String (it.prefix) + juce::File (it.path).getFileName());
            dest.deleteFile();
            bool ok = false;
            {
                juce::FileOutputStream out (dest);
                ok = out.openedOk() && builder.writeToStream (out, nullptr);
            }
            manifest.deleteFile();
            juce::MessageManager::callAsync ([sp, ok, dest]
            {
                if (sp == nullptr) return;
                if (ok) sp->log (T ("Voz exportada: ") + dest.getFullPathName());
                else sp->hooks.showProblem (T ("Exportar voz"), T ("No pude guardar el archivo."));
            });
        });
    });
}

void VoiceStudio::importVoice()
{
    chooser = std::make_unique<juce::FileChooser> (T ("Elige un archivo de voz (.pillovoz)"), juce::File(), "*.pillovoz");
    juce::Component::SafePointer<VoiceStudio> sp (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [sp] (const juce::FileChooser& fc)
    {
        if (sp == nullptr || fc.getResult() == juce::File()) return;
        const auto file = fc.getResult();
        juce::ZipFile zf (file);
        const int mi = zf.getIndexOfFileName ("voice.json");
        std::unique_ptr<juce::InputStream> ms (mi >= 0 ? zf.createStreamForEntry (mi) : nullptr);
        const auto manifest = ms != nullptr ? juce::JSON::parse (ms->readEntireStreamAsString()) : juce::var();
        if (! manifest.isObject())
        {
            sp->hooks.showProblem (T ("Importar voz"), T ("Ese archivo no es una voz de Pillo Studio."));
            return;
        }
        const auto name = manifest["name"].toString().isNotEmpty() ? manifest["name"].toString() : file.getFileNameWithoutExtension();
        const auto kind = manifest["kind"].toString() == "trained" ? juce::String ("trained") : juce::String ("sample");
        auto& nv = sp->library.add (name.substring (0, 30), "training");     // "training" hasta terminar de copiar
        const auto id = nv.id;
        nv.singing = (bool) manifest.getProperty ("singing", true);
        sp->library.save();
        sp->voiceList.updateContent();
        sp->log (T ("Importando \"") + name + T ("\"..."));
        const auto fnames = manifest["files"];
        const auto dir = VoiceLibrary::folder().getChildFile (id);
        juce::Thread::launch ([sp, file, dir, id, kind, fnames]
        {
            dir.createDirectory();
            juce::ZipFile z (file);
            const auto res = z.uncompressTo (dir, true);
            juce::MessageManager::callAsync ([sp, res, dir, id, kind, fnames]
            {
                if (sp == nullptr) return;
                auto* v = sp->library.find (id);
                if (v == nullptr) return;
                if (res.failed())
                {
                    sp->library.remove (id);
                    sp->voiceList.updateContent();
                    sp->hooks.showProblem (T ("Importar voz"), T ("No pude abrir el archivo."));
                    return;
                }
                auto pathOf = [&] (const char* key) -> juce::String
                {
                    const auto n = fnames[key].toString();
                    return n.isNotEmpty() && dir.getChildFile (n).existsAsFile() ? dir.getChildFile (n).getFullPathName() : juce::String();
                };
                v->sample = pathOf ("sample");
                v->checkpoint = pathOf ("checkpoint");
                v->config = pathOf ("config");
                v->kind = (kind == "trained" && v->checkpoint.isNotEmpty() && v->config.isNotEmpty()) ? "trained" : "sample";
                sp->library.activeId = id;
                sp->library.save();
                sp->voiceList.updateContent();
                sp->voiceList.repaint();
                sp->log (T ("Voz importada: ") + v->name);
                sp->hooks.setStatus (T ("Voz importada: ") + v->name);
            });
        });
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
                              : v.kind == "training" ? (trainFrac >= 0.0 ? T ("Entrenando... ") + juce::String (juce::roundToInt (trainFrac * 100.0)) + "%" : T ("Entrenando..."))
                              : T ("Muestra de voz");
    g.drawText (kind, 12, 25, w - 60, 16, juce::Justification::centredLeft);
    if (v.kind == "training" && trainFrac >= 0.0)
    {
        g.setColour (selected ? juce::Colours::white.withAlpha (0.35f) : theme::line);
        g.fillRect (12, h - 6, w - 24, 3);
        g.setColour (selected ? juce::Colours::white : theme::strong);
        g.fillRect (12, h - 6, juce::roundToInt ((w - 24) * trainFrac), 3);
    }
    if (v.id == library.activeId)
        g.drawText (T ("\xe2\x98\x85"), w - 36, 4, 26, 22, juce::Justification::centred);
}

void VoiceStudio::selectedRowsChanged (int row)
{
    if (row >= 0 && row < library.voices.size())
    {
        library.activeId = library.voices[row].id;
        library.save();
        pitchSlider.setValue (library.voices[row].pitch, juce::dontSendNotification);
        qualitySlider.setValue (library.voices[row].quality, juce::dontSendNotification);
        singToggle.setToggleState (library.voices[row].singing, juce::dontSendNotification);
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
    {
        auto rowE = left.removeFromBottom (30).reduced (0, 2);
        exportBtn.setBounds (rowE.removeFromLeft (rowE.getWidth() / 2).reduced (0, 0).withTrimmedRight (2));
        importBtn.setBounds (rowE.withTrimmedLeft (2));
    }
    addSamplesBtn.setBounds (left.removeFromBottom (30).reduced (0, 2));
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
    r.removeFromTop (8);
    convertBtn.setBounds (r.removeFromTop (44));
    r.removeFromTop (6);
    {
        auto row = r.removeFromTop (30);
        testBtn.setBounds (row.removeFromLeft (row.getWidth() / 2).withTrimmedRight (3));
        saveBtn.setBounds (row.withTrimmedLeft (3));
    }
    r.removeFromTop (6);
    {
        auto row = r.removeFromTop (30);
        const int w = row.getWidth() / 3;
        mixBtn.setBounds (row.removeFromLeft (w).withTrimmedRight (3));
        ttsBtn.setBounds (row.removeFromLeft (w).withTrimmedRight (3));
        harmBtn.setBounds (row);
    }
    r.removeFromTop (10);
    logBox.setBounds (r);
}
