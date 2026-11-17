#include "Editor/RootEditors.h"

#include "ChildProcess.h"
#include "Editor/ProjectStore.h"
#include "Editor/RootEditor.h"
#include "Platform.h"
#include "ProjectGenerator/Text.h"
#include "Utils/Log.h"

#include <string>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    std::string Utf8(const std::filesystem::path &path) { return AeProject::Text::PathToUtf8(path); }
  } // namespace

  RootEditors::RootEditors() = default;

  RootEditors::~RootEditors() { build_.Cancel(); }

  bool RootEditors::Open(const std::filesystem::path &root, const BuildSettings &settings) {
    for (Editor &editor : editors_) {
      if (SameRoot(editor.root, root) && editor.process->Running()) {
        (void)editor.process->BringToFront(); // un editor por raíz: el que ya está abierto pasa al frente
        root_ = editor.root;
        state_ = LaunchState::Launched;
        problem_ = LaunchProblem::None;
        return true;
      }
    }
    if (Busy()) {
      return SameRoot(root_, root); // esa ya se prepara; otra espera a que termine
    }
    settings_ = settings;
    Prepare(root, false);
    return state_ == LaunchState::Building;
  }

  void RootEditors::Prepare(const std::filesystem::path &root, bool reopening) {
    root_ = root;
    reopening_ = reopening;
    problem_ = LaunchProblem::None;
    if (!build_.Start(root, BuildAction::Editor, settings_)) {
      state_ = LaunchState::Failed;
      problem_ = LaunchProblem::NotStarted;
      LOG_WARNING("{}: its editor was not built ({}): {}", Utf8(root), static_cast<int>(build_.Refusal()), build_.Detail());
      return;
    }
    state_ = LaunchState::Building;
    reopenStarted_ = reopenStarted_ || reopening;
    LOG_INFO("{}: building its editor{}", Utf8(root), reopening ? " to reopen it" : "");
  }

  void RootEditors::Launch() {
    const std::filesystem::path program = EditorExecutable(root_);
    std::error_code ec;
    if (program.empty() || !std::filesystem::is_regular_file(program, ec)) {
      state_ = LaunchState::Failed;
      problem_ = LaunchProblem::NoExecutable;
      LOG_WARNING("{}: the build ended but its editor is not at {}", Utf8(root_), Utf8(program));
      return;
    }
    // Corre desde su carpeta, donde está su Content/; con el proceso del gestor ofrece «Compilar y reabrir».
    auto process = std::make_unique<DetachedProcess>();
    const std::wstring arguments = AeProject::Text::PathFromUtf8(MANAGER_ARGUMENT).wstring() + L" " + std::to_wstring(Platform::CurrentProcessId());
    if (!process->Start(program, arguments, program.parent_path())) {
      state_ = LaunchState::Failed;
      problem_ = LaunchProblem::CannotLaunch;
      LOG_WARNING("{}: its editor could not be started", Utf8(program));
      return;
    }
    LOG_INFO("{}: its editor is open in process {}", Utf8(root_), process->Id());
    editors_.push_back({root_, std::move(process)});
    state_ = LaunchState::Launched;
  }

  void RootEditors::Update() {
    const bool building = state_ == LaunchState::Building;
    build_.Update();
    if (building && !build_.Busy()) {
      if (build_.State() == BuildState::Succeeded) {
        Launch();
      } else {
        state_ = LaunchState::Failed;
        problem_ = LaunchProblem::BuildFailed;
        LOG_WARNING("{}: building its editor ended with code {}", Utf8(root_), build_.ExitCode());
      }
    }
    // Los que terminaron: con el código acordado pidieron «Compilar y reabrir» (Docs 12 §4).
    for (auto editor = editors_.begin(); editor != editors_.end();) {
      if (editor->process->Running()) {
        ++editor;
        continue;
      }
      const std::optional<int> code = editor->process->ExitCode();
      LOG_INFO("{}: its editor closed with code {}", Utf8(editor->root), code.value_or(-1));
      if (code == REOPEN_EXIT_CODE) {
        waiting_.push_back(editor->root);
      }
      editor = editors_.erase(editor);
    }
    if (!Busy() && !waiting_.empty()) {
      const std::filesystem::path root = waiting_.front();
      waiting_.erase(waiting_.begin());
      Prepare(root, true);
    }
  }

  void RootEditors::Cancel() {
    if (!Busy()) {
      return;
    }
    build_.Cancel();
    state_ = LaunchState::Cancelled;
    LOG_INFO("{}: building its editor was cancelled", Utf8(root_));
  }

  void RootEditors::Dismiss() {
    if (!Busy()) {
      state_ = LaunchState::Idle;
      problem_ = LaunchProblem::None;
    }
  }

  bool RootEditors::IsOpen(const std::filesystem::path &root) {
    for (Editor &editor : editors_) {
      if (SameRoot(editor.root, root) && editor.process->Running()) {
        return true;
      }
    }
    return false;
  }

  bool RootEditors::AnyOpen() {
    for (Editor &editor : editors_) {
      if (editor.process->Running()) {
        return true;
      }
    }
    return false;
  }

  bool RootEditors::TakeReopenStarted() { return std::exchange(reopenStarted_, false); }

  unsigned long RootEditors::ProcessId(const std::filesystem::path &root) const {
    for (const Editor &editor : editors_) {
      if (SameRoot(editor.root, root)) {
        return editor.process->Id();
      }
    }
    return 0;
  }
} // namespace AeEditor
