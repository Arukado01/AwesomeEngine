#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class FileLock;

// Las formas de «eliminar» de Docs 12 §9 que no son del generador, sin interfaz (4C.3): limpiar la compilación de una raíz
// y eliminarla del disco con sus guardas. Quitar de la lista es de ProjectManager y retirar un juego, de ae-project remove.
namespace AeEditor {
  // Limpiar la compilación: borra <raíz>/Build y conserva los archivos del jugador (Content/Save*.json, Content/Slots/ y
  // Content/Screenshots/). Se apartan antes, sin copiarlos, y vuelven después con los mismos bytes.
  enum class CleanOutcome {
    Cleaned, // borrada; los archivos del jugador están en su sitio
    NothingToClean, // la raíz no tiene carpeta de compilación
    InUse, // un programa tiene abierta la carpeta (un juego o un editor lanzado desde ella): nada se borró
    Failed, // otro error; detail lo explica
  };
  struct CleanResult {
    CleanOutcome outcome = CleanOutcome::Failed;
    std::vector<std::string> kept; // archivos del jugador conservados, relativos a Build/
    std::string detail; // causa técnica, en inglés, si no salió bien
  };
  std::vector<std::string> PlayerFiles(const std::filesystem::path &root); // lo que se conservaría, relativo a Build/
  CleanResult CleanBuild(const std::filesystem::path &root);

  // Las siete guardas de «Eliminar del disco» (Docs 12 §9). Cada problema dice qué guarda falla y, si viene al caso, con qué.
  enum class Guard {
    NotListed, // 1. no está en projects.json
    Missing, // 1. no existe
    NotRoot, // 2. sin CMakeLists.txt o sin descriptores
    Engine, // 3. es, contiene o está dentro del motor en uso
    EditorHome, // 3. es, contiene o está dentro de la carpeta del editor
    ProjectsFolder, // 3. es o contiene la carpeta de proyectos
    UserFolder, // 3. es o contiene la carpeta del usuario
    DriveRoot, // 3. es la raíz de una unidad
    OtherRoot, // 3. contiene otra raíz de la lista
    Link, // 4. es un enlace o un punto de montaje
    LinkInside, // 4. contiene uno: el editor no los sigue ni decide qué hay detrás
    Open, // 5. la tiene abierta un editor
    Building, // 5. hay una compilación en curso sobre ella (4C.4)
    NoRecycleBin, // 6. su unidad no tiene papelera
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
    std::optional<GitState> git; // 7. aviso: no impide eliminar, pero la confirmación lo menciona
    bool Allowed() const { return problems.empty(); }
    bool GitWarning() const { return git && (git->changes > 0 || !git->remote); }
  };
  DeleteCheck CheckDelete(const std::filesystem::path &root, const DeleteContext &context);
  // Comprueba otra vez las guardas y la confirmación (el nombre escrito debe ser el del proyecto) y envía la raíz a la
  // papelera del sistema. Vacío si salió bien; si no, la causa, y la carpeta sigue donde estaba.
  std::string DeleteRoot(const std::filesystem::path &root, const std::string &name, const std::string &typed, const DeleteContext &context);
  std::optional<GitState> ReadGitState(const std::filesystem::path &root); // con git --no-optional-locks; vacío si no es un repositorio

  // Nombre de los archivos de una raíz en la carpeta del editor (locks/, sessions/): parte de la huella de su ruta normalizada.
  std::string RootFileStem(const std::filesystem::path &root);

  // Qué raíces tiene abiertas algún editor: cada uno toma un bloqueo por raíz en locks/ de su carpeta, que el sistema
  // suelta si el proceso muere. Sin carpeta del editor no hay bloqueos y solo cuenta la raíz de este proceso.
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
