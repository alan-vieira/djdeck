#include "KeyModelSession.h"

#include "FileHash.h"
#include "ort_bridge.h"

#include <juce_core/juce_core.h>

#include <cstring>
#include <memory>

//==============================================================================
namespace
{
constexpr char modelFileName[] = "openkeyscan3.onnx";
constexpr char manifestFileName[] = "openkeyscan3_manifest.json";
constexpr char expectedInputName[] = "cqt";
constexpr char expectedOutputName[] = "logits";

// Flag de teste: quando falso, a sessao recusa-se a carregar o modelo, de modo
// que o caminho "sem modelo ONNX" possa ser exercitado de forma deterministica
// (o .onnx e copiado ao lado do executavel pelo POST_BUILD do CMake).
std::atomic<bool> modelEnabledForTest { true };

// Softmax numericamente estavel sobre um vetor de logitos.
void softmax (const float* logits, int n, float* probabilities)
{
    float maxLogit = logits[0];
    for (int i = 1; i < n; ++i)
        if (logits[i] > maxLogit)
            maxLogit = logits[i];

    double sum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        probabilities[i] = (float) std::exp ((double) logits[i] - (double) maxLogit);
        sum += probabilities[i];
    }

    if (sum > 0.0)
    {
        double invSum = 1.0 / sum;
        for (int i = 0; i < n; ++i)
            probabilities[i] = (float) (probabilities[i] * invSum);
    }
    else
    {
        const float uniform = 1.0f / static_cast<float> (n);
        for (int i = 0; i < n; ++i)
            probabilities[i] = uniform;
    }
}

juce::File locateModelFile()
{
    // O modelo e copiado ao lado do executavel pelo POST_BUILD do CMake.
    //
    // D6 (plano de correcoes 2026-12-28, Onda 3): procurado APENAS ai. O
    // fallback para o diretorio de trabalho atual foi removido — o CWD e do
    // processo, nao uma raiz de instalacao fixa; uma instalacao incompleta
    // nao pode passar a carregar um modelo de um diretorio nao confiavel so
    // porque o processo foi lancado de la. Ausente, loadModel reporta o erro
    // claro e a deteccao de tom ONNX fica desactivada (o resto da analise
    // segue com o fallback).
    auto exeDir = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                      .getParentDirectory();
    auto candidate = exeDir.getChildFile (modelFileName);
    if (candidate.existsAsFile())
        return candidate;

    return candidate; // pode nao existir; loadModel reporta o erro claro
}

bool validateManifest (const juce::File& manifestFile, juce::String& errorOut)
{
    if (! manifestFile.existsAsFile())
    {
        errorOut = "manifesto nao encontrado: " + manifestFile.getFullPathName();
        return false;
    }

    juce::var root = juce::JSON::parse (manifestFile.loadFileAsString());
    if (! root.isObject() || root.getDynamicObject() == nullptr)
    {
        errorOut = "manifesto mal formado (nao eh objeto JSON)";
        return false;
    }

    auto* obj = root.getDynamicObject();

    auto shaVar = obj->getProperty ("sha256");
    auto sizeVar = obj->getProperty ("size_bytes");
    if (! shaVar.isString () || ! sizeVar.isInt ())
    {
        errorOut = "manifesto falta sha256 ou size_bytes";
        return false;
    }

    auto inputsVar = obj->getProperty ("inputs");
    auto inputsElements = inputsVar.getArrayElements ();
    if (inputsElements.size () == 0)
    {
        errorOut = "manifesto falta inputs";
        return false;
    }
    auto* in0 = inputsElements[0].getDynamicObject ();
    if (in0 == nullptr || ! in0->getProperty ("name").isString ())
    {
        errorOut = "manifesto: input sem nome";
        return false;
    }
    if (in0->getProperty ("name").toString () != expectedInputName)
    {
        errorOut = "manifesto: input esperado \"" + juce::String (expectedInputName)
                   + "\", obtido \"" + in0->getProperty ("name").toString () + "\"";
        return false;
    }

    auto outputsVar = obj->getProperty ("outputs");
    auto outputsElements = outputsVar.getArrayElements ();
    if (outputsElements.size () == 0)
    {
        errorOut = "manifesto falta outputs";
        return false;
    }
    auto* out0 = outputsElements[0].getDynamicObject ();
    if (out0 == nullptr || ! out0->getProperty ("name").isString ())
    {
        errorOut = "manifesto: output sem nome";
        return false;
    }
    if (out0->getProperty ("name").toString () != expectedOutputName)
    {
        errorOut = "manifesto: output esperado \"" + juce::String (expectedOutputName)
                   + "\", obtido \"" + out0->getProperty ("name").toString () + "\"";
        return false;
    }

    return true;
}
} // namespace

//==============================================================================
KeyModelSession& KeyModelSession::get()
{
    static KeyModelSession instance;
    return instance;
}

KeyModelSession::~KeyModelSession()
{
    if (session != nullptr)
        ort_bridge_release_session (session);
    session = nullptr;
}

bool KeyModelSession::isReady() const noexcept
{
    return modelEnabledForTest.load() && ready;
}

bool KeyModelSession::isAvailable() const noexcept
{
    // D8: "disponivel" = os ficheiros existem ao lado do executavel (modelo
    // + manifesto), independentemente de a sessao ter sido carregada. Nao
    // dispara loadModel nem tem efeitos secundarios: e' uma consulta de
    // filesystem para o gate de teste decidir entre EXECUTAR e SALTAR.
    // O seam de teste (modelEnabledForTest) tem o mesmo efeito aqui do
    // que em isReady(): permite exercitar o caminho "sem modelo".
    if (! modelEnabledForTest.load())
        return false;

    const auto modelFile = locateModelFile();
    if (! modelFile.existsAsFile())
        return false;

    return modelFile.getSiblingFile (manifestFileName).existsAsFile();
}

void KeyModelSession::setModelEnabledForTest (bool enabled) noexcept
{
    modelEnabledForTest.store (enabled);
}

juce::String KeyModelSession::getLastError() const noexcept
{
    return lastError;
}

bool KeyModelSession::loadModel() const
{
    if (! modelEnabledForTest.load())
    {
        lastError = "carga do modelo KeyNet desativada (modo de teste)";
        return false;
    }

    if (ready)
        return true;
    lastError.clear();

    auto modelFile = locateModelFile();
    if (! modelFile.existsAsFile())
    {
        lastError = "modelo KeyNet nao encontrado: " + modelFile.getFullPathName();
        // D6: o erro e claro e fica registado — a deteccao de tom ONNX fica
        // desactivada, mas o resto da analise (BPM/grade via fallback DSP)
        // continua a funcionar.
        juce::Logger::writeToLog ("[djdeck] D6: " + lastError
                                  + " - a deteccao de tom ONNX fica desactivada");
        return false;
    }

    auto manifestFile = modelFile.getSiblingFile (manifestFileName);
    if (! validateManifest (manifestFile, lastError))
        return false;

    // Verifica SHA-256 + tamanho do ficheiro (igual ao BeatThisDetector).
    juce::var root = juce::JSON::parse (manifestFile.loadFileAsString());
    auto* obj = root.getDynamicObject();
    auto shaVar = obj->getProperty ("sha256");
    auto sizeVar = obj->getProperty ("size_bytes");
    juce::String expectedSha = shaVar.toString();
    int64_t expectedSize = (int64_t) sizeVar;

    juce::String actualSha;
    if (! FileHash::sha256File (modelFile, actualSha))
    {
        lastError = "nao foi possivel calcular o SHA-256 do modelo: "
                    + modelFile.getFullPathName();
        return false;
    }
    if (actualSha.compareIgnoreCase (expectedSha) != 0)
    {
        lastError = "SHA-256 divergente do modelo: esperado " + expectedSha
                    + ", obtido " + actualSha;
        return false;
    }
    if (modelFile.getSize() != expectedSize)
    {
        lastError = "tamanho divergente do modelo: esperado "
                    + juce::String (expectedSize) + ", obtido "
                    + juce::String (modelFile.getSize());
        return false;
    }

    // Cria a sessao ONNX (caminho amplo no Windows).
    const std::wstring widePath = modelFile.getFullPathName().toWideCharPointer();
    session = ort_bridge_create_session ((const void*) widePath.c_str());
    if (session == nullptr)
    {
        lastError = "falha ao criar sessao ONNX para " + modelFile.getFullPathName();
        return false;
    }

    // Valida assinatura tensor: 1 entrada "cqt" e 1 saida "logits".
    if (! ort_bridge_validate_key_signature (session))
    {
        lastError = "assinatura tensor invalida do KeyNet: esperado 1 entrada "
                    "\"cqt\" e 1 saida \"logits\"";
        return false;
    }

    ready = true;
    return true;
}

bool KeyModelSession::detect (const juce::AudioBuffer<float>& cqt,
                              juce::Array<float>& probabilitiesOut) const
{
    probabilitiesOut.clear();

    // Carrega o modelo na primeira inferencia (lazy, idempotente).
    if (! loadModel())
    {
        lastError = "sessao KeyNet nao esta pronta";
        return false;
    }

    // M11: a local chamava-se `nBins` e ocultava o membro estatico `nBins`
    // (warning C4458 no build Release).
    const int channels = cqt.getNumChannels();
    const int nFrames = cqt.getNumSamples();

    if (channels != KeyModelSession::nBins || nFrames <= 0)
    {
        lastError = "CQT com dimensoes inesperadas: "
                    + juce::String (channels) + " canais x "
                    + juce::String (nFrames) + " frames (esperado "
                    + juce::String (KeyModelSession::nBins) + " canais)";
        return false;
    }

    // Aplanar [canais, nFrames] -> layout ONNX [1, 1, canais, nFrames] (NCHW:
    // o ultimo eixo, o tempo, e o mais rapido/contiguo). Offset = bin * nFrames + frame.
    std::vector<float> input ((size_t) channels * (size_t) nFrames);
    for (int b = 0; b < channels; ++b)
        for (int f = 0; f < nFrames; ++f)
            input[(size_t) b * (size_t) nFrames + (size_t) f]
                = cqt.getSample (b, f);

    std::vector<float> logits (numClasses_);
    if (ort_bridge_run_key (session, input.data(), channels, nFrames,
                            logits.data(), numClasses_) != 0)
    {
        lastError = "falha na inferencia ONNX do KeyNet";
        return false;
    }

    std::vector<float> probabilities (numClasses_);
    softmax (logits.data(), numClasses_, probabilities.data());

    probabilitiesOut.clear();
    probabilitiesOut.ensureStorageAllocated (numClasses_);
    for (int i = 0; i < numClasses_; ++i)
        probabilitiesOut.add (probabilities[i]);

    lastError.clear();
    return true;
}
