/*
  ==============================================================================
    Main.cpp - Ponto de entrada da aplicação DJ
  ==============================================================================
*/

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

#include <climits>

#include "MainComponent.h"

//==============================================================================
// Modo snapshot off-screen (portado do sandbox flexbox_juce/Source/Main.cpp):
//   djdeck.exe --snapshot <caminho.png> [--snapshot-size WxH]
// Renderiza o MainComponent sem janela para um PNG — verificacao visual
// deterministica contra os mockups (gate de regressao visual futuro). Nota:
// o construtor do MainComponent abre a base de dados da biblioteca (leitura/
// escrita); o audio NAO e' inicializado (initialiseAudio=false).
namespace
{
juce::String snapshotTargetFrom (const juce::String& commandLine)
{
    const auto args = juce::StringArray::fromTokens (commandLine, " ", "\"");
    for (int i = 0; i < args.size(); ++i)
        if (args[i] == "--snapshot" && i + 1 < args.size())
            return args[i + 1];
    return {};
}

juce::Point<int> snapshotSizeFrom (const juce::String& commandLine)
{
    // Design 1440x900 (layout desktop); sobreponha para verificar a
    // responsividade a olho (o FlexBox adapta-se; os decks encolhem/crescem).
    juce::Point<int> size { 1440, 900 };
    const auto args = juce::StringArray::fromTokens (commandLine, " ", "\"");
    for (int i = 0; i < args.size(); ++i)
        if (args[i] == "--snapshot-size" && i + 1 < args.size())
        {
            const auto wh = juce::StringArray::fromTokens (args[i + 1], "x", "");
            if (wh.size() == 2)
            {
                size.x = wh[0].getIntValue();
                size.y = wh[1].getIntValue();
            }
        }
    return size;
}

void renderSnapshot (const juce::String& path, int width, int height)
{
    MainComponent content (false);   // sem device de audio no render off-screen
    content.setSize (width, height);

    juce::Image image (juce::Image::ARGB, width, height, true);
    {
        juce::Graphics g (image);
        content.paintEntireComponent (g, true);
    }

    // Chaves (nao parenteses): `FileOutputStream file (File(path))` cai no
    // most vexing parse — o compilador le uma DECLARACAO de funcao.
    {
        juce::FileOutputStream file { juce::File (path) };
        juce::PNGImageFormat pngFormat;
        pngFormat.writeImageToStream (image, file);
    }   // o FileOutputStream fecha no destructor

    // OutputStream nao expoe isOpen(): o resultado e' verificado pelo
    // ficheiro (existe + nao vazio) depois de o fechar.
    const auto outFile = juce::File (path);
    const bool ok = outFile.existsAsFile() && outFile.getSize() > 0;
    juce::Logger::writeToLog (ok ? ("snapshot gravado: " + path)
                                 : ("snapshot FALHOU: " + path));
}
} // namespace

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
inline const char* const ProjectInfo::versionString = "0.10.0";
inline const int ProjectInfo::versionNumber = 1000;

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
        // Modo snapshot: render off-screen e sai (sem janela).
        const auto target = snapshotTargetFrom (commandLine);
        if (target.isNotEmpty())
        {
            const auto size = snapshotSizeFrom (commandLine);
            renderSnapshot (target, size.x, size.y);
            quit();
            return;
        }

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
            setResizable (true, false);   // bordas em todos os lados (sandbox)
            // Piso do layout desktop (decisao 2026-12-22, sandbox
            // flexbox_juce / HANDOFF sec. 4): a janela nao desce de
            // 1024x640 - abaixo disso os decks (W-94)/2 deixam de valer.
            // INT_MAX (nao numeric_limits::max): windows.h define a macro
            // max, que partia o C2589 em 'std::numeric_limits<int>::max()'.
            setResizeLimits (1024, 640, INT_MAX, INT_MAX);

            // Auto-ajuste ao ecran (portado de flexbox_juce/Source/Main.cpp):
            // o design 1440x900 pode ser MAIOR que o ecran do notebook; o
            // userBounds exclui a taskbar e limita o tamanho inicial. O
            // layout e' responsivo: os decks encolhem para (W-94)/2.
            int launchW = 1440;
            int launchH = 900;
            int usableW = INT_MAX;
            int usableH = INT_MAX;
            if (const auto* const primary =
                    juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                usableW = static_cast<int> (primary->userBounds.getWidth());
                usableH = static_cast<int> (primary->userBounds.getHeight());
                launchW = juce::jmin (launchW, usableW);
                launchH = juce::jmin (launchH, usableH);
            }
            setSize (launchW, launchH);

            // O design mede a AREA DE CONTEUDO; em Win32 os limites da
            // janela incluem title bar e bordas. Depois de apresentada, meco
            // a decoracao e compenso para o conteudo ficar em launchW x
            // launchH (limitado a area util para a janela caber no ecran).
            juce::MessageManager::callAsync ([this, launchW, launchH, usableW, usableH]
            {
                auto* const content = getContentComponent();
                if (content == nullptr)
                    return;
                const int frameW = getWidth() - content->getWidth();
                const int frameH = getHeight() - content->getHeight();
                if (frameW > 0 && frameW < 100 && frameH > 0 && frameH < 200)
                    setSize (juce::jmin (launchW + frameW, usableW),
                             juce::jmin (launchH + frameH, usableH));
            });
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
