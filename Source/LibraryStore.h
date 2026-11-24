#pragma once

#include <juce_core/juce_core.h>
#include "Song.h"

//==============================================================================
// Persistencia da biblioteca de faixas.
//
// O SQLite (%APPDATA%/djdeck/library.sqlite) e a fonte da verdade da
// biblioteca em tempo de execucao desde a Task 3. O XML
// (%APPDATA%/djdeck/library.xml) e o formato legado: e usado so como
// importador unico na migracao e mantido como backup apos a migracao
// bem-sucedida.
//
// Todos os metodos recebem ou aceitam caminhos explicitos, para que os testes
// de unidade nao toquem no %APPDATA%/djdeck real.
//
// Ver docs/ROADMAP.md — "Biblioteca para metadados".
class LibraryStore
{
public:
    // Caminho do arquivo onde a biblioteca e gravada.
    static juce::File getLibraryFile();

    // Grava a lista de faixas. Retorna true em caso de sucesso.
    static bool save (const juce::Array<Song>& songs);

    // Le a lista de faixas gravada.
    //
    // Faixas cujo arquivo nao existe mais sao ignoradas — o usuario pode ter
    // movido ou apagado a musica. As metadados sao relidas do arquivo, para
    // que uma edicao feita fora do app apareca.
    static juce::Array<Song> load();

    // Le a lista de faixas gravada em `xmlFile`. Mesmo filtro de existencia de arquivo.
    static juce::Array<Song> load (const juce::File& xmlFile);

    // Grava a lista de faixas em XML em `xmlFile`. Retorna true em caso de sucesso.
    static bool save (const juce::Array<Song>& songs, const juce::File& xmlFile);

    // Caminho do banco SQLite primario: %APPDATA%/djdeck/library.sqlite
    static juce::File getDatabaseFile();

    // Caminho de backup do XML apos migracao bem-sucedida.
    // Nao colide com backups anteriores: .migrated, .migrated.1, .migrated.2, ...
    static juce::File getBackupPath (const juce::File& xmlFile);

    // Renomeia (move, nunca apaga) o XML para o seu caminho de backup.
    // Retorna false se nao houver XML para mover.
    static bool backupXmlFile (const juce::File& xmlFile);

private:
    static juce::File getAppFolder();
    static bool saveToFile (const juce::Array<Song>& songs, const juce::File& xmlFile);
    static juce::Array<Song> loadFromFile (const juce::File& xmlFile);
};
