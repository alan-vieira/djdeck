<#
.SYNOPSIS
    T2 (plano de testes .hermes/plans/2026-12-28_202113): compila e corre a
    suite de testes do djdeck sob o ASan do MSVC.

.DESCRIPTION
    O MSVC NAO tem UBSan (/fsanitize=undefined e so Clang/GCC) nem TSan no
    Windows - o unico sanitizador disponivel e o ASan (/fsanitize=address,
    VS 2019 16.9+), que apanha OOB (classe D7) e UAF (classe A1).

    Usa uma arvore de build dedicada (Builds_asan/) e reusa os Builds/_deps
    (sem re-download). O build normal NAO e tocado: a opcao
    DJDECK_ENABLE_SANITIZERS e OFF por defeito e o bloco ASan do CMakeLists
    so corre com ela ligada.

    Factos MEDIDOS nestas ferramentas (ver comentarios no CMakeLists.txt):
      - Catch2 e TagLib TEM de ser instrumentados tambem; caso contrario o
        link falha com LNK2038 ('annotate_string'/'annotate_vector') - as
        anotacoes de contentores do STL do MSVC divergem entre libs estaticas
        instrumentadas e nao instrumentadas. JUCE compila dentro do
        djdeck_tests (ja coerente); SQLite e C; signalsmith/utfcpp header-only.
      - NAO se passa /fsanitize=address ao link: o link.exe do MSVC nao o
        reconhece (LNK4044). O runtime e ligado pelos directivos que o cl
        embute nos .obj instrumentados.
      - O exe importa clang_rt.asan_dynamic-x86_64.dll -> tem de estar AO LADO
        do exe em runtime. Este script localiza-o no toolchain MSVC (sem
        versao hardcoded) e copia.
      - /INCREMENTAL:NO silencia o LNK4300 (ASan e incompativel com incremental
        linking) - so afeta o link, nao o runtime.

    BASELINE MEDIDO (2026-12-28, MSVC 14.44 / VS 2022): a suite ~[responsive]
    esta CLEAN sob ASan - 406 casos / 227143 assercoes, 0 relatorios
    AddressSanitizer, exit 0. A "mordida" do gate foi verificada com um OOB
    deliberado (heap-buffer-overflow reportado, exit 1) - logo o "clean" e um
    clean real, nao um sanitizador inativo.

    LIMITACAO (6-Q2 do plano): a DLL do ONNX Runtime NAO e instrumentada ->
    bugs INTERNOS do ORT nao sao cobertos. Mas o OOB do djdeck nas copias de
    ort_bridge (a classe D7) E coberto - o ASan intercepta o allocator global
    do processo e o codigo djdeck e instrumentado.

.PARAMETER SuiteFilter
    Filtro Catch2 a correr. Default: "~[responsive]" (o gate padrao do projeto).
    Use um subconjunto para uma verificacao rapida (ex.: "[corpus]").

.PARAMETER BuildOnly
    Compila mas NAO corre a suite (util para preparar a arvore).

.EXAMPLE
    powershell -File tools/run_sanitizers.ps1
    powershell -File tools/run_sanitizers.ps1 -SuiteFilter "[corpus]"
    powershell -File tools/run_sanitizers.ps1 -BuildOnly

.NOTES
    Exit code: 0 se a suite passou clean sob ASan; != 0 caso contrario (ou se
    configure/build falharem). Integrar em CI em T7.
#>
param(
    [string]$SuiteFilter = "~[responsive]",
    [switch]$BuildOnly
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot "Builds_asan"
$DepsDir  = Join-Path $RepoRoot "Builds\_deps"
$ExeDir   = Join-Path $BuildDir "Debug"
$Exe      = Join-Path $ExeDir "djdeck_tests.exe"
$AsanName = "clang_rt.asan_dynamic-x86_64.dll"

Write-Host "=== T2: build ASan do djdeck (arvore dedicada Builds_asan/) ===" -ForegroundColor Cyan

# --- 1. Configure (arvore dedicada, reusa _deps, sanitizadores LIGADOS) -----
Write-Host "[1/4] Configure Builds_asan (DJDECK_ENABLE_SANITIZERS=ON)..."
cmake -S $RepoRoot -B $BuildDir `
    -DJDECK_ENABLE_TESTS=ON `
    -DDJDECK_ENABLE_SANITIZERS=ON `
    -DFETCHCONTENT_BASE_DIR="$DepsDir"
if ($LASTEXITCODE -ne 0) { throw "configure falhou (exit $LASTEXITCODE)" }

# --- 2. Build djdeck_tests sob ASan ----------------------------------------
Write-Host "[2/4] Build djdeck_tests (Debug, /fsanitize=address)..."
cmake --build $BuildDir --config Debug --target djdeck_tests
if ($LASTEXITCODE -ne 0) { throw "build falhou (exit $LASTEXITCODE)" }
if (-not (Test-Path $Exe)) { throw "exe nao gerado: $Exe" }

# --- 3. Runtime ASan ao lado do exe ----------------------------------------
# O exe importa clang_rt.asan_dynamic-x86_64.dll; o Windows procura primeiro
# no directorio do exe. Localiza no toolchain MSVC (curingas na versao) e
# copia se ainda nao estiver presente.
Write-Host "[3/4] Runtime ASan ($AsanName)..."
$AsanDst = Join-Path $ExeDir $AsanName
if (-not (Test-Path $AsanDst)) {
    $patterns = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\$AsanName",
        "C:\Program Files\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\$AsanName"
    )
    $found = Get-ChildItem -Path $patterns -ErrorAction SilentlyContinue |
             Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $found) {
        throw "$AsanName nao encontrado no toolchain MSVC - instale o componente 'VC++ tools' / ASan runtime (VS 2019 16.9+)."
    }
    Copy-Item $found.FullName $AsanDst
    Write-Host "      copiado de: $($found.FullName)"
} else {
    Write-Host "      ja presente em: $AsanDst"
}

if ($BuildOnly) {
    Write-Host "=== BuildOnly: arvore ASan pronta em $ExeDir (suite nao corrida) ===" -ForegroundColor Green
    exit 0
}

# --- 4. Correr a suite sob ASan --------------------------------------------
Write-Host "[4/4] Suite sob ASan: '$SuiteFilter'..." -ForegroundColor Cyan
& $Exe $SuiteFilter
$exit = $LASTEXITCODE

Write-Host ""
if ($exit -eq 0) {
    Write-Host "=== ASan PASS (exit 0) - suite clean sob AddressSanitizer ===" -ForegroundColor Green
} else {
    Write-Host "=== ASan FAIL (exit $exit) - ver relatorios 'AddressSanitizer' acima ===" -ForegroundColor Red
    Write-Host "    Falsos positivos de JUCE/ORT documentam-se e filtram-se (nao se 'consertam' no produto)."
}
exit $exit