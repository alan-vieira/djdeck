/*
  ==============================================================================
    Main.cpp - Ponto de entrada da aplicação DJ
  ==============================================================================
*/

#include <juce_core/juce_core.h>

#include <climits>

#include "MainComponent.h"

#if defined(_WIN32)
 #include <windows.h>
#endif

struct ProjectInfo
{
    static const char* const projectName;
    static const char* const companyName;
    static const char* const versionString;
    static const int         versionNumber;
};

inline const char* const ProjectInfo::projectName = "djdeck";
inline const char* const ProjectInfo::companyName = "DJ App";
inline const char* const ProjectInfo::versionString = "0.9.0";
inline const int ProjectInfo::versionNumber = 900;

//==============================================================================
class DJApplication : public juce::JUCEApplication
{
public:
    DJApplication() {}

    const juce::String getApplicationName() override       { return ProjectInfo::projectName; }
    const juce::String getApplicationVersion() override    { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override             { return true; }

    void initialise(const juce::String& commandLine) override
    {
        juce::ignoreUnused(commandLine);

        try
        {
            mainWindow.reset(new MainWindow(getApplicationName()));
        }
        catch (const std::exception& e)
        {
#if defined(_WIN32)
            // MessageBoxA interpretaria os bytes UTF-8 pela codepage ANSI do
            // sistema. Usamos a versao W com juce::String -> UTF-16.
            const auto titulo = juce::String::fromUTF8 (u8"djdeck — erro ao iniciar");
            const auto mensagem = juce::String::fromUTF8 (e.what());
            ::MessageBoxW (nullptr, mensagem.toWideCharPointer(), titulo.toWideCharPointer(),
                           MB_ICONERROR | MB_OK);
#else
            juce::ignoreUnused(e);
#endif
        }
        catch (...)
        {
#if defined(_WIN32)
            const auto titulo = juce::String::fromUTF8 (u8"djdeck — erro ao iniciar");
            const auto mensagem = juce::String::fromUTF8 (u8"Erro desconhecido ao iniciar o djdeck");
            ::MessageBoxW (nullptr, mensagem.toWideCharPointer(), titulo.toWideCharPointer(),
                           MB_ICONERROR | MB_OK);
#else
#endif
        }
    }

    void shutdown() override
    {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted(const juce::String& commandLine) override
    {
        juce::ignoreUnused(commandLine);
    }

    //==============================================================================
    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow(juce::String name)
            : DocumentWindow(name,
                             juce::Desktop::getInstance().getDefaultLookAndFeel()
                                 .findColour(juce::ResizableWindow::backgroundColourId),
                             DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            setContentOwned(new MainComponent(), true);

#if JUCE_IOS || JUCE_ANDROID
            setFullScreen (true);
#else
            setResizable (true, true);
            // Piso do layout desktop (decisao 2026-12-22, sandbox
            // flexbox_juce / HANDOFF sec. 4): a janela nao desce de
            // 1024x640 - abaixo disso os decks (W-94)/2 deixam de valer.
            // INT_MAX (nao numeric_limits::max): windows.h define a macro
            // max, que partia o C2589 em 'std::numeric_limits<int>::max()'.
            setResizeLimits (1024, 640, INT_MAX, INT_MAX);
            centreWithSize (getWidth(), getHeight());
#endif

            setVisible (true);
        }

        void closeButtonPressed() override
        {
            JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

//==============================================================================
START_JUCE_APPLICATION (DJApplication)
