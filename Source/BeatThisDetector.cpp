#include "BeatThisDetector.h"

#include <juce_core/juce_core.h>

#include "ort_bridge.h"

#if defined(JUCE_WINDOWS) && defined(_M_X64)
#include <windows.h>
#include <bcrypt.h>
#pragma comment (lib, "bcrypt.lib")
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

//==============================================================================
namespace
{

// Chunking e post-processamento idênticos ao upstream CPJKU/beat_this
// (commit b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c).
constexpr int chunkSize = 1500;
constexpr int borderSize = 6;
constexpr double fps = 50.0;

//------------------------------------------------------------------------------
// SHA-256 de um ficheiro usando a API Windows CNG BCrypt (sem dependencias
// criptograficas adicionais no projeto).
bool sha256File (const juce::File& file, juce::String& outHex)
{
#if ! (defined(JUCE_WINDOWS) && defined(_M_X64))
    return false;
#endif

    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    PBYTE pbBlob = NULL;
    PBYTE pbHash = NULL;
    DWORD cbBlob = 0, cbHash = 0, cbData = 0;
    bool ok = false;

    if (BCryptOpenAlgorithmProvider (&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0)
        return false;
    if (BCryptGetProperty (hAlg, BCRYPT_OBJECT_LENGTH, (PBYTE)&cbBlob,
                           sizeof (cbBlob), &cbData, 0) != 0)
    {
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    pbBlob = (PBYTE) HeapAlloc (GetProcessHeap (), 0, cbBlob);
    if (pbBlob == NULL)
    {
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    if (BCryptCreateHash (hAlg, &hHash, pbBlob, cbBlob, NULL, 0, 0) != 0)
    {
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    if (BCryptGetProperty (hAlg, BCRYPT_HASH_LENGTH, (PBYTE)&cbHash,
                           sizeof (cbHash), &cbData, 0) != 0)
    {
        BCryptDestroyHash (hHash);
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    pbHash = (PBYTE) HeapAlloc (GetProcessHeap (), 0, cbHash);
    if (pbHash == NULL)
    {
        BCryptDestroyHash (hHash);
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }

    std::unique_ptr<juce::InputStream> stream (file.createInputStream());
    if (stream == nullptr)
    {
        HeapFree (GetProcessHeap (), 0, pbHash);
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptDestroyHash (hHash);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }

    juce::MemoryBlock block (8192);
    bool readOk = true;
    while (! stream->isExhausted())
    {
        int n = (int) stream->read (block.getData(), (int) block.getSize());
        if (n <= 0)
        {
            readOk = false;
            break;
        }
        if (BCryptHashData (hHash, (PBYTE) block.getData(), (ULONG) n, 0) != 0)
        {
            readOk = false;
            break;
        }
    }

    if (readOk && BCryptFinishHash (hHash, pbHash, cbHash, 0) == 0)
    {
        juce::String hex;
        for (DWORD i = 0; i < cbHash; ++i)
            hex = hex + juce::String::formatted ("%02x", pbHash[i]);
        outHex = hex;
        ok = true;
    }

    HeapFree (GetProcessHeap (), 0, pbHash);
    HeapFree (GetProcessHeap (), 0, pbBlob);
    BCryptDestroyHash (hHash);
    BCryptCloseAlgorithmProvider (hAlg, 0);
    return ok;
}

} // namespace

//==============================================================================
struct BeatThisDetector::Impl
{
    // Sessao ONNX Runtime gerenciada pela ponte C (ort_bridge.c).
    OrtBridgeSessionH session = nullptr;
};

//==============================================================================
BeatThisDetector::BeatThisDetector (const juce::File& modelFileArg)
    : modelFile (modelFileArg)
{
#if ! (defined(JUCE_WINDOWS) && defined(_M_X64))
    // Plataforma nao suportada: falha clara em vez de silenciar.
    return;
#endif

    if (! loadManifest())
        return;
    if (! validateModelFile())
        return;
    if (! createSession())
        return;
    if (! validateSessionSignature())
        return;

    ready = true;
}

BeatThisDetector::~BeatThisDetector()
{
    if (impl != nullptr)
        ort_bridge_release_session (impl->session);
    delete impl;
    impl = nullptr;
}

//------------------------------------------------------------------------------
bool BeatThisDetector::loadManifest()
{
    juce::File manifestFile = modelFile.getSiblingFile ("manifest.json");
    if (! manifestFile.existsAsFile())
    {
        juce::Logger::writeToLog ("[BeatThisDetector] manifesto nao encontrado: "
                                  + manifestFile.getFullPathName());
        return false;
    }

    juce::var root = juce::JSON::parse (manifestFile.loadFileAsString());
    if (! root.isObject() || root.getDynamicObject() == nullptr)
    {
        juce::Logger::writeToLog ("[BeatThisDetector] manifesto mal formado (nao eh objeto JSON)");
        return false;
    }

    auto* obj = root.getDynamicObject();

    auto shaVar = obj->getProperty ("sha256");
    auto sizeVar = obj->getProperty ("size_bytes");
    if (! shaVar.isString () || ! sizeVar.isInt ())
    {
        juce::Logger::writeToLog ("[BeatThisDetector] manifesto falta sha256 ou size_bytes");
        return false;
    }

    // Le a assinatura tensor declarada no manifesto (inputs/outputs) para
    // vinculacao posterior em validateSessionSignature().
    manifestInputName.clear();
    manifestInputShape.clear();
    manifestOutputBeatName.clear();
    manifestOutputDownbeatName.clear();

    auto readShape = [&] (juce::DynamicObject* source, const char* propName,
                          std::vector<int64_t>& out)
    {
        auto var = source->getProperty (propName);
        if (! var.isArray ())
            return false;
        out.clear ();
        for (const auto& v : var.getArrayElements ())
            out.push_back (static_cast<int64_t> (static_cast<double> (v)));
        return true;
    };

    juce::var inputsVar = obj->getProperty ("inputs");
    auto inputsElements = inputsVar.getArrayElements ();
    if (inputsElements.size () == 0)
    {
        juce::Logger::writeToLog ("[BeatThisDetector] manifesto falta inputs");
        return false;
    }
    auto* in0 = inputsElements[0].getDynamicObject ();
    if (in0 == nullptr)
        return false;
    auto inNameVar = in0->getProperty ("name");
    if (! inNameVar.isString())
        return false;
    manifestInputName = inNameVar.toString().toStdString();
    if (! readShape (in0, "shape", manifestInputShape))
        return false;

    juce::var outputsVar = obj->getProperty ("outputs");
    auto outputsElements = outputsVar.getArrayElements ();
    if (outputsElements.size () < 2)
    {
        juce::Logger::writeToLog ("[BeatThisDetector] manifesto falta outputs");
        return false;
    }
    auto* out0 = outputsElements[0].getDynamicObject ();
    auto* out1 = outputsElements[1].getDynamicObject ();
    if (out0 == nullptr || out1 == nullptr)
        return false;
    if (! out0->getProperty ("name").isString ()
        || ! out1->getProperty ("name").isString ())
        return false;
    manifestOutputBeatName = out0->getProperty ("name").toString ().toStdString ();
    manifestOutputDownbeatName = out1->getProperty ("name").toString ().toStdString ();

    return true;
}

bool BeatThisDetector::validateModelFile() const
{
#if ! (defined(JUCE_WINDOWS) && defined(_M_X64))
    return false;
#endif

    if (! modelFile.existsAsFile())
    {
        juce::Logger::writeToLog ("[BeatThisDetector] modelo nao encontrado: "
                                  + modelFile.getFullPathName());
        return false;
    }

    juce::File manifestFile = modelFile.getSiblingFile ("manifest.json");
    juce::var root = juce::JSON::parse (manifestFile.loadFileAsString());
    if (! root.isObject() || root.getDynamicObject() == nullptr)
        return false;
    auto* obj = root.getDynamicObject();

    auto shaVar = obj->getProperty ("sha256");
    auto sizeVar = obj->getProperty ("size_bytes");
    if (! shaVar.isString() || ! sizeVar.isInt())
        return false;

    juce::String expectedSha = shaVar.toString();
    int64_t expectedSize = (int64_t) sizeVar;

    juce::String actualSha;
    if (! sha256File (modelFile, actualSha))
        return false;

    if (actualSha.compareIgnoreCase (expectedSha) != 0)
    {
        juce::Logger::writeToLog ("[BeatThisDetector] SHA-256 divergente: esperado "
                                  + expectedSha + ", obtido " + actualSha);
        return false;
    }

    if (modelFile.getSize() != expectedSize)
    {
        juce::Logger::writeToLog ("[BeatThisDetector] tamanho divergente: esperado "
                                  + juce::String (expectedSize) + ", obtido "
                                  + juce::String (modelFile.getSize()));
        return false;
    }

    return true;
}

bool BeatThisDetector::createSession()
{
#if ! (defined(JUCE_WINDOWS) && defined(_M_X64))
    return false;
#endif

    impl = new Impl();

    // Caminho amplo no Windows (Ruling 2): nao passar char*.
    const std::wstring widePath = modelFile.getFullPathName().toWideCharPointer();
    impl->session = ort_bridge_create_session ((const void*) widePath.c_str());
    return impl->session != nullptr;
}

bool BeatThisDetector::validateSessionSignature() const
{
#if ! (defined(JUCE_WINDOWS) && defined(_M_X64))
    return false;
#endif
    if (impl == nullptr || impl->session == nullptr)
        return false;

    // O manifesto deve declarar uma assinatura canônica (uma entrada
    // input_spectrogram [1,-1,128] e saidas beat/downbeat rank 2).
    const bool manifestIsCanonical =
        manifestInputName == "input_spectrogram"
        && manifestInputShape.size() == 3
        && manifestInputShape[0] == 1
        && manifestInputShape[2] == 128   // dims[1] (tempo) é dinâmico (-1)
        && manifestOutputBeatName == "beat"
        && manifestOutputDownbeatName == "downbeat";
    if (! manifestIsCanonical)
    {
        juce::Logger::writeToLog ("[BeatThisDetector] manifesto declara assinatura tensor nao-canonica");
        return false;
    }

    // A sessao ORT ao vivo deve bater com o declarado no manifesto.
    if (! ort_bridge_validate_signature (
            impl->session,
            manifestInputName.c_str (),
            manifestInputShape.data (),
            static_cast<int> (manifestInputShape.size ()),
            manifestOutputBeatName.c_str (),
            manifestOutputDownbeatName.c_str ()))
    {
        juce::Logger::writeToLog ("[BeatThisDetector] assinatura tensor do modelo "
                                  "incompativel com o manifesto");
        return false;
    }
    return true;
}

//------------------------------------------------------------------------------
// Inferencia em chunks (upstream split_predict_aggregate, keep_first).
//
// Cada tensor de entrada tem limite de um chunk + bordas (nunca todo o
// espectrograma da faixa), conforme o Ruling 5.
void BeatThisDetector::runInference (
    const juce::Array<BeatThisFeatureExtractor::Frame>& frames,
    juce::Array<double>& beatLogits,
    juce::Array<double>& downbeatLogits) const
{
    beatLogits.clear();
    downbeatLogits.clear();

    if (impl == nullptr || impl->session == nullptr)
        return;

    const int T = (int) frames.size();
    if (T == 0)
        return;

    beatLogits.ensureStorageAllocated (T);
    downbeatLogits.ensureStorageAllocated (T);
    for (int i = 0; i < T; ++i)
    {
        beatLogits.add (-1000.0);
        downbeatLogits.add (-1000.0);
    }

    // Starts idênticos ao upstream split_piece (avoid_short_end=true).
    std::vector<int> starts;
    for (int s = -borderSize; s < T - borderSize; s += chunkSize - 2 * borderSize)
        starts.push_back (s);
    if (T > chunkSize - 2 * borderSize && ! starts.empty())
        starts.back() = T - (chunkSize - borderSize);

    // Buffer de entrada com folga para as bordas (maximo chunkSize + 2*borderSize).
    const int maxTotalChunk = chunkSize + 2 * borderSize;
    std::vector<float> inputBuffer ((size_t) maxTotalChunk * BeatThisFeatureExtractor::melBands);
    std::vector<float> chunkBeat (chunkSize);
    std::vector<float> chunkDownbeat (chunkSize);

    // keep_first: processa em ordem inversa, de modo que excerpos anteriores
    // sobrescrevem sobrepostos de excerpos posteriores.
    for (int ci = (int) starts.size() - 1; ci >= 0; --ci)
    {
        const int start = starts[ci];
        const int chunkStart = (start > 0 ? start : 0);
        const int chunkEnd = (start + chunkSize < T ? start + chunkSize : T);
        const int chunkLen = chunkEnd - chunkStart;

        const int leftPad = (-start > 0 ? -start : 0);
        int rightPadRaw = (borderSize < (start + chunkSize - T) ? borderSize : (start + chunkSize - T));
        const int rightPad = (rightPadRaw > 0 ? rightPadRaw : 0);
        const int totalChunk = leftPad + chunkLen + rightPad;

        std::memset (inputBuffer.data(), 0,
                     sizeof (float) * (size_t) totalChunk * BeatThisFeatureExtractor::melBands);
        float* dst = inputBuffer.data() + leftPad * BeatThisFeatureExtractor::melBands;
        for (int f = 0; f < chunkLen; ++f)
        {
            const auto& frame = frames[(size_t) (chunkStart + f)];
            for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
                dst[f * BeatThisFeatureExtractor::melBands + b] = frame[b];
        }

        // Executa o chunk (tamanho limitado a um chunk + bordas).
        if (ort_bridge_run_chunk (impl->session, inputBuffer.data(), totalChunk,
                                  chunkBeat.data(), chunkDownbeat.data()) != 0)
            continue;

        // Descarta a borda e agrega na saida completa (keep_first ja garantido
        // pela ordem inversa de iteracao).
        const int writeStart = start + borderSize;
        for (int i = borderSize; i < totalChunk - borderSize; ++i)
        {
            const int fullIndex = writeStart + (i - borderSize);
            if (fullIndex >= 0 && fullIndex < T)
            {
                beatLogits.set ((size_t) fullIndex, (double) chunkBeat[i]);
                downbeatLogits.set ((size_t) fullIndex, (double) chunkDownbeat[i]);
            }
        }
    }
}

//------------------------------------------------------------------------------
// Post-processamento minimal upstream (Postprocessor(type="minimal")).
//
// 1. pico local: frame i se logit[i] == max em janela centrada de +/-3 e
//    logit > 0 (equivalente a F.max_pool1d(logits, 7, 1, 3) com -inf nas bordas);
// 2. deduplicacao width=1: grupos de picos adjacentes substituidos pela media;
// 3. frames -> segundos em fps exatos (50);
// 4. downbeat movido ao beat mais proximo;
// 5. downbeats duplicados removidos.
void BeatThisDetector::postprocessMinimal (
    const juce::Array<double>& beatLogits,
    const juce::Array<double>& downbeatLogits,
    juce::Array<double>& beatTimes,
    juce::Array<double>& downbeatTimes)
{
    beatTimes.clear();
    downbeatTimes.clear();

    const int n = (int) beatLogits.size();
    if (n == 0)
        return;

    auto localMaxPeaks = [&] (const juce::Array<double>& logits) -> juce::Array<int>
    {
        juce::Array<int> peaks;
        const int nn = (int) logits.size();
        for (int i = 0; i < nn; ++i)
        {
            int lo = (i - 3 > 0 ? i - 3 : 0);
            int hi = (nn < i + 4 ? nn : i + 4); // exclusivo
            double windowMax = -std::numeric_limits<double>::infinity();
            for (int j = lo; j < hi; ++j)
                if (logits[(size_t) j] > windowMax)
                    windowMax = logits[(size_t) j];
            if (logits[(size_t) i] == windowMax && logits[(size_t) i] > 0.0)
                peaks.add (i);
        }
        return peaks;
    };

    auto deduplicatePeaks = [&] (const juce::Array<int>& peaks) -> juce::Array<double>
    {
        juce::Array<double> result;
        if (peaks.size() == 0)
            return result;
        double p = (double) peaks[0];
        int count = 1;
        for (size_t k = 1; k < peaks.size(); ++k)
        {
            double p2 = (double) peaks[(size_t) k];
            if (p2 - p <= 1.0)   // width = 1
            {
                ++count;
                p += (p2 - p) / (double) count; // media acumulativa
            }
            else
            {
                result.add (p);
                p = p2;
                count = 1;
            }
        }
        result.add (p);
        return result;
    };

    juce::Array<int> beatPeaks = localMaxPeaks (beatLogits);
    juce::Array<int> downbeatPeaks = localMaxPeaks (downbeatLogits);

    juce::Array<double> beatFrames = deduplicatePeaks (beatPeaks);
    juce::Array<double> downbeatFrames = deduplicatePeaks (downbeatPeaks);

    for (size_t i = 0; i < beatFrames.size(); ++i)
        beatTimes.add (beatFrames[(size_t) i] / fps);
    for (size_t i = 0; i < downbeatFrames.size(); ++i)
        downbeatTimes.add (downbeatFrames[(size_t) i] / fps);

    // Move cada downbeat ao beat mais proximo.
    if (beatTimes.size() > 0)
    {
        for (size_t i = 0; i < downbeatTimes.size(); ++i)
        {
            double d = downbeatTimes[(size_t) i];
            size_t bestIdx = 0;
            double bestDist = std::fabs (beatTimes[0] - d);
            for (size_t j = 1; j < beatTimes.size(); ++j)
            {
                double dist = std::fabs (beatTimes[(size_t) j] - d);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    bestIdx = j;
                }
            }
            downbeatTimes.set (i, beatTimes[bestIdx]);
        }
    }

    // Remove downbeats duplicados apos a movida.
    juce::Array<double> uniqueDownbeats;
    for (size_t i = 0; i < downbeatTimes.size(); ++i)
    {
        double d = downbeatTimes[(size_t) i];
        bool found = false;
        for (size_t j = 0; j < uniqueDownbeats.size(); ++j)
        {
            if (std::fabs (uniqueDownbeats[(size_t) j] - d) < 1e-9)
            {
                found = true;
                break;
            }
        }
        if (! found)
            uniqueDownbeats.add (d);
    }
    downbeatTimes = uniqueDownbeats;
}

//------------------------------------------------------------------------------
// BPM e confianca a partir apenas dos intervalos de beat detectados.
//
// Candidatos 60/dt com aliases x2 e /2, pico de histograma logaritmico
// (largura 0.05 em log2-BPM) e penalizacao de ambiguidade de oitava. A confianca
// decresce com a ambiguidade de oitava. O canon [70, 180] BPM e preferido via
// aliases quando o pico bruto ficar fora dele.
void BeatThisDetector::computeBpmConfidence (
    const juce::Array<double>& beatTimes, double& bpm, double& confidence)
{
    bpm = 0.0;
    confidence = 0.0;

    const int n = (int) beatTimes.size();
    if (n < 2)
        return;

    juce::Array<double> intervals;
    for (int i = 1; i < n; ++i)
    {
        double dt = beatTimes[(size_t) i] - beatTimes[(size_t) (i - 1)];
        if (dt > 0.0)
            intervals.add (dt);
    }
    if (intervals.size() == 0)
        return;

    // Candidatos base e aliases.
    std::vector<double> candidates;
    candidates.reserve (intervals.size() * 3);
    for (size_t i = 0; i < intervals.size(); ++i)
    {
        double baseBpm = 60.0 / intervals[(size_t) i];
        candidates.push_back (baseBpm / 2.0);
        candidates.push_back (baseBpm);
        candidates.push_back (baseBpm * 2.0);
    }

    // Histograma logaritmico em log2(BPM), janela [30, 300], largura 0.05.
    const double lo = std::log2 (30.0);
    const double hi = std::log2 (300.0);
    const double binWidth = 0.05;
    const int numBins = (int) std::ceil ((hi - lo) / binWidth);
    std::vector<int> counts (numBins, 0);
    int total = 0;

    for (size_t i = 0; i < candidates.size(); ++i)
    {
        double lb = std::log2 (candidates[(size_t) i]);
        if (lb < lo || lb > hi)
            continue;
        int bin = (int) std::floor ((lb - lo) / binWidth);
        if (bin < 0) bin = 0;
        if (bin >= numBins) bin = numBins - 1;
        counts[bin]++;
        total++;
    }

    if (total == 0)
        return;

    int peakBin = 0;
    for (int b = 1; b < numBins; ++b)
        if (counts[b] > counts[peakBin])
            peakBin = b;

    const double peakLog = lo + (peakBin + 0.5) * binWidth;
    bpm = std::pow (2.0, peakLog);

    int peakCount = counts[peakBin];
    double conf = (double) peakCount / (double) total;

    // Ambiguidade de oitava: massa num oitava acima/abaixo do pico.
    const double octave = 1.0; // log2(2)
    auto massNear = [&] (double center) -> int
    {
        int m = 0;
        double low = center - octave - binWidth;
        double high = center - octave + binWidth;
        for (int b = 0; b < numBins; ++b)
        {
            double bc = lo + (b + 0.5) * binWidth;
            if (bc >= low && bc <= high)
                m += counts[b];
        }
        return m;
    };
    int ambHigh = massNear (peakLog + octave);
    int ambLow = massNear (peakLog - octave);
    int ambiguity = (ambHigh > ambLow ? ambHigh : ambLow);
    conf = conf * (1.0 - 0.5 * (double) (ambiguity < peakCount ? ambiguity : peakCount)
                     / (double) (peakCount > 1 ? peakCount : 1));
    if (conf < 0.0) conf = 0.0;
    if (conf > 1.0) conf = 1.0;

    // Preferencia canonica [70, 180] BPM via aliases.
    if (!(70.0 <= bpm && bpm <= 180.0))
    {
        double aliases[4] = { bpm / 4.0, bpm / 2.0, bpm * 2.0, bpm * 4.0 };
        for (double alias : aliases)
        {
            if (70.0 <= alias && alias <= 180.0)
            {
                bpm = alias;
                break;
            }
        }
    }

    confidence = conf;
}

//------------------------------------------------------------------------------
BeatDetection BeatThisDetector::detect (
    const juce::Array<BeatThisFeatureExtractor::Frame>& frames)
{
    BeatDetection result;
    result.valid = false;

    if (! ready || impl == nullptr)
        return result;

    juce::Array<double> beatLogits, downbeatLogits;
    runInference (frames, beatLogits, downbeatLogits);

    if (beatLogits.size() == 0)
        return result;

    juce::Array<double> beatTimes, downbeatTimes;
    postprocessMinimal (beatLogits, downbeatLogits, beatTimes, downbeatTimes);

    if (beatTimes.size() == 0)
        return result;

    double bpm = 0.0, confidence = 0.0;
    computeBpmConfidence (beatTimes, bpm, confidence);

    result.beatTimes = beatTimes;
    result.downbeatTimes = downbeatTimes;
    result.bpm = bpm;
    result.confidence = confidence;
    result.valid = true;
    return result;
}
