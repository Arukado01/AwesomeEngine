#include "ProjectWindow.h"

#include "Editor/Panels/BuildPanel.h"
#include "Editor/Strings.h"
#include "Editor/Widgets.h"
#include "Platform.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cfloat>
#include <cstdarg>
#include <cstdio>

namespace AeEditor {
  namespace {
    std::string Printf(const char *format, ...) {
      char buffer[1024];
      va_list arguments;
      va_start(arguments, format);
      std::vsnprintf(buffer, sizeof(buffer), format, arguments);
      va_end(arguments);
      return buffer;
    }

    std::string Utf8(const std::filesystem::path &path) { return AeProject::Text::PathToUtf8(path); }

    // La causa de una guarda de «Eliminar del disco», como la lee el usuario.
    std::string GuardText(const GuardProblem &problem) {
      const std::string detail = Utf8(problem.detail);
      switch (problem.guard) {
      case Guard::NotListed:
        return Strings::GUARD_NOT_LISTED;
      case Guard::Missing:
        return Strings::GUARD_MISSING;
      case Guard::NotRoot:
        return Strings::GUARD_NOT_ROOT;
      case Guard::Engine:
        return Printf(Strings::GUARD_ENGINE, detail.c_str());
      case Guard::EditorHome:
        return Printf(Strings::GUARD_EDITOR_HOME, detail.c_str());
      case Guard::ProjectsFolder:
        return Printf(Strings::GUARD_PROJECTS, detail.c_str());
      case Guard::UserFolder:
        return Printf(Strings::GUARD_USER, detail.c_str());
      case Guard::DriveRoot:
        return Strings::GUARD_DRIVE;
      case Guard::OtherRoot:
        return Printf(Strings::GUARD_OTHER_ROOT, detail.c_str());
      case Guard::Link:
        return Strings::GUARD_LINK;
      case Guard::LinkInside:
        return Printf(Strings::GUARD_LINK_INSIDE, detail.c_str());
      case Guard::Open:
        return Strings::GUARD_OPEN;
      case Guard::Building:
        return Strings::GUARD_BUILDING;
      case Guard::NoRecycleBin:
        return Strings::GUARD_NO_BIN;
      }
      return {};
    }

    const char *StateText(RootState state) {
      switch (state) {
      case RootState::Ready:
        return Strings::STATE_READY;
      case RootState::NotBuilt:
        return Strings::STATE_NOT_BUILT;
      case RootState::OtherEngine:
        return Strings::STATE_OTHER_ENGINE;
      case RootState::Errors:
        return Strings::STATE_ERRORS;
      case RootState::Missing:
        return Strings::STATE_MISSING;
      }
      return "";
    }

    ImVec4 StateColor(RootState state) {
      switch (state) {
      case RootState::Ready:
        return ImVec4(0.55f, 0.85f, 0.55f, 1.f);
      case RootState::NotBuilt:
      case RootState::OtherEngine:
        return ImVec4(0.98f, 0.78f, 0.35f, 1.f);
      case RootState::Errors:
      case RootState::Missing:
        return ImVec4(1.f, 0.45f, 0.42f, 1.f);
      }
      return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }

    const char *FileStatusText(AeProject::FileStatus status) {
      switch (status) {
      case AeProject::FileStatus::New:
        return Strings::FILE_STATUS_NEW;
      case AeProject::FileStatus::Kept:
        return Strings::FILE_STATUS_KEPT;
      case AeProject::FileStatus::Published:
        return Strings::FILE_STATUS_PUBLISHED;
      case AeProject::FileStatus::Unchanged:
        return Strings::FILE_STATUS_UNCHANGED;
      case AeProject::FileStatus::Conflict:
        return Strings::FILE_STATUS_CONFLICT;
      }
      return "";
    }

    const char *StepTitle(WizardStep step) {
      switch (step) {
      case WizardStep::Location:
        return Strings::WIZARD_STEP_LOCATION;
      case WizardStep::Profile:
        return Strings::WIZARD_STEP_PROFILE;
      case WizardStep::Capabilities:
        return Strings::WIZARD_STEP_CAPABILITIES;
      case WizardStep::Menu:
        return Strings::WIZARD_STEP_MENU;
      case WizardStep::Parts:
        return Strings::WIZARD_STEP_PARTS;
      case WizardStep::Plan:
        return Strings::WIZARD_STEP_PLAN;
      }
      return "";
    }

    std::string Joined(const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      return text;
    }

    // Añade o quita un valor de una lista según se marque una casilla.
    void Toggle(std::vector<std::string> &list, const std::string &value, bool present) {
      std::erase(list, value);
      if (present) {
        list.push_back(value);
      }
    }

    bool Contains(const std::vector<std::string> &list, const std::string &value) { return std::ranges::find(list, value) != list.end(); }

    int Megabytes(std::uint64_t bytes) { return static_cast<int>(std::max<std::uint64_t>(1, (bytes + 512 * 1024) / (1024 * 1024))); }

    // De dónde sale una muestra, con la huella que la fija.
    std::string SourceText(const SampleInfo &sample) {
      switch (sample.source.type) {
      case SampleSource::Type::Git:
        return Printf(Strings::SAMPLES_SOURCE_GIT, sample.source.url.c_str(), sample.source.ref.c_str(), sample.source.commit.c_str());
      case SampleSource::Type::Archive:
        return Printf(Strings::SAMPLES_SOURCE_ARCHIVE, sample.source.url.c_str(), sample.source.sha256.c_str());
      case SampleSource::Type::Path:
        return Printf(Strings::SAMPLES_SOURCE_PATH, Utf8(sample.source.path).c_str());
      }
      return {};
    }

    // Por qué no se instaló, como lo lee el usuario: la causa va detrás, tal como la dieron la red o la comprobación.
    std::string SampleFailureText(const SampleInstaller &installer) {
      const char *detail = installer.Detail().c_str();
      switch (installer.Failure()) {
      case SampleFailure::None:
        return {};
      case SampleFailure::Busy:
        return Strings::SAMPLES_RUNNING;
      case SampleFailure::Occupied:
        return Printf(Strings::SAMPLES_FAILED_OCCUPIED, detail);
      case SampleFailure::MissingTools:
        return Printf(Strings::SAMPLES_FAILED_TOOLS, detail);
      case SampleFailure::CannotStart:
        return Printf(Strings::SAMPLES_FAILED_START, detail);
      case SampleFailure::Download:
        return Printf(Strings::SAMPLES_FAILED_DOWNLOAD, detail);
      case SampleFailure::Verification:
        return Printf(Strings::SAMPLES_FAILED_VERIFY, detail);
      case SampleFailure::Invalid:
        return Printf(Strings::SAMPLES_FAILED_INVALID, detail);
      case SampleFailure::Register:
        return Printf(Strings::SAMPLES_FAILED_REGISTER, detail);
      }
      return {};
    }

    // La raíz registrada como esta muestra: marcada como muestra y con su ID por nombre de carpeta.
    const ManagedRoot *InstalledSample(const ProjectManager &manager, const SampleInfo &sample) {
      const auto &roots = manager.Roots();
      const auto found = std::ranges::find_if(
          roots, [&sample](const ManagedRoot &root) { return root.entry.sample && Utf8(root.entry.path.filename()) == sample.id; });
      return found != roots.end() ? &*found : nullptr;
    }
  } // namespace

  void ProjectWindow::Show(ProjectTab tab) {
    tab_ = tab;
    appearing_ = true;
  }

  void ProjectWindow::Say(std::string text, bool error) {
    message_ = std::move(text);
    messageIsError_ = error;
  }

  ProjectWindowResult ProjectWindow::Draw(ProjectManager &manager, UiProbe &probe, float scale, bool ownWindow, ImFont *content,
                                          const std::filesystem::path &projectsFolder, const DeleteContext &deleteContext, const SamplesView &samples,
                                          const LaunchView &launch) {
    ProjectWindowResult result;
    if (appearing_) {
      // Al abrirse: centrada en el área de trabajo del monitor principal, o en la ventana principal si no hay varias ventanas.
      const ImGuiPlatformIO &platform = ImGui::GetPlatformIO();
      ImVec2 center;
      if (ownWindow && platform.Monitors.Size > 0) {
        const ImGuiPlatformMonitor &monitor = platform.Monitors[0];
        center = ImVec2(monitor.WorkPos.x + monitor.WorkSize.x * 0.5f, monitor.WorkPos.y + monitor.WorkSize.y * 0.5f);
      } else {
        const ImGuiViewport *viewport = ImGui::GetMainViewport();
        center = ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.5f);
      }
      ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
      ImGui::SetNextWindowSize(ImVec2(1000.f * scale, 640.f * scale), ImGuiCond_Always);
      ImGui::SetNextWindowFocus();
      appearing_ = false;
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(760.f * scale, 480.f * scale), ImVec2(FLT_MAX, FLT_MAX));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings;
    if (ownWindow) {
      // Una ventana más de la aplicación, como el navegador de proyectos de otros motores: marco del sistema, icono en la
      // barra de tareas y sin dueña, así que se ve aunque la principal esté oculta.
      ImGuiWindowClass own;
      own.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
      own.ViewportFlagsOverrideClear = ImGuiViewportFlags_NoDecoration | ImGuiViewportFlags_NoTaskBarIcon;
      own.ParentViewportId = 0;
      ImGui::SetNextWindowClass(&own);
      flags |= ImGuiWindowFlags_NoTitleBar; // el título lo pone el sistema en su marco
    }
    bool open = true;
    const std::string name = std::string(Strings::PROJECTS_TITLE) + PROJECT_WINDOW_NAME;
    if (ImGui::Begin(name.c_str(), &open, flags)) {
      ImGui::PushFont(content);
      const ImGuiStyle &style = ImGui::GetStyle();
      const float footer = ImGui::GetFrameHeightWithSpacing() + style.ItemSpacing.y;

      ImGui::BeginChild("##sections", ImVec2(200.f * scale, -footer), ImGuiChildFlags_Borders);
      const auto section = [&](ProjectTab tab, const char *label, const char *probeId) {
        if (ImGui::Selectable(label, tab_ == tab)) {
          tab_ = tab;
          if (tab == ProjectTab::New && manager.Wizard() == nullptr) {
            StartOver(manager, {});
          }
        }
        probe.MarkLastItem(probeId);
      };
      section(ProjectTab::Recent, Strings::PROJECTS_TAB_RECENT, "projects.tab.recent");
      section(ProjectTab::New, Strings::PROJECTS_TAB_NEW, "projects.tab.new");
      section(ProjectTab::Samples, Strings::PROJECTS_TAB_SAMPLES, "projects.tab.samples");
      ImGui::EndChild();
      ImGui::SameLine();

      ImGui::BeginChild("##content", ImVec2(0.f, -footer));
      if (!manager.Ready()) {
        Widgets::Error(Printf(Strings::PROJECTS_NO_CATALOG, manager.CatalogError().c_str()));
      }
      if (launch.editors != nullptr && launch.editors->State() != LaunchState::Idle) {
        DrawLaunch(probe, scale, launch, result);
        ImGui::Separator();
      }
      if (samples.offer && !offerDismissed_ && samples.manifest != nullptr && !samples.manifest->samples.empty()) {
        DrawSamplesOffer(probe, samples, result);
        ImGui::Separator();
      }
      if (projectsFolder.empty()) {
        DrawFolderChoice(probe, DefaultProjectsFolder(), false, result);
        ImGui::Separator();
      }
      switch (tab_) {
      case ProjectTab::Recent:
        DrawRecent(manager, probe, scale, deleteContext, result);
        break;
      case ProjectTab::New:
        DrawNew(manager, probe, scale, projectsFolder.empty() ? DefaultProjectsFolder() : projectsFolder, result);
        break;
      case ProjectTab::Samples:
        DrawSamples(manager, probe, samples, deleteContext, result);
        break;
      }
      DrawRootPopups(manager, probe, deleteContext);
      ImGui::EndChild();

      // Pie: el resultado de la última acción y la salida al editor sin proyecto.
      ImGui::Separator();
      const float openEmptyWidth = ImGui::CalcTextSize(Strings::PROJECTS_OPEN_EMPTY).x + style.FramePadding.x * 2.f;
      if (!message_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, messageIsError_ ? ImVec4(1.f, 0.45f, 0.42f, 1.f) : ImVec4(0.55f, 0.85f, 0.55f, 1.f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(message_.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
      }
      ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - openEmptyWidth));
      if (ImGui::Button(Strings::PROJECTS_OPEN_EMPTY)) {
        result.openEmpty = true;
      }
      probe.MarkLastItem("projects.open_empty");
      ImGui::PopFont();
    }
    ImGui::End();
    if (!open) {
      result.closed = true;
      appearing_ = true;
    }
    return result;
  }

  void ProjectWindow::DrawLaunch(UiProbe &probe, float scale, const LaunchView &launch, ProjectWindowResult &result) {
    const RootEditors &editors = *launch.editors;
    const BuildRunner &build = editors.Build();
    const char *name = launch.name.c_str();
    if (editors.State() == LaunchState::Building) {
      // Mientras compila: qué raíz, cuánto falta según Ninja y cómo pararlo.
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(Printf(editors.Reopening() ? Strings::LAUNCH_REOPENING : Strings::LAUNCH_BUILDING, name).c_str());
      if (const auto &progress = build.Progress(); progress && progress->second > 0) {
        ImGui::SameLine();
        ImGui::ProgressBar(static_cast<float>(progress->first) / static_cast<float>(progress->second), ImVec2(180.f * scale, 0.f),
                           (std::to_string(progress->first) + " / " + std::to_string(progress->second)).c_str());
      }
      ImGui::SameLine();
      if (ImGui::Button(Strings::BUILD_CANCEL)) {
        result.cancelLaunch = true;
      }
      probe.MarkLastItem("launch.cancel");
      return;
    }
    // Lo último que pasó, con un botón para dejar de verlo.
    if (ImGui::SmallButton(Strings::CLOSE)) {
      result.dismissLaunch = true;
    }
    probe.MarkLastItem("launch.dismiss");
    ImGui::SameLine();
    switch (editors.State()) {
    case LaunchState::Launched:
      ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.55f, 1.f), "%s", Printf(Strings::LAUNCH_OPENED, name).c_str());
      break;
    case LaunchState::Cancelled:
      ImGui::TextColored(ImVec4(1.f, 0.8f, 0.35f, 1.f), "%s", Printf(Strings::LAUNCH_CANCELLED, name).c_str());
      break;
    case LaunchState::Failed:
      switch (editors.Problem()) {
      case LaunchProblem::NotStarted:
        Widgets::Error(Printf(Strings::LAUNCH_NOT_STARTED, name, BuildRefusalText(build).c_str()));
        break;
      case LaunchProblem::BuildFailed:
        Widgets::Error(Printf(Strings::LAUNCH_BUILD_FAILED, name, build.ExitCode()));
        break;
      case LaunchProblem::NoExecutable:
        Widgets::Error(Printf(Strings::LAUNCH_NO_EXECUTABLE, name));
        break;
      case LaunchProblem::CannotLaunch:
      case LaunchProblem::None:
        Widgets::Error(Printf(Strings::LAUNCH_CANNOT_START, name));
        break;
      }
      break;
    case LaunchState::Idle:
    case LaunchState::Building:
      break;
    }
    // La salida, para ver qué falló sin abrir la raíz: los errores con su archivo y su línea, y las últimas líneas.
    if (editors.State() == LaunchState::Failed && editors.Problem() == LaunchProblem::BuildFailed && ImGui::TreeNode(Strings::LAUNCH_OUTPUT)) {
      for (const BuildDiagnostic &diagnostic : build.Diagnostics()) {
        ImGui::TextColored(diagnostic.error ? ImVec4(1.f, 0.45f, 0.4f, 1.f) : ImVec4(1.f, 0.8f, 0.35f, 1.f), "%s:%d  %s",
                           Utf8(diagnostic.file.filename()).c_str(), diagnostic.line, diagnostic.message.c_str());
      }
      ImGui::BeginChild("##launch-output", ImVec2(0.f, ImGui::GetTextLineHeightWithSpacing() * 8.f), ImGuiChildFlags_Borders,
                        ImGuiWindowFlags_HorizontalScrollbar);
      const std::vector<std::string> &output = build.Output();
      for (std::size_t line = output.size() > 200 ? output.size() - 200 : 0; line < output.size(); ++line) {
        ImGui::TextUnformatted(output[line].c_str());
      }
      ImGui::EndChild();
      ImGui::TreePop();
    }
  }

  void ProjectWindow::DrawFolderChoice(UiProbe &probe, const std::filesystem::path &proposed, bool, ProjectWindowResult &result) {
    // Primer arranque (Docs 12 §12): se propone Documentos/AwesomeEngine/Projects y el usuario la confirma o elige otra.
    if (folderText_.empty()) {
      folderText_ = Utf8(proposed);
    }
    ImGui::TextUnformatted(Strings::PROJECTS_FOLDER_LABEL);
    Widgets::Hint(Strings::PROJECTS_FOLDER_FIRST);
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize(Strings::PROJECTS_FOLDER_KEEP).x - ImGui::CalcTextSize(Strings::PROJECTS_BROWSE).x -
                            ImGui::GetStyle().FramePadding.x * 4.f - ImGui::GetStyle().ItemSpacing.x * 2.f);
    Widgets::InputString("##projects-folder", folderText_);
    probe.MarkLastItem("projects.folder.path");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PROJECTS_BROWSE)) {
      if (const auto picked = Platform::PickFolder(ImGui::GetWindowViewport()->PlatformHandle, Strings::PROJECTS_FOLDER_LABEL,
                                                   AeProject::Text::PathFromUtf8(folderText_))) {
        folderText_ = Utf8(*picked);
      }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(folderText_.empty());
    if (ImGui::Button(Strings::PROJECTS_FOLDER_KEEP)) {
      result.projectsFolder = NormalizeFolder(AeProject::Text::PathFromUtf8(folderText_));
    }
    ImGui::EndDisabled();
    probe.MarkLastItem("projects.folder.keep");
  }

  void ProjectWindow::DrawRecent(ProjectManager &manager, UiProbe &probe, float scale, const DeleteContext &deleteContext, ProjectWindowResult &result) {
    const ImGuiStyle &style = ImGui::GetStyle();
    ImGui::TextUnformatted(Strings::PROJECTS_ADD_EXISTING);
    const float buttons = ImGui::CalcTextSize(Strings::PROJECTS_BROWSE).x + ImGui::CalcTextSize(Strings::PROJECTS_ADD).x +
                          ImGui::CalcTextSize(Strings::PROJECTS_REFRESH).x + style.FramePadding.x * 6.f + style.ItemSpacing.x * 3.f;
    ImGui::SetNextItemWidth(-buttons);
    const bool submitted = Widgets::InputString("##add-path", addPath_, ImGuiInputTextFlags_EnterReturnsTrue, Strings::PROJECTS_ADD_FOLDER_HINT);
    probe.MarkLastItem("projects.add.path");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PROJECTS_BROWSE)) {
      if (const auto picked = Platform::PickFolder(ImGui::GetWindowViewport()->PlatformHandle, Strings::PROJECTS_ADD_EXISTING,
                                                   AeProject::Text::PathFromUtf8(addPath_))) {
        addPath_ = Utf8(*picked);
      }
    }
    probe.MarkLastItem("projects.browse");
    ImGui::SameLine();
    ImGui::BeginDisabled(addPath_.empty() || !manager.Ready());
    const bool add = ImGui::Button(Strings::PROJECTS_ADD);
    ImGui::EndDisabled();
    probe.MarkLastItem("projects.add");
    if ((add || submitted) && !addPath_.empty() && manager.Ready()) {
      const AddResult added = manager.AddExisting(AeProject::Text::PathFromUtf8(addPath_));
      const std::string where = Utf8(added.root);
      switch (added.outcome) {
      case AddOutcome::Added:
        Say(Printf(Strings::PROJECTS_ADDED, where.c_str()), false);
        break;
      case AddOutcome::AddedWithErrors:
        Say(Printf(Strings::PROJECTS_ADDED_WITH_ERRORS, where.c_str(), added.detail.c_str()), true);
        break;
      case AddOutcome::Missing:
        Say(Printf(Strings::PROJECTS_NOT_FOUND, where.c_str()), true);
        break;
      case AddOutcome::NotARoot:
        Say(Printf(Strings::PROJECTS_NOT_A_ROOT, added.detail.c_str()), true);
        break;
      case AddOutcome::AlreadyListed:
        Say(Printf(Strings::PROJECTS_ALREADY, where.c_str()), true);
        break;
      case AddOutcome::StoreFailed:
        Say(Printf(Strings::PROJECTS_STORE_FAILED, added.detail.c_str()), true);
        break;
      case AddOutcome::Empty:
        break;
      }
      if (added.Listed()) {
        addPath_.clear();
        const auto &roots = manager.Roots();
        const auto found = std::ranges::find_if(roots, [&added](const ManagedRoot &root) { return SameRoot(root.entry.path, added.root); });
        selected_ = found != roots.end() ? static_cast<int>(found - roots.begin()) : -1;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(Strings::PROJECTS_REFRESH)) {
      (void)manager.Refresh();
    }
    probe.MarkLastItem("projects.refresh");
    for (const std::string &note : manager.Notes()) {
      Widgets::Warning(note);
    }
    ImGui::Separator();

    const std::vector<ManagedRoot> &roots = manager.Roots();
    if (roots.empty()) {
      Widgets::Hint(Strings::PROJECTS_EMPTY);
      return;
    }
    selected_ = std::clamp(selected_, -1, static_cast<int>(roots.size()) - 1);
    const float details = ImGui::GetTextLineHeightWithSpacing() * 7.f + ImGui::GetFrameHeightWithSpacing();
    const float tableHeight = std::max(ImGui::GetTextLineHeightWithSpacing() * 3.f, ImGui::GetContentRegionAvail().y - details);
    if (ImGui::BeginTable("##roots", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY, ImVec2(0.f, tableHeight))) {
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn(Strings::PROJECTS_COLUMN_NAME, ImGuiTableColumnFlags_WidthStretch, 2.f);
      ImGui::TableSetupColumn(Strings::PROJECTS_COLUMN_STATE, ImGuiTableColumnFlags_WidthStretch, 1.2f);
      ImGui::TableSetupColumn(Strings::PROJECTS_COLUMN_GAMES, ImGuiTableColumnFlags_WidthFixed, 70.f * scale);
      ImGui::TableSetupColumn(Strings::PROJECTS_COLUMN_OPENED, ImGuiTableColumnFlags_WidthStretch, 1.2f);
      ImGui::TableHeadersRow();
      for (int index = 0; index < static_cast<int>(roots.size()); ++index) {
        const ManagedRoot &root = roots[static_cast<std::size_t>(index)];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(index);
        const std::string label = root.entry.sample ? root.entry.name + " " + Strings::PROJECTS_SAMPLE_TAG : root.entry.name;
        if (ImGui::Selectable(label.c_str(), selected_ == index, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
          selected_ = index;
          if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && CanOpen(root.report.state)) {
            result.open = root.entry.path;
          }
        }
        probe.MarkLastItem("projects.root." + std::to_string(index));
        ImGui::PopID();
        ImGui::TableNextColumn();
        ImGui::TextColored(StateColor(root.report.state), "%s", StateText(root.report.state));
        ImGui::TableNextColumn();
        ImGui::Text("%d", static_cast<int>(root.report.games.size()));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(root.entry.lastOpened.empty() ? Strings::PROJECTS_NEVER : root.entry.lastOpened.c_str());
      }
      ImGui::EndTable();
    }

    if (selected_ < 0) {
      return;
    }
    const ManagedRoot &root = roots[static_cast<std::size_t>(selected_)];
    ImGui::TextUnformatted(Utf8(root.entry.path).c_str());
    ImGui::TextColored(StateColor(root.report.state), "%s", StateText(root.report.state));
    if (!root.report.diagnostic.empty() && root.report.state != RootState::Ready) {
      ImGui::SameLine();
      Widgets::Hint(root.report.diagnostic);
    }
    if (!root.report.games.empty()) {
      std::string games;
      for (const RootGame &game : root.report.games) {
        games += (games.empty() ? "" : ", ") + game.title + (game.visible ? "" : std::string(" ") + Strings::PROJECTS_HIDDEN_GAME);
      }
      ImGui::TextWrapped("%s: %s", Strings::PROJECTS_GAMES_OF, games.c_str());
    }
    ImGui::BeginDisabled(!CanOpen(root.report.state));
    if (ImGui::Button(Strings::PROJECTS_OPEN)) {
      result.open = root.entry.path;
    }
    ImGui::EndDisabled();
    probe.MarkLastItem("projects.open");
    ImGui::SameLine();
    // Compilar y jugar sin terminal (4C.4): la raíz se abre y el panel Compilación enseña su salida.
    ImGui::BeginDisabled(!CanOpen(root.report.state));
    if (ImGui::Button(Strings::PROJECTS_BUILD)) {
      result.build = root.entry.path;
    }
    probe.MarkLastItem("projects.build");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PROJECTS_PLAY)) {
      result.play = root.entry.path;
    }
    probe.MarkLastItem("projects.play");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(root.report.state == RootState::Missing);
    if (ImGui::Button(Strings::PROJECTS_SHOW_FOLDER)) {
      (void)Platform::OpenFolder(root.entry.path);
    }
    ImGui::EndDisabled();
    probe.MarkLastItem("projects.show");
    ImGui::SameLine();
    ImGui::BeginDisabled(!CanOpen(root.report.state) || !manager.Ready());
    if (ImGui::Button(Strings::PROJECTS_ADD_GAME)) {
      tab_ = ProjectTab::New;
      StartOver(manager, root.entry.path);
    }
    ImGui::EndDisabled();
    probe.MarkLastItem("projects.add_game");
    DrawRootActions(probe, root, deleteContext); // root deja de valer si la lista cambia: no se usa después
  }

  void ProjectWindow::DrawRootActions(UiProbe &probe, const ManagedRoot &root, const DeleteContext &deleteContext) {
    // Las tres formas de «eliminar» del gestor, con nombres distintos porque hacen cosas distintas (Docs 12 §9).
    const auto choose = [this, &root] {
      actionRoot_ = root.entry.path;
      actionName_ = root.entry.name;
    };
    if (ImGui::Button(Strings::PROJECTS_REMOVE)) {
      choose();
      ImGui::OpenPopup("###AeRemoveRoot");
    }
    probe.MarkLastItem("projects.remove");
    ImGui::SameLine();
    ImGui::BeginDisabled(root.report.state == RootState::Missing);
    if (ImGui::Button(Strings::PROJECTS_CLEAN)) {
      choose();
      playerFiles_ = PlayerFiles(root.entry.path);
      ImGui::OpenPopup("###AeCleanRoot");
    }
    probe.MarkLastItem("projects.clean");
    ImGui::SameLine();
    if (ImGui::Button(Strings::PROJECTS_DELETE)) {
      choose();
      deleteCheck_ = CheckDelete(root.entry.path, deleteContext);
      typedName_.clear();
      ImGui::OpenPopup("###AeDeleteRoot");
    }
    ImGui::EndDisabled();
    probe.MarkLastItem("projects.delete");
  }

  void ProjectWindow::DrawRootPopups(ProjectManager &manager, UiProbe &probe, const DeleteContext &deleteContext) {
    if (confirmDelete_) {
      ImGui::OpenPopup("###AeDeleteRoot"); // pedido por «Quitar...» de una muestra, fuera de su identificador
      confirmDelete_ = false;
    }
    const ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    const float wrap = ImGui::GetFontSize() * 32.f;
    const auto place = [] { ImGui::SetNextWindowPos(ImGui::GetWindowViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f)); };

    place();
    if (ImGui::BeginPopupModal((std::string(Strings::REMOVE_TITLE) + "###AeRemoveRoot").c_str(), nullptr, flags)) {
      ImGui::PushTextWrapPos(wrap);
      ImGui::TextUnformatted(Printf(Strings::REMOVE_TEXT, actionName_.c_str()).c_str());
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Strings::REMOVE_CONFIRM)) {
        const DocumentResult removed = manager.RemoveFromList(actionRoot_);
        Say(removed ? Printf(Strings::REMOVE_DONE, actionName_.c_str()) : removed.message, !removed);
        selected_ = -1;
        ImGui::CloseCurrentPopup();
      }
      probe.MarkLastItem("remove.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        ImGui::CloseCurrentPopup();
      }
      probe.MarkLastItem("remove.cancel");
      ImGui::EndPopup();
    }

    place();
    if (ImGui::BeginPopupModal((std::string(Strings::CLEAN_TITLE) + "###AeCleanRoot").c_str(), nullptr, flags)) {
      ImGui::PushTextWrapPos(wrap);
      ImGui::TextUnformatted(Printf(Strings::CLEAN_TEXT, actionName_.c_str()).c_str());
      ImGui::TextDisabled("%s", Utf8(actionRoot_ / "Build").c_str());
      if (playerFiles_.empty()) {
        ImGui::TextUnformatted(Strings::CLEAN_KEEP_NONE);
      } else {
        ImGui::TextUnformatted(Printf(Strings::CLEAN_KEEP, static_cast<int>(playerFiles_.size())).c_str());
        for (const std::string &file : playerFiles_) {
          ImGui::BulletText("%s", file.c_str());
        }
      }
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Strings::CLEAN_CONFIRM)) {
        const CleanResult cleaned = CleanBuild(actionRoot_);
        switch (cleaned.outcome) {
        case CleanOutcome::Cleaned:
          Say(Printf(Strings::CLEAN_DONE, static_cast<int>(cleaned.kept.size())), false);
          break;
        case CleanOutcome::NothingToClean:
          Say(Strings::CLEAN_NOTHING, false);
          break;
        case CleanOutcome::InUse:
          Say(std::string(Strings::CLEAN_IN_USE) + " (" + cleaned.detail + ")", true);
          break;
        case CleanOutcome::Failed:
          Say(std::string(Strings::CLEAN_FAILED) + " " + cleaned.detail, true);
          break;
        }
        (void)manager.Refresh(); // el estado de la raíz pasa a «Sin compilar»
        ImGui::CloseCurrentPopup();
      }
      probe.MarkLastItem("clean.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        ImGui::CloseCurrentPopup();
      }
      probe.MarkLastItem("clean.cancel");
      ImGui::EndPopup();
    }

    place();
    if (ImGui::BeginPopupModal((std::string(Strings::DELETE_TITLE) + "###AeDeleteRoot").c_str(), nullptr, flags)) {
      ImGui::PushTextWrapPos(wrap);
      if (!deleteCheck_.Allowed()) {
        // Cada guarda que falla, con su causa: no se ofrece eliminar y no se ha tocado nada.
        Widgets::Error(Printf(Strings::DELETE_REFUSED, actionName_.c_str()));
        for (const GuardProblem &problem : deleteCheck_.problems) {
          ImGui::BulletText("%s", GuardText(problem).c_str());
        }
        probe.MarkLastItem("delete.problem");
      } else {
        ImGui::TextUnformatted(Strings::DELETE_TEXT);
        ImGui::TextDisabled("%s", Utf8(actionRoot_).c_str());
        if (deleteCheck_.git && deleteCheck_.git->changes > 0) {
          Widgets::Warning(Printf(Strings::GIT_CHANGES, deleteCheck_.git->changes));
        }
        if (deleteCheck_.git && !deleteCheck_.git->remote) {
          Widgets::Warning(Strings::GIT_NO_REMOTE);
        }
        ImGui::TextUnformatted(Printf(Strings::DELETE_TYPE, actionName_.c_str()).c_str());
        ImGui::SetNextItemWidth(wrap * 0.6f);
        Widgets::InputString("##typed", typedName_);
        probe.MarkLastItem("delete.name");
        ImGui::BeginDisabled(typedName_ != actionName_);
        if (ImGui::Button(Strings::DELETE_CONFIRM)) {
          const std::string error = DeleteRoot(actionRoot_, actionName_, typedName_, deleteContext);
          if (error.empty()) {
            (void)manager.RemoveFromList(actionRoot_); // ya no existe: tampoco en la lista
            Say(Printf(Strings::DELETE_DONE, actionName_.c_str()), false);
            selected_ = -1;
          } else {
            Say(std::string(Strings::DELETE_FAILED) + " " + error, true);
          }
          ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        probe.MarkLastItem("delete.confirm");
        ImGui::SameLine();
      }
      ImGui::PopTextWrapPos();
      if (ImGui::Button(deleteCheck_.Allowed() ? Strings::CANCEL : Strings::CLOSE)) {
        ImGui::CloseCurrentPopup();
      }
      probe.MarkLastItem("delete.cancel");
      ImGui::EndPopup();
    }
  }

  void ProjectWindow::StartOver(ProjectManager &manager, const std::filesystem::path &existingRoot) {
    newRoot_ = existingRoot.empty();
    existingRoot_ = -1;
    if (!existingRoot.empty()) {
      const auto &roots = manager.Roots();
      const auto found = std::ranges::find_if(roots, [&existingRoot](const ManagedRoot &root) { return SameRoot(root.entry.path, existingRoot); });
      existingRoot_ = found != roots.end() ? static_cast<int>(found - roots.begin()) : -1;
    }
    rootName_.clear();
    projectName_.clear();
    id_.clear();
    title_.clear();
    controls_.clear();
    order_ = 0;
    visible_ = true;
    partName_.clear();
    created_ = false;
    createdRoot_.clear();
    (void)manager.StartWizard(existingRoot);
  }

  void ProjectWindow::SyncWizard(ProjectManager &manager, const std::filesystem::path &projectsFolder) {
    CreateWizard *wizard = manager.Wizard();
    if (wizard == nullptr) {
      return;
    }
    WizardInput &input = wizard->Edit();
    input.existingRoot = !newRoot_;
    if (newRoot_) {
      input.root = rootName_.empty() ? std::filesystem::path() : NormalizeFolder(projectsFolder / AeProject::Text::PathFromUtf8(rootName_));
      input.projectName = projectName_;
    } else {
      const auto &roots = manager.Roots();
      input.root = existingRoot_ >= 0 && existingRoot_ < static_cast<int>(roots.size()) ? roots[static_cast<std::size_t>(existingRoot_)].entry.path
                                                                                         : std::filesystem::path();
      input.projectName.clear();
    }
    input.request.id = id_;
    input.request.title = title_.empty() ? std::nullopt : std::optional<std::string>(title_);
    input.request.controls = controls_.empty() ? std::nullopt : std::optional<std::string>(controls_);
    input.request.order = order_ > 0 ? std::optional<int>(order_) : std::nullopt;
    input.request.hidden = !visible_;
  }

  void ProjectWindow::DrawNew(ProjectManager &manager, UiProbe &probe, float scale, const std::filesystem::path &projectsFolder,
                              ProjectWindowResult &result) {
    if (!manager.Ready()) {
      return;
    }
    CreateWizard *wizard = manager.Wizard();
    if (wizard == nullptr) {
      StartOver(manager, {});
      wizard = manager.Wizard();
    }
    if (created_) {
      ImGui::TextWrapped("%s", message_.c_str());
      if (ImGui::Button(Strings::PROJECTS_OPEN)) {
        result.open = createdRoot_;
      }
      probe.MarkLastItem("wizard.open_created");
      ImGui::SameLine();
      if (ImGui::Button(Strings::WIZARD_START_OVER)) {
        StartOver(manager, {});
      }
      probe.MarkLastItem("wizard.start_over");
      return;
    }

    const AeProject::Catalog &catalog = *manager.Catalog();
    const WizardStep step = wizard->Step();
    ImGui::Text(Strings::WIZARD_STEP, wizard->StepIndex() + 1, WIZARD_STEPS, StepTitle(step));
    ImGui::Separator();
    bool changed = false;
    const float field = 420.f * scale;

    switch (step) {
    case WizardStep::Location: {
      if (ImGui::RadioButton(Strings::WIZARD_NEW_ROOT, newRoot_)) {
        newRoot_ = true;
        changed = true;
      }
      probe.MarkLastItem("wizard.mode.new");
      ImGui::SameLine();
      ImGui::BeginDisabled(manager.Roots().empty());
      if (ImGui::RadioButton(Strings::WIZARD_EXISTING_ROOT, !newRoot_)) {
        newRoot_ = false;
        changed = true;
      }
      ImGui::EndDisabled();
      probe.MarkLastItem("wizard.mode.existing");
      if (newRoot_) {
        ImGui::SetNextItemWidth(field);
        changed |= Widgets::InputString(Strings::WIZARD_ROOT_NAME, rootName_);
        probe.MarkLastItem("wizard.root_name");
        if (!rootName_.empty()) {
          Widgets::Hint(Printf(Strings::WIZARD_ROOT_PATH, Utf8(NormalizeFolder(projectsFolder / AeProject::Text::PathFromUtf8(rootName_))).c_str()));
        }
        ImGui::SetNextItemWidth(field);
        changed |= Widgets::InputString(Strings::WIZARD_PROJECT_NAME, projectName_);
        probe.MarkLastItem("wizard.project");
        Widgets::Hint(Strings::WIZARD_PROJECT_HELP);
      } else {
        const auto &roots = manager.Roots();
        ImGui::TextUnformatted(Strings::WIZARD_ROOT_LIST);
        for (int index = 0; index < static_cast<int>(roots.size()); ++index) {
          const ManagedRoot &root = roots[static_cast<std::size_t>(index)];
          ImGui::BeginDisabled(!CanOpen(root.report.state));
          ImGui::PushID(index);
          if (ImGui::RadioButton(root.entry.name.c_str(), existingRoot_ == index)) {
            existingRoot_ = index;
            changed = true;
          }
          ImGui::PopID();
          ImGui::EndDisabled();
          probe.MarkLastItem("wizard.root." + std::to_string(index));
        }
      }
      ImGui::Spacing();
      ImGui::SetNextItemWidth(field);
      changed |= Widgets::InputString(Strings::WIZARD_ID, id_);
      probe.MarkLastItem("wizard.id");
      Widgets::Hint(Strings::WIZARD_ID_HELP);
      break;
    }
    case WizardStep::Profile: {
      for (const auto &[key, profile] : catalog.profiles) {
        ImGui::BeginDisabled(!profile.available);
        if (ImGui::RadioButton(key.c_str(), wizard->Input().request.profile == key)) {
          AeProject::AuthorRequest &request = wizard->Edit().request;
          request.profile = key;
          request.enable.clear(); // las capacidades de otro perfil no valen para este
          request.disable.clear();
        }
        ImGui::EndDisabled();
        probe.MarkLastItem("wizard.profile." + key);
        ImGui::Indent();
        Widgets::Hint(profile.summary);
        if (!profile.available) {
          Widgets::Warning(Printf(Strings::WIZARD_PROFILE_PLANNED, profile.phase.c_str()));
        }
        ImGui::Unindent();
      }
      break;
    }
    case WizardStep::Capabilities: {
      if (const AeProject::Profile *profile = catalog.FindProfile(wizard->Input().request.profile)) {
        Widgets::Hint(Printf(Strings::WIZARD_ALWAYS, Joined(profile->required).c_str()));
      }
      for (const CapabilityChoice &choice : CapabilityChoices(catalog, wizard->Input().request.profile)) {
        const AeProject::AuthorRequest &request = wizard->Input().request;
        bool on = choice.defaultOn ? !Contains(request.disable, choice.id) : Contains(request.enable, choice.id);
        ImGui::BeginDisabled(!choice.available);
        const std::string label = choice.id + (choice.defaultOn ? std::string(" ") + Strings::WIZARD_DEFAULT_ON : std::string());
        if (ImGui::Checkbox(label.c_str(), &on)) {
          AeProject::AuthorRequest &edited = wizard->Edit().request;
          if (choice.defaultOn) {
            Toggle(edited.disable, choice.id, !on);
          } else {
            Toggle(edited.enable, choice.id, on);
          }
        }
        ImGui::EndDisabled();
        probe.MarkLastItem("wizard.capability." + choice.id);
        ImGui::Indent();
        Widgets::Hint(choice.available ? choice.summary : Printf(Strings::WIZARD_PROFILE_PLANNED, choice.phase.c_str()));
        ImGui::Unindent();
      }
      break;
    }
    case WizardStep::Menu: {
      ImGui::SetNextItemWidth(field);
      changed |= Widgets::InputString(Strings::WIZARD_MENU_TITLE, title_, 0, id_.c_str());
      probe.MarkLastItem("wizard.title");
      ImGui::TextUnformatted(Strings::WIZARD_MENU_CONTROLS);
      changed |= Widgets::InputStringMultiline("##controls", controls_, ImVec2(field * 1.4f, ImGui::GetTextLineHeight() * 5.f));
      probe.MarkLastItem("wizard.controls");
      Widgets::Hint(Strings::WIZARD_MENU_CONTROLS_HELP);
      ImGui::SetNextItemWidth(field * 0.4f);
      if (ImGui::InputInt(Strings::WIZARD_MENU_ORDER, &order_)) {
        order_ = std::clamp(order_, 0, AeProject::MAX_MENU_ORDER);
        changed = true;
      }
      probe.MarkLastItem("wizard.order");
      Widgets::Hint(Strings::WIZARD_MENU_ORDER_HELP);
      changed |= ImGui::Checkbox(Strings::WIZARD_MENU_VISIBLE, &visible_);
      probe.MarkLastItem("wizard.visible");
      break;
    }
    case WizardStep::Parts: {
      Widgets::Hint(Strings::WIZARD_PARTS_HELP);
      const std::vector<std::string> parts = wizard->Input().request.parts;
      if (parts.empty()) {
        ImGui::TextUnformatted(Strings::WIZARD_NO_PARTS);
      }
      for (const std::string &part : parts) {
        ImGui::BulletText("%s", part.c_str());
        ImGui::SameLine();
        ImGui::PushID(part.c_str());
        if (ImGui::SmallButton(Strings::WIZARD_PART_REMOVE)) {
          std::erase(wizard->Edit().request.parts, part);
        }
        ImGui::PopID();
        probe.MarkLastItem("wizard.part_remove." + part);
      }
      ImGui::SetNextItemWidth(field * 0.6f);
      const bool enter = Widgets::InputString(Strings::WIZARD_PART_NAME, partName_, ImGuiInputTextFlags_EnterReturnsTrue);
      probe.MarkLastItem("wizard.part_name");
      ImGui::SameLine();
      ImGui::BeginDisabled(partName_.empty());
      const bool add = ImGui::Button(Strings::WIZARD_PART_ADD);
      ImGui::EndDisabled();
      probe.MarkLastItem("wizard.part_add");
      if ((add || enter) && !partName_.empty()) {
        if (!Contains(wizard->Input().request.parts, partName_)) {
          wizard->Edit().request.parts.push_back(partName_);
        }
        partName_.clear();
      }
      break;
    }
    case WizardStep::Plan: {
      const std::optional<AeProject::CreatePlan> &plan = wizard->Plan();
      if (plan) {
        ImGui::TextUnformatted(Strings::WIZARD_PLAN_CAPABILITIES);
        for (const AeProject::ResolvedModule &module : plan->resolution.modules) {
          ImGui::BulletText("%s: %s", module.id.c_str(), AeProject::ReasonText(module).c_str());
        }
        ImGui::Spacing();
        ImGui::TextUnformatted(Strings::WIZARD_PLAN_FILES);
        if (ImGui::BeginTable("##plan", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
          ImGui::TableSetupColumn("##estado", ImGuiTableColumnFlags_WidthFixed, 110.f * scale);
          ImGui::TableSetupColumn("##ruta", ImGuiTableColumnFlags_WidthStretch);
          for (const AeProject::FilePlan &file : plan->files) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const bool conflict = file.status == AeProject::FileStatus::Conflict;
            ImGui::TextColored(conflict ? ImVec4(1.f, 0.45f, 0.42f, 1.f) : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", FileStatusText(file.status));
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(file.file.path.c_str());
          }
          ImGui::EndTable();
        }
        if (plan->complete) {
          Widgets::Warning(Strings::WIZARD_PLAN_COMPLETE);
        } else if (plan->recovering) {
          Widgets::Warning(Strings::WIZARD_PLAN_RECOVERING);
        }
      }
      const std::vector<AeProject::Problem> &problems = wizard->Problems();
      if (!problems.empty()) {
        Widgets::Error(Strings::WIZARD_PLAN_CONFLICTS);
        for (const AeProject::Problem &problem : problems) {
          Widgets::Error(AeProject::Format(problem));
        }
      }
      break;
    }
    }
    if (changed) {
      SyncWizard(manager, projectsFolder);
    }

    // Lo que falta en este paso, con archivo y campo; el plan muestra los suyos arriba.
    if (step != WizardStep::Plan) {
      for (const AeProject::Problem &problem : wizard->StepProblems(step)) {
        Widgets::Error(AeProject::Format(problem));
      }
    }
    ImGui::Separator();
    ImGui::BeginDisabled(step == WizardStep::Location);
    if (ImGui::Button(Strings::WIZARD_BACK)) {
      wizard->Back();
    }
    ImGui::EndDisabled();
    probe.MarkLastItem("wizard.back");
    ImGui::SameLine();
    if (step != WizardStep::Plan) {
      ImGui::BeginDisabled(!wizard->StepProblems(step).empty());
      if (ImGui::Button(Strings::WIZARD_NEXT)) {
        (void)wizard->Next();
      }
      ImGui::EndDisabled();
      probe.MarkLastItem("wizard.next");
    } else {
      ImGui::BeginDisabled(!wizard->CanCreate());
      if (ImGui::Button(Strings::WIZARD_CREATE)) {
        const std::string id = wizard->Input().request.id;
        const AddResult created = manager.Create();
        if (created.Listed()) {
          created_ = true;
          createdRoot_ = created.root;
          Say(Printf(Strings::WIZARD_CREATED, id.c_str(), Utf8(created.root).c_str()), false);
        } else {
          Say(Printf(Strings::WIZARD_NOT_CREATED, created.detail.c_str()), true);
        }
      }
      ImGui::EndDisabled();
      probe.MarkLastItem("wizard.create");
    }
  }

  void ProjectWindow::DrawSamplesOffer(UiProbe &probe, const SamplesView &samples, ProjectWindowResult &result) {
    // Docs 12 §11: hasta pulsar «Descargar» no se abre ninguna conexión, no se lanza nada y no se escribe más que la preferencia.
    const SampleInfo &sample = samples.manifest->samples.front();
    ImGui::SeparatorText(sample.title.c_str());
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextUnformatted(Printf(Strings::SAMPLES_OFFER_TEXT, Megabytes(sample.bytes)).c_str());
    ImGui::PopTextWrapPos();
    probe.MarkLastItem("samples.offer");
    if (ImGui::Button(Strings::SAMPLES_DOWNLOAD)) {
      result.downloadSample = sample.id;
      offerDismissed_ = true;
      tab_ = ProjectTab::Samples; // allí se ve cómo va
    }
    probe.MarkLastItem("samples.offer.download");
    ImGui::SameLine();
    if (ImGui::Button(Strings::SAMPLES_LATER)) {
      offerDismissed_ = true;
      result.neverOfferSamples = neverOffer_;
    }
    probe.MarkLastItem("samples.offer.later");
    ImGui::SameLine();
    ImGui::Checkbox(Strings::SAMPLES_NEVER, &neverOffer_);
    probe.MarkLastItem("samples.offer.never");
  }

  void ProjectWindow::DrawSamples(ProjectManager &manager, UiProbe &probe, const SamplesView &samples, const DeleteContext &deleteContext,
                                  ProjectWindowResult &result) {
    ImGui::PushTextWrapPos(0.f);
    Widgets::Hint(Strings::SAMPLES_INTRO);
    if (samples.manifest == nullptr) {
      Widgets::Error(Printf(Strings::SAMPLES_NO_MANIFEST, samples.manifestError.c_str()));
      ImGui::PopTextWrapPos();
      return;
    }
    if (samples.manifest->samples.empty()) {
      Widgets::Hint(Strings::SAMPLES_NONE);
    }
    const SampleInstaller *installer = samples.installer;
    const bool busy = installer != nullptr && installer->Busy();
    for (const SampleInfo &sample : samples.manifest->samples) {
      ImGui::PushID(sample.id.c_str());
      ImGui::SeparatorText(sample.title.c_str());
      ImGui::TextUnformatted(sample.summary.c_str());
      ImGui::TextDisabled("%s %s", Printf(Strings::SAMPLES_SIZE, Megabytes(sample.bytes)).c_str(), SourceText(sample).c_str());
      const ManagedRoot *installed = InstalledSample(manager, sample);
      const bool mine = installer != nullptr && installer->SampleId() == sample.id;
      if (mine && busy) {
        // En curso: lo último que dijeron git o CMake, y la forma de pararlo sin dejar nada a medias.
        ImGui::TextUnformatted(Strings::SAMPLES_RUNNING);
        const std::vector<std::string> &output = installer->Output();
        for (std::size_t line = output.size() > 3 ? output.size() - 3 : 0; line < output.size(); ++line) {
          ImGui::TextDisabled("%s", output[line].c_str());
        }
        if (ImGui::Button(Strings::SAMPLES_CANCEL)) {
          result.cancelSample = true;
        }
        probe.MarkLastItem("samples.cancel." + sample.id);
      } else if (installed != nullptr) {
        ImGui::TextUnformatted(Printf(Strings::SAMPLES_INSTALLED, Utf8(installed->entry.path).c_str()).c_str());
        ImGui::BeginDisabled(!CanOpen(installed->report.state));
        if (ImGui::Button(Strings::SAMPLES_OPEN)) {
          result.open = installed->entry.path;
        }
        ImGui::EndDisabled();
        probe.MarkLastItem("samples.open." + sample.id);
        ImGui::SameLine();
        if (ImGui::Button(Strings::SAMPLES_REMOVE)) {
          // «Quitar» es «Eliminar del disco» con sus guardas y su confirmación: la muestra va a la papelera.
          actionRoot_ = installed->entry.path;
          actionName_ = installed->entry.name;
          deleteCheck_ = CheckDelete(installed->entry.path, deleteContext);
          typedName_.clear();
          confirmDelete_ = true;
        }
        probe.MarkLastItem("samples.remove." + sample.id);
      } else {
        ImGui::TextUnformatted(Printf(Strings::SAMPLES_TARGET, Utf8(SampleDestination(samples.projectsFolder, sample)).c_str()).c_str());
        ImGui::BeginDisabled(busy);
        if (ImGui::Button(Strings::SAMPLES_DOWNLOAD)) {
          result.downloadSample = sample.id;
        }
        ImGui::EndDisabled();
        probe.MarkLastItem("samples.download." + sample.id);
      }
      // Cómo terminó la última vez: instalada, cancelada o la causa del fallo.
      if (mine && !busy) {
        switch (installer->State()) {
        case SampleState::Installed:
          Widgets::Hint(Strings::SAMPLES_DONE);
          break;
        case SampleState::Cancelled:
          Widgets::Warning(Strings::SAMPLES_CANCELLED);
          break;
        case SampleState::Failed:
          Widgets::Error(SampleFailureText(*installer));
          break;
        case SampleState::Idle:
        case SampleState::Running:
          break;
        }
        probe.MarkLastItem("samples.status." + sample.id);
      }
      ImGui::PopID();
    }
    ImGui::PopTextWrapPos();
  }
} // namespace AeEditor
