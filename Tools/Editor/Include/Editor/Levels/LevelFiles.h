#pragma once

#include "Editor/Levels/LevelEdit.h"
#include "Scene/Document/SceneDocument.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Niveles en Content/Scenes/<proyecto>, guardado determinista y seguro.
namespace AeEditor::Levels {
  inline constexpr const char *SCENES_FOLDER = "Content/Scenes"; // relativo a la raíz
  inline constexpr const char *LEVEL_TRASH = ".ae-trash"; // papelera en la carpeta de niveles, eliminar se deshace

  std::filesystem::path LevelsFolder(const std::filesystem::path &root, const std::string &project);
  std::filesystem::path LevelPath(const std::filesystem::path &root, const std::string &project, const std::string &level);
  std::string LevelName(const std::string &project, const std::string &level); // "Content/Scenes/<proyecto>/<nivel>.json", para los mensajes
  std::vector<std::string> ListLevels(const std::filesystem::path &root, const std::string &project); // por nombre, sin la papelera

  enum class FileStatus {
    Ok,
    Unchanged, // no había nada que escribir
    InvalidName, // nombre no válido para nivel o archivo
    Exists, // ya hay un nivel con ese nombre
    Missing, // el archivo no existe
    Unreadable, // documento no válido para el motor, con sus problemas
    ChangedOutside, // cambió desde que se leyó, no se escribe
    Failed, // el sistema no dejó leer o escribir
  };

  struct FileResult {
    FileStatus status = FileStatus::Ok;
    std::string message; // archivo y causa, en inglés como el registro
    SceneDocument::Problems problems;
    std::vector<std::string> warnings; // avisos que no impiden, como una copia sin refrescar

    explicit operator bool() const { return status == FileStatus::Ok || status == FileStatus::Unchanged; }
  };

  // Nivel nuevo con «fondo», «mundo» y una cámara primaria.
  SceneDocument NewLevel(const std::string &name, SceneDocument::Vector designSize);
  // Cada operación llega a las copias de ejecución.
  FileResult CreateLevel(const std::filesystem::path &root, const std::string &project, const std::string &name, SceneDocument::Vector designSize,
                         const std::vector<std::filesystem::path> &runFolders = {});
  FileResult DuplicateLevel(const std::filesystem::path &root, const std::string &project, const std::string &from, const std::string &to,
                            const std::vector<std::filesystem::path> &runFolders = {});
  // Escribe el nuevo entero antes de apartar el viejo.
  FileResult RenameLevel(const std::filesystem::path &root, const std::string &project, const std::string &from, const std::string &to,
                         const std::vector<std::filesystem::path> &runFolders = {});
  // Lo mueve a .ae-trash y quita sus copias de ejecución.
  FileResult DeleteLevel(const std::filesystem::path &root, const std::string &project, const std::string &name,
                         const std::vector<std::filesystem::path> &runFolders = {});

  // Refresca las copias de ejecución y devuelve sus fallos.
  std::vector<std::string> RefreshRunCopies(const std::vector<std::filesystem::path> &runFolders, const std::string &project,
                                            const std::string &level, const std::string &bytes);

  // Prefabs en Content/Scenes/<proyecto>/Prefabs, con nombres de nivel.
  inline constexpr const char *PREFABS_FOLDER = "Prefabs"; // dentro de la carpeta de niveles del proyecto
  std::filesystem::path PrefabsFolder(const std::filesystem::path &root, const std::string &project);
  std::filesystem::path PrefabPath(const std::filesystem::path &root, const std::string &project, const std::string &prefab);
  std::string PrefabName(const std::string &project, const std::string &prefab); // "Content/Scenes/<proyecto>/Prefabs/<prefab>.json"
  std::vector<std::string> ListPrefabs(const std::filesystem::path &root, const std::string &project); // por nombre, sin la papelera
  // Lee el prefab como la escena, con sus reglas.
  FileResult ReadPrefab(const std::filesystem::path &root, const std::string &project, const std::string &prefab, SceneDocument &document);
  // Guarda con su nombre, Exists si ya hay salvo overwrite.
  FileResult SavePrefab(const std::filesystem::path &root, const std::string &project, const SceneDocument &prefab, bool overwrite,
                        const std::vector<std::filesystem::path> &runFolders);
  // Lo mueve a Prefabs/.ae-trash y quita sus copias.
  FileResult DeletePrefab(const std::filesystem::path &root, const std::string &project, const std::string &prefab,
                          const std::vector<std::filesystem::path> &runFolders = {});

  // Copias quitadas de ejecución y sus fallos.
  struct RunCleanup {
    int removed = 0;
    std::vector<std::string> failures;
  };
  // Quita de ejecución una textura que la raíz ya no tiene.
  RunCleanup RemoveRunTexture(const std::vector<std::filesystem::path> &runFolders, const std::filesystem::path &root, const std::string &texture);

  // Nivel abierto con su archivo, lo leído y su edición.
  class LevelSession {
  public:
    FileResult Open(const std::filesystem::path &root, const std::string &project, const std::string &level);
    void Close();
    bool IsOpen() const { return open_; }

    // Guarda si hay cambios, overwrite pisa un cambio externo.
    FileResult Save(bool overwrite = false);
    FileResult Reload(); // descarta la edición y vuelve a leer el archivo
    bool Dirty() const { return open_ && edit_.State() != savedState_; }
    bool ChangedOutside() const; // compara el archivo con lo último leído o guardado

    LevelEdit &Edit() { return edit_; }
    const LevelEdit &Edit() const { return edit_; }
    const std::filesystem::path &Root() const { return root_; }
    const std::string &Project() const { return project_; }
    const std::string &Level() const { return level_; }
    const std::filesystem::path &File() const { return file_; }
    const std::string &Bytes() const { return bytes_; } // lo leído o lo último guardado
    const SceneDocument::Problems &Warnings() const { return warnings_; } // los avisos al abrir

    void SetRunFolders(std::vector<std::filesystem::path> folders) { runFolders_ = std::move(folders); }

  private:
    std::filesystem::path root_;
    std::string project_;
    std::string level_;
    std::filesystem::path file_;
    std::string bytes_;
    std::uint64_t savedState_ = 0;
    SceneDocument::Problems warnings_;
    std::vector<std::filesystem::path> runFolders_;
    LevelEdit edit_;
    bool open_ = false;
  };
} // namespace AeEditor::Levels
