#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class FileLock;

// Compilar, probar y jugar una raíz sin terminal (4C.4, Docs 12 §10) con las órdenes de la guía de ae-project.
namespace AeEditor {
  class ChildProcess;

  // Editor: el ejecutable <proyecto>_editor, configurando antes con AE_BUILD_EDITOR si la caché no lo tiene (4C.7).
  enum class BuildAction { Configure, Build, Test, Play, Editor };
  enum class BuildState { Idle, Running, Succeeded, Failed, Cancelled };
  enum class BuildRefusal {
    None,
    Busy, // este editor ya está compilando
    Locked, // otra compilación (quizá de otro editor) tiene la carpeta
    MissingTools, // falta cmake, ninja o el compilador en PATH
    NothingToPlay, // no hay ejecutable: hay que compilar antes
    CannotStart, // el sistema no lanzó el proceso
  };

  struct BuildDiagnostic {
    std::filesystem::path file; // absoluta
    int line = 0;
    int column = 0;
    bool error = true; // false: aviso
    std::string message;
  };
  // Error o aviso de GCC, Clang o MSVC en una línea de salida; una ruta relativa cuelga de la carpeta de compilación.
  std::optional<BuildDiagnostic> ParseDiagnostic(std::string_view line, const std::filesystem::path &buildDir);
  std::optional<std::pair<int, int>> ParseProgress(std::string_view line); // «[12/240] …» de Ninja

  // Lo que falta en path (vacío: el PATH del editor): «cmake», «ninja» y «c++» si no hay ningún compilador de C++.
  std::vector<std::string> MissingTools(const std::wstring &path = {});
  bool ToolInPath(std::wstring_view name, const std::wstring &path = {}); // name, name.exe, .cmd o .bat en alguna carpeta de path

  std::filesystem::path BuildLockPath(const std::filesystem::path &root); // <raíz>/Build/.ae-build.lock
  bool BuildInProgress(const std::filesystem::path &root); // alguien compila en esa carpeta (este u otro editor)
  std::filesystem::path GameExecutable(const std::filesystem::path &root); // el de CMAKE_PROJECT_NAME; vacío si no hay caché
  std::filesystem::path EditorExecutable(const std::filesystem::path &root); // Build/Editor/<proyecto>_editor; vacío si no hay caché

  struct BuildSettings {
    std::filesystem::path engine; // AE_ENGINE_DIR: el motor que compiló este editor
    std::string configuration = "Debug";
    std::vector<std::string> configureArguments; // -D… de más (las pruebas: dependencias sin red)
    std::vector<std::string> targets; // «Compilar» solo esos targets (--target); vacío: todos
    std::wstring cmake = L"cmake"; // orden que lanza CMake; las pruebas la sustituyen por un simulador
    std::wstring ctest = L"ctest";
    std::optional<std::wstring> path; // PATH de los hijos; sin valor, el del editor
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
    std::string detail_; // lo que falta, la carpeta ocupada o el código de salida
    bool configureFirst_ = false; // «Compilar» sin caché: se configura antes
    int exitCode_ = 0;
    std::string pending_; // la última línea, todavía sin terminar
    std::vector<std::string> output_;
    std::vector<BuildDiagnostic> diagnostics_;
    std::optional<std::pair<int, int>> progress_;
    std::string gameOutput_;

    bool Launch(const std::wstring &command);
    std::optional<std::wstring> BuildStep(); // la orden de compilar; la del editor de la raíz toma su target de la caché
    void Consume(const std::string &text);
    void Release();

  public:
    BuildRunner();
    ~BuildRunner(); // cancela lo que siga en marcha: nada sobrevive al editor
    BuildRunner(const BuildRunner &) = delete;
    BuildRunner &operator=(const BuildRunner &) = delete;

    // false si no empezó; Refusal() y Detail() dicen por qué.
    bool Start(const std::filesystem::path &root, BuildAction action, const BuildSettings &settings);
    void Update(); // cada frame: salida nueva, errores, avance y fin del proceso
    void Cancel(); // termina el árbol de procesos y suelta la carpeta
    void StopGame();
    void Reset(); // al cerrar la raíz o abrir otra: cancela, cierra el juego y olvida su salida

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
    unsigned long ActiveProcesses() const; // los de la compilación que siguen vivos, nietos incluidos: 0 tras cancelar
  };
} // namespace AeEditor
