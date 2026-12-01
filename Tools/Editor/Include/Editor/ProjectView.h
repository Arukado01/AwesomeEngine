#pragma once

#include "Editor/RootStatus.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Resolver.h"
#include "ProjectGenerator/Trash.h"

#include <SFML/System/Vector2.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// La raíz abierta vista desde sus archivos, sin motor.
namespace AeEditor {
  enum class FileKind {
    Descriptor, // Games/Projects/<ID>.json
    Config, // Games/Include/Config/<ID>Config.h
    Types, // Games/Include/Types/<ID>Types.h
    Header, // Games/Include/<ID>.h
    Source, // Games/Source/<ID>.cpp
    Part, // par declarado en Games/{Include,Source}/<ID>/<Parte>
    GameFile, // otro archivo de las carpetas del juego
    Asset, // bajo Content/, declarado o en la carpeta del juego
    RootFile, // archivo común de la raíz
  };

  enum class AssetType { Texture, Sound, Music, Font, Data, Other };
  enum class AssetOrigin { Declared, Folder, Detected }; // de más a menos fiable

  struct TreeFile {
    std::string path; // relativa a la raíz, con '/'
    FileKind kind = FileKind::RootFile;
    std::uintmax_t size = 0;
  };

  struct GameNode {
    std::string id;
    std::string title;
    bool visible = true;
    std::vector<TreeFile> files; // descriptor, fuentes, pares, archivos y assets
  };

  struct RootTree {
    std::vector<GameNode> games; // en orden de ID, como los registra el motor
    std::vector<TreeFile> common; // archivos de la raíz sin juego
    std::vector<std::string> links; // enlaces y montajes que se listan sin seguir
    std::vector<std::string> engineBase; // la base de Content/ del motor, en solo lectura
    std::vector<std::string> onDisk; // archivos mirados sin Build/, .git/ ni .ae-*
  };

  struct AssetUse {
    std::string game; // ID
    AssetOrigin origin = AssetOrigin::Detected;
  };

  struct AssetEntry {
    std::string path; // relativa a Content/, con '/'
    AssetType type = AssetType::Other;
    std::uintmax_t size = 0;
    std::vector<AssetUse> uses; // un uso por juego, con su origen más fiable
  };

  AssetType AssetTypeOf(std::string_view path); // por extensión y, en audio, por la carpeta
  std::string AssetFolder(AssetType type); // Textures, Sounds, Musics, Fonts, Data u Other

  RootTree ScanRoot(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games, const std::filesystem::path &engineContent);
  std::vector<AssetEntry> IndexAssets(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games);

  // Filtro de Contenido por juego, tipo y texto.
  inline constexpr const char *SHARED_ASSETS = "*shared*";
  inline constexpr const char *UNASSIGNED_ASSETS = "*unassigned*";
  struct AssetFilter {
    std::string game;
    std::optional<AssetType> type;
    std::string search;
  };
  std::vector<const AssetEntry *> FilterAssets(const std::vector<AssetEntry> &assets, const AssetFilter &filter);
  const AssetUse *UseBy(const AssetEntry &asset, std::string_view game); // nullptr si ese juego no lo usa

  // Datos de un asset leídos de su archivo al previsualizar.
  struct AssetPreview {
    bool ok = false; // se pudo leer
    std::string error; // por qué no
    sf::Vector2u size; // ancho y alto de la textura
    std::string family; // familia de la fuente
    float seconds = 0.f; // duración del audio
    unsigned channels = 0;
    unsigned sampleRate = 0;
    std::string text; // primeros 4 KB de datos y texto
  };
  AssetPreview InspectAsset(const std::filesystem::path &file, AssetType type);

  struct EditResult {
    bool ok = false;
    std::string asset; // ruta del asset importado, relativa a Content/
    std::string message; // la causa si no salió bien, con archivo y campo
    bool retry = false; // conflicto sin escribir nada, repetir puede funcionar
  };
  // Copia un archivo externo a Content/ sin sustituir nada.
  EditResult ImportAsset(const std::filesystem::path &root, const std::filesystem::path &file, const std::string &game,
                         std::optional<AssetType> as = std::nullopt);
  // Declara assets cambiando solo el campo «assets».
  EditResult AssignAssets(const AeProject::Catalog &catalog, const std::filesystem::path &root, const std::string &game,
                          const std::vector<std::string> &assets);
  // Cambia solo el campo «menu» con el mismo protocolo.
  EditResult SaveMenu(const AeProject::Catalog &catalog, const std::filesystem::path &root, const std::string &game, const AeProject::MenuEntry &menu);

  // Descriptores, árbol y assets que se releen al cambiar.
  class ProjectView {
  private:
    const AeProject::Catalog *catalog_ = nullptr;
    AeProject::Options options_;
    std::filesystem::path engineContent_;
    std::filesystem::path root_;
    std::string name_;
    std::vector<AeProject::Descriptor> games_;
    std::string problem_; // por qué no se pudieron leer los descriptores
    RootTree tree_;
    std::vector<AssetEntry> assets_;
    std::vector<AeProject::TrashEntry> trash_; // juegos retirados en Games/Projects/.ae-trash
    std::string fingerprint_; // rutas, tamaños y fechas, si cambia se relee
    std::string game_; // juego elegido (selector y ventana «Abrir juego»)
    std::string file_; // archivo elegido, relativo a la raíz
    int revision_ = 0; // sube cada vez que cambia lo leído
    bool requested_ = false; // un panel pidió volver a leer mientras dibujaba

    std::string Fingerprint() const;
    void Load();

  public:
    void Configure(const AeProject::Catalog *catalog, AeProject::Options options, std::filesystem::path engineContent);
    bool Open(const std::filesystem::path &root, std::string name); // false si la raíz no se puede leer
    void Close();
    bool IsOpen() const { return !root_.empty(); }
    bool RefreshIfChanged(); // true si cambió el disco y se releyó
    void Refresh(); // vuelve a leer siempre
    // Pide releer antes del próximo frame, no al dibujar.
    void RequestRefresh() { requested_ = !root_.empty(); }
    bool RefreshIfRequested(); // true si había una petición y se volvió a leer

    const std::filesystem::path &Root() const { return root_; }
    const std::string &Name() const { return name_; }
    const std::vector<AeProject::Descriptor> &Games() const { return games_; }
    const AeProject::Descriptor *Game(std::string_view id) const;
    const std::string &Problem() const { return problem_; }
    const RootTree &Tree() const { return tree_; }
    const std::vector<AssetEntry> &Assets() const { return assets_; }
    const std::vector<AeProject::TrashEntry> &Trash() const { return trash_; } // la retirada más reciente primero
    const AeProject::Catalog *Catalog() const { return catalog_; }
    int Revision() const { return revision_; }

    const std::string &CurrentGame() const { return game_; }
    bool SelectGame(const std::string &id); // false si la raíz no tiene ese juego
    const std::string &SelectedFile() const { return file_; }
    void SelectFile(std::string path) { file_ = std::move(path); }
  };
} // namespace AeEditor
