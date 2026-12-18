#pragma once

#include "Editor/Levels/LevelEdit.h"
#include "Scene/Document/SceneDocument.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Los niveles de un proyecto en disco: Content/Scenes/<proyecto>/<nivel>.json en la raíz, que es lo versionable.
// Guardar escribe bytes deterministas de una vez, nunca pisa un cambio hecho fuera del editor y refresca las copias de ejecución.
namespace AeEditor::Levels {
  inline constexpr const char *SCENES_FOLDER = "Content/Scenes"; // relativo a la raíz
  inline constexpr const char *LEVEL_TRASH = ".ae-trash"; // dentro de la carpeta de niveles del proyecto: eliminar se deshace

  std::filesystem::path LevelsFolder(const std::filesystem::path &root, const std::string &project);
  std::filesystem::path LevelPath(const std::filesystem::path &root, const std::string &project, const std::string &level);
  std::string LevelName(const std::string &project, const std::string &level); // "Content/Scenes/<proyecto>/<nivel>.json", para los mensajes
  std::vector<std::string> ListLevels(const std::filesystem::path &root, const std::string &project); // por nombre, sin la papelera

  enum class FileStatus {
    Ok,
    Unchanged, // no había nada que escribir
    InvalidName, // el nombre no vale para un nivel ni para su archivo
    Exists, // ya hay un nivel con ese nombre
    Missing, // el archivo no existe
    Unreadable, // no es un documento válido de la versión que conoce el motor (con sus problemas)
    ChangedOutside, // el archivo cambió desde que se leyó: no se escribe
    Failed, // el sistema no dejó leer o escribir
  };

  struct FileResult {
    FileStatus status = FileStatus::Ok;
    std::string message; // archivo y causa, en inglés como el registro
    SceneDocument::Problems problems;
    std::vector<std::string> warnings; // lo que no impidió la operación, como una copia de ejecución sin refrescar

    explicit operator bool() const { return status == FileStatus::Ok || status == FileStatus::Unchanged; }
  };

  // Un nivel nuevo: las capas «fondo» y «mundo» y una cámara primaria del tamaño de diseño, centrada en él.
  SceneDocument NewLevel(const std::string &name, SceneDocument::Vector designSize);
  // Las operaciones de archivo llevan sus cambios a las copias de ejecución (runFolders): el juego ve lo mismo que la raíz.
  FileResult CreateLevel(const std::filesystem::path &root, const std::string &project, const std::string &name, SceneDocument::Vector designSize,
                         const std::vector<std::filesystem::path> &runFolders = {});
  FileResult DuplicateLevel(const std::filesystem::path &root, const std::string &project, const std::string &from, const std::string &to,
                            const std::vector<std::filesystem::path> &runFolders = {});
  // El archivo nuevo se escribe entero antes de apartar el viejo a la papelera: un corte deja dos copias, nunca ninguna.
  FileResult RenameLevel(const std::filesystem::path &root, const std::string &project, const std::string &from, const std::string &to,
                         const std::vector<std::filesystem::path> &runFolders = {});
  // A .ae-trash, sin borrar; sus copias de ejecución sí se quitan, porque la raíz ya no lo tiene.
  FileResult DeleteLevel(const std::filesystem::path &root, const std::string &project, const std::string &name,
                         const std::vector<std::filesystem::path> &runFolders = {});

  // Escribe el nivel en el Content/ de cada carpeta de ejecución que lo tenga; devuelve los fallos, uno por carpeta.
  std::vector<std::string> RefreshRunCopies(const std::vector<std::filesystem::path> &runFolders, const std::string &project,
                                            const std::string &level, const std::string &bytes);

  // Los prefabs de un proyecto: Content/Scenes/<proyecto>/Prefabs/<prefab>.json, con las reglas de nombre de un nivel.
  inline constexpr const char *PREFABS_FOLDER = "Prefabs"; // dentro de la carpeta de niveles del proyecto
  std::filesystem::path PrefabsFolder(const std::filesystem::path &root, const std::string &project);
  std::filesystem::path PrefabPath(const std::filesystem::path &root, const std::string &project, const std::string &prefab);
  std::string PrefabName(const std::string &project, const std::string &prefab); // "Content/Scenes/<proyecto>/Prefabs/<prefab>.json"
  std::vector<std::string> ListPrefabs(const std::filesystem::path &root, const std::string &project); // por nombre, sin la papelera
  // Como lo leería la escena: un documento válido, con el nombre de su archivo y las reglas de prefab del motor.
  FileResult ReadPrefab(const std::filesystem::path &root, const std::string &project, const std::string &prefab, SceneDocument &document);
  // Con el nombre que lleva dentro; Exists si ya hay uno, salvo con overwrite. Refresca sus copias de ejecución.
  FileResult SavePrefab(const std::filesystem::path &root, const std::string &project, const SceneDocument &prefab, bool overwrite,
                        const std::vector<std::filesystem::path> &runFolders);
  // A Prefabs/.ae-trash, y fuera de las copias de ejecución: el juego ya no puede crearlo.
  FileResult DeletePrefab(const std::filesystem::path &root, const std::string &project, const std::string &prefab,
                          const std::vector<std::filesystem::path> &runFolders = {});

  // Lo que se quitó de las carpetas de ejecución: cuántas copias y los fallos, uno por carpeta.
  struct RunCleanup {
    int removed = 0;
    std::vector<std::string> failures;
  };
  // Quita Content/Textures/<texture> de cada carpeta de ejecución si la raíz ya no la tiene; una ruta que salga de Textures/ no se sigue.
  RunCleanup RemoveRunTexture(const std::vector<std::filesystem::path> &runFolders, const std::filesystem::path &root, const std::string &texture);

  // El nivel abierto: su archivo, lo que se leyó de él y su edición.
  class LevelSession {
  public:
    FileResult Open(const std::filesystem::path &root, const std::string &project, const std::string &level);
    void Close();
    bool IsOpen() const { return open_; }

    // Guarda si hay cambios; overwrite escribe aunque el archivo haya cambiado fuera (solo si el usuario lo confirma).
    FileResult Save(bool overwrite = false);
    FileResult Reload(); // descarta la edición y vuelve a leer el archivo
    bool Dirty() const { return open_ && edit_.State() != savedState_; }
    bool ChangedOutside() const; // lee el archivo y lo compara con lo leído o guardado la última vez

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
