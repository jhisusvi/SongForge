#include <juce_gui_extra/juce_gui_extra.h>
#include "MainComponent.h"
#include "Theme.h"
#include "Updater.h"
#include "BinaryData.h"
#if JUCE_WINDOWS
 #include <shlobj.h>
#endif

class PilloStudioApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Pillo Studio"; }
    const juce::String getApplicationVersion() override { return PILLO_VERSION; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        window = std::make_unique<MainWindow> (getApplicationName());
        registerFileType();
        openFromCommandLine (getCommandLineParameterArray());
    }
    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        openFromCommandLine (juce::StringArray::fromTokens (commandLine, true));
        if (window != nullptr)
            window->toFront (true);
    }
    void shutdown() override
    {
        window = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    void systemRequestedQuit() override { quit(); }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name)
            : DocumentWindow (name, juce::Colours::white, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            main = new MainComponent();
            setContentOwned (main, true);
            setResizable (true, true);
            setResizeLimits (1100, 640, 2600, 1500);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainComponent* main = nullptr;
    };

private:
    // Doble clic en un .pillo (o "Abrir con"): abre ese proyecto
    void openFromCommandLine (const juce::StringArray& args)
    {
        juce::StringArray files;
        for (auto a : args)
        {
            a = a.unquoted();
            if (a.endsWithIgnoreCase (".pillo") && juce::File (a).existsAsFile())
                files.add (a);
        }
        if (! files.isEmpty() && window != nullptr && window->main != nullptr)
            window->main->openPaths (files);
    }

    // Asocia los archivos .pillo con Pillo Studio y su icono (solo el usuario actual, sin permisos de administrador)
    void registerFileType()
    {
       #if JUCE_WINDOWS
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        const auto iconFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                  .getChildFile ("PilloStudio").getChildFile ("pillo_file.ico");
        if (! iconFile.existsAsFile() || iconFile.getSize() != (juce::int64) BinaryData::pillo_file_icoSize)
        {
            iconFile.getParentDirectory().createDirectory();
            iconFile.replaceWithData (BinaryData::pillo_file_ico, (size_t) BinaryData::pillo_file_icoSize);
        }

        const juce::String base = "HKEY_CURRENT_USER\\Software\\Classes\\";
        const juce::String command = "\"" + exe + "\" \"%1\"";
        const juce::String icon = iconFile.getFullPathName();
        bool changed = false;
        auto setIfDifferent = [&changed] (const juce::String& path, const juce::String& value)
        {
            if (juce::WindowsRegistry::getValue (path) != value)
            {
                juce::WindowsRegistry::setValue (path, value);
                changed = true;
            }
        };
        setIfDifferent (base + ".pillo\\", "PilloStudio.Project");
        setIfDifferent (base + "PilloStudio.Project\\", "Proyecto de Pillo Studio");
        setIfDifferent (base + "PilloStudio.Project\\DefaultIcon\\", icon);
        setIfDifferent (base + "PilloStudio.Project\\shell\\open\\command\\", command);
        if (changed)
            SHChangeNotify (SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
       #endif
    }

    GreyLookAndFeel lnf;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (PilloStudioApp)
