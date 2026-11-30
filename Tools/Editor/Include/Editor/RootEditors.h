#pragma once

#include "Editor/BuildRunner.h"

#include <filesystem>
#include <memory>
#include <vector>

// Editores de raíz que el gestor compila, abre y reabre.
namespace AeEditor {
  class DetachedProcess;

  // Último estado del editor de raíz que se lanza.
  enum class LaunchState {
    Idle, // nada que contar
    Building, // compila <proyecto>_editor, configurando antes si hace falta
    Launched, // se abrió en su propio proceso
    Failed, // falló, LaunchProblem dice en qué paso
    Cancelled // se canceló la compilación
  };

  enum class LaunchProblem {
    None,
    NotStarted, // no empezó, Build().Refusal() dice por qué
    BuildFailed, // falló, con Build().ExitCode() y su salida
    NoExecutable, // compiló pero falta el ejecutable del editor
    CannotLaunch // el sistema no lanzó el ejecutable
  };

  class RootEditors {
  private:
    struct Editor {
      std::filesystem::path root;
      std::unique_ptr<DetachedProcess> process;
    };
    BuildRunner build_; // compilación del editor, una cada vez
    BuildSettings settings_; // las del último Open, también para reabrir
    std::filesystem::path root_; // la raíz de la que se cuenta el estado
    LaunchState state_ = LaunchState::Idle;
    LaunchProblem problem_ = LaunchProblem::None;
    bool reopening_ = false; // la compilación sigue a un «Compilar y reabrir»
    bool reopenStarted_ = false; // empezó una reapertura y el gestor aún no lo miró
    std::vector<Editor> editors_; // los abiertos por este gestor
    std::vector<std::filesystem::path> waiting_; // pidieron reabrir mientras se compilaba otro

    void Prepare(const std::filesystem::path &root, bool reopening);
    void Launch();

  public:
    RootEditors();
    ~RootEditors(); // cancela la compilación, los editores siguen vivos
    RootEditors(const RootEditors &) = delete;
    RootEditors &operator=(const RootEditors &) = delete;

    // Compila el editor si hace falta y lo abre.
    bool Open(const std::filesystem::path &root, const BuildSettings &settings);
    void Update(); // cada frame compila, lanza y reabre los que lo piden
    void Cancel();
    void Dismiss(); // olvida lo último contado

    bool IsOpen(const std::filesystem::path &root); // su editor, lanzado por este gestor, sigue abierto
    bool AnyOpen();
    bool Busy() const { return build_.Busy(); }
    bool TakeReopenStarted(); // true una vez por cada reapertura que empieza a compilar
    LaunchState State() const { return state_; }
    LaunchProblem Problem() const { return problem_; }
    bool Reopening() const { return reopening_; }
    const std::filesystem::path &Root() const { return root_; }
    const BuildRunner &Build() const { return build_; }
    unsigned long ProcessId(const std::filesystem::path &root) const; // el de su editor abierto, 0 si no hay
  };
} // namespace AeEditor
