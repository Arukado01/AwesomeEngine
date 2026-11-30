#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class FileLock;

// Limpiar la compilación o eliminar una raíz con sus guardas.
namespace AeEditor {
  // Borra <raíz>/Build conservando los archivos del jugador.
  enum class CleanOutcome {
    Cleaned, // borrada con los archivos del jugador intactos
    NothingToClean, // la raíz no tiene carpeta de compilación
    InUse, // un programa usa la carpeta, no se borró nada
    Failed, // otro error que explica detail
  };
  struct CleanResult {
    CleanOutcome outcome = CleanOutcome::Failed;
    std::vector<std::string> kept; // archivos del jugador conservados, relativos a Build/
    std::string detail; // causa técnica, en inglés, si no salió bien
  };
  std::vector<std::string> PlayerFiles(const std::filesystem::path &root); // lo que se conservaría, relativo a Build/
  CleanResult CleanBuild(const std::filesystem::path &root);

  // Las siete guardas de «Eliminar del disco».
  enum class Guard {
    NotListed, // no está en projects.json
    Missing, // no existe
    NotRoot, // sin CMakeLists.txt o sin descriptores
    Engine, // es, contiene o está en el motor en uso
    EditorHome, // es, contiene o está en la carpeta del editor
    ProjectsFolder, // es o contiene la carpeta de proyectos
    UserFolder, // es o contiene la carpeta del usuario
    DriveRoot, // es la raíz de una unidad
    OtherRoot, // contiene otra raíz de la lista
    Link, // es un enlace o un punto de montaje
    LinkInside, // contiene un enlace que el editor no sigue
    Open, // la tiene abierta un editor
    Building, // hay una compilación en curso sobre ella
    NoRecycleBin, // su unidad no tiene papelera
  };
  struct GuardProblem {
    Guard guard;
    std::filesystem::path detail; // la carpeta con la que choca, si viene al caso
  };
  struct GitState {
    int changes = 0; // archivos con cambios sin confirmar
    bool remote = true; // tiene al menos un remoto
  };
  struct DeleteContext {
    std::vector<std::filesystem::path> registered; // las raíces de projects.json
    std::filesystem::path engine; // la raíz del motor en uso
    std::filesystem::path editorHome; // la carpeta del editor
    std::filesystem::path projectsFolder; // la carpeta de proyectos
    std::filesystem::path userFolder; // la carpeta del usuario
    std::function<bool(const std::filesystem::path &)> isOpen; // la tiene abierta este u otro editor
    std::function<bool(const std::filesystem::path &)> hasRecycleBin; // su unidad tiene papelera
    std::function<std::optional<GitState>(const std::filesystem::path &)> git; // vacío si no es un repositorio
  };
  struct DeleteCheck {
    std::vector<GuardProblem> problems; // con uno, no se elimina y no se toca nada
    std::optional<GitState> git; // aviso que la confirmación menciona sin impedir
    bool Allowed() const { return problems.empty(); }
    bool GitWarning() const { return git && (git->changes > 0 || !git->remote); }
  };
  DeleteCheck CheckDelete(const std::filesystem::path &root, const DeleteContext &context);
  // Con guardas y nombre confirmados, envía la raíz a la papelera.
  std::string DeleteRoot(const std::filesystem::path &root, const std::string &name, const std::string &typed, const DeleteContext &context);
  std::optional<GitState> ReadGitState(const std::filesystem::path &root); // con git --no-optional-locks, vacío fuera de un repositorio

  // Nombre de archivo por raíz según la huella de su ruta.
  std::string RootFileStem(const std::filesystem::path &root);

  // Bloqueo por raíz abierta que el sistema suelta al morir.
  class RootLock {
  private:
    std::unique_ptr<FileLock> lock_;

  public:
    RootLock(const std::filesystem::path &editorHome, const std::filesystem::path &root);
    ~RootLock();
    RootLock(RootLock &&) noexcept;
    RootLock &operator=(RootLock &&) noexcept;
    bool Held() const;
  };
  bool OpenInSomeEditor(const std::filesystem::path &editorHome, const std::filesystem::path &root);
} // namespace AeEditor
