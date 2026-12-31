cmake_minimum_required(VERSION 3.25)

project(djdeck VERSION 0.10.6)

set(CMAKE_CXX_STANDARD 17)

# Runtime estático do MSVC (/MT em vez de /MD) - elimina dependência de DLLs
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Codificação dos fontes.
#
# Sem /utf-8, o MSVC assume a codepage do sistema (Windows-1252) ao ler os
# fontes, e strings acentuadas viram mojibake na interface: o cabeçalho
# "Duração" aparecia com os acentos quebrados.
#
# /utf-8 faz o compilador ler E gravar os fontes como UTF-8, independente da
# configuração regional da máquina — o que mantém a acentuação correta em
# qualquer computador. No GCC/Clang, as flags equivalentes já são o padrão,
# mas explicitá-las não causa mal e documenta a intenção.
if (MSVC)
    add_compile_options(/utf-8 /FS)
else()
    add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

# JUCE via FetchContent (baixa automaticamente, não precisa instalar manualmente)
set(FETCHCONTENT_QUIET OFF)
include(FetchContent)

option(JUCE_ENABLE_MODULE_SOURCE_GROUPS "Enable Module Source Groups" ON)
set_property(GLOBAL PROPERTY USE_FOLDERS YES)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.5          # tag versionada: build reprodutivel
    GIT_SHALLOW ON
    FIND_PACKAGE_ARGS 7.0.3 GLOBAL)

FetchContent_MakeAvailable(JUCE)

#===============================================================================
# SQLite 3.54.1 — amalgamacao project-owned (sem dependencia de sistema).
#
# URL e SHA-256 verificadas independentemente: preservar exatamente.
#
# Compila sqlite3.c como biblioteca estatica vinculada a djdeck e a
# djdeck_tests, com:
#   SQLITE_THREADSAFE=1      — seguranca para uso em threads distintas
#   SQLITE_OMIT_LOAD_EXTENSION=1 — sem carregamento de extensoes externas
#   SQLITE_DQS=0             — identificadores duplamente citados desligados
#===============================================================================
FetchContent_Declare(
    SQLITE
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
    URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(SQLITE)

# Resolve the SQLite amalgamation source dir through the documented
# FetchContent accessor (FETCHCONTENT_SOURCE_DIR_SQLITE / SQLITE_SOURCE_DIR are
# not visible in this directory scope on a fresh configure). sqlite3.c and its
# header live right next to each other in that directory.
FetchContent_GetProperties(SQLITE SOURCE_DIR djdeck_sqlite_SOURCE_DIR)

add_library (djdeck_sqlite STATIC ${djdeck_sqlite_SOURCE_DIR}/sqlite3.c)

target_compile_definitions (djdeck_sqlite PRIVATE
    SQLITE_THREADSAFE=1
    SQLITE_OMIT_LOAD_EXTENSION=1
    SQLITE_DQS=0)

target_include_directories (djdeck_sqlite INTERFACE ${djdeck_sqlite_SOURCE_DIR})

#===============================================================================
# ONNX Runtime 1.32.0 — pacote oficial Microsoft NuGet (apenas Windows x64/MSVC).
#
# Ruling 2: a fonte oficial e o NuGet 1.32.0 (o release do GitHub esta 404);
# URL e SHA-256 fixados. Resolve o diretorio extraido via
# FetchContent_GetProperties (nome da variavel e case-sensitive, igual ao SQLite).
#
#   URL:  https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.32.0/microsoft.ml.onnxruntime.1.32.0.nupkg
#   SHA-256: a9150bc2992cbbb6722070da9910e1ffa989a8bfc67bdd5bb8e745ca755641db
#   DLL SHA-256: 348c3d29d6995eee37e3451825eaddb7ea7400be3afda6ca2286b12bc775f042
#
# BeatThisDetector requer Windows x64/MSVC; plataformas nao suportadas falham
# claramente em vez de silenciar.
#===============================================================================
if (NOT (MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_NAME STREQUAL "Windows"))
    message(FATAL_ERROR
        "BeatThisDetector/ONNX Runtime requer Windows x64/MSVC. "
        "Plataformas nao suportadas falham claramente em vez de selecionar "
        "uma biblioteca invalida.")
endif()

set(ONNXRUNTIME_URL "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.32.0/microsoft.ml.onnxruntime.1.32.0.nupkg")
set(ONNXRUNTIME_SHA256 "a9150bc2992cbbb6722070da9910e1ffa989a8bfc67bdd5bb8e745ca755641db")

FetchContent_Declare(
    ONNXRUNTIME
    URL ${ONNXRUNTIME_URL}
    URL_HASH SHA256=${ONNXRUNTIME_SHA256})
FetchContent_MakeAvailable(ONNXRUNTIME)

# O nome da variavel de FetchContent e MAIUSCULO: ONNXRUNTIME_SOURCE_DIR.
FetchContent_GetProperties(ONNXRUNTIME SOURCE_DIR onnxruntime_SOURCE_DIR)

# O cabeçalho onnxruntime_c_api.h usa NO_EXception (= noexcept em C++) em
# typedefs de ponteiro de funcao, que o MSVC rejeita (C2279). Gere uma copia
# sanitizada (sem NO_EXception) no diretorio de build e inclua essa copia.
file (READ "${onnxruntime_SOURCE_DIR}/build/native/include/onnxruntime_c_api.h" _ort_h)
string (REGEX REPLACE "#[ \t]*(define|undef)[ \t]+NO_EXCEPTION[^\n]*\n?" "" _ort_h "${_ort_h}")
string (REGEX REPLACE "NO_EXCEPTION" "" _ort_h "${_ort_h}")
file (WRITE "${CMAKE_CURRENT_BINARY_DIR}/onnxruntime_c_api_sanitized.h" "${_ort_h}")

set(ONNXRUNTIME_INCLUDE_DIR "${onnxruntime_SOURCE_DIR}/build/native/include")
set(ONNXRUNTIME_SANITIZED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
set(ONNXRUNTIME_LIB "${onnxruntime_SOURCE_DIR}/runtimes/win-x64/native/onnxruntime.lib")
set(ONNXRUNTIME_DLL "${onnxruntime_SOURCE_DIR}/runtimes/win-x64/native/onnxruntime.dll")

if (NOT EXISTS "${ONNXRUNTIME_LIB}")
    message(FATAL_ERROR "onnxruntime.lib nao encontrado em ${ONNXRUNTIME_LIB}")
endif()
if (NOT EXISTS "${ONNXRUNTIME_DLL}")
    message(FATAL_ERROR "onnxruntime.dll nao encontrado em ${ONNXRUNTIME_DLL}")
endif()

#===============================================================================
# Codegen do layout (JSON -> header C++)
#===============================================================================
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(LayoutCodegen)

#===============================================================================
# TagLib — leitura e escrita de metadados de audio.
#
# Decisao registrada em docs/ROADMAP.md. Le e escreve tags ID3 (MP3),
# Vorbis Comments (OGG/FLAC/Opus), MP4 (M4A) e APE.
#
# Configuracao:
#   - Build estatico (BUILD_SHARED_LIBS OFF) e com o mesmo runtime /MT do app.
#     Sem ENABLE_STATIC_RUNTIME, o TagLib seria compilado com /MD e o link
#     falharia com LNK2038 (runtime mismatch) contra o /MT do djdeck.
#   - WITH_ZLIB OFF: zlib so e necessario para descomprimir DADOS de audio.
#     Os metadados ficam em blocos nao comprimidos (ID3, Vorbis Comments,
#     FLAC METADATA_BLOCK, atoms MP4). Desligar remove a dependencia e
#     elimina o risco de linkar uma zlib /MD contra o app /MT.
#   - Formatos exoticos desligados (ASF, MOD, Shorten, TrueAudio, DSF,
#     Matroska): nao usados pelo djdeck e cada um adiciona tempo de build.
#   - BUILD_TESTING OFF: o TagLib procuraria CppUnit, que nao existe aqui.
#   - BUILD_BINDINGS OFF: as bindings C do TagLib nao sao usadas.
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ENABLE_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
set(WITH_ZLIB OFF CACHE BOOL "" FORCE)
set(WITH_ASF OFF CACHE BOOL "" FORCE)
set(WITH_MOD OFF CACHE BOOL "" FORCE)
set(WITH_SHORTEN OFF CACHE BOOL "" FORCE)
set(WITH_TRUEAUDIO OFF CACHE BOOL "" FORCE)
set(WITH_DSF OFF CACHE BOOL "" FORCE)
set(WITH_MATROSKA OFF CACHE BOOL "" FORCE)

# utfcpp — dependencia header-only do TagLib (UTF-8 <-> UTF-16).
#
# O TagLib normalmente usa o proprio submodule 3rdparty/utfcpp, mas
# FetchContent com GIT_SHALLOW nao popula submodules. Buscamos o utfcpp
# separadamente e apontamos a variavel de cache que o TagLib procura via
# find_path.
FetchContent_Declare(
    UTF8CPP
    GIT_REPOSITORY https://github.com/nemtrif/utfcpp.git
    GIT_TAG v4.2.1
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(UTF8CPP)

# O nome das variaveis de FetchContent e MINUSCULO: `utf8cpp_SOURCE_DIR`.
set(utf8cpp_INCLUDE_DIR "${utf8cpp_SOURCE_DIR}/source"
    CACHE PATH "Include directory for utfcpp")

FetchContent_Declare(
    TAGLIB
    GIT_REPOSITORY https://github.com/taglib/taglib.git
    GIT_TAG v2.3.2          # tag versionada: build reprodutivel
    GIT_SHALLOW ON)

FetchContent_MakeAvailable(TAGLIB)

#===============================================================================
# Signalsmith Stretch 1.4.0 — motor de tempo (Key Lock / Master Tempo).
#
# Licenca MIT (o aviso esta em third_party/signalsmith/LICENSE.txt e a entrada
# em LICENSES.md). A tag 1.4.0 usa Signalsmith Linear 0.6.4 como dependencia
# (tambem MIT), obtida pelo proprio CMake do Stretch.
#
# O target e' INTERFACE e adiciona os include dirs; o include no codigo e'
# "signalsmith-stretch/signalsmith-stretch.h".
#===============================================================================
FetchContent_Declare(
    SIGNALSMITH_STRETCH
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG 1.4.0          # tag versionada: build reprodutivel
    GIT_SHALLOW ON)

FetchContent_MakeAvailable(SIGNALSMITH_STRETCH)

juce_add_gui_app(djdeck)

# NOTA (M14): `djdeck_layout_codegen()` e' chamada DEPOIS de o target de
# testes existir (la' para o fim do bloco de testes), nao aqui. A funcao
# liga a dependencia a `djdeck_tests` so quando esse target ja existe — e
# chamada antes, o `if (TARGET djdeck_tests)` avalia falso e os testes
# podiam compilar contra um LayoutConfig.hpp obsoleto. Rede provado:
# tocar em Source/layout.json e compilar so `djdeck_tests` NAO regenerava o
# header.
file(GLOB_RECURSE SourceFiles
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h")

# Arquivos de diagnostico ficam em Scratch/ e nao devem ser compilados
list(FILTER SourceFiles EXCLUDE REGEX "/Scratch/")

target_sources("${PROJECT_NAME}" PRIVATE
    ${SourceFiles}
    Source/ort_bridge.c   # ponte C para o ONNX Runtime (Task 5; nao e pego pelo glob *.cpp)
)

# O target do TagLib chama-se `tag` (o nome `TagLib::taglib` so existe no
# pacote instalado). O target `tag` expoe apenas os include dirs de
# INSTALL_INTERFACE, entao os diretorios de include do codigo-fonte e do
# build precisam ser declarados aqui para o codigo do djdeck.
#
# Os headers do TagLib incluem uns aos outros por nome curto ("tfile.h",
# "taglib_export.h"), e cada um vive no seu subdiretorio (toolkit, mpeg,
# mpeg/id3v2, ogg, flac, mp4, ...). Por isso precisamos de TODOS esses
# diretorios no include path, nao apenas da raiz.
#
# A raiz `taglib/` tambem e necessaria: e onde esta o `taglib_export.h`, e o
# target `tag` do proprio TagLib a recebe implicitamente (CMake sempre
# adiciona o source dir e o binary dir do target ao include path) — o nosso
# target, que vive na raiz do projeto, nao recebe.
set(TAGLIB_INCLUDE_DIRS
    ${taglib_SOURCE_DIR}/taglib/toolkit
    ${taglib_SOURCE_DIR}/taglib/mpeg
    ${taglib_SOURCE_DIR}/taglib/mpeg/id3v2
    ${taglib_SOURCE_DIR}/taglib/mpeg/id3v2/frames
    ${taglib_SOURCE_DIR}/taglib/mpeg/id3v1
    ${taglib_SOURCE_DIR}/taglib/ogg
    ${taglib_SOURCE_DIR}/taglib/ogg/flac
    ${taglib_SOURCE_DIR}/taglib/ogg/vorbis
    ${taglib_SOURCE_DIR}/taglib/ogg/speex
    ${taglib_SOURCE_DIR}/taglib/ogg/opus
    ${taglib_SOURCE_DIR}/taglib/flac
    ${taglib_SOURCE_DIR}/taglib/ape
    ${taglib_SOURCE_DIR}/taglib/mpc
    ${taglib_SOURCE_DIR}/taglib/wavpack
    ${taglib_SOURCE_DIR}/taglib/mp4
    ${taglib_SOURCE_DIR}/taglib/riff
    ${taglib_SOURCE_DIR}/taglib/riff/aiff
    ${taglib_SOURCE_DIR}/taglib/riff/wav)

target_include_directories("${PROJECT_NAME}" PRIVATE
    ${taglib_SOURCE_DIR}          # taglib/fileref.h
    ${taglib_SOURCE_DIR}/taglib   # taglib_export.h
    ${taglib_BINARY_DIR}          # config.h e taglib_config.h gerados
    ${utf8cpp_SOURCE_DIR}/source  # utf8.h, exigido pelos headers do TagLib
    ${TAGLIB_INCLUDE_DIRS}        # "tfile.h", "toolkit/tstring.h", ...
    ${ONNXRUNTIME_SANITIZED_INCLUDE_DIR}  # onnxruntime_c_api_sanitized.h
    ${ONNXRUNTIME_INCLUDE_DIR})           # onnxruntime_c_api.h (real, para simbolos)

target_link_libraries("${PROJECT_NAME}" PRIVATE
    tag
    djdeck_sqlite
    signalsmith-stretch        # motor de tempo (Key Lock); MIT, ver LICENSES.md
    ${ONNXRUNTIME_LIB}            # import biblioteca do ONNX Runtime (win-x64)
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_dsp
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# Copia a DLL do ONNX Runtime, o modelo e o manifesto ao lado do exe
# apos a build, para que o detetor encontre os artefactos independentemente
# do diretorio de trabalho do processo.
add_custom_command(TARGET "${PROJECT_NAME}" POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${ONNXRUNTIME_DLL}"           "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        "${CMAKE_CURRENT_SOURCE_DIR}/models/beat_this_small0.onnx"  "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        "${CMAKE_CURRENT_SOURCE_DIR}/models/manifest.json"          "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        "${CMAKE_CURRENT_SOURCE_DIR}/models/openkeyscan3.onnx"      "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        "${CMAKE_CURRENT_SOURCE_DIR}/models/openkeyscan3_manifest.json" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    COMMENT "Copiando onnxruntime.dll, modelos e manifestos ao lado do ${PROJECT_NAME}.exe"
    VERBATIM)

#===============================================================================
# Testes automatizados (opcional, ON por padrao)
#
# Desative com:  cmake -B Builds -DJDECK_ENABLE_TESTS=OFF ...
# Ative com:     cmake -B Builds -DJDECK_ENABLE_TESTS=ON ...
# Execute:       cmake --build Builds --config Debug --target djdeck_tests
#                Builds/djdeck_artefacts/Debug/djdeck_tests.exe
#
# Dependencia: Catch2 v3 via FetchContent (fornece implementacoes .cpp completas).
#===============================================================================
option(DJDECK_ENABLE_TESTS "Build unit tests with Catch2" ON)

# T2 (plano de testes .hermes/plans/2026-12-28_202113): sanitizador de memória.
# O MSVC NÃO tem UBSan (/fsanitize=undefined é Clang/GCC) nem TSan no Windows;
# o único sanitizador disponível é o ASan (/fsanitize=address, VS 2019 16.9+),
# que é justamente o que apanha as classes de bug que importam aqui — OOB
# (D7) e UAF (A1). Default OFF: o build normal não muda nenhum flag.
option(DJDECK_ENABLE_SANITIZERS "Compilar djdeck_tests com o ASan do MSVC (/fsanitize=address)" OFF)

if (DJDECK_ENABLE_TESTS)
    FetchContent_Declare(
        CATCH2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.5.2
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(CATCH2)

    # M17: os ficheiros de teste sao apanhados por GLOB (com
        # CONFIGURE_DEPENDS, como o glob de Source/), nao listados a mao.
        #
        # Com a lista manual, um `tests/test_*.cpp` novo entrava no repositorio e
        # NUNCA na suite — sem aviso. RED provado: um ficheiro de teste novo nao
        # era compilado no binario e `--list-tests` nao o listava.
        #
        # main.cpp entra explicitamente porque NAO segue a convencao test_*.cpp:
        # e' o ponto de entrada (inicializa o JUCE dentro de main()), por isso o
        # target usa Catch2::Catch2 (SEM main) e nao Catch2::Catch2WithMain.
        file(GLOB TestFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.cpp")
        # GLOB do Visual Studio nao detecta ficheiros novos automaticamente;
        # estes sao adicionados explicitamente (veja comentario na linha 332).
        list(APPEND TestFiles
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_deck_quantize_button.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_deckplayer_filter.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mixer_frequency_response.cpp"
        )
        list(APPEND TestFiles "${CMAKE_CURRENT_SOURCE_DIR}/tests/main.cpp")
        list(SORT TestFiles)

        add_executable(djdeck_tests
            ${TestFiles}

        # Implementacoes do projeto necessarias pelos testes
        Source/Song.cpp
        Source/DeckPlayer.cpp
        Source/CrossfaderComponent.cpp
        Source/CamelotKeyComponent.cpp
        Source/MusicalKey.cpp   # Task 11: tabela Camelot canonica compartilhada
        Source/DeckHeaderComponent.cpp
        Source/JogWheelComponent.cpp
        Source/KeyLockButton.cpp   # botao do Key Lock (o cadeado ao lado do pitch)

        # Task 9b: as DUAS waveforms, para o teste de coerencia entre elas
        # (brief da Task 9b, teste 2b). Sao adicionadas — nunca substituem.
        Source/BigWaveformComponent.cpp
        Source/MiniWaveformComponent.cpp
        Source/LibraryDatabase.cpp
        Source/LibraryStore.cpp
        Source/LibraryTreeModel.cpp   # paintItem da arvore (teste de regressao)
        Source/BeatGrid.cpp
        # Task 10: editor de grade. Nao arrasta a arvore GUI — o editor so
        # depende de BeatGrid.h e de juce_core (R6 do plano).
        Source/BeatGridEditor.cpp
        Source/BeatThisFeatureExtractor.cpp
        Source/BeatThisDetector.cpp   # detetor ONNX Beat This! (Task 5)
        Source/TempoEstimator.cpp     # estimador puro do periodo observado
        Source/ort_bridge.c           # ponte C para o ONNX Runtime (compilado como C)

        # Task 8: servico de analise offline e colunas da playlist.
        Source/AnalysisService.cpp
        Source/PlaylistColumns.cpp

        # M15 (parcial): o PlaylistComponent passa a ser testado. Antes ele
        # ficava de fora por causa do TagLib — mas o TagLib e um target
        # FetchContent disponivel aqui, entao nao ha motivo para deixar a
        # playlist sem regressao automatizada.
        Source/PlaylistComponent.cpp
        Source/TagLibReader.cpp
        Source/TagLibFileStream.cpp

        # M15 (parcial): o canal do mixer passa a ser testado (botao CUE).
        Source/ChannelStripComponent.cpp
        Source/KnobComponent.cpp
        Source/VUMeterComponent.cpp

        # M15 (final): a camada de integracao que faltava. O argumento antigo
        # era "dependem de toda a arvore GUI" — mas o que estes ficheiros usam
        # ja esta tudo ligado aqui (juce_gui_basics, juce_audio_*, taglib, os
        # modulos do projeto). Ficarem fora do target nao era falta de
        # dependencia: era falta de os ter acrescentado. Main.cpp fica de fora
        # de proposito — define main(), que colidiria com o do Catch2 em
        # tests/main.cpp (a suite corre com o seu proprio entry point).
        Source/DeckComponent.cpp
        Source/MixerComponent.cpp
        Source/LibraryComponent.cpp
        Source/GlobalHeaderComponent.cpp
        Source/BigWaveformsComponent.cpp
        Source/HotCuePadsComponent.cpp
        Source/BeatJumpComponent.cpp
        Source/MainComponent.cpp
        Source/RekordboxLookAndFeel.cpp   # exigido pelo construtor do MainComponent

        # M1: regra master/escravo, isolada da GUI para poder ser testada.
                Source/DeckMasterState.cpp

                # M4: o que dizer ao utilizador quando o banco da biblioteca nao abre.
                Source/LibraryOpenReport.cpp

        # O detector de BPM por analise de audio (usa juce::dsp::FFT).
        Source/BpmDetector.cpp

        # C3: o envelope de magnitude derivado dos picos persistidos (o snap
        # da grade ao ataque/pico).
        Source/WaveformEnvelope.cpp

        # A1: motor de tempo (Key Lock) — wrapper do Signalsmith Stretch.
        Source/TimeStretchAudioSource.cpp

        # A4: matemática do sync (classe pura, sem áudio nem GUI).
        Source/DeckSyncController.cpp

        # Pipeline de analise de uma decodificacao (Task 7).
        Source/FileHash.cpp
        Source/TrackAnalysisPipeline.cpp
        Source/WaveformPeakBuilder.cpp
        Source/KeyAnalyzer.cpp          # deteccao de tom (Task 7b)
        Source/KeyModelSession.cpp      # sessao ONNX do KeyNet (Task 7b)
    )

    target_link_libraries(djdeck_tests PRIVATE
        Catch2::Catch2
        djdeck_sqlite
        tag                      # TagLib: leitura de metadados (PlaylistComponent)
        signalsmith-stretch      # motor de tempo (Key Lock); MIT, ver LICENSES.md
        ${ONNXRUNTIME_LIB}
        juce::juce_core
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_utils

        # juce::dsp: o BpmDetector usa juce::dsp::FFT e o DeckPlayer usa
        # juce::IIRFilter (EQ e filtro).
        juce::juce_dsp
    )

    target_include_directories(djdeck_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
        ${ONNXRUNTIME_SANITIZED_INCLUDE_DIR}
        ${ONNXRUNTIME_INCLUDE_DIR}

        # TagLib: os headers incluem-se uns aos outros pelo nome curto
        # ("tfile.h", "taglib_export.h"), entao todos os subdiretorios
        # precisam estar no include path (ver TAGLIB_INCLUDE_DIRS acima).
        ${taglib_SOURCE_DIR}
        ${taglib_SOURCE_DIR}/taglib
        ${taglib_BINARY_DIR}
        ${utf8cpp_SOURCE_DIR}/source
        ${TAGLIB_INCLUDE_DIRS}
    )

    target_compile_definitions(djdeck_tests PRIVATE
        DJDECK_TESTS=1

        # No JUCE 9 o default de JUCE_MODAL_LOOPS_PERMITTED passou de 1 para 0
        # (ver BREAKING_CHANGES.md). Sem ele, MessageManager nao tem
        # runDispatchLoopUntil() e os testes nao conseguem processar a fila de
        # mensagens -- o callback do AnalysisService chega por
        # MessageManager::callAsync e so e entregue se o message loop correr.
        #
        # As fontes do juce_events sao compiladas DENTRO deste target (nao ha
        # uma biblioteca estatica partilhada), por isso o define e coerente
        # com o header em todas as TUs deste binario.
        JUCE_MODAL_LOOPS_PERMITTED=1

        # Caminho absoluto (independente do diretorio de trabalho do processo)
        # para o fixture golden do frontend Beat This (Task 4).
        "DJDECK_GOLDEN_JSON=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/data/beat_this_frontend_golden.json\""

        # Caminho absoluto (independente do diretorio de trabalho do processo)
        # para a pasta de fixtures de teste (Task 5).
        "DJDECK_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/data\""

        # Raiz de Source/ para a varredura de literais nao-ASCII (teste de UI).
        "DJDECK_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/Source\""
        "DJDECK_TEST_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests\""
    )

    # T2 (plano de testes .hermes/plans/2026-12-28_202113): ASan do MSVC.
    # O MSVC NÃO tem UBSan (/fsanitize=undefined é Clang/GCC) nem TSan no
    # Windows — só ASan (/fsanitize=address), que apanha OOB (D7) e UAF (A1).
    #
    # MEDIDO (build Builds_asan): a instrumentação PARCIAL falha no link —
    # Catch2 e TagLib (libs estáticas C++ separadas) sem o flag fazem as
    # anotações de contentores do STL do MSVC divergirem (LNK2038
    # 'annotate_string'/'annotate_vector', 334 ocorrências). Têm de ser
    # instrumentados TAMBÉM. JUCE compila DENTRO do djdeck_tests (já coerente),
    # SQLite é C (sem anotações STL) e signalsmith/utfcpp são header-only —
    # nenhum destes deu mismatch.
    # O link NÃO leva /fsanitize=address: o link.exe do MSVC não o reconhece
    # (LNK4044); o runtime (clang_rt.asan_dynamic-x86_64) é ligado pelos
    # directivos que o próprio cl embute nos .obj instrumentados (medido: sem
    # LNK2019 de runtime no link, só os LNK2038 de anotações).
    # Limitação (§6-Q2): a DLL do ONNX Runtime não é instrumentada → bugs
    # INTERNOS do ORT não são cobertos (mas o OOB do djdeck nas cópias de
    # ort_bridge é, que é a classe D7). O runtime DLL tem de estar acessível
    # no runtime — o tools/run_sanitizers.ps1 trata disso. Default OFF.
    if (DJDECK_ENABLE_SANITIZERS AND MSVC)
        target_compile_options(djdeck_tests PRIVATE /fsanitize=address)
        target_compile_options(Catch2 PRIVATE /fsanitize=address)
        target_compile_options(tag     PRIVATE /fsanitize=address)
        # ASan é incompatível com incremental linking: o link.exe emite LNK4300
        # ("ignorando /INCREMENTAL porque o módulo de entrada contém metadados
        # ASAN"). /INCREMENTAL:NO é opção legítima do link (ao contrário de
        # /fsanitize=address, que o link.exe rejeita com LNK4044) e silencia o
        # aviso — só afeta o link, não o comportamento em runtime.
        target_link_options(djdeck_tests PRIVATE /INCREMENTAL:NO)
    endif()

    # Os testes rodam como console app (sem janela GUI).
    set_target_properties(djdeck_tests PROPERTIES
        WIN32_EXECUTABLE FALSE
    )

    # A6: este POST_BUILD referencia o target djdeck_tests, por isso TEM que
    # ficar dentro do if(DJDECK_ENABLE_TESTS). Fora dele, configurar com testes
    # desligados falhava com "No TARGET 'djdeck_tests' has been created".
    #
    # Copia a DLL do ONNX Runtime, o modelo e o manifesto ao lado do exe de
    # testes (os testes localizam os ficheiros ao lado do proprio executavel).
    add_custom_command(TARGET djdeck_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ONNXRUNTIME_DLL}"           "$<TARGET_FILE_DIR:djdeck_tests>"
            "${CMAKE_CURRENT_SOURCE_DIR}/models/beat_this_small0.onnx"  "$<TARGET_FILE_DIR:djdeck_tests>"
            "${CMAKE_CURRENT_SOURCE_DIR}/models/manifest.json"          "$<TARGET_FILE_DIR:djdeck_tests>"
            "${CMAKE_CURRENT_SOURCE_DIR}/models/openkeyscan3.onnx"      "$<TARGET_FILE_DIR:djdeck_tests>"
            "${CMAKE_CURRENT_SOURCE_DIR}/models/openkeyscan3_manifest.json" "$<TARGET_FILE_DIR:djdeck_tests>"
        COMMENT "Copiando onnxruntime.dll, modelos e manifestos ao lado do djdeck_tests.exe"
                VERBATIM)

            # M14: o codegen corre DEPOIS de os dois targets existirem. A funcao liga
            # a dependencia a cada target so quando ele ja existe — chamada antes
            # (como era, ao lado de `juce_add_gui_app`), o `if (TARGET djdeck_tests)`
            # avaliava falso e os testes compilavam contra um LayoutConfig.hpp
            # obsoleto. RED provado: tocar em Source/layout.json e compilar apenas
            # `djdeck_tests` nao regenerava o header.
            djdeck_layout_codegen()
        endif()

        # ---------------------------------------------------------------------
        # Sonda de diagnostico dos dispositivos (PFL / MIDI).
        #
        # Nao e' parte do produto: e' uma consola que lista os dispositivos de
        # audio e MIDI da maquina e escuta o MIDI durante N segundos. E' como
        # se leem as mensagens exactas de uma controladora (para um layout
        # fixo do modelo) sem as adivinhar.
        #
        # A sonda VIVE em Source/Scratch/, que o .gitignore exclui — e' uma
        # ferramenta LOCAL, por decisao do repo. Por isso o target so existe se
        # o ficheiro estiver no disco: num clone limpo o configure tem de
        # continuar a passar (sem esta guarda, quebraria com
        # "Cannot find source file").
        # ---------------------------------------------------------------------
        if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Scratch/device_probe.cpp")
            juce_add_console_app(djdeck_device_probe
                PRODUCT_NAME "djdeck-device-probe")

            target_sources(djdeck_device_probe PRIVATE
                Source/Scratch/device_probe.cpp)

            target_link_libraries(djdeck_device_probe PRIVATE
                juce::juce_audio_devices
                juce::juce_audio_basics
                juce::juce_core
                juce::juce_events
                juce::juce_gui_basics
                juce::juce_graphics
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)

            target_compile_definitions(djdeck_device_probe PRIVATE
                JUCE_MODAL_LOOPS_PERMITTED=1)

            # O target so existe localmente: um aviso deixa isso claro no
            # configure, para ninguem procurar dele num clone.
            message (STATUS "djdeck: sonda de dispositivos (Source/Scratch) activa — nao versionada")
        endif()
