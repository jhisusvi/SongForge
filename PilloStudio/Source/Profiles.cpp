// Perfiles de artista: guardan la voz activa, las armonias, la cadena de efectos y la mezcla de un canal,
// para que el artista (por ejemplo Yeli Rouge) suene siempre igual en cada cancion nueva.
#include "MainComponent.h"

namespace
{
juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

juce::File artistsDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("SongForge").getChildFile ("artists");
    d.createDirectory();
    return d;
}
juce::File profileFile (const juce::String& name)
{
    return artistsDir().getChildFile (juce::File::createLegalFileName (name) + ".json");
}
juce::File activeFile() { return artistsDir().getChildFile ("active.txt"); }
juce::File photoFile (const juce::String& name) { return artistsDir().getChildFile (juce::File::createLegalFileName (name) + ".photo"); }
juce::Image loadPhoto (const juce::String& name, int size)
{
    auto img = juce::ImageFileFormat::loadFrom (photoFile (name));
    if (! img.isValid()) return {};
    const int s = juce::jmin (img.getWidth(), img.getHeight());       // recorte cuadrado centrado
    return img.getClippedImage ({ (img.getWidth() - s) / 2, (img.getHeight() - s) / 2, s, s })
              .rescaled (size, size, juce::Graphics::highResamplingQuality);
}
}

juce::StringArray MainComponent::listProfiles() const
{
    juce::StringArray out;
    for (auto& f : artistsDir().findChildFiles (juce::File::findFiles, false, "*.json"))
    {
        const auto n = juce::JSON::parse (f)["name"].toString();
        out.add (n.isNotEmpty() ? n : f.getFileNameWithoutExtension());
    }
    out.sort (true);
    return out;
}

bool MainComponent::saveProfile (const juce::String& name, int track)
{
    if (name.trim().isEmpty()) return false;
    auto* root = new juce::DynamicObject();
    root->setProperty ("name", name.trim());

    auto* vs = ensureVoiceStudio();
    if (auto* v = vs->library.active())
    {
        root->setProperty ("voiceId", v->id);
        root->setProperty ("voiceName", v->name);
    }

    juce::Array<juce::var> harm;
    for (auto& h : VoiceStudio::loadHarmony())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("on", h.on);          o->setProperty ("semis", h.semis);
        o->setProperty ("gain", h.gainDb);    o->setProperty ("pan", h.pan);
        o->setProperty ("delay", h.delayMs);  o->setProperty ("detune", h.detuneCents);
        harm.add (juce::var (o));
    }
    root->setProperty ("harmonies", harm);

    if (track >= 0 && track < engine.getNumTracks())
    {
        auto& t = engine.tracks[(size_t) track];
        auto* mix = new juce::DynamicObject();
        mix->setProperty ("gain", t.gainDb.load());  mix->setProperty ("pan", t.pan.load());
        mix->setProperty ("reverb", t.reverb.load()); mix->setProperty ("hpf", t.hpfOn.load());
        mix->setProperty ("comp", t.comp.load());
        root->setProperty ("mix", juce::var (mix));

        juce::Array<juce::var> fx;
        for (int s = 0; s < Track::maxInserts; ++s)
            if (auto* p = engine.getInsert (track, s))
            {
                auto* fo = new juce::DynamicObject();
                if (auto xml = p->getPluginDescription().createXml())
                    fo->setProperty ("desc", xml->toString());
                juce::MemoryBlock mb;
                p->getStateInformation (mb);
                fo->setProperty ("state", mb.toBase64Encoding());
                fo->setProperty ("slot", s);
                fo->setProperty ("bypass", t.insertBypass[s].load());
                fx.add (juce::var (fo));
            }
        root->setProperty ("inserts", fx);
    }
    const bool ok = profileFile (name.trim()).replaceWithText (juce::JSON::toString (juce::var (root)));
    if (ok) activeFile().replaceWithText (name.trim());
    return ok;
}

bool MainComponent::applyProfile (const juce::String& name, int track, bool voiceOnly)
{
    const auto root = juce::JSON::parse (profileFile (name));
    if (! root.isObject()) return false;

    auto* vs = ensureVoiceStudio();
    juce::String msg;
    const auto vid = root["voiceId"].toString();
    if (vid.isNotEmpty())
    {
        if (vs->library.find (vid) != nullptr) { vs->library.activeId = vid; vs->library.save(); msg << U ("voz \"") << root["voiceName"].toString() << "\"";}
        else msg << U ("(la voz del perfil ya no existe en la biblioteca)");
        vs->repaint();
    }
    if (auto* arr = root["harmonies"].getArray())
    {
        std::vector<VoiceStudio::HarmSetting> hs (4);
        for (int i = 0; i < juce::jmin (4, arr->size()); ++i)
        {
            auto& o = arr->getReference (i);
            hs[(size_t) i] = { (bool) o.getProperty ("on", false), (int) o.getProperty ("semis", 0), (float) (double) o.getProperty ("gain", -4.0),
                               (float) (double) o.getProperty ("pan", 0.0), (int) o.getProperty ("delay", 0), (int) o.getProperty ("detune", 0) };
        }
        VoiceStudio::saveHarmony (hs);
        msg << U (", armon\xc3\xad" "as");
    }
    activeFile().replaceWithText (name);

    if (! voiceOnly && track >= 0 && track < engine.getNumTracks())
    {
        auto& t = engine.tracks[(size_t) track];
        const auto mix = root["mix"];
        if (mix.isObject())
        {
            t.gainDb = (float) (double) mix.getProperty ("gain", 0.0);
            t.pan = (float) (double) mix.getProperty ("pan", 0.0);
            t.reverb = (float) (double) mix.getProperty ("reverb", 0.0);
            t.hpfOn = (bool) mix.getProperty ("hpf", false);
            t.comp = (float) (double) mix.getProperty ("comp", 0.0);
            msg << U (", mezcla");
        }
        if (auto* fx = root["inserts"].getArray())
        {
            for (int s = 0; s < Track::maxInserts; ++s) engine.removeInsert (track, s);
            int n = 0;
            for (auto& fv : *fx)
            {
                juce::PluginDescription d;
                if (auto xml = juce::XmlDocument::parse (fv.getProperty ("desc", {}).toString()))
                    if (d.loadFromXml (*xml))
                    {
                        juce::MemoryBlock mb;
                        mb.fromBase64Encoding (fv.getProperty ("state", {}).toString());
                        const int slot = juce::jlimit (0, Track::maxInserts - 1, (int) fv.getProperty ("slot", 0));
                        if (engine.setInsert (track, slot, d, &mb).isEmpty())
                        {
                            t.insertBypass[slot] = (bool) fv.getProperty ("bypass", false);
                            ++n;
                        }
                    }
            }
            msg << U (", cadena de efectos (") << n << ")";
        }
        syncAll();
    }
    setStatus (U ("Perfil \"") + name + U ("\" aplicado: ") + msg.trimCharactersAtStart (", ") + ".");
    updateProfileButton();
    return true;
}

juce::String MainComponent::activeProfileName() const { return activeFile().loadFileAsString().trim(); }

void MainComponent::updateProfileButton()
{
    const auto a = activeFile().loadFileAsString().trim();
    profileBtn.setButtonText (a.isEmpty() ? U ("Perfiles") : U ("Perfil: ") + a);
    const auto img = a.isEmpty() ? juce::Image() : loadPhoto (a, 48);
    profilePic.setImage (img);
    const bool show = img.isValid();
    if (show != profilePic.isVisible()) { profilePic.setVisible (show); resized(); }
}

void MainComponent::showProfileMenu()
{
    int track = selTrack >= 0 ? selTrack : lastEdited;
    const auto names = listProfiles();
    const auto active = activeFile().loadFileAsString().trim();

    juce::PopupMenu m;
    m.addSectionHeader (U ("Perfiles de artista"));
    m.addItem (1, U ("Crear perfil nuevo con la voz activa y el canal seleccionado..."));
    if (active.isNotEmpty())
        m.addItem (2, U ("Actualizar \"") + active + U ("\" con lo que tengo ahora"), track >= 0);
    m.addSeparator();
    for (int i = 0; i < names.size(); ++i)
    {
        juce::PopupMenu sub;
        sub.addItem (100 + i * 10, U ("Aplicar al canal seleccionado (voz + mezcla + efectos)"), track >= 0);
        sub.addItem (101 + i * 10, U ("Usar solo la voz y las armon\xc3\xad" "as"));
        sub.addItem (103 + i * 10, U ("Poner o cambiar la foto del artista..."));
        sub.addItem (102 + i * 10, U ("Borrar perfil"));
        std::unique_ptr<juce::Drawable> icon;
        const auto ph = loadPhoto (names[i], 24);
        if (ph.isValid()) { auto di = std::make_unique<juce::DrawableImage>(); di->setImage (ph); icon = std::move (di); }
        m.addSubMenu (names[i] + (names[i] == active ? U ("  (activo)") : juce::String()), sub, true, std::move (icon));
    }
    if (names.isEmpty()) m.addItem (3, U ("(aun no hay perfiles)"), false);

    juce::Component::SafePointer<MainComponent> sp (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&profileBtn), [sp, names, active, track] (int r)
    {
        if (sp == nullptr || r == 0) return;
        if (r == 1)
        {
            auto* aw = new juce::AlertWindow (U ("Nuevo perfil de artista"),
                U ("Guarda la voz activa, las armon\xc3\xad" "as y, del canal seleccionado, la mezcla y la cadena de efectos."),
                juce::MessageBoxIconType::NoIcon);
            aw->addTextEditor ("name", {}, "Nombre del artista");
            aw->addButton ("Guardar", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, track] (int res)
            {
                const auto nm = aw->getTextEditorContents ("name").trim();
                if (res == 1 && sp != nullptr && nm.isNotEmpty())
                {
                    const bool ok = sp->saveProfile (nm, track);
                    sp->setStatus (ok ? U ("Perfil \"") + nm + U ("\" guardado: voz, armon\xc3\xad" "as") + (track >= 0 ? U (", mezcla y efectos del canal.") : juce::String ("."))
                                      : U ("No pude guardar el perfil."));
                    sp->updateProfileButton();
                }
            }), true);
            return;
        }
        if (r == 2) { sp->saveProfile (active, track); sp->setStatus (U ("Perfil \"") + active + U ("\" actualizado.")); return; }
        if (r >= 100)
        {
            const int i = (r - 100) / 10, act = (r - 100) % 10;
            if (i < 0 || i >= names.size()) return;
            if (act == 0) sp->applyProfile (names[i], track, false);
            else if (act == 1) sp->applyProfile (names[i], track, true);
            else if (act == 3)
            {
                const auto nm = names[i];
                sp->chooser = std::make_unique<juce::FileChooser> (U ("Foto del artista"), juce::File::getSpecialLocation (juce::File::userPicturesDirectory), "*.png;*.jpg;*.jpeg;*.bmp;*.gif");
                sp->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp, nm] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (sp == nullptr || f == juce::File()) return;
                    if (! juce::ImageFileFormat::loadFrom (f).isValid()) { sp->setStatus (U ("Ese archivo no es una imagen.")); return; }
                    f.copyFileTo (photoFile (nm));
                    sp->updateProfileButton();
                    sp->setStatus (U ("Foto guardada en el perfil \"") + nm + "\".");
                });
            }
            else
            {
                profileFile (names[i]).deleteFile();
                photoFile (names[i]).deleteFile();
                if (active == names[i]) activeFile().deleteFile();
                sp->updateProfileButton();
                sp->setStatus (U ("Perfil borrado."));
            }
        }
    });
}
