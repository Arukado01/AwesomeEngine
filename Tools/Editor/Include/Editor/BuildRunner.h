#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class FileLock;

// Compila, prueba y juega una raíz sin terminal.
namespace AeEditor {
  class ChildProcess;

  // Editor lanza <proyecto>_editor y configura AE_BUILD_EDITOR si falta.
  enum class BuildAction { Configure, Build, Test, Play, Editor };
  enum class BuildState { Idle, Running, Succeeded, Failed, Cancelled };
  enum class BuildRefusal {
    None,
    Busy, // este editor ya está compilando
    Locked, // otra compilación (quizá de otro editor) tiene la carpeta
    MissingTools, // falta cmake, ninja o el compilador en PATH
    NothingToPlay, // sin ejecutable, hay que compilar antes
    CannotStart, // el sistema no lanzó el proceso
  };

  struct BuildDiagnostic {
    std::filesystem::path file; // absoluta
    int line = 0;
    int column = 0;
    bool error = true; // false si es aviso
    std::string message;
  };
  // Error o aviso de GCC, Clang o MSVC en una línea.
  std::optional<BuildDiagnostic> ParseDiagnostic(std::string_view line, const std::filesystem::path &buildDir);
  std::optional<std::pair<int, int>> ParseProgress(std::string_view line); // «[12/240] …» de Ninja

  // Qué falta de cmake, ninja y compilador en path.
  std::vector<std::string> MissingTools(const std::wstring &path = {});
  bool ToolInPath(std::wstring_view name, const std::wstring &path = {}); // name, name.exe, .cmd o .bat en alguna carpeta de path

  std::filesystem::path BuildLockPath(const std::filesystem::path &root); // <raíz>/Build/.ae-build.lock
  bool BuildInProgress(const std::filesystem::path &root); // alguien compila en esa carpeta (este u otro editor)
  std::filesystem::path GameExecutable(const std::filesystem::path &root); // el de CMAKE_PROJECT_NAME, vacío sin caché
  std::filesystem::path EditorExecutable(const std::filesystem::path &root); // Build/Editor/<proyecto>_editor, vacío sin caché

  struct BuildSettings {
    std::filesystem::path engine; // AE_ENGINE_DIR del motor del editor
    std::string configuration = "Debug";
    std::vector<std::string> configureArguments; // -D extra, como dependencias sin red
    std::vector<std::string> targets; // targets a compilar, vacío todos
    std::wstring cmake = L"cmake"; // orden de CMake, las pruebas usan un simulador
    std::wstring ctest = L"ctest";
    std::optional<std::wstring> path; // PATH de los hijos, sin valor el del editor
  };

  class BuildRunner {
  private:
    std::unique_ptr<ChildProcess> process_; // la compilación en curso
    std::unique_ptr<ChildProcess> game_; // el juego en ventana aparte
    std::unique_ptr<FileLock> lock_; // la carpeta de compilación es suya mientras dura
    std::filesystem::path root_;
    BuildAction action_ = BuildAction::Build;
    BuildSettings settings_;
    BuildState state_ = BuildState::Idle;
    BuildRefusal refusal_ = BuildRefusal::None;
    std::string detail_; // lo que falta, carpeta ocupada o código de salida
    bool configureFirst_ = false; // sin caché se configura antes
    int exitCode_ = 0;
    std::string pending_; // la última línea, todavía sin terminar
    std::vector<std::string> output_;
    std::vector<BuildDiagnostic> diagnostics_;
    std::optional<std::pair<int, int>> progress_;
    std::string gameOutput_;

    bool Launch(const std::wstring &command);
    std::optional<std::wstring> BuildStep(); // orden de compilar, el editor toma su target de la caché
    void Consume(const std::string &text);
    void Release();

  public:
    BuildRunner();
    ~BuildRunner(); // cancela lo que siga, nada sobrevive al editor
    BuildRunner(const BuildRunner &) = delete;
    BuildRunner &operator=(const BuildRunner &) = delete;

    // Devuelve false si no empezó, Refusal() dice por qué.
    bool Start(const std::filesystem::path &root, BuildAction action, const BuildSettings &settings);
    void Update(); // cada frame lee salida, errores, avance y fin
    void Cancel(); // termina el árbol de procesos y suelta la carpeta
    void StopGame();
    void Reset(); // al cambiar de raíz cancela y cierra el juego

    bool Busy() const { return state_ == BuildState::Running; }
    bool CanPlay() const { return !Busy() || action_ != BuildAction::Build; } // mientras compila, el juego no dejaría enlazar
    bool GameRunning() const;
    BuildState State() const { return state_; }
    BuildAction Action() const { return action_; }
    BuildRefusal Refusal() const { return refusal_; }
    const std::string &Detail() const { return detail_; }
    int ExitCode() const { return exitCode_; }
    const std::filesystem::path &Root() const { return root_; }
    const std::vector<std::string> &Output() const { return output_; }
    const std::vector<BuildDiagnostic> &Diagnostics() const { return diagnostics_; }
    const std::optional<std::pair<int, int>> &Progress() const { return progress_; }
    const std::string &GameOutput() const { return gameOutput_; }
    unsigned long ProcessId() const; // el proceso de la compilación, para las pruebas
    unsigned long GameId() const;
    unsigned long ActiveProcesses() const; // procesos vivos con nietos, 0 tras cancelar
  };
} // namespace AeEditor
