#pragma once

#include "Editor/BuildRunner.h"

#include <filesystem>
#include <memory>
#include <vector>

// Los editores de raíz que lanza el gestor (Docs 12 §4): los compila, los abre en su propio proceso y los vuelve a abrir.
namespace AeEditor {
  class DetachedProcess;

  // Lo último que pasó con el editor de raíz que el gestor tiene entre manos.
  enum class LaunchState {
    Idle, // nada que contar
    Building, // compila <proyecto>_editor, configurando antes si hace falta
    Launched, // se abrió en su propio proceso
    Failed, // no se pudo: LaunchProblem dice en qué paso
    Cancelled // se canceló la compilación
  };

  enum class LaunchProblem {
    None,
    NotStarted, // la compilación no empezó: Build().Refusal() y Build().Detail() dicen por qué
    BuildFailed, // la compilación terminó con error: Build().ExitCode() y su salida
    NoExecutable, // compiló, pero el ejecutable del editor no está donde lo deja ae_add_project
    CannotLaunch // el sistema no lanzó el ejecutable
  };

  class RootEditors {
  private:
    struct Editor {
      std::filesystem::path root;
      std::unique_ptr<DetachedProcess> process;
    };
    BuildRunner build_; // la compilación del editor que se prepara: una cada vez
    BuildSettings settings_; // las del último Open: también para reabrir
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
    ~RootEditors(); // cancela la compilación; los editores abiertos siguen: no mueren con el gestor
    RootEditors(const RootEditors &) = delete;
    RootEditors &operator=(const RootEditors &) = delete;

    // Compila su editor si falta o está desfasado y lo abre; si ya lo abrió este gestor, lo trae al frente. false si no empezó.
    bool Open(const std::filesystem::path &root, const BuildSettings &settings);
    void Update(); // cada frame: la compilación, el lanzamiento al terminar y los que pidieron «Compilar y reabrir»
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
    unsigned long ProcessId(const std::filesystem::path &root) const; // el de su editor abierto; 0 si no hay
  };
} // namespace AeEditor
